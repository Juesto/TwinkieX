#pragma once
#include <Utils/Offsets.h>
#include <cstdint>
#include <string>
#include <type_traits>

namespace Gecko::Exports::Import
{
	class Library;
	class Function;
}

namespace TwinkieX::Import
{
	using Library = Gecko::Exports::Import::Library;
	using Function = Gecko::Exports::Import::Function;

	enum class CallConvention : int32_t { Cdecl, Stdcall };

	TWINKIEX_API Library* GetLibrary(const std::string& Path);
	TWINKIEX_API void AddRef(Library* Target);
	TWINKIEX_API void Release(Library* Target);
	TWINKIEX_API bool IsModuleLoaded(const std::string& Name);
	TWINKIEX_API std::string GetPath(Library* Target);
	TWINKIEX_API Function* GetFunction(Library* Target, const std::string& Symbol);

	TWINKIEX_API Library* GetLibrary(Function* Target);
	TWINKIEX_API void SetConvention(Function* Target, CallConvention Convention);
	TWINKIEX_API CallConvention GetConvention(Function* Target);
	TWINKIEX_API uintptr_t GetAddress(Function* Target);

	template<typename ReturnT = void, typename... ArgsT>
	ReturnT Call(Function* Target, ArgsT... Args)
	{
		uintptr_t Address = GetAddress(Target);
		if (not Address)
		{
			if constexpr (std::is_void_v<ReturnT>) return;
			else return ReturnT{};
		}
#ifdef X86
		if (GetConvention(Target) == CallConvention::Stdcall) return reinterpret_cast<ReturnT(__stdcall*)(ArgsT...)>(Address)(Args...);
#endif
		return reinterpret_cast<ReturnT(__cdecl*)(ArgsT...)>(Address)(Args...);
	}
}
