#pragma once
#include <Utils/Offsets.h>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace TwinkieX::Crypto
{
	TWINKIEX_API std::string MD5(const std::string& Str);
	TWINKIEX_API std::string Sha1(const std::string& Str);
	TWINKIEX_API std::string Sha256(const std::string& Str);
	TWINKIEX_API std::string Sha512(const std::string& Str);
	TWINKIEX_API std::vector<uint8_t> Random(int32_t Length);
	TWINKIEX_API std::string RandomBase64(int32_t Length, bool Url = false);
}

namespace TwinkieX::Display
{
	using vec2 = std::array<float, 2>;

	TWINKIEX_API int32_t GetWidth();
	TWINKIEX_API int32_t GetHeight();
	TWINKIEX_API vec2 GetSize();
	TWINKIEX_API void SetSize(int32_t Width, int32_t Height);
	TWINKIEX_API void SetSize(const vec2& Size);
	TWINKIEX_API void Activate();
	TWINKIEX_API void Restore();
	TWINKIEX_API void Maximize();
	TWINKIEX_API void Minimize();
	TWINKIEX_API void Foreground();
}

namespace TwinkieX::Regex
{
	enum Flags : int32_t
	{
		None = 0,
		ECMAScript = 1,
		Basic = 2,
		Extended = 4,
		Awk = 8,
		Grep = 16,
		Egrep = 32,
		CaseInsensitive = 256,
		NoSubs = 512,
		Optimize = 1024,
		Collate = 2048
	};

	using SearchAllResult = std::vector<std::vector<std::string>>;

	TWINKIEX_API std::string Replace(const std::string& Source, const std::string& Pattern, const std::string& With, int32_t Options = ECMAScript);
	TWINKIEX_API bool IsMatch(const std::string& Source, const std::string& Pattern, int32_t Options = ECMAScript);
	TWINKIEX_API bool Contains(const std::string& Source, const std::string& Pattern, int32_t Options = ECMAScript);
	TWINKIEX_API std::vector<std::string> Match(const std::string& Source, const std::string& Pattern, int32_t Options = ECMAScript);
	TWINKIEX_API std::vector<std::string> Search(const std::string& Source, const std::string& Pattern, int32_t Options = ECMAScript);
	TWINKIEX_API SearchAllResult SearchAll(const std::string& Source, const std::string& Pattern, int32_t Options = ECMAScript);
}
