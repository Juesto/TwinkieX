#include "pch.h"
#include "ExportExtras.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <Gecko/Exports/Global/MemoryBuffer/MemoryBuffer.h>
#include <Gecko/Exports/Math/Math.h>
#include <Twinkie/TwinkUi/TwinkUi.h>
#include <ModuleApi/Extras.h>
#include <bcrypt.h>
#include <random>
#include <regex>

#pragma comment(lib, "bcrypt.lib")

namespace Gecko::Exports::Extras
{
	static std::vector<GeckoExport> s_Exports;
	static asIScriptEngine* s_Engine = nullptr;

#define REGEX_FN(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "Regex", Decl_, Fn_)
#define CRYPTO_FN(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "Crypto", Decl_, Fn_)
#define DISPLAY_FN(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "Display", Decl_, Fn_)
#define RANDOMIZER_BEHAVIOUR(Beh_, Decl_, Fn_) GECKO_EXPORT_BEHAVIOUR(s_Exports, "Math", "Randomizer", Beh_, Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define RANDOMIZER_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "Math", "Randomizer", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define SEARCHALL_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "Regex", "SearchAllResult", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)

	static void Throw(const std::string& Message)
	{
		if (auto Ctx = asGetActiveContext()) Ctx->SetException(Message.c_str());
	}

	static CScriptArray* NewStringArray()
	{
		return CScriptArray::Create(s_Engine->GetTypeInfoByDecl("array<string>"));
	}

	enum RegexFlags : int
	{
		RegexNone = 0,
		RegexECMAScript = 1,
		RegexBasic = 2,
		RegexExtended = 4,
		RegexAwk = 8,
		RegexGrep = 16,
		RegexEgrep = 32,
		RegexCaseInsensitive = 256,
		RegexNoSubs = 512,
		RegexOptimize = 1024,
		RegexCollate = 2048,
	};

	/*
	!CompatMeta
	for     Regex
	with    Flags
	being   enum
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static bool Compile(const std::string& Pattern, int Flags, std::regex& Out)
	{
		using namespace std::regex_constants;
		syntax_option_type Options = ECMAScript;
		if (Flags & RegexBasic) Options = basic;
		else if (Flags & RegexExtended) Options = extended;
		else if (Flags & RegexAwk) Options = awk;
		else if (Flags & RegexGrep) Options = grep;
		else if (Flags & RegexEgrep) Options = egrep;
		if (Flags & RegexCaseInsensitive) Options |= icase;
		if (Flags & RegexNoSubs) Options |= nosubs;
		if (Flags & RegexOptimize) Options |= optimize;
		if (Flags & RegexCollate) Options |= collate;

		try
		{
			Out.assign(Pattern, Options);
			return true;
		}
		catch (const std::regex_error& Error)
		{
			Throw(std::format("Invalid regex \"{}\": {}", Pattern, Error.what()));
			return false;
		}
	}

	static std::vector<std::string> Groups(const std::smatch& Match)
	{
		std::vector<std::string> Result;
		for (const auto& Group : Match) Result.push_back(Group.str());
		return Result;
	}

	static CScriptArray* ToStringArray(std::vector<std::string>&& Strings)
	{
		CScriptArray* Result = NewStringArray();
		for (std::string& Text : Strings) Result->InsertLast(&Text);
		return Result;
	}

	class SearchAllResult
	{
		mutable int RefCount = 1;

	public:
		std::vector<std::vector<std::string>> Matches;

		void AddRef() const { RefCount++; }
		void Release() const { if (--RefCount == 0) delete this; }
	};

	/*
	!CompatMeta
	for     Regex
	with    string Replace(const string&in source, const string&in pattern, const string&in replace, int flags = Regex::Flags::ECMAScript)
	with    bool IsMatch(const string&in source, const string&in pattern, int flags = Regex::Flags::ECMAScript)
	with    bool Contains(const string&in source, const string&in pattern, int flags = Regex::Flags::ECMAScript)
	with    string[]@ Match(const string&in source, const string&in pattern, int flags = Regex::Flags::ECMAScript)
	with    string[]@ Search(const string&in source, const string&in pattern, int flags = Regex::Flags::ECMAScript)
	with    SearchAllResult@ SearchAll(const string&in source, const string&in pattern, int flags = Regex::Flags::ECMAScript)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string Replace(const std::string& Source, const std::string& Pattern, const std::string& With, int Flags)
	{
		std::regex Regex;
		if (not Compile(Pattern, Flags, Regex)) return Source;
		return std::regex_replace(Source, Regex, With);
	}
	REGEX_FN("string Replace(const string&in source, const string&in pattern, const string&in replace, int flags = Regex::Flags::ECMAScript)", Replace);

	static bool IsMatch(const std::string& Source, const std::string& Pattern, int Flags)
	{
		std::regex Regex;
		return Compile(Pattern, Flags, Regex) and std::regex_match(Source, Regex);
	}
	REGEX_FN("bool IsMatch(const string&in source, const string&in pattern, int flags = Regex::Flags::ECMAScript)", IsMatch);

	static bool Contains(const std::string& Source, const std::string& Pattern, int Flags)
	{
		std::regex Regex;
		return Compile(Pattern, Flags, Regex) and std::regex_search(Source, Regex);
	}
	REGEX_FN("bool Contains(const string&in source, const string&in pattern, int flags = Regex::Flags::ECMAScript)", Contains);

	static std::vector<std::string> MatchGroups(const std::string& Source, const std::string& Pattern, int Flags)
	{
		std::regex Regex;
		std::smatch Result;
		if (Compile(Pattern, Flags, Regex) and std::regex_match(Source, Result, Regex)) return Groups(Result);
		return {};
	}

	static CScriptArray* Match(const std::string& Source, const std::string& Pattern, int Flags)
	{
		return ToStringArray(MatchGroups(Source, Pattern, Flags));
	}
	REGEX_FN("string[]@ Match(const string&in source, const string&in pattern, int flags = Regex::Flags::ECMAScript)", Match);

	static std::vector<std::string> SearchGroups(const std::string& Source, const std::string& Pattern, int Flags)
	{
		std::regex Regex;
		std::smatch Result;
		if (Compile(Pattern, Flags, Regex) and std::regex_search(Source, Result, Regex)) return Groups(Result);
		return {};
	}

	static CScriptArray* Search(const std::string& Source, const std::string& Pattern, int Flags)
	{
		return ToStringArray(SearchGroups(Source, Pattern, Flags));
	}
	REGEX_FN("string[]@ Search(const string&in source, const string&in pattern, int flags = Regex::Flags::ECMAScript)", Search);

	static std::vector<std::vector<std::string>> CollectAll(const std::string& Source, const std::string& Pattern, int Flags)
	{
		std::vector<std::vector<std::string>> Matches;
		std::regex Regex;
		if (not Compile(Pattern, Flags, Regex)) return Matches;
		for (auto It = std::sregex_iterator(Source.begin(), Source.end(), Regex); It != std::sregex_iterator(); ++It)
		{
			std::vector<std::string> Groups;
			for (const auto& Group : *It) Groups.push_back(Group.str());
			Matches.push_back(std::move(Groups));
		}
		return Matches;
	}

	static SearchAllResult* SearchAll(const std::string& Source, const std::string& Pattern, int Flags)
	{
		SearchAllResult* Result = new SearchAllResult();
		Result->Matches = CollectAll(Source, Pattern, Flags);
		return Result;
	}
	REGEX_FN("SearchAllResult@ SearchAll(const string&in source, const string&in pattern, int flags = Regex::Flags::ECMAScript)", SearchAll);

	/*
	!CompatMeta
	for     Regex
	with    void $beh5()
	with    void $beh6()
	being   behavior
	of      SearchAllResult
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Regex", "SearchAllResult", asBEHAVE_ADDREF, "void f()", asMETHOD(SearchAllResult, AddRef), asCALL_THISCALL);
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Regex", "SearchAllResult", asBEHAVE_RELEASE, "void f()", asMETHOD(SearchAllResult, Release), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Regex
	with    string[]@ opIndex(int index)
	with    uint get_Length()
	being   method
	of      SearchAllResult
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static CScriptArray* SearchAll_Index(int Index, SearchAllResult* Self)
	{
		CScriptArray* Result = NewStringArray();
		if (Index < 0 or (size_t)Index >= Self->Matches.size())
		{
			Throw(std::format("Match index {} is out of range (length {})", Index, Self->Matches.size()));
			return Result;
		}
		for (const std::string& Group : Self->Matches[(size_t)Index]) Result->InsertLast((void*)&Group);
		return Result;
	}
	SEARCHALL_METHOD("string[]@ opIndex(int index)", SearchAll_Index);

	static uint32_t SearchAll_Length(SearchAllResult* Self) { return (uint32_t)Self->Matches.size(); }
	SEARCHALL_METHOD("uint get_Length() property", SearchAll_Length);

	static std::string Hash(LPCWSTR Algorithm, const std::string& Data)
	{
		BCRYPT_ALG_HANDLE Provider = nullptr;
		if (BCryptOpenAlgorithmProvider(&Provider, Algorithm, nullptr, 0) < 0) return {};

		DWORD Length = 0, Written = 0;
		BCryptGetProperty(Provider, BCRYPT_HASH_LENGTH, (PUCHAR)&Length, sizeof(Length), &Written, 0);
		std::vector<UCHAR> Digest(Length);
		BCryptHash(Provider, nullptr, 0, (PUCHAR)Data.data(), (ULONG)Data.size(), Digest.data(), Length);
		BCryptCloseAlgorithmProvider(Provider, 0);

		std::string Hex;
		for (UCHAR Byte : Digest) Hex += std::format("{:02x}", Byte);
		return Hex;
	}

	static std::vector<uint8_t> RandomBytes(int Length)
	{
		std::vector<uint8_t> Bytes((size_t)(std::max)(Length, 0));
		if (not Bytes.empty()) BCryptGenRandom(nullptr, Bytes.data(), (ULONG)Bytes.size(), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
		return Bytes;
	}

	/*
	!CompatMeta
	for     Crypto
	with    string MD5(const string&in str)
	with    string Sha1(const string&in str)
	with    string Sha256(const string&in str)
	with    string Sha512(const string&in str)
	with    MemoryBuffer@ Random(int length)
	with    string RandomBase64(int length, bool url = false)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string MD5(const std::string& Data) { return Hash(BCRYPT_MD5_ALGORITHM, Data); }
	CRYPTO_FN("string MD5(const string&in str)", MD5);

	static std::string Sha1(const std::string& Data) { return Hash(BCRYPT_SHA1_ALGORITHM, Data); }
	CRYPTO_FN("string Sha1(const string&in str)", Sha1);

	static std::string Sha256(const std::string& Data) { return Hash(BCRYPT_SHA256_ALGORITHM, Data); }
	CRYPTO_FN("string Sha256(const string&in str)", Sha256);

	static std::string Sha512(const std::string& Data) { return Hash(BCRYPT_SHA512_ALGORITHM, Data); }
	CRYPTO_FN("string Sha512(const string&in str)", Sha512);

	static MemoryBuffer* Random(int Length)
	{
		std::vector<uint8_t> Bytes = RandomBytes(Length);
		return new MemoryBuffer(Bytes.data(), Bytes.size());
	}
	CRYPTO_FN("MemoryBuffer@+ Random(int length)", Random);

	static std::string RandomBase64(int Length, bool Url)
	{
		std::vector<uint8_t> Bytes = RandomBytes(Length);
		const char* Alphabet = Url ? "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_" : "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		std::string Out;
		for (size_t Idx = 0; Idx < Bytes.size(); Idx += 3)
		{
			uint32_t Chunk = (uint32_t)Bytes[Idx] << 16;
			if (Idx + 1 < Bytes.size()) Chunk |= (uint32_t)Bytes[Idx + 1] << 8;
			if (Idx + 2 < Bytes.size()) Chunk |= Bytes[Idx + 2];
			Out += Alphabet[(Chunk >> 18) & 63];
			Out += Alphabet[(Chunk >> 12) & 63];
			Out += Idx + 1 < Bytes.size() ? Alphabet[(Chunk >> 6) & 63] : '=';
			Out += Idx + 2 < Bytes.size() ? Alphabet[Chunk & 63] : '=';
		}
		if (Url) while (not Out.empty() and Out.back() == '=') Out.pop_back();
		return Out;
	}
	CRYPTO_FN("string RandomBase64(int length, bool url = false)", RandomBase64);

	using Randomizer = std::mt19937_64;

	/*
	!CompatMeta
	for     Math
	with    ~Randomizer()
	with    Randomizer()
	with    Randomizer(const Math::Randomizer&in)
	with    Randomizer(uint64 seed)
	being   behavior
	of      Randomizer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void Randomizer_Construct(Randomizer* Self) { new (Self) Randomizer(5489u); }
	RANDOMIZER_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f()", Randomizer_Construct);

	static void Randomizer_ConstructCopy(const Randomizer& Other, Randomizer* Self) { new (Self) Randomizer(Other); }
	RANDOMIZER_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f(const Math::Randomizer&in)", Randomizer_ConstructCopy);

	static void Randomizer_ConstructSeed(uint64_t Seed, Randomizer* Self) { new (Self) Randomizer(Seed); }
	RANDOMIZER_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f(uint64 seed)", Randomizer_ConstructSeed);

	static void Randomizer_Destruct(Randomizer* Self) { Self->~Randomizer(); }
	RANDOMIZER_BEHAVIOUR(asBEHAVE_DESTRUCT, "void f()", Randomizer_Destruct);

	static Randomizer& Randomizer_Assign(const Randomizer& Other, Randomizer* Self) { return *Self = Other; }
	RANDOMIZER_METHOD("Math::Randomizer& opAssign(const Math::Randomizer&in)", Randomizer_Assign);

	template<typename T>
	static T Uniform(Randomizer& Engine, T Min, T Max)
	{
		if (Min > Max) std::swap(Min, Max);
		if constexpr (std::is_floating_point_v<T>) return std::uniform_real_distribution<T>(Min, Max)(Engine);
		else return std::uniform_int_distribution<T>(Min, Max)(Engine);
	}

	template<typename T>
	static T Randomizer_Full(Randomizer* Self)
	{
		if constexpr (std::is_floating_point_v<T>) return Uniform<T>(*Self, (T)0, (T)1);
		else return Uniform<T>(*Self, (std::numeric_limits<T>::min)(), (std::numeric_limits<T>::max)());
	}

	template<typename T>
	static T Randomizer_Range(T Min, T Max, Randomizer* Self) { return Uniform<T>(*Self, Min, Max); }

	/*
	!CompatMeta
	for     Math
	with    int Int()
	with    int Int(int min, int max)
	with    uint Uint()
	with    uint Uint(uint min, uint max)
	with    int64 Int64()
	with    int64 Int64(int64 min, int64 max)
	with    uint64 Uint64()
	with    uint64 Uint64(uint64 min, uint64 max)
	with    float Float()
	with    float Float(float min, float max)
	with    double Double()
	with    double Double(double min, double max)
	with    void Seed()
	with    void Seed(uint64 seed)
	being   method
	of      Randomizer
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	RANDOMIZER_METHOD("int Int()", Randomizer_Full<int32_t>);
	RANDOMIZER_METHOD("int Int(int min, int max)", Randomizer_Range<int32_t>);
	RANDOMIZER_METHOD("uint Uint()", Randomizer_Full<uint32_t>);
	RANDOMIZER_METHOD("uint Uint(uint min, uint max)", Randomizer_Range<uint32_t>);
	RANDOMIZER_METHOD("int64 Int64()", Randomizer_Full<int64_t>);
	RANDOMIZER_METHOD("int64 Int64(int64 min, int64 max)", Randomizer_Range<int64_t>);
	RANDOMIZER_METHOD("uint64 Uint64()", Randomizer_Full<uint64_t>);
	RANDOMIZER_METHOD("uint64 Uint64(uint64 min, uint64 max)", Randomizer_Range<uint64_t>);
	RANDOMIZER_METHOD("float Float()", Randomizer_Full<float>);
	RANDOMIZER_METHOD("float Float(float min, float max)", Randomizer_Range<float>);
	RANDOMIZER_METHOD("double Double()", Randomizer_Full<double>);
	RANDOMIZER_METHOD("double Double(double min, double max)", Randomizer_Range<double>);

	static void Randomizer_SeedDefault(Randomizer* Self) { Self->seed(5489u); }
	RANDOMIZER_METHOD("void Seed()", Randomizer_SeedDefault);

	static void Randomizer_Seed(uint64_t Seed, Randomizer* Self) { Self->seed(Seed); }
	RANDOMIZER_METHOD("void Seed(uint64 seed)", Randomizer_Seed);

	static HWND GameWindow()
	{
		return TwinkUiState::Window;
	}

	static RECT ClientRect()
	{
		RECT Rect{};
		if (HWND Window = GameWindow()) GetClientRect(Window, &Rect);
		return Rect;
	}

	/*
	!CompatMeta
	for     Display
	with    int GetWidth()
	with    int GetHeight()
	with    vec2 GetSize()
	with    void SetSize(int width, int height)
	with    void SetSize(const vec2&in size)
	with    void Activate()
	with    void Restore()
	with    void Maximize()
	with    void Minimize()
	with    void Foreground()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static int GetWidth() { RECT Rect = ClientRect(); return Rect.right - Rect.left; }
	DISPLAY_FN("int GetWidth()", GetWidth);

	static int GetHeight() { RECT Rect = ClientRect(); return Rect.bottom - Rect.top; }
	DISPLAY_FN("int GetHeight()", GetHeight);

	static Math::vec2 GetSize() { return { (float)GetWidth(), (float)GetHeight() }; }
	DISPLAY_FN("vec2 GetSize()", GetSize);

	static void SetSize(int Width, int Height)
	{
		HWND Window = GameWindow();
		if (not Window) return;
		if (Width <= 0 or Height <= 0)
		{
			Throw("The display size has to be positive");
			return;
		}
		RECT Rect{ 0, 0, Width, Height };
		AdjustWindowRectEx(&Rect, (DWORD)GetWindowLongPtr(Window, GWL_STYLE), FALSE, (DWORD)GetWindowLongPtr(Window, GWL_EXSTYLE));
		SetWindowPos(Window, nullptr, 0, 0, Rect.right - Rect.left, Rect.bottom - Rect.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	}
	DISPLAY_FN("void SetSize(int width, int height)", SetSize);

	static void SetSizeVec(const Math::vec2& Size) { SetSize((int)Size.x, (int)Size.y); }
	DISPLAY_FN("void SetSize(const vec2&in size)", SetSizeVec);

	static void Activate() { if (HWND Window = GameWindow()) SetActiveWindow(Window); }
	DISPLAY_FN("void Activate()", Activate);

	static void Restore() { if (HWND Window = GameWindow()) ShowWindow(Window, SW_RESTORE); }
	DISPLAY_FN("void Restore()", Restore);

	static void Maximize() { if (HWND Window = GameWindow()) ShowWindow(Window, SW_MAXIMIZE); }
	DISPLAY_FN("void Maximize()", Maximize);

	static void Minimize() { if (HWND Window = GameWindow()) ShowWindow(Window, SW_MINIMIZE); }
	DISPLAY_FN("void Minimize()", Minimize);

	static void Foreground() { if (HWND Window = GameWindow()) SetForegroundWindow(Window); }
	DISPLAY_FN("void Foreground()", Foreground);

	void Registrar(asIScriptEngine* Engine)
	{
		s_Engine = Engine;

		Engine->SetDefaultNamespace("Regex");
		Engine->RegisterEnum("Flags");
		Engine->RegisterEnumValue("Flags", "None", RegexNone);
		Engine->RegisterEnumValue("Flags", "CaseInsensitive", RegexCaseInsensitive);
		Engine->RegisterEnumValue("Flags", "NoSubs", RegexNoSubs);
		Engine->RegisterEnumValue("Flags", "Optimize", RegexOptimize);
		Engine->RegisterEnumValue("Flags", "Collate", RegexCollate);
		Engine->RegisterEnumValue("Flags", "ECMAScript", RegexECMAScript);
		Engine->RegisterEnumValue("Flags", "Basic", RegexBasic);
		Engine->RegisterEnumValue("Flags", "Extended", RegexExtended);
		Engine->RegisterEnumValue("Flags", "Awk", RegexAwk);
		Engine->RegisterEnumValue("Flags", "Grep", RegexGrep);
		Engine->RegisterEnumValue("Flags", "Egrep", RegexEgrep);
		Engine->RegisterObjectType("SearchAllResult", 0, asOBJ_REF);

		Engine->SetDefaultNamespace("Math");
		Engine->RegisterObjectType("Randomizer", sizeof(Randomizer), asOBJ_VALUE | asGetTypeTraits<Randomizer>());
		Engine->SetDefaultNamespace("");

		RegisterAll(Engine, s_Exports);
	}
}

namespace TwinkieX::Crypto
{
	namespace GE = Gecko::Exports::Extras;

	std::string MD5(const std::string& Str) { return GE::MD5(Str); }
	std::string Sha1(const std::string& Str) { return GE::Sha1(Str); }
	std::string Sha256(const std::string& Str) { return GE::Sha256(Str); }
	std::string Sha512(const std::string& Str) { return GE::Sha512(Str); }
	std::vector<uint8_t> Random(int32_t Length) { return GE::RandomBytes(Length); }
	std::string RandomBase64(int32_t Length, bool Url) { return GE::RandomBase64(Length, Url); }
}

namespace TwinkieX::Display
{
	namespace GE = Gecko::Exports::Extras;

	int32_t GetWidth() { return GE::GetWidth(); }
	int32_t GetHeight() { return GE::GetHeight(); }

	vec2 GetSize()
	{
		Gecko::Exports::Math::vec2 Size = GE::GetSize();
		return { { Size.x, Size.y } };
	}

	void SetSize(int32_t Width, int32_t Height) { GE::SetSize(Width, Height); }
	void SetSize(const vec2& Size) { GE::SetSizeVec({ Size[0], Size[1] }); }
	void Activate() { GE::Activate(); }
	void Restore() { GE::Restore(); }
	void Maximize() { GE::Maximize(); }
	void Minimize() { GE::Minimize(); }
	void Foreground() { GE::Foreground(); }
}

namespace TwinkieX::Regex
{
	namespace GE = Gecko::Exports::Extras;

	static_assert((int32_t)Flags::Collate == (int32_t)GE::RegexCollate and (int32_t)Flags::Egrep == (int32_t)GE::RegexEgrep);

	std::string Replace(const std::string& Source, const std::string& Pattern, const std::string& With, int32_t Options) { return GE::Replace(Source, Pattern, With, Options); }
	bool IsMatch(const std::string& Source, const std::string& Pattern, int32_t Options) { return GE::IsMatch(Source, Pattern, Options); }
	bool Contains(const std::string& Source, const std::string& Pattern, int32_t Options) { return GE::Contains(Source, Pattern, Options); }
	std::vector<std::string> Match(const std::string& Source, const std::string& Pattern, int32_t Options) { return GE::MatchGroups(Source, Pattern, Options); }
	std::vector<std::string> Search(const std::string& Source, const std::string& Pattern, int32_t Options) { return GE::SearchGroups(Source, Pattern, Options); }
	SearchAllResult SearchAll(const std::string& Source, const std::string& Pattern, int32_t Options) { return GE::CollectAll(Source, Pattern, Options); }
}
