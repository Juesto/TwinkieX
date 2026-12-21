#pragma once
#include <Utils/Offsets.h>
#include <string>
#include <vector>

namespace Gecko
{
	struct SettingsSection
	{
		std::string Name;

		TWINKIEX_API bool Get(const std::string& Key, std::string& Out) const;
		TWINKIEX_API void Set(const std::string& Key, const std::string& Value) const;
		TWINKIEX_API void Remove(const std::string& Key) const;
		TWINKIEX_API void Clear() const;
		TWINKIEX_API std::vector<std::string> Keys() const;
	};
}
