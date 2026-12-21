#include "pch.h"
#include <Gecko/LiveCount.h>
#include "ExportIO.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <Gecko/Exports/Global/MemoryBuffer/MemoryBuffer.h>
#include <Gecko/ScriptFiles.h>
#include <Gecko/Exports/Fids/Fids.h>
#include <Twinkie/TwinkUi/TwinkUi.h>
#include <ModuleApi/IO.h>
#include <ModuleApi/Coroutines.h>
#include <Modules/IModule.h>
#include <io.h>
#include <share.h>
#include <fstream>
#include <optional>
#include <span>
#include <Utils/Folders.h>

namespace Gecko::Exports::IO
{
	static std::vector<GeckoExport> s_Exports;
#define FILESOURCE_BEHAVIOUR(Beh_, Decl_, Fn_) GECKO_EXPORT_BEHAVIOUR(s_Exports, "IO", "FileSource", Beh_, Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define FILESOURCE_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "IO", "FileSource", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define FILE_BEHAVIOUR(Beh_, Decl_, Fn_) GECKO_EXPORT_BEHAVIOUR(s_Exports, "IO", "File", Beh_, Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define FILE_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "IO", "File", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define IO_FN(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "IO", Decl_, Fn_)
#define PATH_FN(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "Path", Decl_, Fn_)

	struct FileSource : public LiveCount<FileSource>
	{
		std::vector<uint8_t> Data;
		size_t Pos = 0;

		size_t Remaining() const { return Data.size() - Pos; }
	};

	static void Construct(const std::string& Filename, FileSource* Self)
	{
		new (Self) FileSource();
		if (not Gecko::ReadScriptFile(std::filesystem::path((const char8_t*)Filename.c_str()), Self->Data))
		{
			if (auto Ctx = asGetActiveContext()) Ctx->SetException(("Could not open file source: " + Filename).c_str());
		}
	}

	static void ConstructCopy(const FileSource& Other, FileSource* Self) { new (Self) FileSource(Other); }
	static void Destruct(FileSource* Self) { Self->~FileSource(); }
	static FileSource& Assign(const FileSource& Other, FileSource* Self) { return *Self = Other; }

	static uint64_t Size(FileSource* Self) { return Self->Data.size(); }
	static bool Eof(FileSource* Self) { return Self->Pos >= Self->Data.size(); }
	static void SetPos(uint64_t Pos, FileSource* Self) { Self->Pos = (size_t)(std::min)(Pos, (uint64_t)Self->Data.size()); }
	static uint64_t GetPos(FileSource* Self) { return Self->Pos; }

	static std::span<const uint8_t> Take(uint64_t Size, FileSource* Self)
	{
		size_t Count = (size_t)(std::min)(Size, (uint64_t)Self->Remaining());
		std::span<const uint8_t> Bytes(Self->Data.data() + Self->Pos, Count);
		Self->Pos += Count;
		return Bytes;
	}

	static MemoryBuffer* Read(uint64_t Size, FileSource* Self)
	{
		std::span<const uint8_t> Bytes = Take(Size, Self);
		return new MemoryBuffer(Bytes.data(), Bytes.size());
	}

	static std::string ReadLine(FileSource* Self)
	{
		const char* Begin = (const char*)Self->Data.data() + Self->Pos;
		const char* End = (const char*)Self->Data.data() + Self->Data.size();
		const char* Newline = std::find(Begin, End, '\n');

		std::string Line(Begin, Newline);
		if (not Line.empty() and Line.back() == '\r') Line.pop_back();

		Self->Pos = Newline == End ? Self->Data.size() : (size_t)(Newline - (const char*)Self->Data.data()) + 1;
		return Line;
	}

	static std::string ReadToEnd(FileSource* Self)
	{
		std::string Rest((const char*)Self->Data.data() + Self->Pos, Self->Remaining());
		Self->Pos = Self->Data.size();
		return Rest;
	}

	/*
	!CompatMeta
	for     IO
	with    FileSource(const string&in filename)
	with    FileSource(const IO::FileSource&in)
	with    ~FileSource()
	being   behavior
	of      FileSource
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	FILESOURCE_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f(const string&in filename)", Construct);
	FILESOURCE_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f(const IO::FileSource&in)", ConstructCopy);
	FILESOURCE_BEHAVIOUR(asBEHAVE_DESTRUCT, "void f()", Destruct);

	/*
	!CompatMeta
	for     IO
	with    uint64 Size()
	with    bool EOF()
	with    void SetPos(uint64 pos)
	with    uint64 Pos()
	with    MemoryBuffer@ Read(uint64 size)
	with    string ReadLine()
	with    string ReadToEnd()
	being   method
	of      FileSource
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	FILESOURCE_METHOD("IO::FileSource& opAssign(const IO::FileSource&in)", Assign);
	FILESOURCE_METHOD("uint64 Size()", Size);
	FILESOURCE_METHOD("bool EOF()", Eof);
	FILESOURCE_METHOD("void SetPos(uint64 pos)", SetPos);
	FILESOURCE_METHOD("uint64 Pos()", GetPos);
	FILESOURCE_METHOD("MemoryBuffer@+ Read(uint64 size)", Read);
	FILESOURCE_METHOD("string ReadLine()", ReadLine);
	FILESOURCE_METHOD("string ReadToEnd()", ReadToEnd);

	static void Throw(const std::string& Message)
	{
		if (auto Ctx = asGetActiveContext()) Ctx->SetException(Message.c_str());
	}

	static std::filesystem::path ToPath(const std::string& Utf8)
	{
		return std::filesystem::path((const char8_t*)Utf8.c_str());
	}

	static std::string FromPath(const std::filesystem::path& Path)
	{
		std::u8string Generic = Path.generic_u8string();
		return std::string((const char*)Generic.c_str(), Generic.size());
	}

	static std::filesystem::path DataFolder()
	{
		return TwinkUiState::UiMgr ? TwinkUiState::UiMgr->DocumentsFolderPath / L"TwinkieX" : std::filesystem::path();
	}

	/*
	!CompatMeta
	for     IO
	with    string FromStorageFolder(const string&in filename)
	with    string FromDataFolder(const string&in filename)
	with    string FromAppFolder(const string&in filename)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string FromStorageFolder(const std::string& Filename)
	{
		Script* Plugin = Gecko::CallingScript();
		if (not Plugin)
		{
			Throw("FromStorageFolder can only be called by a plugin");
			return {};
		}
		return FromPath(Folders::Ensure(DataFolder() / L"PluginStorage" / std::filesystem::path(Plugin->Id)) / ToPath(Filename));
	}
	IO_FN("string FromStorageFolder(const string&in filename)", FromStorageFolder);

	static std::string FromDataFolder(const std::string& Filename)
	{
		return FromPath(Folders::Ensure(DataFolder()) / ToPath(Filename));
	}
	IO_FN("string FromDataFolder(const string&in filename)", FromDataFolder);

	static std::string FromAppFolder(const std::string& Filename)
	{
		wchar_t Exe[MAX_PATH * 4] = {};
		GetModuleFileNameW(nullptr, Exe, (DWORD)std::size(Exe));
		return FromPath(std::filesystem::path(Exe).parent_path() / ToPath(Filename));
	}
	IO_FN("string FromAppFolder(const string&in filename)", FromAppFolder);

	/*
	!CompatMeta
	for     IO
	with    string FromUserGameFolder(const string&in filename)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string FromUserGameFolder(const std::string& Filename)
	{
		std::filesystem::path UserFolder = Fids::GetFolderPath(Fids::GetRootFolder(Fids::Root::User));
		if (!UserFolder.empty()) return FromPath(UserFolder / ToPath(Filename));
		if (not TwinkUiState::UiMgr) return Filename;
		std::filesystem::path Documents = TwinkUiState::UiMgr->DocumentsFolderPath;
#ifdef X64
		const wchar_t* Candidates[] = { L"Trackmania2020", L"Trackmania", L"ManiaPlanet" };
#else
		const wchar_t* Candidates[] = { L"TrackMania", L"TmForever", L"TmNationsESWC" };
#endif
		std::error_code Error;
		for (const wchar_t* Candidate : Candidates)
		{
			if (std::filesystem::is_directory(Documents / Candidate, Error)) return FromPath(Documents / Candidate / ToPath(Filename));
		}
		return Filename;
	}
	IO_FN("string FromUserGameFolder(const string&in filename)", FromUserGameFolder);

	static int64_t UnixTime(const FILETIME& Time)
	{
		ULARGE_INTEGER Ticks;
		Ticks.LowPart = Time.dwLowDateTime;
		Ticks.HighPart = Time.dwHighDateTime;
		return (int64_t)(Ticks.QuadPart / 10000000ULL) - 11644473600LL;
	}

	static bool Attributes(const std::string& Filename, WIN32_FILE_ATTRIBUTE_DATA& Out)
	{
		if (GetFileAttributesExW(ToPath(Filename).c_str(), GetFileExInfoStandard, &Out)) return true;
		Throw("Could not read the attributes of " + Filename);
		return false;
	}

	/*
	!CompatMeta
	for     IO
	with    bool FileExists(const string&in filename)
	with    uint64 FileSize(const string&in filename)
	with    int64 FileCreatedTime(const string&in filename)
	with    int64 FileModifiedTime(const string&in filename)
	with    void Delete(const string&in filename)
	with    void Copy(const string&in path, const string&in target)
	with    void Move(const string&in path, const string&in target)
	with    bool FolderExists(const string&in path)
	with    void CreateFolder(const string&in path, bool recursive = true)
	with    void DeleteFolder(const string&in path, bool recursive = false)
	with    string[]@ IndexFolder(const string&in path, bool recursive)
	with    void SetClipboard(const string&in text)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static bool FileExists(const std::string& Filename)
	{
		std::error_code Error;
		return std::filesystem::is_regular_file(ToPath(Filename), Error);
	}
	IO_FN("bool FileExists(const string&in filename)", FileExists);

	static uint64_t FileSize(const std::string& Filename)
	{
		std::error_code Error;
		uint64_t Size = std::filesystem::file_size(ToPath(Filename), Error);
		if (Error)
		{
			Throw(std::format("Could not get the size of {}: {}", Filename, Error.message()));
			return 0;
		}
		return Size;
	}
	IO_FN("uint64 FileSize(const string&in filename)", FileSize);

	static int64_t FileCreatedTime(const std::string& Filename)
	{
		WIN32_FILE_ATTRIBUTE_DATA Data{};
		return Attributes(Filename, Data) ? UnixTime(Data.ftCreationTime) : 0;
	}
	IO_FN("int64 FileCreatedTime(const string&in filename)", FileCreatedTime);

	static int64_t FileModifiedTime(const std::string& Filename)
	{
		WIN32_FILE_ATTRIBUTE_DATA Data{};
		return Attributes(Filename, Data) ? UnixTime(Data.ftLastWriteTime) : 0;
	}
	IO_FN("int64 FileModifiedTime(const string&in filename)", FileModifiedTime);

	static void Delete(const std::string& Filename)
	{
		std::error_code Error;
		if (not std::filesystem::is_regular_file(ToPath(Filename), Error))
		{
			Throw("There is no file at " + Filename);
			return;
		}
		std::filesystem::remove(ToPath(Filename), Error);
		if (Error) Throw(std::format("Could not delete {}: {}", Filename, Error.message()));
	}
	IO_FN("void Delete(const string&in filename)", Delete);

	static void Copy(const std::string& From, const std::string& To)
	{
		std::error_code Error;
		std::filesystem::copy_file(ToPath(From), ToPath(To), std::filesystem::copy_options::overwrite_existing, Error);
		if (Error) Throw(std::format("Could not copy {} to {}: {}", From, To, Error.message()));
	}
	IO_FN("void Copy(const string&in path, const string&in target)", Copy);

	static void Move(const std::string& From, const std::string& To)
	{
		std::error_code Error;
		std::filesystem::rename(ToPath(From), ToPath(To), Error);
		if (Error) Throw(std::format("Could not move {} to {}: {}", From, To, Error.message()));
	}
	IO_FN("void Move(const string&in path, const string&in target)", Move);

	static bool FolderExists(const std::string& Path)
	{
		std::error_code Error;
		return std::filesystem::is_directory(ToPath(Path), Error);
	}
	IO_FN("bool FolderExists(const string&in path)", FolderExists);

	static void CreateFolder(const std::string& Path, bool Recursive)
	{
		std::error_code Error;
		if (Recursive) std::filesystem::create_directories(ToPath(Path), Error);
		else std::filesystem::create_directory(ToPath(Path), Error);
		if (Error) Throw(std::format("Could not create the folder {}: {}", Path, Error.message()));
	}
	IO_FN("void CreateFolder(const string&in path, bool recursive = true)", CreateFolder);

	static void DeleteFolder(const std::string& Path, bool Recursive)
	{
		std::error_code Error;
		if (not std::filesystem::is_directory(ToPath(Path), Error))
		{
			Throw("There is no folder at " + Path);
			return;
		}
		if (Recursive) std::filesystem::remove_all(ToPath(Path), Error);
		else std::filesystem::remove(ToPath(Path), Error);
		if (Error) Throw(std::format("Could not delete the folder {}: {}", Path, Error.message()));
	}
	IO_FN("void DeleteFolder(const string&in path, bool recursive = false)", DeleteFolder);

	static std::vector<std::string> CollectFolder(const std::string& Path, bool Recursive, std::error_code& Error)
	{
		std::vector<std::string> Result;
		auto Add = [&](const std::filesystem::directory_entry& Entry)
		{
			std::string Name = FromPath(Entry.path());
			if (Entry.is_directory(Error)) Name += '/';
			Result.push_back(std::move(Name));
		};

		if (Recursive)
		{
			for (auto It = std::filesystem::recursive_directory_iterator(ToPath(Path), std::filesystem::directory_options::skip_permission_denied, Error); not Error and It != std::filesystem::recursive_directory_iterator(); It.increment(Error))
			{
				if (It->is_regular_file(Error)) Add(*It);
			}
		}
		else
		{
			for (auto It = std::filesystem::directory_iterator(ToPath(Path), std::filesystem::directory_options::skip_permission_denied, Error); not Error and It != std::filesystem::directory_iterator(); It.increment(Error))
			{
				Add(*It);
			}
		}
		return Result;
	}

	static CScriptArray* IndexFolder(const std::string& Path, bool Recursive)
	{
		asIScriptContext* Ctx = asGetActiveContext();
		CScriptArray* Result = CScriptArray::Create(Ctx->GetEngine()->GetTypeInfoByDecl("array<string>"));
		std::error_code Error;
		for (std::string& Name : CollectFolder(Path, Recursive, Error)) Result->InsertLast(&Name);
		if (Error) Throw(std::format("Could not index the folder {}: {}", Path, Error.message()));
		return Result;
	}
	IO_FN("string[]@ IndexFolder(const string&in path, bool recursive)", IndexFolder);

	static void SetClipboard(const std::string& Text)
	{
		if (::ImGui::GetCurrentContext()) ::ImGui::SetClipboardText(Text.c_str());
	}
	IO_FN("void SetClipboard(const string&in text)", SetClipboard);

	enum class FileMode : int { None = 0, Read = 1, Write = 2, Append = 3 };
	enum class ShareMode : int { None = 0, DenyNone = 1, DenyRead = 2, DenyWrite = 3, DenyReadWrite = 4 };
	enum class NewLineMode : int { CR = 0, LF = 1, CRLF = 2 };

	/*
	!CompatMeta
	for     IO
	with    FileMode
	with    ShareMode
	with    NewLineMode
	being   enum
	declare full
	since   v1.0.0
	!CompatMeta
	*/

	struct File
	{
		std::string Filename;
		FILE* Handle = nullptr;
		FileMode Mode = FileMode::None;
		ShareMode Share = ShareMode::None;
		NewLineMode NewLine = NewLineMode::LF;

		File() = default;
		File(const File&) = delete;
		File& operator=(const File&) = delete;
		~File() { Close(); }

		void Close()
		{
			if (Handle) fclose(Handle);
			Handle = nullptr;
			Mode = FileMode::None;
		}

		bool Open(FileMode NewMode, ShareMode NewShare)
		{
			Close();
			const wchar_t* Flags = nullptr;
			switch (NewMode)
			{
			case FileMode::Read: Flags = L"rb"; break;
			case FileMode::Write: Flags = L"wb"; break;
			case FileMode::Append: Flags = L"ab"; break;
			default:
				Throw("A file has to be opened with FileMode::Read, Write or Append");
				return false;
			}
			int Shared = _SH_DENYNO;
			switch (NewShare)
			{
			case ShareMode::DenyRead: Shared = _SH_DENYRD; break;
			case ShareMode::DenyWrite: Shared = _SH_DENYWR; break;
			case ShareMode::DenyReadWrite: Shared = _SH_DENYRW; break;
			default: break;
			}
			Handle = _wfsopen(ToPath(Filename).c_str(), Flags, Shared);
			if (not Handle)
			{
				Throw("Could not open the file " + Filename);
				return false;
			}
			Mode = NewMode;
			Share = NewShare;
			return true;
		}

		bool Need(bool Reading)
		{
			if (not Handle) Throw("The file " + Filename + " isn't open");
			else if (Reading and Mode != FileMode::Read) Throw("The file " + Filename + " isn't open for reading");
			else if (not Reading and Mode == FileMode::Read) Throw("The file " + Filename + " isn't open for writing");
			else return true;
			return false;
		}

		uint64_t Size()
		{
			if (not Handle) return 0;
			fflush(Handle);
			int64_t Length = _filelengthi64(_fileno(Handle));
			return Length < 0 ? 0 : (uint64_t)Length;
		}

		uint64_t Position()
		{
			if (not Handle) return 0;
			int64_t Pos = _ftelli64(Handle);
			return Pos < 0 ? 0 : (uint64_t)Pos;
		}

		void WriteBytes(const void* Bytes, size_t Count)
		{
			if (Need(false) and Count and fwrite(Bytes, 1, Count, Handle) != Count) Throw("Could not write to the file " + Filename);
		}
	};

	/*
	!CompatMeta
	for     IO
	with    ~File()
	with    File()
	with    File(const string&in filename)
	with    File(const string&in filename, IO::FileMode mode)
	with    File(const string&in filename, IO::FileMode mode, IO::ShareMode share)
	being   behavior
	of      File
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void File_Construct(File* Self) { new (Self) File(); }
	FILE_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f()", File_Construct);

	static void File_ConstructName(const std::string& Filename, File* Self)
	{
		new (Self) File();
		Self->Filename = Filename;
	}
	FILE_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f(const string&in filename)", File_ConstructName);

	static void File_ConstructOpen(const std::string& Filename, int Mode, File* Self)
	{
		File_ConstructName(Filename, Self);
		Self->Open((FileMode)Mode, ShareMode::None);
	}
	FILE_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f(const string&in filename, IO::FileMode mode)", File_ConstructOpen);

	static void File_ConstructShare(const std::string& Filename, int Mode, int Share, File* Self)
	{
		File_ConstructName(Filename, Self);
		Self->Open((FileMode)Mode, (ShareMode)Share);
	}
	FILE_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f(const string&in filename, IO::FileMode mode, IO::ShareMode share)", File_ConstructShare);

	static void File_Destruct(File* Self) { Self->~File(); }
	FILE_BEHAVIOUR(asBEHAVE_DESTRUCT, "void f()", File_Destruct);

	/*
	!CompatMeta
	for     IO
	with    void Open(IO::FileMode mode)
	with    void Open(const string&in filename, IO::FileMode mode)
	with    void Open(const string&in filename, IO::FileMode mode, IO::ShareMode share)
	with    void Close()
	with    uint64 Size()
	with    bool EOF()
	with    void Flush()
	with    IO::FileMode GetMode()
	with    IO::ShareMode GetShareMode()
	with    void SetPos(uint64 pos)
	with    uint64 Pos()
	with    MemoryBuffer@ Read(uint64 size)
	with    void Write(const MemoryBuffer&in buffer)
	with    string ReadLine()
	with    string ReadToEnd()
	with    void Write(const uint8&in i)
	with    void Write(const uint16&in i)
	with    void Write(const uint&in i)
	with    void Write(const uint64&in i)
	with    void Write(const int8&in i)
	with    void Write(const int16&in i)
	with    void Write(const int&in i)
	with    void Write(const int64&in i)
	with    void Write(const float&in i)
	with    void Write(const double&in i)
	with    void Write(const string&in str)
	with    void WriteLine(const string&in str = "")
	with    void SetNewLineMode(IO::NewLineMode mode)
	being   method
	of      File
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void File_Open(int Mode, File* Self)
	{
		if (Self->Filename.empty()) Throw("The file has no name to open");
		else Self->Open((FileMode)Mode, ShareMode::None);
	}
	FILE_METHOD("void Open(IO::FileMode mode)", File_Open);

	static void File_OpenName(const std::string& Filename, int Mode, File* Self)
	{
		Self->Filename = Filename;
		Self->Open((FileMode)Mode, ShareMode::None);
	}
	FILE_METHOD("void Open(const string&in filename, IO::FileMode mode)", File_OpenName);

	static void File_OpenShare(const std::string& Filename, int Mode, int Share, File* Self)
	{
		Self->Filename = Filename;
		Self->Open((FileMode)Mode, (ShareMode)Share);
	}
	FILE_METHOD("void Open(const string&in filename, IO::FileMode mode, IO::ShareMode share)", File_OpenShare);

	static void File_Close(File* Self) { Self->Close(); }
	FILE_METHOD("void Close()", File_Close);

	static uint64_t File_Size(File* Self) { return Self->Size(); }
	FILE_METHOD("uint64 Size()", File_Size);

	static bool File_Eof(File* Self) { return not Self->Handle or Self->Position() >= Self->Size(); }
	FILE_METHOD("bool EOF()", File_Eof);

	static void File_Flush(File* Self) { if (Self->Handle) fflush(Self->Handle); }
	FILE_METHOD("void Flush()", File_Flush);

	static int File_GetMode(File* Self) { return (int)Self->Mode; }
	FILE_METHOD("IO::FileMode GetMode()", File_GetMode);

	static int File_GetShareMode(File* Self) { return (int)Self->Share; }
	FILE_METHOD("IO::ShareMode GetShareMode()", File_GetShareMode);

	static void File_SetPos(uint64_t Pos, File* Self)
	{
		if (not Self->Handle) Throw("The file " + Self->Filename + " isn't open");
		else _fseeki64(Self->Handle, (int64_t)Pos, SEEK_SET);
	}
	FILE_METHOD("void SetPos(uint64 pos)", File_SetPos);

	static uint64_t File_Pos(File* Self) { return Self->Position(); }
	FILE_METHOD("uint64 Pos()", File_Pos);

	static std::optional<std::vector<uint8_t>> File_ReadBytes(uint64_t Size, File* Self)
	{
		if (not Self->Need(true)) return std::nullopt;
		uint64_t Remaining = Self->Size() - (std::min)(Self->Position(), Self->Size());
		std::vector<uint8_t> Bytes((size_t)(std::min)(Size, Remaining));
		size_t Count = Bytes.empty() ? 0 : fread(Bytes.data(), 1, Bytes.size(), Self->Handle);
		Bytes.resize(Count);
		return Bytes;
	}

	static MemoryBuffer* File_Read(uint64_t Size, File* Self)
	{
		std::optional<std::vector<uint8_t>> Bytes = File_ReadBytes(Size, Self);
		return Bytes ? new MemoryBuffer(Bytes->data(), Bytes->size()) : nullptr;
	}
	FILE_METHOD("MemoryBuffer@+ Read(uint64 size)", File_Read);

	static void File_WriteBuffer(const MemoryBuffer& Buffer, File* Self) { Self->WriteBytes(Buffer.GetData(), (size_t)Buffer.GetSize()); }
	FILE_METHOD("void Write(const MemoryBuffer&in buffer)", File_WriteBuffer);

	static std::string File_ReadLine(File* Self)
	{
		std::string Line;
		if (not Self->Need(true)) return Line;
		int Char;
		while ((Char = fgetc(Self->Handle)) != EOF and Char != '\n') Line += (char)Char;
		if (not Line.empty() and Line.back() == '\r') Line.pop_back();
		return Line;
	}
	FILE_METHOD("string ReadLine()", File_ReadLine);

	static std::string File_ReadToEnd(File* Self)
	{
		std::string Rest;
		if (not Self->Need(true)) return Rest;
		char Chunk[4096];
		size_t Count;
		while ((Count = fread(Chunk, 1, sizeof(Chunk), Self->Handle)) > 0) Rest.append(Chunk, Count);
		return Rest;
	}
	FILE_METHOD("string ReadToEnd()", File_ReadToEnd);

	template<typename T>
	static void File_WriteValue(const T& Value, File* Self) { Self->WriteBytes(&Value, sizeof(T)); }
	FILE_METHOD("void Write(const uint8&in i)", File_WriteValue<uint8_t>);
	FILE_METHOD("void Write(const uint16&in i)", File_WriteValue<uint16_t>);
	FILE_METHOD("void Write(const uint&in i)", File_WriteValue<uint32_t>);
	FILE_METHOD("void Write(const uint64&in i)", File_WriteValue<uint64_t>);
	FILE_METHOD("void Write(const int8&in i)", File_WriteValue<int8_t>);
	FILE_METHOD("void Write(const int16&in i)", File_WriteValue<int16_t>);
	FILE_METHOD("void Write(const int&in i)", File_WriteValue<int32_t>);
	FILE_METHOD("void Write(const int64&in i)", File_WriteValue<int64_t>);
	FILE_METHOD("void Write(const float&in i)", File_WriteValue<float>);
	FILE_METHOD("void Write(const double&in i)", File_WriteValue<double>);

	static void File_WriteString(const std::string& Text, File* Self) { Self->WriteBytes(Text.data(), Text.size()); }
	FILE_METHOD("void Write(const string&in str)", File_WriteString);

	static void File_WriteLine(const std::string& Text, File* Self)
	{
		Self->WriteBytes(Text.data(), Text.size());
		switch (Self->NewLine)
		{
		case NewLineMode::CR: Self->WriteBytes("\r", 1); break;
		case NewLineMode::CRLF: Self->WriteBytes("\r\n", 2); break;
		default: Self->WriteBytes("\n", 1); break;
		}
	}
	FILE_METHOD("void WriteLine(const string&in str = \"\")", File_WriteLine);

	static void File_SetNewLineMode(int Mode, File* Self)
	{
		if (Mode < (int)NewLineMode::CR or Mode > (int)NewLineMode::CRLF) Mode = (int)NewLineMode::LF;
		Self->NewLine = (NewLineMode)Mode;
	}
	FILE_METHOD("void SetNewLineMode(IO::NewLineMode mode)", File_SetNewLineMode);

	static bool IsSeparator(char Char) { return Char == '/' or Char == '\\'; }

	static size_t NameStart(const std::string& Path)
	{
		size_t Slash = Path.find_last_of("/\\");
		return Slash == std::string::npos ? 0 : Slash + 1;
	}

	static size_t ExtensionStart(const std::string& Path)
	{
		size_t Dot = Path.find_last_of('.');
		return Dot == std::string::npos or Dot < NameStart(Path) ? std::string::npos : Dot;
	}

	/*
	!CompatMeta
	for     Path
	with    string GetExtension(const string&in path)
	with    bool HasExtension(const string&in path)
	with    string ChangeExtension(const string&in path, const string&in extension)
	with    string RemoveExtension(const string&in path)
	with    string Join(const string&in a, const string&in b)
	with    bool Equals(const string&in a, const string&in b, bool caseSensitive = false)
	with    string GetDirectoryName(const string&in path)
	with    string GetFileName(const string&in path)
	with    string GetFileNameWithoutExtension(const string&in path)
	with    string SanitizeFileName(const string&in name)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string GetExtension(const std::string& Path)
	{
		size_t Dot = ExtensionStart(Path);
		return Dot == std::string::npos ? std::string() : Path.substr(Dot);
	}
	PATH_FN("string GetExtension(const string&in path)", GetExtension);

	static bool HasExtension(const std::string& Path) { return GetExtension(Path).size() > 1; }
	PATH_FN("bool HasExtension(const string&in path)", HasExtension);

	static std::string RemoveExtension(const std::string& Path)
	{
		size_t Dot = ExtensionStart(Path);
		return Dot == std::string::npos ? Path : Path.substr(0, Dot);
	}
	PATH_FN("string RemoveExtension(const string&in path)", RemoveExtension);

	static std::string ChangeExtension(const std::string& Path, const std::string& Extension)
	{
		std::string Base = RemoveExtension(Path);
		if (Extension.empty()) return Base;
		return Base + (Extension[0] == '.' ? Extension : "." + Extension);
	}
	PATH_FN("string ChangeExtension(const string&in path, const string&in extension)", ChangeExtension);

	static std::string Join(const std::string& A, const std::string& B)
	{
		if (A.empty()) return B;
		size_t Skip = 0;
		while (Skip < B.size() and IsSeparator(B[Skip])) Skip++;
		return IsSeparator(A.back()) ? A + B.substr(Skip) : A + "/" + B.substr(Skip);
	}
	PATH_FN("string Join(const string&in a, const string&in b)", Join);

	static std::string NormalizeForCompare(std::string Path, bool CaseSensitive)
	{
		for (char& Char : Path)
		{
			if (Char == '\\') Char = '/';
			else if (not CaseSensitive and Char >= 'A' and Char <= 'Z') Char = (char)(Char - 'A' + 'a');
		}
		while (Path.size() > 1 and Path.back() == '/') Path.pop_back();
		return Path;
	}

	static bool Equals(const std::string& A, const std::string& B, bool CaseSensitive)
	{
		return NormalizeForCompare(A, CaseSensitive) == NormalizeForCompare(B, CaseSensitive);
	}
	PATH_FN("bool Equals(const string&in a, const string&in b, bool caseSensitive = false)", Equals);

	static std::string GetDirectoryName(const std::string& Path) { return Path.substr(0, NameStart(Path)); }
	PATH_FN("string GetDirectoryName(const string&in path)", GetDirectoryName);

	static std::string GetFileName(const std::string& Path) { return Path.substr(NameStart(Path)); }
	PATH_FN("string GetFileName(const string&in path)", GetFileName);

	static std::string GetFileNameWithoutExtension(const std::string& Path) { return RemoveExtension(GetFileName(Path)); }
	PATH_FN("string GetFileNameWithoutExtension(const string&in path)", GetFileNameWithoutExtension);

	static std::string SanitizeFileName(const std::string& Name)
	{
		std::string Result = Name;
		for (char& Char : Result)
		{
			if ((unsigned char)Char < 0x20 or strchr("<>:\"/\\|?*", Char)) Char = '_';
		}
		return Result;
	}
	PATH_FN("string SanitizeFileName(const string&in name)", SanitizeFileName);

	int64_t LiveFileSourceCount()
	{
		return FileSource::Live();
	}

	void Registrar(asIScriptEngine* Engine)
	{
		Engine->SetDefaultNamespace("IO");
		Engine->RegisterObjectType("FileSource", sizeof(FileSource), asOBJ_VALUE | asGetTypeTraits<FileSource>());
		Engine->RegisterEnum("FileMode");
		Engine->RegisterEnumValue("FileMode", "None", (int)FileMode::None);
		Engine->RegisterEnumValue("FileMode", "Read", (int)FileMode::Read);
		Engine->RegisterEnumValue("FileMode", "Write", (int)FileMode::Write);
		Engine->RegisterEnumValue("FileMode", "Append", (int)FileMode::Append);
		Engine->RegisterEnum("ShareMode");
		Engine->RegisterEnumValue("ShareMode", "None", (int)ShareMode::None);
		Engine->RegisterEnumValue("ShareMode", "DenyNone", (int)ShareMode::DenyNone);
		Engine->RegisterEnumValue("ShareMode", "DenyRead", (int)ShareMode::DenyRead);
		Engine->RegisterEnumValue("ShareMode", "DenyWrite", (int)ShareMode::DenyWrite);
		Engine->RegisterEnumValue("ShareMode", "DenyReadWrite", (int)ShareMode::DenyReadWrite);
		Engine->RegisterEnum("NewLineMode");
		Engine->RegisterEnumValue("NewLineMode", "CR", (int)NewLineMode::CR);
		Engine->RegisterEnumValue("NewLineMode", "LF", (int)NewLineMode::LF);
		Engine->RegisterEnumValue("NewLineMode", "CRLF", (int)NewLineMode::CRLF);
		Engine->RegisterObjectType("File", sizeof(File), asOBJ_VALUE | asGetTypeTraits<File>());
		Engine->SetDefaultNamespace("");

		RegisterAll(Engine, s_Exports);
	}
}

namespace TwinkieX::IO
{
	namespace GI = Gecko::Exports::IO;

	static_assert((int32_t)FileMode::Append == (int32_t)GI::FileMode::Append);
	static_assert((int32_t)ShareMode::DenyReadWrite == (int32_t)GI::ShareMode::DenyReadWrite);

	static GI::FileSource* SourceOf(void* Impl)
	{
		return (GI::FileSource*)Impl;
	}

	static GI::File* FileOf(void* Impl)
	{
		return (GI::File*)Impl;
	}

	FileSource::FileSource(const std::string& Filename) : Impl(new GI::FileSource()), Loaded(false)
	{
		std::error_code Error;
		if (not std::filesystem::is_regular_file(GI::ToPath(Filename), Error)) return;
		std::ifstream Stream(GI::ToPath(Filename), std::ios::binary);
		if (not Stream) return;
		SourceOf(Impl)->Data.assign(std::istreambuf_iterator<char>(Stream), std::istreambuf_iterator<char>());
		Loaded = true;
	}

	FileSource::FileSource(const FileSource& Other) : Impl(new GI::FileSource(*SourceOf(Other.Impl))), Loaded(Other.Loaded) {}

	FileSource& FileSource::operator=(const FileSource& Other)
	{
		GI::Assign(*SourceOf(Other.Impl), SourceOf(Impl));
		Loaded = Other.Loaded;
		return *this;
	}

	FileSource::~FileSource() { delete SourceOf(Impl); }

	bool FileSource::IsValid() const { return Loaded; }
	uint64_t FileSource::Size() const { return GI::Size(SourceOf(Impl)); }
	bool FileSource::Eof() const { return GI::Eof(SourceOf(Impl)); }
	void FileSource::SetPos(uint64_t Position) { GI::SetPos(Position, SourceOf(Impl)); }
	uint64_t FileSource::Pos() const { return GI::GetPos(SourceOf(Impl)); }

	std::vector<uint8_t> FileSource::Read(uint64_t Count)
	{
		std::span<const uint8_t> Bytes = GI::Take(Count, SourceOf(Impl));
		return std::vector<uint8_t>(Bytes.begin(), Bytes.end());
	}

	std::string FileSource::ReadLine() { return GI::ReadLine(SourceOf(Impl)); }
	std::string FileSource::ReadToEnd() { return GI::ReadToEnd(SourceOf(Impl)); }

	File::File() : Impl(new GI::File()) {}
	File::File(const std::string& Filename) : Impl(new GI::File()) { FileOf(Impl)->Filename = Filename; }
	File::File(const std::string& Filename, FileMode Mode) : Impl(new GI::File()) { Open(Filename, Mode); }
	File::File(const std::string& Filename, FileMode Mode, ShareMode Share) : Impl(new GI::File()) { Open(Filename, Mode, Share); }
	File::~File() { delete FileOf(Impl); }

	bool File::Open(FileMode Mode)
	{
		GI::File_Open((int)Mode, FileOf(Impl));
		return IsOpen();
	}

	bool File::Open(const std::string& Filename, FileMode Mode)
	{
		GI::File_OpenName(Filename, (int)Mode, FileOf(Impl));
		return IsOpen();
	}

	bool File::Open(const std::string& Filename, FileMode Mode, ShareMode Share)
	{
		GI::File_OpenShare(Filename, (int)Mode, (int)Share, FileOf(Impl));
		return IsOpen();
	}

	void File::Close() { GI::File_Close(FileOf(Impl)); }
	bool File::IsOpen() const { return FileOf(Impl)->Handle != nullptr; }
	std::string File::GetFilename() const { return FileOf(Impl)->Filename; }
	uint64_t File::Size() { return GI::File_Size(FileOf(Impl)); }
	bool File::Eof() { return GI::File_Eof(FileOf(Impl)); }
	void File::Flush() { GI::File_Flush(FileOf(Impl)); }
	FileMode File::GetMode() const { return (FileMode)GI::File_GetMode(FileOf(Impl)); }
	ShareMode File::GetShareMode() const { return (ShareMode)GI::File_GetShareMode(FileOf(Impl)); }
	void File::SetPos(uint64_t Position) { GI::File_SetPos(Position, FileOf(Impl)); }
	uint64_t File::Pos() { return GI::File_Pos(FileOf(Impl)); }

	std::vector<uint8_t> File::Read(uint64_t Count)
	{
		std::optional<std::vector<uint8_t>> Bytes = GI::File_ReadBytes(Count, FileOf(Impl));
		return Bytes ? std::move(*Bytes) : std::vector<uint8_t>();
	}

	std::string File::ReadLine() { return GI::File_ReadLine(FileOf(Impl)); }
	std::string File::ReadToEnd() { return GI::File_ReadToEnd(FileOf(Impl)); }

	void File::Write(const std::vector<uint8_t>& Buffer) { FileOf(Impl)->WriteBytes(Buffer.data(), Buffer.size()); }
	void File::Write(uint8_t Value) { GI::File_WriteValue<uint8_t>(Value, FileOf(Impl)); }
	void File::Write(uint16_t Value) { GI::File_WriteValue<uint16_t>(Value, FileOf(Impl)); }
	void File::Write(uint32_t Value) { GI::File_WriteValue<uint32_t>(Value, FileOf(Impl)); }
	void File::Write(uint64_t Value) { GI::File_WriteValue<uint64_t>(Value, FileOf(Impl)); }
	void File::Write(int8_t Value) { GI::File_WriteValue<int8_t>(Value, FileOf(Impl)); }
	void File::Write(int16_t Value) { GI::File_WriteValue<int16_t>(Value, FileOf(Impl)); }
	void File::Write(int32_t Value) { GI::File_WriteValue<int32_t>(Value, FileOf(Impl)); }
	void File::Write(int64_t Value) { GI::File_WriteValue<int64_t>(Value, FileOf(Impl)); }
	void File::Write(float Value) { GI::File_WriteValue<float>(Value, FileOf(Impl)); }
	void File::Write(double Value) { GI::File_WriteValue<double>(Value, FileOf(Impl)); }
	void File::Write(const std::string& Text) { GI::File_WriteString(Text, FileOf(Impl)); }
	void File::WriteLine(const std::string& Text) { GI::File_WriteLine(Text, FileOf(Impl)); }
	void File::SetNewLineMode(NewLineMode Mode) { GI::File_SetNewLineMode((int)Mode, FileOf(Impl)); }

	std::string FromStorageFolder(const std::string& Filename)
	{
		IModule* Module = TwinkieX::CurrentModule();
		if (not Module or not Module->ID) return {};
		return GI::FromPath(Folders::Ensure(GI::DataFolder() / L"ModuleStorage" / GI::ToPath(Module->ID)) / GI::ToPath(Filename));
	}

	std::string FromDataFolder(const std::string& Filename) { return GI::FromDataFolder(Filename); }
	std::string FromAppFolder(const std::string& Filename) { return GI::FromAppFolder(Filename); }
	std::string FromUserGameFolder(const std::string& Filename) { return GI::FromUserGameFolder(Filename); }

	bool FileExists(const std::string& Filename) { return GI::FileExists(Filename); }
	uint64_t FileSize(const std::string& Filename) { return GI::FileSize(Filename); }
	int64_t FileCreatedTime(const std::string& Filename) { return GI::FileCreatedTime(Filename); }
	int64_t FileModifiedTime(const std::string& Filename) { return GI::FileModifiedTime(Filename); }
	void Delete(const std::string& Filename) { GI::Delete(Filename); }
	void Copy(const std::string& Source, const std::string& Target) { GI::Copy(Source, Target); }
	void Move(const std::string& Source, const std::string& Target) { GI::Move(Source, Target); }
	bool FolderExists(const std::string& Folder) { return GI::FolderExists(Folder); }
	void CreateFolder(const std::string& Folder, bool Recursive) { GI::CreateFolder(Folder, Recursive); }
	void DeleteFolder(const std::string& Folder, bool Recursive) { GI::DeleteFolder(Folder, Recursive); }

	std::vector<std::string> IndexFolder(const std::string& Folder, bool Recursive)
	{
		std::error_code Error;
		return GI::CollectFolder(Folder, Recursive, Error);
	}

	void SetClipboard(const std::string& Text) { GI::SetClipboard(Text); }
}

namespace TwinkieX::Path
{
	namespace GI = Gecko::Exports::IO;

	std::string GetExtension(const std::string& Str) { return GI::GetExtension(Str); }
	bool HasExtension(const std::string& Str) { return GI::HasExtension(Str); }
	std::string ChangeExtension(const std::string& Str, const std::string& Extension) { return GI::ChangeExtension(Str, Extension); }
	std::string RemoveExtension(const std::string& Str) { return GI::RemoveExtension(Str); }
	std::string Join(const std::string& A, const std::string& B) { return GI::Join(A, B); }
	bool Equals(const std::string& A, const std::string& B, bool CaseSensitive) { return GI::Equals(A, B, CaseSensitive); }
	std::string GetDirectoryName(const std::string& Str) { return GI::GetDirectoryName(Str); }
	std::string GetFileName(const std::string& Str) { return GI::GetFileName(Str); }
	std::string GetFileNameWithoutExtension(const std::string& Str) { return GI::GetFileNameWithoutExtension(Str); }
	std::string SanitizeFileName(const std::string& Str) { return GI::SanitizeFileName(Str); }
}
