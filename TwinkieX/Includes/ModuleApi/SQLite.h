#pragma once
#include <Utils/Offsets.h>
#include <cstdint>
#include <string>
#include <vector>

namespace TwinkieX::SQLite
{
	class Statement
	{
	public:
		Statement(Statement&& Other) noexcept : Impl(Other.Impl) { Other.Impl = nullptr; }
		Statement(const Statement&) = delete;
		Statement& operator=(const Statement&) = delete;
		Statement& operator=(Statement&&) = delete;
		TWINKIEX_API ~Statement();

		explicit operator bool() const { return Impl != nullptr; }

		TWINKIEX_API void Reset();
		TWINKIEX_API void Execute();
		TWINKIEX_API bool NextRow();
		TWINKIEX_API std::string GetQuery();
		TWINKIEX_API std::string GetQueryExpanded();
		TWINKIEX_API int32_t GetColumnCount();
		TWINKIEX_API std::string GetColumnName(int32_t Index);
		TWINKIEX_API float GetColumnFloat(const std::string& Name);
		TWINKIEX_API double GetColumnDouble(const std::string& Name);
		TWINKIEX_API int32_t GetColumnInt(const std::string& Name);
		TWINKIEX_API int64_t GetColumnInt64(const std::string& Name);
		TWINKIEX_API std::string GetColumnString(const std::string& Name);
		TWINKIEX_API std::vector<uint8_t> GetColumnBuffer(const std::string& Name);

		TWINKIEX_API void BindFloat(int32_t Index, float Value);
		TWINKIEX_API void BindDouble(int32_t Index, double Value);
		TWINKIEX_API void BindInt64(int32_t Index, int64_t Value);
		TWINKIEX_API void BindString(int32_t Index, const std::string& Value);
		TWINKIEX_API void BindBuffer(int32_t Index, const std::vector<uint8_t>& Value);
		TWINKIEX_API void BindFloat(const std::string& Name, float Value);
		TWINKIEX_API void BindDouble(const std::string& Name, double Value);
		TWINKIEX_API void BindInt64(const std::string& Name, int64_t Value);
		TWINKIEX_API void BindString(const std::string& Name, const std::string& Value);
		TWINKIEX_API void BindBuffer(const std::string& Name, const std::vector<uint8_t>& Value);

	private:
		friend class Database;
		explicit Statement(void* Handle) : Impl(Handle) {}
		void* Impl;
	};

	class Database
	{
	public:
		TWINKIEX_API Database();
		TWINKIEX_API explicit Database(const std::string& Path);
		Database(const Database&) = delete;
		Database& operator=(const Database&) = delete;
		TWINKIEX_API ~Database();

		explicit operator bool() const { return Impl != nullptr; }

		TWINKIEX_API void Execute(const std::string& Query);
		TWINKIEX_API Statement Prepare(const std::string& Query);

	private:
		void* Impl;
	};

	TWINKIEX_API std::string LastError();
}
