#pragma once
#include <Utils/Offsets.h>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace TwinkieX::Text
{
	using vec3 = std::array<float, 3>;
	using vec4 = std::array<float, 4>;

	TWINKIEX_API int32_t ParseInt(const std::string& Str, int32_t Base = 10);
	TWINKIEX_API int64_t ParseInt64(const std::string& Str, int32_t Base = 10);
	TWINKIEX_API uint32_t ParseUInt(const std::string& Str, int32_t Base = 10);
	TWINKIEX_API uint64_t ParseUInt64(const std::string& Str, int32_t Base = 10);
	TWINKIEX_API float ParseFloat(const std::string& Str);
	TWINKIEX_API double ParseDouble(const std::string& Str);

	TWINKIEX_API bool TryParseInt(const std::string& Str, int32_t& Out, int32_t Base = 10);
	TWINKIEX_API bool TryParseInt64(const std::string& Str, int64_t& Out, int32_t Base = 10);
	TWINKIEX_API bool TryParseUInt(const std::string& Str, uint32_t& Out, int32_t Base = 10);
	TWINKIEX_API bool TryParseUInt64(const std::string& Str, uint64_t& Out, int32_t Base = 10);
	TWINKIEX_API bool TryParseFloat(const std::string& Str, float& Out);
	TWINKIEX_API bool TryParseDouble(const std::string& Str, double& Out);

	TWINKIEX_API vec4 ParseHexColor(const std::string& Str);
	TWINKIEX_API bool TryParseHexColor(const std::string& Str, vec4& Out);

	TWINKIEX_API std::string Format(const std::string& Fmt, int8_t Number);
	TWINKIEX_API std::string Format(const std::string& Fmt, int16_t Number);
	TWINKIEX_API std::string Format(const std::string& Fmt, int32_t Number);
	TWINKIEX_API std::string Format(const std::string& Fmt, int64_t Number);
	TWINKIEX_API std::string Format(const std::string& Fmt, uint8_t Number);
	TWINKIEX_API std::string Format(const std::string& Fmt, uint16_t Number);
	TWINKIEX_API std::string Format(const std::string& Fmt, uint32_t Number);
	TWINKIEX_API std::string Format(const std::string& Fmt, uint64_t Number);
	TWINKIEX_API std::string Format(const std::string& Fmt, float Number);
	TWINKIEX_API std::string Format(const std::string& Fmt, double Number);
	TWINKIEX_API std::string FormatPointer(uint64_t Ptr);
	TWINKIEX_API std::string FormatGameColor(const vec3& Rgb);
	TWINKIEX_API std::string FormatOpenplanetColor(const vec3& Rgb);

	TWINKIEX_API std::string StripFormatCodes(const std::string& Str);
	TWINKIEX_API std::string StripNonColorFormatCodes(const std::string& Str);
	TWINKIEX_API std::string OpenplanetFormatCodes(const std::string& Str);
	TWINKIEX_API std::string StripOpenplanetFormatCodes(const std::string& Str);

	TWINKIEX_API std::string EncodeHex(const std::string& Str, bool Upper = false);
	TWINKIEX_API std::string DecodeHex(const std::string& Str);
	TWINKIEX_API std::string EncodeBase64(const std::string& Str, bool Url = false);
	TWINKIEX_API std::string DecodeBase64(const std::string& Str, bool Url = false);

	TWINKIEX_API std::string Join(const std::vector<std::string>& Parts, const std::string& Delimiter);
	TWINKIEX_API std::string Repeat(const std::string& Str, int32_t Count);
}
