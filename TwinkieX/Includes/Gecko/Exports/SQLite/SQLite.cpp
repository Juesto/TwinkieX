#include "pch.h"
#include "SQLite.h"
#include <ModuleApi/SQLite.h>
#include <Gecko/Exports/Global/MemoryBuffer/MemoryBuffer.h>
#include <sqlite/sqlite3.h>

namespace Gecko::Exports::SQLite
{
	static thread_local std::string s_LastError;

	static void Fail(const std::string& Detail)
	{
		s_LastError = Detail;
		if (asIScriptContext* Ctx = asGetActiveContext()) Ctx->SetException(Detail.c_str());
	}

	static std::string ErrorOf(sqlite3_stmt* Stmt)
	{
		const char* Message = sqlite3_errmsg(sqlite3_db_handle(Stmt));
		return Message ? Message : "unknown error";
	}

	class Database;

	class Statement
	{
		int RefCount = 1;
		Database* Owner = nullptr;
		std::vector<sqlite3_stmt*> Statements;
		std::vector<std::pair<std::string, int>> Columns;

	public:
		Statement(Database* Db, std::vector<sqlite3_stmt*>&& List);
		Statement(const Statement&) = delete;
		Statement& operator=(const Statement&) = delete;
		~Statement();

		void AddRef() { RefCount++; }
		void Release() { if (!--RefCount) delete this; }

		bool Single()
		{
			if (Statements.size() == 1) return true;
			Fail("Statement count is not 1, this is probably not what you meant to do");
			return false;
		}

		void Execute()
		{
			for (sqlite3_stmt* Stmt : Statements)
			{
				int Result = sqlite3_step(Stmt);
				if (Result == SQLITE_MISUSE) return;
				if (Result == SQLITE_ERROR)
				{
					Fail(ErrorOf(Stmt));
					return;
				}
			}
		}

		bool NextRow()
		{
			if (!Single()) return false;
			sqlite3_stmt* Stmt = Statements[0];
			int Result = sqlite3_step(Stmt);
			if (Result == SQLITE_ERROR)
			{
				Fail(ErrorOf(Stmt));
				return false;
			}
			if (Result != SQLITE_ROW) return false;

			if (Columns.empty())
			{
				int Count = sqlite3_column_count(Stmt);
				for (int Index = 0; Index < Count; Index++)
				{
					const char* Name = sqlite3_column_name(Stmt, Index);
					std::string Key = Name ? Name : "";
					auto Found = std::find_if(Columns.begin(), Columns.end(), [&](const auto& Item) { return Item.first == Key; });
					if (Found != Columns.end()) Found->second = Index;
					else Columns.emplace_back(Key, Index);
				}
			}
			return true;
		}

		void Reset()
		{
			for (sqlite3_stmt* Stmt : Statements) sqlite3_reset(Stmt);
		}

		std::string GetQuery()
		{
			std::string Result;
			for (sqlite3_stmt* Stmt : Statements)
			{
				if (!Result.empty()) Result += ' ';
				const char* Text = sqlite3_sql(Stmt);
				if (Text) Result += Text;
				Result += ';';
			}
			return Result;
		}

		std::string GetQueryExpanded()
		{
			std::string Result;
			for (sqlite3_stmt* Stmt : Statements)
			{
				if (!Result.empty()) Result += ' ';
				char* Text = sqlite3_expanded_sql(Stmt);
				if (Text) Result += Text;
				if (Text) sqlite3_free(Text);
				Result += ';';
			}
			return Result;
		}

		int GetColumnCount()
		{
			if (!Single()) return 0;
			return sqlite3_column_count(Statements[0]);
		}

		std::string GetColumnName(int Index)
		{
			if (!Single()) return {};
			if (Index < 0 or Index >= sqlite3_column_count(Statements[0]))
			{
				Fail("Index out of range");
				return {};
			}
			const char* Name = sqlite3_column_name(Statements[0], Index);
			return Name ? Name : "";
		}

		int FindColumn(const std::string& Name)
		{
			if (!Single()) return -1;
			for (const auto& Item : Columns) if (Item.first == Name) return Item.second;
			return -1;
		}

		int GetColumnInt(const std::string& Name)
		{
			int Index = FindColumn(Name);
			return Index == -1 ? 0 : sqlite3_column_int(Statements[0], Index);
		}

		int64_t GetColumnInt64(const std::string& Name)
		{
			int Index = FindColumn(Name);
			return Index == -1 ? 0 : sqlite3_column_int64(Statements[0], Index);
		}

		double GetColumnDouble(const std::string& Name)
		{
			int Index = FindColumn(Name);
			return Index == -1 ? 0.0 : sqlite3_column_double(Statements[0], Index);
		}

		float GetColumnFloat(const std::string& Name)
		{
			return (float)GetColumnDouble(Name);
		}

		std::string GetColumnString(const std::string& Name)
		{
			int Index = FindColumn(Name);
			if (Index == -1) return {};
			const unsigned char* Text = sqlite3_column_text(Statements[0], Index);
			if (!Text) return {};
			return std::string((const char*)Text, (size_t)sqlite3_column_bytes(Statements[0], Index));
		}

		std::vector<uint8_t> GetColumnBytes(const std::string& Name)
		{
			int Index = FindColumn(Name);
			if (Index == -1) return {};
			const uint8_t* Data = (const uint8_t*)sqlite3_column_blob(Statements[0], Index);
			int Size = sqlite3_column_bytes(Statements[0], Index);
			if (!Data or Size <= 0) return {};
			return std::vector<uint8_t>(Data, Data + Size);
		}

		MemoryBuffer* GetColumnBuffer(const std::string& Name)
		{
			std::vector<uint8_t> Bytes = GetColumnBytes(Name);
			return Bytes.empty() ? new MemoryBuffer() : new MemoryBuffer(Bytes.data(), (uint64_t)Bytes.size());
		}

		int ParameterIndex(const std::string& Name)
		{
			return sqlite3_bind_parameter_index(Statements[0], Name.c_str());
		}

		void Check(int Result)
		{
			if (Result != SQLITE_OK) Fail(ErrorOf(Statements[0]));
		}

		void BindDouble(int Index, double Value)
		{
			if (Single()) Check(sqlite3_bind_double(Statements[0], Index, Value));
		}

		void BindInt64(int Index, int64_t Value)
		{
			if (Single()) Check(sqlite3_bind_int64(Statements[0], Index, Value));
		}

		void BindText(int Index, const std::string& Value)
		{
			if (Single()) Check(sqlite3_bind_text(Statements[0], Index, Value.data(), (int)Value.size(), SQLITE_TRANSIENT));
		}

		void BindBytes(int Index, const uint8_t* Data, size_t Size)
		{
			if (Single()) Check(sqlite3_bind_blob(Statements[0], Index, Data ? (const void*)Data : (const void*)"", (int)Size, SQLITE_TRANSIENT));
		}

		void BindBlob(int Index, const MemoryBuffer& Value)
		{
			uint64_t Position = Value.GetPosition();
			uint64_t Size = Value.GetSize() > Position ? Value.GetSize() - Position : 0;
			BindBytes(Index, Value.GetData() ? Value.GetData() + Position : nullptr, (size_t)Size);
		}

		void BindDoubleNamed(const std::string& Name, double Value) { if (Single()) BindDouble(ParameterIndex(Name), Value); }
		void BindInt64Named(const std::string& Name, int64_t Value) { if (Single()) BindInt64(ParameterIndex(Name), Value); }
		void BindTextNamed(const std::string& Name, const std::string& Value) { if (Single()) BindText(ParameterIndex(Name), Value); }
		void BindBlobNamed(const std::string& Name, const MemoryBuffer& Value) { if (Single()) BindBlob(ParameterIndex(Name), Value); }
	};

	class Database
	{
		int RefCount = 1;
		sqlite3* Handle = nullptr;

	public:
		explicit Database(sqlite3* Db) : Handle(Db) {}
		Database(const Database&) = delete;
		Database& operator=(const Database&) = delete;
		~Database() { if (Handle) sqlite3_close_v2(Handle); }

		void AddRef() { RefCount++; }
		void Release() { if (!--RefCount) delete this; }

		bool PrepareAll(const std::string& Query, std::vector<sqlite3_stmt*>& Out)
		{
			const char* Cursor = Query.c_str();
			const char* End = Cursor + Query.size();
			while (Cursor < End and *Cursor)
			{
				sqlite3_stmt* Stmt = nullptr;
				const char* Tail = nullptr;
				if (sqlite3_prepare_v2(Handle, Cursor, (int)(End - Cursor), &Stmt, &Tail) != SQLITE_OK)
				{
					std::string Message = sqlite3_errmsg(Handle);
					for (sqlite3_stmt* Item : Out) sqlite3_finalize(Item);
					Out.clear();
					Fail(Message);
					return false;
				}
				if (Stmt) Out.push_back(Stmt);
				if (!Tail or Tail <= Cursor) break;
				Cursor = Tail;
			}

			if (Out.empty())
			{
				Fail("Invalid statement!");
				return false;
			}
			return true;
		}

		void Execute(const std::string& Query)
		{
			const char* Cursor = Query.c_str();
			const char* End = Cursor + Query.size();
			bool Ran = false;
			while (Cursor < End and *Cursor)
			{
				sqlite3_stmt* Stmt = nullptr;
				const char* Tail = nullptr;
				if (sqlite3_prepare_v2(Handle, Cursor, (int)(End - Cursor), &Stmt, &Tail) != SQLITE_OK)
				{
					Fail(sqlite3_errmsg(Handle));
					return;
				}
				if (Stmt)
				{
					Ran = true;
					int Result = SQLITE_ROW;
					while (Result == SQLITE_ROW) Result = sqlite3_step(Stmt);
					std::string Message = Result == SQLITE_DONE ? std::string() : sqlite3_errmsg(Handle);
					sqlite3_finalize(Stmt);
					if (not Message.empty())
					{
						Fail(Message);
						return;
					}
				}
				if (!Tail or Tail <= Cursor) break;
				Cursor = Tail;
			}
			if (not Ran) Fail("Invalid statement!");
		}

		Statement* Prepare(const std::string& Query)
		{
			std::vector<sqlite3_stmt*> List;
			if (!PrepareAll(Query, List)) return nullptr;
			return new Statement(this, std::move(List));
		}
	};

	Statement::Statement(Database* Db, std::vector<sqlite3_stmt*>&& List) : Owner(Db), Statements(std::move(List))
	{
		Owner->AddRef();
	}

	Statement::~Statement()
	{
		for (sqlite3_stmt* Stmt : Statements) sqlite3_finalize(Stmt);
		Owner->Release();
	}

	static Database* OpenDatabase(const std::string& Path)
	{
		sqlite3* Handle = nullptr;
		if (sqlite3_open_v2(Path.c_str(), &Handle, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_EXRESCODE, nullptr) != SQLITE_OK)
		{
			std::string Message = Handle ? sqlite3_errmsg(Handle) : "unable to open database";
			if (Handle) sqlite3_close_v2(Handle);
			Fail(Message);
			return nullptr;
		}
		return new Database(Handle);
	}

	/*
	!CompatMeta
	for     SQLite
	with    SQLite::Database@ Database()
	with    SQLite::Database@ Database(const string&in path)
	with    void $beh5()
	with    void $beh6()
	being   behavior
	of      Database
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Database* Database_Factory() { return OpenDatabase(":memory:"); }
	static Database* Database_FactoryPath(const std::string& Path) { return OpenDatabase(Path); }

	/*
	!CompatMeta
	for     SQLite
	with    void Execute(const string&in query)
	with    SQLite::Statement@ Prepare(const string&in query)
	being   method
	of      Database
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void Database_Execute(const std::string& Query, Database* Self) { Self->Execute(Query); }
	static Statement* Database_Prepare(const std::string& Query, Database* Self) { return Self->Prepare(Query); }

	/*
	!CompatMeta
	for     SQLite
	with    void $beh5()
	with    void $beh6()
	being   behavior
	of      Statement
	declare full
	since   v1.0.0
	!CompatMeta
	*/

	/*
	!CompatMeta
	for     SQLite
	with    void Reset()
	with    void Execute()
	with    bool NextRow()
	with    string GetQuery()
	with    string GetQueryExpanded()
	with    int GetColumnCount()
	with    string GetColumnName(int index)
	with    float GetColumnFloat(const string&in name)
	with    double GetColumnDouble(const string&in name)
	with    int GetColumnInt(const string&in name)
	with    int64 GetColumnInt64(const string&in name)
	with    string GetColumnString(const string&in name)
	with    MemoryBuffer@ GetColumnBuffer(const string&in name)
	with    void Bind(int index, float)
	with    void Bind(int index, double)
	with    void Bind(int index, int64)
	with    void Bind(int index, const string&in)
	with    void Bind(int index, const MemoryBuffer&in)
	with    void Bind(const string&in name, float)
	with    void Bind(const string&in name, double)
	with    void Bind(const string&in name, int64)
	with    void Bind(const string&in name, const string&in)
	with    void Bind(const string&in name, const MemoryBuffer&in)
	being   method
	of      Statement
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void Statement_Reset(Statement* Self) { Self->Reset(); }
	static void Statement_Execute(Statement* Self) { Self->Execute(); }
	static bool Statement_NextRow(Statement* Self) { return Self->NextRow(); }
	static std::string Statement_GetQuery(Statement* Self) { return Self->GetQuery(); }
	static std::string Statement_GetQueryExpanded(Statement* Self) { return Self->GetQueryExpanded(); }
	static int Statement_GetColumnCount(Statement* Self) { return Self->GetColumnCount(); }
	static std::string Statement_GetColumnName(int Index, Statement* Self) { return Self->GetColumnName(Index); }
	static float Statement_GetColumnFloat(const std::string& Name, Statement* Self) { return Self->GetColumnFloat(Name); }
	static double Statement_GetColumnDouble(const std::string& Name, Statement* Self) { return Self->GetColumnDouble(Name); }
	static int Statement_GetColumnInt(const std::string& Name, Statement* Self) { return Self->GetColumnInt(Name); }
	static int64_t Statement_GetColumnInt64(const std::string& Name, Statement* Self) { return Self->GetColumnInt64(Name); }
	static std::string Statement_GetColumnString(const std::string& Name, Statement* Self) { return Self->GetColumnString(Name); }
	static MemoryBuffer* Statement_GetColumnBuffer(const std::string& Name, Statement* Self) { return Self->GetColumnBuffer(Name); }
	static void Statement_BindFloat(int Index, float Value, Statement* Self) { Self->BindDouble(Index, (double)Value); }
	static void Statement_BindDouble(int Index, double Value, Statement* Self) { Self->BindDouble(Index, Value); }
	static void Statement_BindInt64(int Index, int64_t Value, Statement* Self) { Self->BindInt64(Index, Value); }
	static void Statement_BindString(int Index, const std::string& Value, Statement* Self) { Self->BindText(Index, Value); }
	static void Statement_BindBuffer(int Index, const MemoryBuffer& Value, Statement* Self) { Self->BindBlob(Index, Value); }
	static void Statement_BindFloatNamed(const std::string& Name, float Value, Statement* Self) { Self->BindDoubleNamed(Name, (double)Value); }
	static void Statement_BindDoubleNamed(const std::string& Name, double Value, Statement* Self) { Self->BindDoubleNamed(Name, Value); }
	static void Statement_BindInt64Named(const std::string& Name, int64_t Value, Statement* Self) { Self->BindInt64Named(Name, Value); }
	static void Statement_BindStringNamed(const std::string& Name, const std::string& Value, Statement* Self) { Self->BindTextNamed(Name, Value); }
	static void Statement_BindBufferNamed(const std::string& Name, const MemoryBuffer& Value, Statement* Self) { Self->BindBlobNamed(Name, Value); }

	void Registrar(asIScriptEngine* Engine)
	{
		Engine->SetDefaultNamespace("SQLite");
		Engine->RegisterObjectType("Statement", 0, asOBJ_REF);
		Engine->RegisterObjectType("Database", 0, asOBJ_REF);

		Engine->RegisterObjectBehaviour("Statement", asBEHAVE_ADDREF, "void f()", asMETHOD(Statement, AddRef), asCALL_THISCALL);
		Engine->RegisterObjectBehaviour("Statement", asBEHAVE_RELEASE, "void f()", asMETHOD(Statement, Release), asCALL_THISCALL);
		Engine->RegisterObjectBehaviour("Database", asBEHAVE_FACTORY, "SQLite::Database@ f()", asFUNCTION(Database_Factory), asCALL_CDECL);
		Engine->RegisterObjectBehaviour("Database", asBEHAVE_FACTORY, "SQLite::Database@ f(const string&in path)", asFUNCTION(Database_FactoryPath), asCALL_CDECL);
		Engine->RegisterObjectBehaviour("Database", asBEHAVE_ADDREF, "void f()", asMETHOD(Database, AddRef), asCALL_THISCALL);
		Engine->RegisterObjectBehaviour("Database", asBEHAVE_RELEASE, "void f()", asMETHOD(Database, Release), asCALL_THISCALL);

		Engine->RegisterObjectMethod("Database", "void Execute(const string&in query)", asFUNCTION(Database_Execute), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Database", "SQLite::Statement@ Prepare(const string&in query)", asFUNCTION(Database_Prepare), asCALL_CDECL_OBJLAST);

		auto Method = [Engine](const char* Decl, const asSFuncPtr& Fn) { Engine->RegisterObjectMethod("Statement", Decl, Fn, asCALL_CDECL_OBJLAST); };
		Method("void Reset()", asFUNCTION(Statement_Reset));
		Method("void Execute()", asFUNCTION(Statement_Execute));
		Method("bool NextRow()", asFUNCTION(Statement_NextRow));
		Method("string GetQuery()", asFUNCTION(Statement_GetQuery));
		Method("string GetQueryExpanded()", asFUNCTION(Statement_GetQueryExpanded));
		Method("int GetColumnCount()", asFUNCTION(Statement_GetColumnCount));
		Method("string GetColumnName(int index)", asFUNCTION(Statement_GetColumnName));
		Method("float GetColumnFloat(const string&in name)", asFUNCTION(Statement_GetColumnFloat));
		Method("double GetColumnDouble(const string&in name)", asFUNCTION(Statement_GetColumnDouble));
		Method("int GetColumnInt(const string&in name)", asFUNCTION(Statement_GetColumnInt));
		Method("int64 GetColumnInt64(const string&in name)", asFUNCTION(Statement_GetColumnInt64));
		Method("string GetColumnString(const string&in name)", asFUNCTION(Statement_GetColumnString));
		Method("MemoryBuffer@+ GetColumnBuffer(const string&in name)", asFUNCTION(Statement_GetColumnBuffer));
		Method("void Bind(int index, float)", asFUNCTION(Statement_BindFloat));
		Method("void Bind(int index, double)", asFUNCTION(Statement_BindDouble));
		Method("void Bind(int index, int64)", asFUNCTION(Statement_BindInt64));
		Method("void Bind(int index, const string&in)", asFUNCTION(Statement_BindString));
		Method("void Bind(int index, const MemoryBuffer&in)", asFUNCTION(Statement_BindBuffer));
		Method("void Bind(const string&in name, float)", asFUNCTION(Statement_BindFloatNamed));
		Method("void Bind(const string&in name, double)", asFUNCTION(Statement_BindDoubleNamed));
		Method("void Bind(const string&in name, int64)", asFUNCTION(Statement_BindInt64Named));
		Method("void Bind(const string&in name, const string&in)", asFUNCTION(Statement_BindStringNamed));
		Method("void Bind(const string&in name, const MemoryBuffer&in)", asFUNCTION(Statement_BindBufferNamed));

		Engine->SetDefaultNamespace("");
	}
}

namespace TwinkieX::SQLite
{
	namespace GS = Gecko::Exports::SQLite;

	static GS::Statement* StatementOf(void* Impl)
	{
		return (GS::Statement*)Impl;
	}

	static GS::Statement* OperationOf(void* Impl)
	{
		GS::s_LastError.clear();
		return (GS::Statement*)Impl;
	}

	static GS::Database* DatabaseOf(void* Impl)
	{
		GS::s_LastError.clear();
		return (GS::Database*)Impl;
	}

	Statement::~Statement() { if (Impl) ((GS::Statement*)Impl)->Release(); }

	void Statement::Reset() { if (auto Self = OperationOf(Impl)) Self->Reset(); }
	void Statement::Execute() { if (auto Self = OperationOf(Impl)) Self->Execute(); }
	bool Statement::NextRow() { auto Self = OperationOf(Impl); return Self and Self->NextRow(); }
	std::string Statement::GetQuery() { auto Self = StatementOf(Impl); return Self ? Self->GetQuery() : std::string(); }
	std::string Statement::GetQueryExpanded() { auto Self = StatementOf(Impl); return Self ? Self->GetQueryExpanded() : std::string(); }
	int32_t Statement::GetColumnCount() { auto Self = StatementOf(Impl); return Self ? Self->GetColumnCount() : 0; }
	std::string Statement::GetColumnName(int32_t Index) { auto Self = StatementOf(Impl); return Self ? Self->GetColumnName(Index) : std::string(); }
	float Statement::GetColumnFloat(const std::string& Name) { auto Self = StatementOf(Impl); return Self ? Self->GetColumnFloat(Name) : 0.0f; }
	double Statement::GetColumnDouble(const std::string& Name) { auto Self = StatementOf(Impl); return Self ? Self->GetColumnDouble(Name) : 0.0; }
	int32_t Statement::GetColumnInt(const std::string& Name) { auto Self = StatementOf(Impl); return Self ? Self->GetColumnInt(Name) : 0; }
	int64_t Statement::GetColumnInt64(const std::string& Name) { auto Self = StatementOf(Impl); return Self ? Self->GetColumnInt64(Name) : 0; }
	std::string Statement::GetColumnString(const std::string& Name) { auto Self = StatementOf(Impl); return Self ? Self->GetColumnString(Name) : std::string(); }
	std::vector<uint8_t> Statement::GetColumnBuffer(const std::string& Name) { auto Self = StatementOf(Impl); return Self ? Self->GetColumnBytes(Name) : std::vector<uint8_t>(); }

	void Statement::BindFloat(int32_t Index, float Value) { if (auto Self = OperationOf(Impl)) Self->BindDouble(Index, (double)Value); }
	void Statement::BindDouble(int32_t Index, double Value) { if (auto Self = OperationOf(Impl)) Self->BindDouble(Index, Value); }
	void Statement::BindInt64(int32_t Index, int64_t Value) { if (auto Self = OperationOf(Impl)) Self->BindInt64(Index, Value); }
	void Statement::BindString(int32_t Index, const std::string& Value) { if (auto Self = OperationOf(Impl)) Self->BindText(Index, Value); }
	void Statement::BindBuffer(int32_t Index, const std::vector<uint8_t>& Value) { if (auto Self = OperationOf(Impl)) Self->BindBytes(Index, Value.data(), Value.size()); }
	void Statement::BindFloat(const std::string& Name, float Value) { if (auto Self = OperationOf(Impl)) Self->BindDoubleNamed(Name, (double)Value); }
	void Statement::BindDouble(const std::string& Name, double Value) { if (auto Self = OperationOf(Impl)) Self->BindDoubleNamed(Name, Value); }
	void Statement::BindInt64(const std::string& Name, int64_t Value) { if (auto Self = OperationOf(Impl)) Self->BindInt64Named(Name, Value); }
	void Statement::BindString(const std::string& Name, const std::string& Value) { if (auto Self = OperationOf(Impl)) Self->BindTextNamed(Name, Value); }

	void Statement::BindBuffer(const std::string& Name, const std::vector<uint8_t>& Value)
	{
		auto Self = OperationOf(Impl);
		if (Self and Self->Single()) Self->BindBytes(Self->ParameterIndex(Name), Value.data(), Value.size());
	}

	Database::Database() : Impl((GS::s_LastError.clear(), GS::OpenDatabase(":memory:"))) {}
	Database::Database(const std::string& Path) : Impl((GS::s_LastError.clear(), GS::OpenDatabase(Path))) {}
	Database::~Database() { if (Impl) ((GS::Database*)Impl)->Release(); }

	void Database::Execute(const std::string& Query)
	{
		if (auto Self = DatabaseOf(Impl)) Self->Execute(Query);
		else GS::s_LastError = "The database isn't open";
	}

	Statement Database::Prepare(const std::string& Query)
	{
		auto Self = DatabaseOf(Impl);
		if (not Self)
		{
			GS::s_LastError = "The database isn't open";
			return Statement(nullptr);
		}
		return Statement(Self->Prepare(Query));
	}

	std::string LastError()
	{
		return GS::s_LastError;
	}
}
