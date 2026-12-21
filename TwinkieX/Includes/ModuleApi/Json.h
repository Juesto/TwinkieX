#pragma once
#include <Utils/Offsets.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace TwinkieX::Json
{
	enum class Type : int32_t { Unknown = 0, String = 1, Number = 2, Object = 3, Array = 4, Boolean = 5, Null = 6 };

	struct ValueAccess;

	class Value
	{
	public:
		TWINKIEX_API Value();
		TWINKIEX_API Value(std::nullptr_t);
		TWINKIEX_API Value(bool Boolean);
		TWINKIEX_API Value(int32_t Number);
		TWINKIEX_API Value(uint32_t Number);
		TWINKIEX_API Value(int64_t Number);
		TWINKIEX_API Value(uint64_t Number);
		TWINKIEX_API Value(float Number);
		TWINKIEX_API Value(double Number);
		TWINKIEX_API Value(const char* Text);
		TWINKIEX_API Value(const std::string& Text);
		TWINKIEX_API Value(const std::vector<Value>& Items);
		TWINKIEX_API Value(const std::vector<std::pair<std::string, Value>>& Members);
		TWINKIEX_API Value(const Value& Other);
		TWINKIEX_API Value(Value&& Other) noexcept;
		TWINKIEX_API Value& operator=(const Value& Other);
		TWINKIEX_API Value& operator=(Value&& Other) noexcept;
		TWINKIEX_API ~Value();

		TWINKIEX_API bool IsValid() const;
		TWINKIEX_API Type GetType() const;
		TWINKIEX_API uint32_t Length() const;

		TWINKIEX_API Value operator[](const std::string& Key);
		TWINKIEX_API Value operator[](int32_t Index) const;
		TWINKIEX_API Value Get(const std::string& Key) const;
		TWINKIEX_API Value Get(const std::string& Key, const Value& Default) const;
		TWINKIEX_API bool HasKey(const std::string& Key) const;
		TWINKIEX_API std::vector<std::string> GetKeys() const;

		TWINKIEX_API Value& Assign(const Value& Other);
		TWINKIEX_API void Add(const Value& Item);
		TWINKIEX_API void Remove(int32_t Index);
		TWINKIEX_API void Remove(const std::string& Key);

		TWINKIEX_API std::string AsString() const;
		TWINKIEX_API int32_t AsInt() const;
		TWINKIEX_API float AsFloat() const;
		TWINKIEX_API double AsDouble() const;
		TWINKIEX_API bool AsBool() const;

	private:
		struct EmptyTag {};
		explicit Value(EmptyTag);

		friend struct ValueAccess;
		void* Impl;
	};

	TWINKIEX_API Value Object();
	TWINKIEX_API Value Array();
	TWINKIEX_API Value Parse(const std::string& Source);
	TWINKIEX_API Value Parse(const std::string& Source, std::string& Error);
	TWINKIEX_API std::string Write(const Value& Root, bool Pretty = false);
	TWINKIEX_API Value FromFile(const std::string& Filename);
	TWINKIEX_API void ToFile(const std::string& Filename, const Value& Root, bool Pretty = false);
}
