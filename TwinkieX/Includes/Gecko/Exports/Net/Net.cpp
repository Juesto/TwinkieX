#include "pch.h"
#include "Net.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <Gecko/Exports/Global/MemoryBuffer/MemoryBuffer.h>
#include <Gecko/Awaitable.h>
#include <Gecko/Exports/Json/ExportJson.h>
#include <angelscript/sdk/add_on/scriptdictionary/scriptdictionary.h>
#include <fstream>
#include <filesystem>

class HttpRequestAwaitable final : public Gecko::Awaitable
{
	HttpRequest* Request;
public:
	HttpRequestAwaitable(HttpRequest* Request) : Request(Request) { Request->AddRef(); }
	~HttpRequestAwaitable() { Request->RemoveRef(); }

	bool IsRunning() const override { return !Request->Finished(); }
};

namespace Gecko::Exports::Net
{
	static std::vector<GeckoExport> s_BaseExports;
	static std::vector<GeckoExport> s_Exports;

#define NET_HTTPREQUEST_PROP(Decl_, Offset_)        GECKO_EXPORT_PROP(s_Exports, "Net", "HttpRequest", Decl_, Offset_)
#define NET_HTTPREQUEST_METHOD(Decl_, Ptr_, Conv_)          GECKO_EXPORT_METHOD(s_BaseExports, "Net", "HttpRequest", Decl_, Ptr_, Conv_)
#define NET_HTTPREQUEST_BEHAVIOUR(Beh_, Decl_, Ptr_, Conv_) GECKO_EXPORT_BEHAVIOUR(s_BaseExports, "Net", "HttpRequest", Beh_, Decl_, Ptr_, Conv_)
#define NET_FN(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "Net", Decl_, Fn_)
	// A comma. For use with NET_HTTPMETHOD_ENUM.
#define C ,
	// Usage: NET_HTTPMETHOD_ENUM({ "Value1" C "Value2" }, { 0, 1 })
	// Don't ask.
#define NET_HTTPMETHOD_ENUM(Names_, ...) GECKO_EXPORT_ENUM(s_BaseExports, Net, HttpMethod, Names_, __VA_ARGS__)

	static const char8_t* s_HttpMethodVerbs[] = { u8"GET", u8"POST", u8"HEAD", u8"PUT", u8"DELETE", u8"PATCH" };

	static std::u8string FromStr(const std::string& that)
	{
		return std::u8string((const char8_t*)that.data(), that.size());
	}

	static std::string ToStr(const std::u8string& that)
	{
		return std::string((const char*)that.data(), that.size());
	}

	static std::string FromBytes(const std::vector<uint8_t>& Bytes)
	{
		return std::string((const char*)Bytes.data(), Bytes.size());
	}

	static void PutStrIntoBytes(std::vector<uint8_t>& Bytes, const std::string& Str)
	{
		Bytes.assign((const uint8_t*)Str.data(), (const uint8_t*)Str.data() + Str.size());
	}

	static int s_StringTypeId = 0;

	static void ApplyHeaders(HttpRequest* Req)
	{
		if (not Req->Headers) return;
		for (auto It = Req->Headers->begin(); It != Req->Headers->end(); It++)
		{
			std::u8string Key = FromStr(It.GetKey());
			for (char8_t& Char : Key) if (Char >= u8'A' and Char <= u8'Z') Char = (char8_t)(Char | 32);

			int TypeId = It.GetTypeId();
			std::string Value;
			if (TypeId == s_StringTypeId) Value = *(const std::string*)It.GetAddressOfValue();
			else if (TypeId == asTYPEID_INT64) Value = std::to_string(*(const asINT64*)It.GetAddressOfValue());
			else if (TypeId == asTYPEID_DOUBLE) Value = std::format("{}", *(const double*)It.GetAddressOfValue());
			else continue;
			Req->ReqHeadersInOut[Key] = FromStr(Value);
		}
	}

	/*
	!CompatMeta
	for     Net
	with    int ResponseCode()
	with    string Error()
	with    dictionary@ ResponseHeaders()
	with    Json::Value@ Json()
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static int HttpRequest_ResponseCode(HttpRequest* Req)
	{
		return Req->Finished() ? Req->StatusCode : 0;
	}
	NET_HTTPREQUEST_METHOD("int ResponseCode()", asFUNCTION(HttpRequest_ResponseCode), asCALL_CDECL_OBJLAST);

	static std::string HttpRequest_Error(HttpRequest* Req)
	{
		return Req->Finished() ? ToStr(Req->LastErr) : std::string();
	}
	NET_HTTPREQUEST_METHOD("string Error()", asFUNCTION(HttpRequest_Error), asCALL_CDECL_OBJLAST);

	static CScriptDictionary* HttpRequest_ResponseHeaders(HttpRequest* Req)
	{
		asIScriptContext* Ctx = asGetActiveContext();
		CScriptDictionary* Result = CScriptDictionary::Create(Ctx->GetEngine());
		if (not Req->Finished()) return Result;
		for (const auto& Header : Req->ResponseHeadersOut)
		{
			std::string Value = ToStr(Header.second);
			Result->Set(ToStr(Header.first), &Value, s_StringTypeId);
		}
		return Result;
	}
	NET_HTTPREQUEST_METHOD("dictionary@ ResponseHeaders()", asFUNCTION(HttpRequest_ResponseHeaders), asCALL_CDECL_OBJLAST);

	static Json::Value* HttpRequest_Json(HttpRequest* Req)
	{
		if (not Req->Finished())
		{
			if (auto Ctx = asGetActiveContext()) Ctx->SetException("The request hasn't finished yet");
			return nullptr;
		}
		std::string Error;
		Json::Value* Root = Json::Parse(std::string_view((const char*)Req->DataOut.data(), Req->DataOut.size()), Error);
		if (not Root)
		{
			if (auto Ctx = asGetActiveContext()) Ctx->SetException(("Json parse error: " + Error).c_str());
		}
		return Root;
	}
	NET_HTTPREQUEST_METHOD("Json::Value@ Json()", asFUNCTION(HttpRequest_Json), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    dictionary@ Headers
	being   prop
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static CScriptDictionary* HttpRequest_GetHeaders(HttpRequest* Req)
	{
		if (not Req->Headers) Req->Headers = CScriptDictionary::Create(asGetActiveContext()->GetEngine());
		Req->Headers->AddRef();
		return Req->Headers;
	}
	NET_HTTPREQUEST_METHOD("dictionary@ get_Headers() property", asFUNCTION(HttpRequest_GetHeaders), asCALL_CDECL_OBJLAST);

	static void HttpRequest_SetHeaders(CScriptDictionary* Headers, HttpRequest* Req)
	{
		if (Req->Headers) Req->Headers->Release();
		Req->Headers = Headers;
	}
	NET_HTTPREQUEST_METHOD("void set_Headers(dictionary@) property", asFUNCTION(HttpRequest_SetHeaders), asCALL_CDECL_OBJLAST);

	struct FormPair
	{
		std::string Name;
		std::string Value;
	};

	static std::string FormEncode(const std::string& Text)
	{
		std::string Out;
		for (unsigned char Char : Text)
		{
			if (isalnum(Char) or Char == '*' or Char == '-' or Char == '.' or Char == '_') Out += (char)Char;
			else if (Char == ' ') Out += '+';
			else Out += std::format("%{:02X}", Char);
		}
		return Out;
	}

	static int FormHex(char Char)
	{
		if (Char >= '0' and Char <= '9') return Char - '0';
		if (Char >= 'a' and Char <= 'f') return Char - 'a' + 10;
		if (Char >= 'A' and Char <= 'F') return Char - 'A' + 10;
		return -1;
	}

	static std::string FormDecode(std::string_view Text)
	{
		std::string Out;
		for (size_t Idx = 0; Idx < Text.size(); Idx++)
		{
			char Char = Text[Idx];
			if (Char == '+') Out += ' ';
			else if (Char == '%' and Idx + 2 < Text.size() and FormHex(Text[Idx + 1]) >= 0 and FormHex(Text[Idx + 2]) >= 0)
			{
				Out += (char)((FormHex(Text[Idx + 1]) << 4) | FormHex(Text[Idx + 2]));
				Idx += 2;
			}
			else Out += Char;
		}
		return Out;
	}

	/*
	!CompatMeta
	for     Net
	with    ~FormPair()
	with    FormPair()
	with    FormPair(const Net::FormPair&in)
	being   behavior
	of      FormPair
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void FormPair_Construct(FormPair* Self) { new (Self) FormPair(); }
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Net", "FormPair", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(FormPair_Construct), asCALL_CDECL_OBJLAST);

	static void FormPair_ConstructCopy(const FormPair& Other, FormPair* Self) { new (Self) FormPair(Other); }
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Net", "FormPair", asBEHAVE_CONSTRUCT, "void f(const Net::FormPair&in)", asFUNCTION(FormPair_ConstructCopy), asCALL_CDECL_OBJLAST);

	static void FormPair_Destruct(FormPair* Self) { Self->~FormPair(); }
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Net", "FormPair", asBEHAVE_DESTRUCT, "void f()", asFUNCTION(FormPair_Destruct), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    Net::FormPair& opAssign(const Net::FormPair&in)
	with    string ToString() const
	being   method
	of      FormPair
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static FormPair& FormPair_Assign(const FormPair& Other, FormPair* Self) { return *Self = Other; }
	GECKO_EXPORT_METHOD(s_Exports, "Net", "FormPair", "Net::FormPair& opAssign(const Net::FormPair&in)", asFUNCTION(FormPair_Assign), asCALL_CDECL_OBJLAST);

	static std::string FormPair_ToString(const FormPair* Self) { return FormEncode(Self->Name) + "=" + FormEncode(Self->Value); }
	GECKO_EXPORT_METHOD(s_Exports, "Net", "FormPair", "string ToString() const", asFUNCTION(FormPair_ToString), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    string Name
	with    string Value
	being   prop
	of      FormPair
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GECKO_EXPORT_PROP(s_Exports, "Net", "FormPair", "string Name", asOFFSET(FormPair, Name));
	GECKO_EXPORT_PROP(s_Exports, "Net", "FormPair", "string Value", asOFFSET(FormPair, Value));

	/*
	!CompatMeta
	for     Net
	with    FormPair[]@ ParseUrlEncodedForm(const string&in input)
	with    string WriteUrlEncodedForm(const FormPair[]&in pairs)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static CScriptArray* ParseUrlEncodedForm(const std::string& Input)
	{
		CScriptArray* Result = CScriptArray::Create(asGetActiveContext()->GetEngine()->GetTypeInfoByDecl("array<Net::FormPair>"));
		std::string_view Rest = Input;
		if (not Rest.empty() and Rest[0] == '?') Rest.remove_prefix(1);
		while (not Rest.empty())
		{
			size_t Amp = Rest.find('&');
			std::string_view Part = Rest.substr(0, Amp);
			Rest = Amp == std::string_view::npos ? std::string_view() : Rest.substr(Amp + 1);
			if (Part.empty()) continue;

			size_t Equals = Part.find('=');
			FormPair Pair{ FormDecode(Part.substr(0, Equals)), Equals == std::string_view::npos ? std::string() : FormDecode(Part.substr(Equals + 1)) };
			Result->InsertLast(&Pair);
		}
		return Result;
	}
	NET_FN("FormPair[]@ ParseUrlEncodedForm(const string&in input)", ParseUrlEncodedForm);

	static std::string WriteUrlEncodedForm(const CScriptArray& Pairs)
	{
		std::string Out;
		for (asUINT Idx = 0; Idx < Pairs.GetSize(); Idx++)
		{
			if (Idx) Out += '&';
			Out += FormPair_ToString((const FormPair*)Pairs.At(Idx));
		}
		return Out;
	}
	NET_FN("string WriteUrlEncodedForm(const FormPair[]&in pairs)", WriteUrlEncodedForm);

	static HttpRequest* StartNewRequest(const std::string& Url, const char8_t* Verb, const std::string& Data, const std::string& ContentType)
	{
		HttpRequest* Req = new HttpRequest(FromStr(Url));
		Req->Verb = Verb;
		PutStrIntoBytes(Req->DataIn, Data);
		if (!ContentType.empty()) Req->ReqHeadersInOut[u8"content-type"] = FromStr(ContentType);
		Req->Start();
		return Req;
	}

	/*
	!CompatMeta
	for     Net
	with    HttpMethod
	as      HttpMethod
	being   enum
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	NET_HTTPMETHOD_ENUM({"Get" C "Post" C "Head" C "Put" C "Delete" C "Patch"}, {0, 1, 2, 3, 4, 5});

	/*
	!CompatMeta
	for     Net
	with    string Url
	as      string Url
	of      HttpRequest
	being   prop
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	NET_HTTPREQUEST_PROP("string Url", asOFFSET(HttpRequest, Url));

	/*
	!CompatMeta
	for     Net
	with    bool Redirect
	as      bool Redirect
	being   prop
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	NET_HTTPREQUEST_PROP("bool Redirect", asOFFSET(HttpRequest, Redirect));

	/*
	!CompatMeta
	for     Net
	with    Net::HttpMethod Method
	as      HttpMethod Method
	being   prop
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static int HttpRequest_get_Method(HttpRequest* Req)
	{
		for (int MethodIdx = 0; MethodIdx < (int)std::size(s_HttpMethodVerbs); MethodIdx++)
		{
			if (Req->Verb == s_HttpMethodVerbs[MethodIdx]) return MethodIdx;
		}
		return 0;
	}

	static void HttpRequest_set_Method(int Method, HttpRequest* Req)
	{
		if (Method < 0 || Method >= (int)std::size(s_HttpMethodVerbs)) return;
		Req->Verb = s_HttpMethodVerbs[Method];
	}
	NET_HTTPREQUEST_METHOD("HttpMethod get_Method() property", asFUNCTION(HttpRequest_get_Method), asCALL_CDECL_OBJLAST);
	NET_HTTPREQUEST_METHOD("void set_Method(HttpMethod) property", asFUNCTION(HttpRequest_set_Method), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    string Body
	as      string Body
	being   prop
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string HttpRequest_get_Body(HttpRequest* Req)
	{
		return FromBytes(Req->DataIn);
	}

	static void HttpRequest_set_Body(const std::string& Body, HttpRequest* Req)
	{
		PutStrIntoBytes(Req->DataIn, Body);
	}
	NET_HTTPREQUEST_METHOD("string get_Body() property", asFUNCTION(HttpRequest_get_Body), asCALL_CDECL_OBJLAST);
	NET_HTTPREQUEST_METHOD("void set_Body(const string&in) property", asFUNCTION(HttpRequest_set_Body), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    Net::HttpRequest@ HttpRequest()
	as      Net::HttpRequest@ HttpRequest()
	being   behavior
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static HttpRequest* HttpRequest_Factory()
	{
		return new HttpRequest();
	}
	NET_HTTPREQUEST_BEHAVIOUR(asBEHAVE_FACTORY, "HttpRequest@+ f()", asFUNCTION(HttpRequest_Factory), asCALL_CDECL);

	/*
	!CompatMeta
	for     Net
	with    Net::HttpRequest@ HttpRequest(const string&in url)
	as      Net::HttpRequest@ HttpRequest(const string&in url)
	being   behavior
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static HttpRequest* HttpRequest_FactoryUrl(const std::string& Url)
	{
		return new HttpRequest(FromStr(Url));
	}
	NET_HTTPREQUEST_BEHAVIOUR(asBEHAVE_FACTORY, "HttpRequest@+ f(const string&in url)", asFUNCTION(HttpRequest_FactoryUrl), asCALL_CDECL);

	/*
	!CompatMeta
	for     Net
	with    Net::HttpRequest@ HttpRequest(const string&in url, const string&in body)
	as      Net::HttpRequest@ HttpRequest(const string&in url, const string&in body)
	being   behavior
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static HttpRequest* HttpRequest_FactoryUrlBody(const std::string& Url, const std::string& Body)
	{
		HttpRequest* Req = new HttpRequest(FromStr(Url));
		Req->Verb = u8"POST";
		PutStrIntoBytes(Req->DataIn, Body);
		return Req;
	}
	NET_HTTPREQUEST_BEHAVIOUR(asBEHAVE_FACTORY, "HttpRequest@+ f(const string&in url, const string&in body)", asFUNCTION(HttpRequest_FactoryUrlBody), asCALL_CDECL);

	/*
	!CompatMeta
	for     Net
	with    awaitable@ Start()
	as      awaitable@ Start()
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Gecko::Awaitable* HttpRequest_Start(HttpRequest* Req)
	{
		if (!Req->HasStarted())
		{
			ApplyHeaders(Req);
			Req->Start();
		}
		return new HttpRequestAwaitable(Req);
	}
	NET_HTTPREQUEST_METHOD("awaitable@ Start()", asFUNCTION(HttpRequest_Start), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    awaitable@ StartToFile(const string&in path)
	as      awaitable@ StartToFile(const string&in path)
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Gecko::Awaitable* HttpRequest_StartToFile(const std::string& Path, HttpRequest* Req)
	{
		if (Req->HasStarted())
		{
			if (auto Ctx = asGetActiveContext()) Ctx->SetException("The request has already been started");
			return nullptr;
		}
		ApplyHeaders(Req);
		Req->StartToFile(FromStr(Path));
		return new HttpRequestAwaitable(Req);
	}
	NET_HTTPREQUEST_METHOD("awaitable@ StartToFile(const string&in path)", asFUNCTION(HttpRequest_StartToFile), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    bool Finished()
	as      bool Finished()
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	NET_HTTPREQUEST_METHOD("bool Finished()", asMETHOD(HttpRequest, Finished), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Net
	with    int64 ProgressDownload()
	as      int64 ProgressDownload()
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static int64_t HttpRequest_ProgressDownload(HttpRequest* Req)
	{
		return (int64_t)Req->ProgressDownload();
	}
	NET_HTTPREQUEST_METHOD("int64 ProgressDownload()", asFUNCTION(HttpRequest_ProgressDownload), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    int64 ProgressDownloadTotal()
	as      int64 ProgressDownloadTotal()
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static int64_t HttpRequest_ProgressDownloadTotal(HttpRequest* Req)
	{
		return (int64_t)Req->ProgressDownloadTotal();
	}
	NET_HTTPREQUEST_METHOD("int64 ProgressDownloadTotal()", asFUNCTION(HttpRequest_ProgressDownloadTotal), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    int64 ProgressUpload()
	as      int64 ProgressUpload()
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static int64_t HttpRequest_ProgressUpload(HttpRequest* Req)
	{
		return (int64_t)Req->ProgressUpload();
	}
	NET_HTTPREQUEST_METHOD("int64 ProgressUpload()", asFUNCTION(HttpRequest_ProgressUpload), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    int64 ProgressUploadTotal()
	as      int64 ProgressUploadTotal()
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static int64_t HttpRequest_ProgressUploadTotal(HttpRequest* Req)
	{
		return (int64_t)Req->ProgressUploadTotal();
	}
	NET_HTTPREQUEST_METHOD("int64 ProgressUploadTotal()", asFUNCTION(HttpRequest_ProgressUploadTotal), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    void Cancel()
	as      void Cancel()
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void HttpRequest_Cancel(HttpRequest* Req)
	{
		if (!Req->HasStarted())
		{
			if (auto Ctx = asGetActiveContext()) Ctx->SetException("The request has not been started");
			return;
		}
		Req->Cancel();
	}
	NET_HTTPREQUEST_METHOD("void Cancel()", asFUNCTION(HttpRequest_Cancel), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    string ResponseHeader(const string&in key)
	as      string ResponseHeader(const string&in key)
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string HttpRequest_ResponseHeader(const std::string& Key, HttpRequest* Req)
	{
		if (!Req->Finished()) return "";

		std::u8string LowerKey = FromStr(Key);
		for (char8_t& Char : LowerKey)
		{
			if (Char >= u8'A' && Char <= u8'Z') Char = (char8_t)(Char | 32);
		}

		auto Header = Req->ResponseHeadersOut.find(LowerKey);
		if (Header == Req->ResponseHeadersOut.end()) return "";
		return ToStr(Header->second);
	}
	NET_HTTPREQUEST_METHOD("string ResponseHeader(const string&in key)", asFUNCTION(HttpRequest_ResponseHeader), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    string String()
	as      string String()
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string HttpRequest_String(HttpRequest* Req)
	{
		if (!Req->Finished()) return "";
		return FromBytes(Req->DataOut);
	}
	NET_HTTPREQUEST_METHOD("string String()", asFUNCTION(HttpRequest_String), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    void SaveToFile(const string&in path)
	as      void SaveToFile(const string&in path)
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void HttpRequest_SaveToFile(const std::string& Path, HttpRequest* Req)
	{
		if (!Req->Finished())
		{
			// TODO: Raise an exception here and elsewhere
			return;
		}

		std::ofstream File(std::filesystem::path(FromStr(Path)), std::ios::binary | std::ios::out);
		if (!File.is_open())
		{
			return;
		}

		File.write((const char*)Req->DataOut.data(), (std::streamsize)Req->DataOut.size());
		if (!File.good()) return;
	}
	NET_HTTPREQUEST_METHOD("void SaveToFile(const string&in path)", asFUNCTION(HttpRequest_SaveToFile), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    MemoryBuffer@ Buffer()
	as      MemoryBuffer@ Buffer()
	being   method
	of      HttpRequest
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static MemoryBuffer* HttpRequest_Buffer(HttpRequest* Req)
	{
		return new MemoryBuffer(Req->DataOut.data(), Req->DataOut.size());
	}
	NET_HTTPREQUEST_METHOD("MemoryBuffer@+ Buffer()", asFUNCTION(HttpRequest_Buffer), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Net
	with    HttpRequest@ HttpGet(const string&in url)
	as      HttpRequest@ HttpGet(const string&in url)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static HttpRequest* HttpGet(const std::string& Url)
	{
		return StartNewRequest(Url, u8"GET", "", "");
	}
	NET_FN("HttpRequest@+ HttpGet(const string&in url)", HttpGet);

	/*
	!CompatMeta
	for     Net
	with    HttpRequest@ HttpPost(const string&in url, const string&in data = "", const string&in contentType = "application/x-www-form-urlencoded")
	as      HttpRequest@ HttpPost(const string&in url, const string&in data = "", const string&in contentType = "application/x-www-form-urlencoded")
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static HttpRequest* HttpPost(const std::string& Url, const std::string& Data, const std::string& ContentType)
	{
		return StartNewRequest(Url, u8"POST", Data, ContentType);
	}
	NET_FN("HttpRequest@+ HttpPost(const string&in url, const string&in data = \"\", const string&in contentType = \"application/x-www-form-urlencoded\")", HttpPost);

	/*
	!CompatMeta
	for     Net
	with    HttpRequest@ HttpHead(const string&in url)
	as      HttpRequest@ HttpHead(const string&in url)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static HttpRequest* HttpHead(const std::string& Url)
	{
		return StartNewRequest(Url, u8"HEAD", "", "");
	}
	NET_FN("HttpRequest@+ HttpHead(const string&in url)", HttpHead);

	/*
	!CompatMeta
	for     Net
	with    HttpRequest@ HttpPut(const string&in url, const string&in data = "", const string&in contentType = "application/x-www-form-urlencoded")
	as      HttpRequest@ HttpPut(const string&in url, const string&in data = "", const string&in contentType = "application/x-www-form-urlencoded")
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static HttpRequest* HttpPut(const std::string& Url, const std::string& Data, const std::string& ContentType)
	{
		return StartNewRequest(Url, u8"PUT", Data, ContentType);
	}
	NET_FN("HttpRequest@+ HttpPut(const string&in url, const string&in data = \"\", const string&in contentType = \"application/x-www-form-urlencoded\")", HttpPut);

	/*
	!CompatMeta
	for     Net
	with    HttpRequest@ HttpDelete(const string&in url)
	as      HttpRequest@ HttpDelete(const string&in url)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static HttpRequest* HttpDelete(const std::string& Url)
	{
		return StartNewRequest(Url, u8"DELETE", "", "");
	}
	NET_FN("HttpRequest@+ HttpDelete(const string&in url)", HttpDelete);

	/*
	!CompatMeta
	for     Net
	with    HttpRequest@ HttpPatch(const string&in url, const string&in data = "", const string&in contentType = "application/x-www-form-urlencoded")
	as      HttpRequest@ HttpPatch(const string&in url, const string&in data = "", const string&in contentType = "application/x-www-form-urlencoded")
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static HttpRequest* HttpPatch(const std::string& Url, const std::string& Data, const std::string& ContentType)
	{
		return StartNewRequest(Url, u8"PATCH", Data, ContentType);
	}
	NET_FN("HttpRequest@+ HttpPatch(const string&in url, const string&in data = \"\", const string&in contentType = \"application/x-www-form-urlencoded\")", HttpPatch);

	/*
	!CompatMeta
	for     Net
	with    string UrlEncode(const string&in str)
	as      string UrlEncode(const string&in str)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string UrlEncode(const std::string& Str)
	{
		static const char* HexDigits = "0123456789ABCDEF";

		std::string Encoded;
		Encoded.reserve(Str.size() * 3);
		for (char Char : Str)
		{
			uint8_t Byte = (uint8_t)Char;
			bool Unreserved =
				(Byte >= 'A' && Byte <= 'Z') ||
				(Byte >= 'a' && Byte <= 'z') ||
				(Byte >= '0' && Byte <= '9') ||
				Byte == '-' || Byte == '_' || Byte == '.' || Byte == '~';

			if (Unreserved)
			{
				Encoded.push_back(Char);
			}
			else
			{
				Encoded.push_back('%');
				Encoded.push_back(HexDigits[Byte >> 4]);
				Encoded.push_back(HexDigits[Byte & 0xF]);
			}
		}
		return Encoded;
	}
	NET_FN("string UrlEncode(const string&in str)", UrlEncode);

	/*
	!CompatMeta
	for     Net
	with    string UrlDecode(const string&in str)
	as      string UrlDecode(const string&in str)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static int HexDigitValue(char Char)
	{
		if (Char >= '0' && Char <= '9') return Char - '0';
		if (Char >= 'a' && Char <= 'f') return Char - 'a' + 10;
		if (Char >= 'A' && Char <= 'F') return Char - 'A' + 10;
		return -1;
	}

	static std::string UrlDecode(const std::string& Str)
	{
		std::string Decoded;
		Decoded.reserve(Str.size());
		for (size_t CharIdx = 0; CharIdx < Str.size(); CharIdx++)
		{
			if (Str[CharIdx] == '%' && CharIdx + 2 < Str.size())
			{
				int High = HexDigitValue(Str[CharIdx + 1]);
				int Low = HexDigitValue(Str[CharIdx + 2]);
				if (High != -1 && Low != -1)
				{
					Decoded.push_back((char)((High << 4) | Low));
					CharIdx += 2;
					continue;
				}
			}
			Decoded.push_back(Str[CharIdx]);
		}
		return Decoded;
	}
	NET_FN("string UrlDecode(const string&in str)", UrlDecode);

	void Registrar(asIScriptEngine* Engine)
	{
		s_StringTypeId = Engine->GetTypeIdByDecl("string");
		Engine->SetDefaultNamespace("Net");
		Engine->RegisterObjectType("HttpRequest", sizeof(HttpRequest), asOBJ_REF);
		Engine->RegisterObjectType("FormPair", sizeof(FormPair), asOBJ_VALUE | asGetTypeTraits<FormPair>());

		/*
		!CompatMeta
		for     Net
		with    void $beh5()
		as      void $beh5()
		being   behavior
		of      HttpRequest
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Engine->RegisterObjectBehaviour("HttpRequest", asBEHAVE_ADDREF, "void f()", asMETHOD(HttpRequest, AddRef), asCALL_THISCALL);

		/*
		!CompatMeta
		for     Net
		with    void $beh6()
		as      void $beh6()
		being   behavior
		of      HttpRequest
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Engine->RegisterObjectBehaviour("HttpRequest", asBEHAVE_RELEASE, "void f()", asMETHOD(HttpRequest, RemoveRef), asCALL_THISCALL);
		Engine->SetDefaultNamespace("");

		RegisterAll(Engine, s_BaseExports);
		RegisterAll(Engine, s_Exports);
	}

#undef C
}