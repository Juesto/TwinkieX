#pragma once
#include <Utils/Offsets.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

class CMwNod;
struct CMwMemberInfo;
struct CMwClassInfo;
struct CFastString;
struct CFastStringInt;
struct CFastBufferGen;

namespace TwinkieX
{
	TWINKIEX_API CMwNod* GetApp();
	TWINKIEX_API CMwNod* GetCmdBufferCore();
	TWINKIEX_API CMwNod* GetSystemConfig();
	TWINKIEX_API CMwNod* GetFidFromNod(CMwNod* Nod);
}

namespace TwinkieX::Trackmania
{
	using vec3 = std::array<float, 3>;
	using vec4 = std::array<float, 4>;

	struct MwId
	{
		uint32_t Value = 0xFFFFFFFFU;

		MwId() = default;
		explicit MwId(uint32_t Id) : Value(Id) {}
		bool operator==(const MwId& Other) const { return Value == Other.Value; }

		TWINKIEX_API std::string GetName() const;
		TWINKIEX_API void SetName(const std::string& Name);
		TWINKIEX_API bool IsValid() const;
	};

	struct RGBAColor
	{
		uint8_t r = 0;
		uint8_t g = 0;
		uint8_t b = 0;
		uint8_t a = 0;

		RGBAColor() = default;
		TWINKIEX_API explicit RGBAColor(const vec3& Color);
		TWINKIEX_API explicit RGBAColor(const vec4& Color);

		TWINKIEX_API uint32_t GetRgba() const;
		TWINKIEX_API void SetRgba(uint32_t Rgba);
		TWINKIEX_API vec3 ToVec3() const;
		TWINKIEX_API vec4 ToVec4() const;
	};

	TWINKIEX_API std::wstring GetDataRefFilename(void* DataRef);
	TWINKIEX_API void SetDataRefFilename(void* DataRef, const std::wstring& Filename);

	TWINKIEX_API CMwClassInfo* GetClassInfo(const std::string& ClassName);
	TWINKIEX_API CMwClassInfo* GetClassInfo(uint32_t ClassId);
	TWINKIEX_API CMwMemberInfo* FindMember(CMwNod* Nod, const std::string& MemberName);
	TWINKIEX_API bool IsKindOf(CMwNod* Nod, const std::string& ClassName);
	TWINKIEX_API CMwNod* Cast(CMwNod* Nod, const std::string& ClassName);

	TWINKIEX_API CMwNod* GetNod(CMwNod* Nod, const std::string& MemberName);
	TWINKIEX_API bool SetNod(CMwNod* Nod, const std::string& MemberName, CMwNod* Value);
	TWINKIEX_API bool GetValue(CMwNod* Nod, const std::string& MemberName, void* Out, size_t Size);
	TWINKIEX_API bool SetValue(CMwNod* Nod, const std::string& MemberName, const void* Value, size_t Size);
	TWINKIEX_API bool GetBool(CMwNod* Nod, const std::string& MemberName);
	TWINKIEX_API bool SetBool(CMwNod* Nod, const std::string& MemberName, bool Value);
	TWINKIEX_API std::string GetString(CMwNod* Nod, const std::string& MemberName);
	TWINKIEX_API bool SetString(CMwNod* Nod, const std::string& MemberName, const std::string& Value);
	TWINKIEX_API std::wstring GetWString(CMwNod* Nod, const std::string& MemberName);
	TWINKIEX_API bool SetWString(CMwNod* Nod, const std::string& MemberName, const std::wstring& Value);
	TWINKIEX_API bool CallAction(CMwNod* Nod, const std::string& ActionName);

	template<typename T>
	T Get(CMwNod* Nod, const std::string& MemberName)
	{
		T Value{};
		GetValue(Nod, MemberName, &Value, sizeof(T));
		return Value;
	}

	template<typename T>
	bool Set(CMwNod* Nod, const std::string& MemberName, const T& Value)
	{
		return SetValue(Nod, MemberName, &Value, sizeof(T));
	}

	struct ListView
	{
		void* Ptr = nullptr;
		uint32_t Count = 0;
		uint32_t Stride = 0;

		template<typename T>
		T& At(uint32_t Index) const { return *(T*)((uint8_t*)Ptr + (size_t)Index * Stride); }
	};

	TWINKIEX_API bool GetList(CMwNod* Nod, const std::string& MemberName, ListView& List);

	enum class EBufferElement
	{
		Unknown,
		Plain,
		Destructible
	};

	TWINKIEX_API bool BufferAdd(CFastBufferGen* Buffer, const void* Value, uint32_t ElemSize, EBufferElement Element = EBufferElement::Unknown);
	TWINKIEX_API bool BufferRemove(CFastBufferGen* Buffer, uint32_t Index, uint32_t ElemSize);
	TWINKIEX_API bool BufferRemoveRange(CFastBufferGen* Buffer, uint32_t Index, uint32_t Count, uint32_t ElemSize);

	TWINKIEX_API std::string ReadString(const CFastString& Str);
	TWINKIEX_API std::wstring ReadString(const CFastStringInt& Str);
	TWINKIEX_API bool AssignString(CFastString* Str, const std::string& Value);
	TWINKIEX_API bool AssignString(CFastStringInt* Str, const std::wstring& Value);
	TWINKIEX_API std::string ToUtf8(const std::wstring& Str);
	TWINKIEX_API std::wstring FromUtf8(const std::string& Str);
}
