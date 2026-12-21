#include "pch.h"
#include "ExportJson.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <Gecko/ScriptFiles.h>
#include <ModuleApi/Json.h>
#include <angelscript/sdk/add_on/scriptdictionary/scriptdictionary.h>
#include <cmath>
#include <fstream>

#pragma warning(disable : 4623 4626 4868 5027)
#pragma warning(push, 0)
#include <nlohmann/json.hpp>
#pragma warning(pop)

namespace Gecko::Exports::Json
{
	static std::vector<GeckoExport> s_Exports;
	static asIScriptEngine* s_Engine = nullptr;
	static int s_StringTypeId = 0;
	static asITypeInfo* s_ValueType = nullptr;

#define JSON_FN(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "Json", Decl_, Fn_)
#define JSON_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "Json", "Value", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)

	static void Throw(const std::string& Message)
	{
		if (auto Ctx = asGetActiveContext()) Ctx->SetException(Message.c_str());
	}

	Value::~Value()
	{
		Clear();
	}

	void Value::AddRef() const
	{
		RefCount++;
	}

	void Value::Release() const
	{
		if (--RefCount == 0) delete this;
	}

	void Value::Clear()
	{
		for (Value* Item : Items) Item->Release();
		Items.clear();
		for (auto& Member : Members) Member.second->Release();
		Members.clear();
		Text.clear();
		Number = 0.0;
		Boolean = false;
	}

	static Value* Clone(const Value& Source)
	{
		Value* Copy = new Value(Source.Kind);
		Copy->Text = Source.Text;
		Copy->Number = Source.Number;
		Copy->Boolean = Source.Boolean;
		Copy->Items.reserve(Source.Items.size());
		for (const Value* Item : Source.Items) Copy->Items.push_back(Clone(*Item));
		Copy->Members.reserve(Source.Members.size());
		for (const auto& Member : Source.Members) Copy->Members.emplace_back(Member.first, Clone(*Member.second));
		return Copy;
	}

	void Value::CopyFrom(const Value& Other)
	{
		if (&Other == this) return;
		Value* Copy = Clone(Other);
		Clear();
		Kind = Copy->Kind;
		Text.swap(Copy->Text);
		Number = Copy->Number;
		Boolean = Copy->Boolean;
		Items.swap(Copy->Items);
		Members.swap(Copy->Members);
		Copy->Release();
	}

	Value* Value::Find(std::string_view Key) const
	{
		for (const auto& Member : Members)
		{
			if (Member.first == Key) return Member.second;
		}
		return nullptr;
	}

	class TreeBuilder : public nlohmann::json_sax<nlohmann::json>
	{
		std::vector<Value*> Stack;
		std::string PendingKey;

		bool Add(Value* Node)
		{
			if (Stack.empty())
			{
				Root = Node;
				return true;
			}
			Value* Parent = Stack.back();
			if (Parent->Kind == Type::Array)
			{
				Parent->Items.push_back(Node);
				return true;
			}
			for (auto& Member : Parent->Members)
			{
				if (Member.first != PendingKey) continue;
				Member.second->Release();
				Member.second = Node;
				return true;
			}
			Parent->Members.emplace_back(std::move(PendingKey), Node);
			return true;
		}

		bool Open(Type Kind)
		{
			if (Stack.size() >= 512)
			{
				Error = "Nesting is too deep";
				return false;
			}
			Value* Node = new Value(Kind);
			Add(Node);
			Stack.push_back(Node);
			return true;
		}

		bool AddNumber(double Number)
		{
			Value* Node = new Value(Type::Number);
			Node->Number = Number;
			return Add(Node);
		}

	public:
		Value* Root = nullptr;
		std::string Error;

		bool null() override { return Add(new Value(Type::Null)); }

		bool boolean(bool Boolean) override
		{
			Value* Node = new Value(Type::Boolean);
			Node->Boolean = Boolean;
			return Add(Node);
		}

		bool number_integer(number_integer_t Number) override { return AddNumber((double)Number); }
		bool number_unsigned(number_unsigned_t Number) override { return AddNumber((double)Number); }
		bool number_float(number_float_t Number, const string_t&) override { return AddNumber(Number); }

		bool string(string_t& Text) override
		{
			Value* Node = new Value(Type::String);
			Node->Text = std::move(Text);
			return Add(Node);
		}

		bool binary(binary_t&) override { return false; }
		bool start_object(std::size_t) override { return Open(Type::Object); }

		bool key(string_t& Name) override
		{
			PendingKey = std::move(Name);
			return true;
		}

		bool end_object() override
		{
			Stack.pop_back();
			return true;
		}

		bool start_array(std::size_t) override { return Open(Type::Array); }

		bool end_array() override
		{
			Stack.pop_back();
			return true;
		}

		bool parse_error(std::size_t, const std::string&, const nlohmann::json::exception& Failure) override
		{
			std::string_view Message = Failure.what();
			if (size_t Prefix = Message.find("] "); Prefix != std::string_view::npos) Message.remove_prefix(Prefix + 2);
			Error = Message;
			return false;
		}
	};

	Value* Parse(std::string_view Source, std::string& Error)
	{
		TreeBuilder Builder;
		bool Parsed = nlohmann::json::sax_parse(Source.data(), Source.data() + Source.size(), &Builder);
		if (Parsed and Builder.Root) return Builder.Root;
		if (Builder.Root) Builder.Root->Release();
		Error = Builder.Error.empty() ? "Invalid Json" : Builder.Error;
		return nullptr;
	}

	static nlohmann::ordered_json ToLibrary(const Value& Node)
	{
		switch (Node.Kind)
		{
		case Type::String:
			return Node.Text;
		case Type::Number:
			if (std::isfinite(Node.Number) and Node.Number == std::floor(Node.Number) and std::fabs(Node.Number) < 9007199254740992.0) return (int64_t)Node.Number;
			return Node.Number;
		case Type::Boolean:
			return Node.Boolean;
		case Type::Array:
		{
			nlohmann::ordered_json Out = nlohmann::ordered_json::array();
			auto& Items = Out.get_ref<nlohmann::ordered_json::array_t&>();
			Items.reserve(Node.Items.size());
			for (const Value* Item : Node.Items) Items.push_back(ToLibrary(*Item));
			return Out;
		}
		case Type::Object:
		{
			nlohmann::ordered_json Out = nlohmann::ordered_json::object();
			auto& Members = Out.get_ref<nlohmann::ordered_json::object_t&>();
			Members.reserve(Node.Members.size());
			for (const auto& Member : Node.Members) Members.Container::emplace_back(Member.first, ToLibrary(*Member.second));
			return Out;
		}
		default:
			return nullptr;
		}
	}

	std::string Write(const Value* Root, bool Pretty)
	{
		if (not Root) return "null";
		return ToLibrary(*Root).dump(Pretty ? 4 : -1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
	}

	static bool IsTemplateNamed(asITypeInfo* Type, const char* Name)
	{
		return Type and strcmp(Type->GetName(), Name) == 0;
	}

	Value* FromScript(void* Ref, int TypeId)
	{
		if (TypeId & asTYPEID_OBJHANDLE)
		{
			Ref = Ref ? *(void**)Ref : nullptr;
			TypeId &= ~asTYPEID_OBJHANDLE;
		}
		if (not Ref or TypeId == asTYPEID_VOID) return new Value(Type::Null);

		switch (TypeId)
		{
		case asTYPEID_BOOL:
		{
			Value* Result = new Value(Type::Boolean);
			Result->Boolean = *(const bool*)Ref;
			return Result;
		}
		case asTYPEID_INT8: case asTYPEID_INT16: case asTYPEID_INT32: case asTYPEID_INT64:
		case asTYPEID_UINT8: case asTYPEID_UINT16: case asTYPEID_UINT32: case asTYPEID_UINT64:
		case asTYPEID_FLOAT: case asTYPEID_DOUBLE:
		{
			Value* Result = new Value(Type::Number);
			switch (TypeId)
			{
			case asTYPEID_INT8: Result->Number = *(const int8_t*)Ref; break;
			case asTYPEID_INT16: Result->Number = *(const int16_t*)Ref; break;
			case asTYPEID_INT32: Result->Number = *(const int32_t*)Ref; break;
			case asTYPEID_INT64: Result->Number = (double)*(const int64_t*)Ref; break;
			case asTYPEID_UINT8: Result->Number = *(const uint8_t*)Ref; break;
			case asTYPEID_UINT16: Result->Number = *(const uint16_t*)Ref; break;
			case asTYPEID_UINT32: Result->Number = *(const uint32_t*)Ref; break;
			case asTYPEID_UINT64: Result->Number = (double)*(const uint64_t*)Ref; break;
			case asTYPEID_FLOAT: Result->Number = *(const float*)Ref; break;
			default: Result->Number = *(const double*)Ref; break;
			}
			return Result;
		}
		default:
			break;
		}

		if (not (TypeId & asTYPEID_MASK_OBJECT))
		{
			Value* Result = new Value(Type::Number);
			Result->Number = *(const int32_t*)Ref;
			return Result;
		}

		if (TypeId == s_StringTypeId)
		{
			Value* Result = new Value(Type::String);
			Result->Text = *(const std::string*)Ref;
			return Result;
		}

		asITypeInfo* Info = s_Engine->GetTypeInfoById(TypeId);
		if (Info == s_ValueType)
		{
			Value* Result = new Value();
			Result->CopyFrom(*(const Value*)Ref);
			return Result;
		}

		if (IsTemplateNamed(Info, "array"))
		{
			auto Array = (CScriptArray*)Ref;
			Value* Result = new Value(Type::Array);
			int ElementTypeId = Array->GetElementTypeId();
			for (asUINT Idx = 0; Idx < Array->GetSize(); Idx++)
			{
				Value* Item = FromScript(Array->At(Idx), ElementTypeId);
				if (not Item)
				{
					Result->Release();
					return nullptr;
				}
				Result->Items.push_back(Item);
			}
			return Result;
		}

		if (IsTemplateNamed(Info, "dictionary"))
		{
			auto Dictionary = (CScriptDictionary*)Ref;
			Value* Result = new Value(Type::Object);
			for (auto It = Dictionary->begin(); It != Dictionary->end(); It++)
			{
				Value* Member = FromScript((void*)It.GetAddressOfValue(), It.GetTypeId());
				if (not Member)
				{
					Result->Release();
					return nullptr;
				}
				Result->Members.emplace_back(It.GetKey(), Member);
			}
			return Result;
		}

		Throw(std::format("Can't convert {} to a Json value", s_Engine->GetTypeDeclaration(TypeId, true)));
		return nullptr;
	}

	static std::string TypeName(Type Kind)
	{
		switch (Kind)
		{
		case Type::String: return "a string";
		case Type::Number: return "a number";
		case Type::Object: return "an object";
		case Type::Array: return "an array";
		case Type::Boolean: return "a boolean";
		case Type::Null: return "null";
		default: return "unknown";
		}
	}

	static bool Expect(const Value* Self, Type Kind)
	{
		if (Self->Kind == Kind) return true;
		Throw(std::format("The Json value is {}, not {}", TypeName(Self->Kind), TypeName(Kind)));
		return false;
	}

	static Value* Retained(Value* Node)
	{
		if (Node) Node->AddRef();
		return Node;
	}

	/*
	!CompatMeta
	for     Json
	with    Type
	being   enum
	declare full
	since   v1.0.0
	!CompatMeta
	*/

	/*
	!CompatMeta
	for     Json
	with    Value@ Object()
	with    Value@ Array()
	with    Value@ Parse(const string&in json)
	with    string Write(const Value@ value, bool pretty = false)
	with    Value@ FromFile(const string&in filename)
	with    void ToFile(const string&in filename, const Value@ value, bool pretty = false)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Value* ObjectAs() { return new Value(Type::Object); }
	JSON_FN("Value@ Object()", ObjectAs);

	static Value* ArrayAs() { return new Value(Type::Array); }
	JSON_FN("Value@ Array()", ArrayAs);

	static Value* ParseAs(const std::string& Source)
	{
		std::string Error;
		Value* Root = Parse(Source, Error);
		if (not Root) Throw("Json parse error: " + Error);
		return Root;
	}
	JSON_FN("Value@ Parse(const string&in json)", ParseAs);

	static std::string WriteAs(const Value* Root, bool Pretty)
	{
		return Write(Root, Pretty);
	}
	JSON_FN("string Write(const Value@+ value, bool pretty = false)", WriteAs);

	static Value* FromFileAs(const std::string& Filename)
	{
		std::filesystem::path Path((const char8_t*)Filename.c_str());
		std::vector<uint8_t> Data;
		std::error_code Error;
		if (Path.is_absolute() and std::filesystem::is_regular_file(Path, Error))
		{
			std::ifstream File(Path, std::ios::binary);
			Data.assign(std::istreambuf_iterator<char>(File), std::istreambuf_iterator<char>());
		}
		else if (not Gecko::ReadScriptFile(Path, Data))
		{
			Throw("Could not open the Json file " + Filename);
			return nullptr;
		}

		std::string ParseError;
		Value* Root = Parse(std::string_view((const char*)Data.data(), Data.size()), ParseError);
		if (not Root) Throw(std::format("Json parse error in {}: {}", Filename, ParseError));
		return Root;
	}
	JSON_FN("Value@ FromFile(const string&in filename)", FromFileAs);

	static void ToFileAs(const std::string& Filename, const Value* Root, bool Pretty)
	{
		std::ofstream File(std::filesystem::path((const char8_t*)Filename.c_str()), std::ios::binary | std::ios::trunc);
		if (not File)
		{
			Throw("Could not write the Json file " + Filename);
			return;
		}
		std::string Text = Write(Root, Pretty);
		File.write(Text.data(), (std::streamsize)Text.size());
	}
	JSON_FN("void ToFile(const string&in filename, const Value@+ value, bool pretty = false)", ToFileAs);

	/*
	!CompatMeta
	for     Json
	with    Json::Value@ Value()
	with    Json::Value@ Value(const ?&in)
	with    void $beh5()
	with    void $beh6()
	being   behavior
	of      Value
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Value* ValueFactory() { return new Value(); }
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Json", "Value", asBEHAVE_FACTORY, "Json::Value@ f()", asFUNCTION(ValueFactory), asCALL_CDECL);

	static Value* ValueFactoryFrom(void* Ref, int TypeId) { return FromScript(Ref, TypeId); }
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Json", "Value", asBEHAVE_FACTORY, "Json::Value@ f(const ?&in)", asFUNCTION(ValueFactoryFrom), asCALL_CDECL);

	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Json", "Value", asBEHAVE_ADDREF, "void f()", asMETHOD(Value, AddRef), asCALL_THISCALL);
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Json", "Value", asBEHAVE_RELEASE, "void f()", asMETHOD(Value, Release), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Json
	with    Json::Type GetType() const
	with    Json::Value@ opIndex(const string&in)
	with    const Json::Value@ opIndex(const string&in) const
	with    Json::Value@ opIndex(int)
	with    const Json::Value@ opIndex(int) const
	with    string opImplConv() const
	with    int opImplConv() const
	with    float opImplConv() const
	with    double opImplConv() const
	with    bool opImplConv() const
	with    uint get_Length() const
	with    Json::Value@ opAssign(const Json::Value&in)
	with    void Add(Json::Value@)
	with    Json::Value@ Get(const string&in key)
	with    const Json::Value@ Get(const string&in key) const
	with    const Json::Value@ Get(const string&in key, const Json::Value&in def) const
	with    bool HasKey(const string&in key) const
	with    void Remove(int index)
	with    void Remove(const string&in key)
	with    string[]@ GetKeys() const
	being   method
	of      Value
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static int GetTypeAs(const Value* Self) { return (int)Self->Kind; }
	JSON_METHOD("Json::Type GetType() const", GetTypeAs);

	static Value* IndexKey(const std::string& Key, Value* Self)
	{
		if (Self->Kind == Type::Null) Self->Kind = Type::Object;
		if (not Expect(Self, Type::Object)) return nullptr;
		Value* Member = Self->Find(Key);
		if (not Member)
		{
			Member = new Value();
			Self->Members.emplace_back(Key, Member);
		}
		return Retained(Member);
	}
	JSON_METHOD("Json::Value@ opIndex(const string&in)", IndexKey);

	static Value* IndexKeyConst(const std::string& Key, const Value* Self)
	{
		if (not Expect(Self, Type::Object)) return nullptr;
		Value* Member = Self->Find(Key);
		if (not Member) Throw("The Json object has no key " + Key);
		return Retained(Member);
	}
	JSON_METHOD("const Json::Value@ opIndex(const string&in) const", IndexKeyConst);

	static Value* IndexAt(int Index, const Value* Self)
	{
		if (not Expect(Self, Type::Array)) return nullptr;
		if (Index < 0 or (size_t)Index >= Self->Items.size())
		{
			Throw(std::format("Json array index {} is out of range (length {})", Index, Self->Items.size()));
			return nullptr;
		}
		return Retained(Self->Items[(size_t)Index]);
	}
	JSON_METHOD("Json::Value@ opIndex(int)", IndexAt);
	JSON_METHOD("const Json::Value@ opIndex(int) const", IndexAt);

	static std::string ToStringAs(const Value* Self) { return Expect(Self, Type::String) ? Self->Text : std::string(); }
	JSON_METHOD("string opImplConv() const", ToStringAs);

	static int ToIntAs(const Value* Self) { return Expect(Self, Type::Number) ? (int)Self->Number : 0; }
	JSON_METHOD("int opImplConv() const", ToIntAs);

	static float ToFloatAs(const Value* Self) { return Expect(Self, Type::Number) ? (float)Self->Number : 0.0f; }
	JSON_METHOD("float opImplConv() const", ToFloatAs);

	static double ToDoubleAs(const Value* Self) { return Expect(Self, Type::Number) ? Self->Number : 0.0; }
	JSON_METHOD("double opImplConv() const", ToDoubleAs);

	static bool ToBoolAs(const Value* Self) { return Expect(Self, Type::Boolean) ? Self->Boolean : false; }
	JSON_METHOD("bool opImplConv() const", ToBoolAs);

	static uint32_t LengthAs(const Value* Self)
	{
		if (Self->Kind == Type::Array) return (uint32_t)Self->Items.size();
		if (Self->Kind == Type::Object) return (uint32_t)Self->Members.size();
		return 0;
	}
	JSON_METHOD("uint get_Length() const property", LengthAs);

	static Value* AssignAs(const Value& Other, Value* Self)
	{
		Self->CopyFrom(Other);
		return Retained(Self);
	}
	JSON_METHOD("Json::Value@ opAssign(const Json::Value&in)", AssignAs);

	static bool Contains(const Value* Tree, const Value* Node)
	{
		if (Tree == Node) return true;
		for (const Value* Item : Tree->Items) if (Contains(Item, Node)) return true;
		for (const auto& Member : Tree->Members) if (Contains(Member.second, Node)) return true;
		return false;
	}

	static void AddAs(Value* Item, Value* Self)
	{
		if (not Item)
		{
			Throw("Can't add a null handle to a Json array");
			return;
		}
		if (Self->Kind == Type::Null) Self->Kind = Type::Array;
		if (not Expect(Self, Type::Array) or Contains(Item, Self))
		{
			if (Self->Kind == Type::Array) Throw("Can't add a Json value to itself");
			Item->Release();
			return;
		}
		Self->Items.push_back(Item);
	}
	JSON_METHOD("void Add(Json::Value@)", AddAs);

	static Value* GetAs(const std::string& Key, const Value* Self)
	{
		if (Self->Kind != Type::Object) return nullptr;
		return Retained(Self->Find(Key));
	}
	JSON_METHOD("Json::Value@ Get(const string&in key)", GetAs);
	JSON_METHOD("const Json::Value@ Get(const string&in key) const", GetAs);

	static Value* GetDefaultAs(const std::string& Key, const Value& Default, const Value* Self)
	{
		Value* Member = Self->Kind == Type::Object ? Self->Find(Key) : nullptr;
		return Retained(Member ? Member : (Value*)&Default);
	}
	JSON_METHOD("const Json::Value@ Get(const string&in key, const Json::Value&in def) const", GetDefaultAs);

	static bool HasKeyAs(const std::string& Key, const Value* Self)
	{
		return Self->Kind == Type::Object and Self->Find(Key) != nullptr;
	}
	JSON_METHOD("bool HasKey(const string&in key) const", HasKeyAs);

	static void RemoveAtAs(int Index, Value* Self)
	{
		if (not Expect(Self, Type::Array)) return;
		if (Index < 0 or (size_t)Index >= Self->Items.size())
		{
			Throw(std::format("Json array index {} is out of range (length {})", Index, Self->Items.size()));
			return;
		}
		Self->Items[(size_t)Index]->Release();
		Self->Items.erase(Self->Items.begin() + Index);
	}
	JSON_METHOD("void Remove(int index)", RemoveAtAs);

	static void RemoveKeyAs(const std::string& Key, Value* Self)
	{
		if (not Expect(Self, Type::Object)) return;
		for (auto It = Self->Members.begin(); It != Self->Members.end(); It++)
		{
			if (It->first != Key) continue;
			It->second->Release();
			Self->Members.erase(It);
			return;
		}
	}
	JSON_METHOD("void Remove(const string&in key)", RemoveKeyAs);

	static std::vector<std::string> CollectKeys(const Value* Self)
	{
		std::vector<std::string> Names;
		if (Self->Kind != Type::Object) return Names;
		Names.reserve(Self->Members.size());
		for (const auto& Member : Self->Members) Names.push_back(Member.first);
		return Names;
	}

	static CScriptArray* GetKeysAs(const Value* Self)
	{
		CScriptArray* Keys = CScriptArray::Create(s_Engine->GetTypeInfoByDecl("array<string>"));
		std::vector<std::string> Names = CollectKeys(Self);
		Keys->Resize((asUINT)Names.size());
		for (size_t Idx = 0; Idx < Names.size(); Idx++)
		{
			*(std::string*)Keys->At((asUINT)Idx) = std::move(Names[Idx]);
		}
		return Keys;
	}
	JSON_METHOD("string[]@ GetKeys() const", GetKeysAs);

	/*
	!CompatMeta
	for     Global
	with    Json::Value@ ToJson() const
	being   method
	of      array
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Value* ArrayToJson(CScriptArray* Self)
	{
		return FromScript(Self, Self->GetArrayTypeId());
	}

	/*
	!CompatMeta
	for     Global
	with    Json::Value@ ToJson() const
	being   method
	of      dictionary
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Value* DictionaryToJson(CScriptDictionary* Self)
	{
		return FromScript(Self, s_Engine->GetTypeIdByDecl("dictionary"));
	}

	void RegisterTypes(asIScriptEngine* Engine)
	{
		s_Engine = Engine;
		s_StringTypeId = Engine->GetTypeIdByDecl("string");

		Engine->SetDefaultNamespace("Json");
		Engine->RegisterObjectType("Value", 0, asOBJ_REF);
		Engine->SetDefaultNamespace("");
		s_ValueType = Engine->GetTypeInfoByDecl("Json::Value");
	}

	void RegisterArrayToJson(asIScriptEngine* Engine)
	{
		Engine->RegisterObjectMethod("array<T>", "Json::Value@ ToJson() const", asFUNCTION(ArrayToJson), asCALL_CDECL_OBJLAST);
	}

	void RegisterDictionaryToJson(asIScriptEngine* Engine)
	{
		Engine->RegisterObjectMethod("dictionary", "Json::Value@ ToJson() const", asFUNCTION(DictionaryToJson), asCALL_CDECL_OBJLAST);
	}

	void Registrar(asIScriptEngine* Engine)
	{
		Engine->SetDefaultNamespace("Json");
		Engine->RegisterEnum("Type");
		Engine->RegisterEnumValue("Type", "Unknown", (int)Type::Unknown);
		Engine->RegisterEnumValue("Type", "String", (int)Type::String);
		Engine->RegisterEnumValue("Type", "Number", (int)Type::Number);
		Engine->RegisterEnumValue("Type", "Object", (int)Type::Object);
		Engine->RegisterEnumValue("Type", "Array", (int)Type::Array);
		Engine->RegisterEnumValue("Type", "Boolean", (int)Type::Boolean);
		Engine->RegisterEnumValue("Type", "Null", (int)Type::Null);
		Engine->SetDefaultNamespace("");

		RegisterAll(Engine, s_Exports);
	}
}

namespace TwinkieX::Json
{
	namespace GJ = Gecko::Exports::Json;

	static_assert((int32_t)Type::Null == (int32_t)GJ::Type::Null);

	static GJ::Value* NodeOf(void* Impl)
	{
		return (GJ::Value*)Impl;
	}

	static GJ::Value* NewNode(GJ::Type Kind)
	{
		return new GJ::Value(Kind);
	}

	struct ValueAccess
	{
		static Value Adopt(GJ::Value* Raw)
		{
			Value Out{ Value::EmptyTag{} };
			Out.Impl = Raw;
			return Out;
		}

		static GJ::Value* NodeIn(const Value& Handle)
		{
			return NodeOf(Handle.Impl);
		}
	};

	static void CopyInto(GJ::Value* Target, const Value& Source)
	{
		if (GJ::Value* From = ValueAccess::NodeIn(Source))
		{
			Target->CopyFrom(*From);
			return;
		}
		Target->Clear();
		Target->Kind = GJ::Type::Null;
	}

	Value::Value(EmptyTag) : Impl(nullptr) {}
	Value::Value() : Impl(new GJ::Value()) {}
	Value::Value(std::nullptr_t) : Impl(new GJ::Value()) {}
	Value::Value(bool Boolean) : Impl(NewNode(GJ::Type::Boolean)) { NodeOf(Impl)->Boolean = Boolean; }
	Value::Value(int32_t Number) : Value((double)Number) {}
	Value::Value(uint32_t Number) : Value((double)Number) {}
	Value::Value(int64_t Number) : Value((double)Number) {}
	Value::Value(uint64_t Number) : Value((double)Number) {}
	Value::Value(float Number) : Value((double)Number) {}
	Value::Value(double Number) : Impl(NewNode(GJ::Type::Number)) { NodeOf(Impl)->Number = Number; }
	Value::Value(const char* Text) : Value(Text ? std::string(Text) : std::string()) {}
	Value::Value(const std::string& Text) : Impl(NewNode(GJ::Type::String)) { NodeOf(Impl)->Text = Text; }

	Value::Value(const std::vector<Value>& Items) : Impl(NewNode(GJ::Type::Array))
	{
		for (const Value& Item : Items)
		{
			GJ::Value* Copy = new GJ::Value();
			CopyInto(Copy, Item);
			NodeOf(Impl)->Items.push_back(Copy);
		}
	}

	Value::Value(const std::vector<std::pair<std::string, Value>>& Members) : Impl(NewNode(GJ::Type::Object))
	{
		for (const auto& Member : Members)
		{
			GJ::Value* Target = GJ::IndexKey(Member.first, NodeOf(Impl));
			if (not Target) continue;
			CopyInto(Target, Member.second);
			Target->Release();
		}
	}

	Value::Value(const Value& Other) : Impl(Other.Impl)
	{
		if (Impl) NodeOf(Impl)->AddRef();
	}

	Value::Value(Value&& Other) noexcept : Impl(Other.Impl)
	{
		Other.Impl = nullptr;
	}

	Value& Value::operator=(const Value& Other)
	{
		if (Other.Impl) NodeOf(Other.Impl)->AddRef();
		if (Impl) NodeOf(Impl)->Release();
		Impl = Other.Impl;
		return *this;
	}

	Value& Value::operator=(Value&& Other) noexcept
	{
		if (this == &Other) return *this;
		if (Impl) NodeOf(Impl)->Release();
		Impl = Other.Impl;
		Other.Impl = nullptr;
		return *this;
	}

	Value::~Value()
	{
		if (Impl) NodeOf(Impl)->Release();
	}

	bool Value::IsValid() const { return Impl != nullptr; }
	Type Value::GetType() const { return Impl ? (Type)GJ::GetTypeAs(NodeOf(Impl)) : Type::Unknown; }
	uint32_t Value::Length() const { return Impl ? GJ::LengthAs(NodeOf(Impl)) : 0u; }

	Value Value::operator[](const std::string& Key)
	{
		return Impl ? ValueAccess::Adopt(GJ::IndexKey(Key, NodeOf(Impl))) : Value(EmptyTag{});
	}

	Value Value::operator[](int32_t Index) const
	{
		return Impl ? ValueAccess::Adopt(GJ::IndexAt(Index, NodeOf(Impl))) : Value(EmptyTag{});
	}

	Value Value::Get(const std::string& Key) const
	{
		return Impl ? ValueAccess::Adopt(GJ::GetAs(Key, NodeOf(Impl))) : Value(EmptyTag{});
	}

	Value Value::Get(const std::string& Key, const Value& Default) const
	{
		if (not Impl or not Default.Impl)
		{
			Value Found = Get(Key);
			return Found.IsValid() ? Found : Default;
		}
		return ValueAccess::Adopt(GJ::GetDefaultAs(Key, *NodeOf(Default.Impl), NodeOf(Impl)));
	}

	bool Value::HasKey(const std::string& Key) const { return Impl and GJ::HasKeyAs(Key, NodeOf(Impl)); }
	std::vector<std::string> Value::GetKeys() const { return Impl ? GJ::CollectKeys(NodeOf(Impl)) : std::vector<std::string>(); }

	Value& Value::Assign(const Value& Other)
	{
		if (not Impl) Impl = new GJ::Value();
		CopyInto(NodeOf(Impl), Other);
		return *this;
	}

	void Value::Add(const Value& Item)
	{
		if (not Impl or not Item.Impl) return;
		NodeOf(Item.Impl)->AddRef();
		GJ::AddAs(NodeOf(Item.Impl), NodeOf(Impl));
	}

	void Value::Remove(int32_t Index) { if (Impl) GJ::RemoveAtAs(Index, NodeOf(Impl)); }
	void Value::Remove(const std::string& Key) { if (Impl) GJ::RemoveKeyAs(Key, NodeOf(Impl)); }

	std::string Value::AsString() const { return Impl ? GJ::ToStringAs(NodeOf(Impl)) : std::string(); }
	int32_t Value::AsInt() const { return Impl ? GJ::ToIntAs(NodeOf(Impl)) : 0; }
	float Value::AsFloat() const { return Impl ? GJ::ToFloatAs(NodeOf(Impl)) : 0.0f; }
	double Value::AsDouble() const { return Impl ? GJ::ToDoubleAs(NodeOf(Impl)) : 0.0; }
	bool Value::AsBool() const { return Impl and GJ::ToBoolAs(NodeOf(Impl)); }

	Value Object() { return ValueAccess::Adopt(GJ::ObjectAs()); }
	Value Array() { return ValueAccess::Adopt(GJ::ArrayAs()); }

	Value Parse(const std::string& Source)
	{
		std::string Error;
		return Parse(Source, Error);
	}

	Value Parse(const std::string& Source, std::string& Error)
	{
		Error.clear();
		return ValueAccess::Adopt(GJ::Parse(Source, Error));
	}

	std::string Write(const Value& Root, bool Pretty) { return GJ::Write(ValueAccess::NodeIn(Root), Pretty); }
	Value FromFile(const std::string& Filename) { return ValueAccess::Adopt(GJ::FromFileAs(Filename)); }
	void ToFile(const std::string& Filename, const Value& Root, bool Pretty) { GJ::ToFileAs(Filename, ValueAccess::NodeIn(Root), Pretty); }
}
