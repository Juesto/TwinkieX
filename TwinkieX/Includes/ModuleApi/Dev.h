#pragma once
#include <Utils/Offsets.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>

class IModule;
class CMwNod;
class CMwStack;
struct CFastString;
struct CFastStringInt;
template <typename T> struct CFastBuffer;

namespace TwinkieX::Dev
{
	using vec2 = std::array<float, 2>;
	using vec3 = std::array<float, 3>;
	using vec4 = std::array<float, 4>;
	using int2 = std::array<int32_t, 2>;
	using int3 = std::array<int32_t, 3>;
	using nat2 = std::array<uint32_t, 2>;
	using nat3 = std::array<uint32_t, 3>;
	using iso3 = std::array<float, 6>;
	using iso4 = std::array<float, 12>;

	using ProcIntercept = std::function<bool(CMwStack& Stack)>;
	using ProcInterceptEx = std::function<bool(CMwStack& Stack, CMwNod* Nod)>;
	using InterceptHandle = uint64_t;

	TWINKIEX_API void Sleep(uint32_t Ms);
	TWINKIEX_API uint64_t BaseAddress();
	TWINKIEX_API uint64_t BaseAddressEnd();
	TWINKIEX_API uint64_t FindPattern(const std::string& Pattern);
	TWINKIEX_API std::string Patch(uint64_t Ptr, const std::string& Pattern);
	TWINKIEX_API uint64_t Allocate(uint32_t Size, bool Executable = false);
	TWINKIEX_API void Free(uint64_t Ptr);
	TWINKIEX_API void DebugBreak();

	TWINKIEX_API std::string Read(uint64_t Ptr, uint64_t Size);
	TWINKIEX_API int8_t ReadInt8(uint64_t Ptr);
	TWINKIEX_API int16_t ReadInt16(uint64_t Ptr);
	TWINKIEX_API int32_t ReadInt32(uint64_t Ptr);
	TWINKIEX_API int64_t ReadInt64(uint64_t Ptr);
	TWINKIEX_API uint8_t ReadUint8(uint64_t Ptr);
	TWINKIEX_API uint16_t ReadUint16(uint64_t Ptr);
	TWINKIEX_API uint32_t ReadUint32(uint64_t Ptr);
	TWINKIEX_API uint64_t ReadUint64(uint64_t Ptr);
	TWINKIEX_API float ReadFloat(uint64_t Ptr);
	TWINKIEX_API double ReadDouble(uint64_t Ptr);
	TWINKIEX_API vec2 ReadVec2(uint64_t Ptr);
	TWINKIEX_API vec3 ReadVec3(uint64_t Ptr);
	TWINKIEX_API vec4 ReadVec4(uint64_t Ptr);
	TWINKIEX_API int2 ReadInt2(uint64_t Ptr);
	TWINKIEX_API int3 ReadInt3(uint64_t Ptr);
	TWINKIEX_API nat2 ReadNat2(uint64_t Ptr);
	TWINKIEX_API nat3 ReadNat3(uint64_t Ptr);
	TWINKIEX_API iso3 ReadIso3(uint64_t Ptr);
	TWINKIEX_API iso4 ReadIso4(uint64_t Ptr);
	TWINKIEX_API std::string ReadCString(uint64_t Ptr, uint32_t Length);
	TWINKIEX_API std::string ReadCString(uint64_t Ptr);

	TWINKIEX_API std::string SafeRead(uint64_t Ptr, uint64_t Size);
	TWINKIEX_API int8_t SafeReadInt8(uint64_t Ptr);
	TWINKIEX_API int16_t SafeReadInt16(uint64_t Ptr);
	TWINKIEX_API int32_t SafeReadInt32(uint64_t Ptr);
	TWINKIEX_API int64_t SafeReadInt64(uint64_t Ptr);
	TWINKIEX_API uint8_t SafeReadUint8(uint64_t Ptr);
	TWINKIEX_API uint16_t SafeReadUint16(uint64_t Ptr);
	TWINKIEX_API uint32_t SafeReadUint32(uint64_t Ptr);
	TWINKIEX_API uint64_t SafeReadUint64(uint64_t Ptr);
	TWINKIEX_API float SafeReadFloat(uint64_t Ptr);
	TWINKIEX_API double SafeReadDouble(uint64_t Ptr);
	TWINKIEX_API vec2 SafeReadVec2(uint64_t Ptr);
	TWINKIEX_API vec3 SafeReadVec3(uint64_t Ptr);
	TWINKIEX_API vec4 SafeReadVec4(uint64_t Ptr);
	TWINKIEX_API int2 SafeReadInt2(uint64_t Ptr);
	TWINKIEX_API int3 SafeReadInt3(uint64_t Ptr);
	TWINKIEX_API nat2 SafeReadNat2(uint64_t Ptr);
	TWINKIEX_API nat3 SafeReadNat3(uint64_t Ptr);
	TWINKIEX_API iso3 SafeReadIso3(uint64_t Ptr);
	TWINKIEX_API iso4 SafeReadIso4(uint64_t Ptr);
	TWINKIEX_API std::string SafeReadCString(uint64_t Ptr, uint32_t Length);

	TWINKIEX_API void Write(uint64_t Ptr, const std::string& Pattern);
	TWINKIEX_API void Write(uint64_t Ptr, int8_t Value);
	TWINKIEX_API void Write(uint64_t Ptr, int16_t Value);
	TWINKIEX_API void Write(uint64_t Ptr, int32_t Value);
	TWINKIEX_API void Write(uint64_t Ptr, int64_t Value);
	TWINKIEX_API void Write(uint64_t Ptr, uint8_t Value);
	TWINKIEX_API void Write(uint64_t Ptr, uint16_t Value);
	TWINKIEX_API void Write(uint64_t Ptr, uint32_t Value);
	TWINKIEX_API void Write(uint64_t Ptr, uint64_t Value);
	TWINKIEX_API void Write(uint64_t Ptr, float Value);
	TWINKIEX_API void Write(uint64_t Ptr, double Value);
	TWINKIEX_API void Write(uint64_t Ptr, const vec2& Value);
	TWINKIEX_API void Write(uint64_t Ptr, const vec3& Value);
	TWINKIEX_API void Write(uint64_t Ptr, const vec4& Value);
	TWINKIEX_API void Write(uint64_t Ptr, const int2& Value);
	TWINKIEX_API void Write(uint64_t Ptr, const int3& Value);
	TWINKIEX_API void Write(uint64_t Ptr, const nat2& Value);
	TWINKIEX_API void Write(uint64_t Ptr, const nat3& Value);
	TWINKIEX_API void Write(uint64_t Ptr, const iso3& Value);
	TWINKIEX_API void Write(uint64_t Ptr, const iso4& Value);
	TWINKIEX_API void WriteCString(uint64_t Ptr, const std::string& Str);

	TWINKIEX_API void SafeWrite(uint64_t Ptr, const std::string& Pattern);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, int8_t Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, int16_t Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, int32_t Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, int64_t Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, uint8_t Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, uint16_t Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, uint32_t Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, uint64_t Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, float Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, double Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, const vec2& Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, const vec3& Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, const vec4& Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, const int2& Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, const int3& Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, const nat2& Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, const nat3& Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, const iso3& Value);
	TWINKIEX_API void SafeWrite(uint64_t Ptr, const iso4& Value);
	TWINKIEX_API void SafeWriteCString(uint64_t Ptr, const std::string& Str);

	TWINKIEX_API int8_t GetOffsetInt8(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API int16_t GetOffsetInt16(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API int32_t GetOffsetInt32(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API int64_t GetOffsetInt64(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API uint8_t GetOffsetUint8(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API uint16_t GetOffsetUint16(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API uint32_t GetOffsetUint32(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API uint64_t GetOffsetUint64(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API float GetOffsetFloat(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API double GetOffsetDouble(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API vec2 GetOffsetVec2(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API vec3 GetOffsetVec3(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API vec4 GetOffsetVec4(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API int2 GetOffsetInt2(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API int3 GetOffsetInt3(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API nat2 GetOffsetNat2(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API nat3 GetOffsetNat3(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API iso3 GetOffsetIso3(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API iso4 GetOffsetIso4(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API CMwNod* GetOffsetNod(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API std::string GetOffsetString(CMwNod* Nod, uint32_t Offset);
	TWINKIEX_API void GetOffsetBytes(CMwNod* Nod, uint32_t Offset, void* Value, size_t Size);

	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, int8_t Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, int16_t Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, int32_t Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, int64_t Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, uint8_t Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, uint16_t Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, uint32_t Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, uint64_t Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, float Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, double Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, const vec2& Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, const vec3& Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, const vec4& Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, const int2& Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, const int3& Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, const nat2& Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, const nat3& Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, const iso3& Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, const iso4& Value);
	TWINKIEX_API void SetOffset(CMwNod* Nod, uint32_t Offset, CMwNod* NewNod);
	TWINKIEX_API bool SetOffset(CMwNod* Nod, uint32_t Offset, const std::string& Str);
	TWINKIEX_API void SetOffsetBytes(CMwNod* Nod, uint32_t Offset, const void* Value, size_t Size);

	template <typename T>
	T Get(CMwNod* Nod, uint32_t Offset)
	{
		if constexpr (std::is_same_v<T, std::string>)
		{
			return GetOffsetString(Nod, Offset);
		}
		else
		{
			static_assert(std::is_trivially_copyable_v<T>);
			T Value{};
			GetOffsetBytes(Nod, Offset, &Value, sizeof(T));
			return Value;
		}
	}

	template <typename T>
	void Set(CMwNod* Nod, uint32_t Offset, const T& Value)
	{
		if constexpr (std::is_same_v<T, std::string>)
		{
			SetOffset(Nod, Offset, Value);
		}
		else
		{
			static_assert(std::is_trivially_copyable_v<T>);
			SetOffsetBytes(Nod, Offset, &Value, sizeof(T));
		}
	}

	TWINKIEX_API int32_t Index(CMwStack& Stack);
	TWINKIEX_API int32_t Count(CMwStack& Stack);
	TWINKIEX_API void CopyStack(CMwStack& Target, const CMwStack& Source);
	TWINKIEX_API void* Current(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API bool* CurrentBool(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CMwNod** CurrentNod(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API int32_t* CurrentEnum(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API iso4* CurrentIso4(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API vec2* CurrentVec2(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API vec3* CurrentVec3(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API int2* CurrentInt2(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API int3* CurrentInt3(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API nat3* CurrentNat3(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API int32_t* CurrentInt(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API uint32_t* CurrentUint(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API float* CurrentFloat(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API uint32_t* CurrentId(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API std::string CurrentString(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API bool SetCurrentString(CMwStack& Stack, const std::string& Value, int32_t Offset = 0);
	TWINKIEX_API std::wstring CurrentWString(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API bool SetCurrentWString(CMwStack& Stack, const std::wstring& Value, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<uint32_t>* CurrentBufferBool(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<CMwNod*>* CurrentBufferNod(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<int32_t>* CurrentBufferEnum(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<iso4>* CurrentBufferIso4(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<vec2>* CurrentBufferVec2(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<vec3>* CurrentBufferVec3(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<int2>* CurrentBufferInt2(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<int3>* CurrentBufferInt3(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<nat3>* CurrentBufferNat3(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<int32_t>* CurrentBufferInt(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<uint32_t>* CurrentBufferUint(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<float>* CurrentBufferFloat(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<CFastString>* CurrentBufferString(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<CFastStringInt>* CurrentBufferWString(CMwStack& Stack, int32_t Offset = 0);
	TWINKIEX_API CFastBuffer<uint32_t>* CurrentBufferId(CMwStack& Stack, int32_t Offset = 0);

	TWINKIEX_API InterceptHandle InterceptProc(const std::string& ClassName, const std::string& ProcName, ProcIntercept Function);
	TWINKIEX_API InterceptHandle InterceptProc(const std::string& ClassName, const std::string& ProcName, ProcInterceptEx Function);
	TWINKIEX_API void ResetInterceptProc(const std::string& ClassName, const std::string& ProcName);
	TWINKIEX_API void ResetInterceptProc(const std::string& ClassName, const std::string& ProcName, InterceptHandle Handle);
	TWINKIEX_API void ResetInterceptProcs(IModule& Module);
}
