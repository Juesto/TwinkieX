#pragma once
#include <Utils/Offsets.h>
#include <cstdint>
#include <string>

namespace TwinkieX::Time
{
	struct Info
	{
		int32_t Year = 0;
		int32_t Month = 0;
		int32_t Day = 0;
		int32_t Hour = 0;
		int32_t Minute = 0;
		int32_t Second = 0;
	};

	TWINKIEX_API uint64_t Now();
	TWINKIEX_API int64_t Stamp();
	TWINKIEX_API int64_t MilliStamp();
	TWINKIEX_API int64_t MicroStamp();
	TWINKIEX_API uint64_t FrameCount();

	TWINKIEX_API std::string FormatString(const std::string& Format, int64_t Timestamp = -1);
	TWINKIEX_API std::string FormatStringUTC(const std::string& Format, int64_t Timestamp = -1);
	TWINKIEX_API int64_t ParseFormatString(const std::string& Format, const std::string& Timestamp);
	TWINKIEX_API uint64_t ParseRelativeTime(const std::string& Str);
	TWINKIEX_API Info Parse(int64_t Timestamp = -1);
	TWINKIEX_API Info ParseUTC(int64_t Timestamp = -1);

	TWINKIEX_API std::string Format(uint64_t Duration, bool Fractions = true, bool ForceMinutes = true, bool ForceHours = false, bool Short = false, bool ForceZeroPadding = false);
	TWINKIEX_API std::string Format(int64_t Duration, bool Fractions = true, bool ForceMinutes = true, bool ForceHours = false, bool Short = false, bool ForceZeroPadding = false);
	TWINKIEX_API std::string Format(uint32_t Duration, bool Fractions = true, bool ForceMinutes = true, bool ForceHours = false, bool Short = false, bool ForceZeroPadding = false);
	TWINKIEX_API std::string Format(int32_t Duration, bool Fractions = true, bool ForceMinutes = true, bool ForceHours = false, bool Short = false, bool ForceZeroPadding = false);
}
