#pragma once
#include <Utils/Offsets.h>
#include <imgui/imgui.h>
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class CMwNod;
struct CMwMemberInfo;

namespace TwinkieX::UI
{
	struct TextureAccess;
	struct FontAccess;

	using InputTextCallback = std::function<void(ImGuiInputTextCallbackData* Data)>;
	using NodTreeMemberCallback = std::function<void(CMwNod* Nod, CMwMemberInfo* Member)>;

	class Texture
	{
	public:
		TWINKIEX_API Texture();
		TWINKIEX_API Texture(const Texture& Other);
		TWINKIEX_API Texture(Texture&& Other) noexcept;
		TWINKIEX_API Texture& operator=(const Texture& Other);
		TWINKIEX_API Texture& operator=(Texture&& Other) noexcept;
		TWINKIEX_API ~Texture();

		TWINKIEX_API bool IsValid() const;
		TWINKIEX_API explicit operator bool() const;
		TWINKIEX_API ImTextureID GetID() const;
		TWINKIEX_API ImVec2 GetSize() const;

	private:
		friend struct TextureAccess;
		void* Impl;
	};

	class Font
	{
	public:
		TWINKIEX_API Font();
		TWINKIEX_API Font(const Font& Other);
		TWINKIEX_API Font(Font&& Other) noexcept;
		TWINKIEX_API Font& operator=(const Font& Other);
		TWINKIEX_API Font& operator=(Font&& Other) noexcept;
		TWINKIEX_API ~Font();

		TWINKIEX_API bool IsValid() const;
		TWINKIEX_API explicit operator bool() const;
		TWINKIEX_API ImFont* Get() const;
		TWINKIEX_API float GetFontSize() const;

	private:
		friend struct FontAccess;
		void* Impl;
	};

	TWINKIEX_API Texture LoadTexture(const std::string& Path);
	TWINKIEX_API Texture LoadTexture(const std::vector<uint8_t>& Data);

	TWINKIEX_API Font LoadFont(const std::string& Path, float Size = 16.0f);
	TWINKIEX_API Font LoadFont(const std::string& Path, float Size, const std::vector<uint32_t>& Ranges);
	TWINKIEX_API Font LoadFont(const std::string& Path, float Size, int32_t MinChar, int32_t MaxChar);
	TWINKIEX_API Font LoadSystemFont(const std::string& Filename);
	TWINKIEX_API Font DefaultFont();
	TWINKIEX_API Font DefaultBoldFont();
	TWINKIEX_API Font DefaultMonoFont();
	TWINKIEX_API void PushFont(const Font& Using);
	TWINKIEX_API void PushFont(const Font& Using, float Size);
	TWINKIEX_API int32_t CalcWordWrapPosition(float Size, const std::string& Text, float WrapWidth, int32_t TextOffset = 0, const Font* Using = nullptr);
	TWINKIEX_API ImVec2 MeasureString(const std::string& Text, const Font* Using = nullptr, float Size = 0.0f, float WrapWidth = 0.0f);

	TWINKIEX_API void AddText(ImDrawList* DrawList, const ImVec2& Pos, ImU32 Color, const std::string& Text, const Font* Using = nullptr, float Size = 0.0f, float WrapWidth = 0.0f);
	TWINKIEX_API void AddImageRotated(ImDrawList* DrawList, const Texture& Tex, const ImVec2& Pos, const ImVec2& Size, ImU32 Color, float Rotation, const ImVec2& Origin = ImVec2(0.0f, 0.0f));
	TWINKIEX_API void Dummy(const ImVec2& Size, float TextBaselineY);

	TWINKIEX_API ImGuiWindowFlags GetDefaultWindowFlags();
	TWINKIEX_API bool IsOverlayShown();
	TWINKIEX_API void ShowOverlay();
	TWINKIEX_API void HideOverlay();
	TWINKIEX_API bool IsGameUIVisible();
	TWINKIEX_API bool IsDockingEnabled();
	TWINKIEX_API float GetScale();
	TWINKIEX_API std::string CurrentActionMap();

	TWINKIEX_API void ShowNotification(const std::string& Text, int32_t TimeMs = 5000);
	TWINKIEX_API void ShowNotification(const std::string& Header, const std::string& Text, int32_t TimeMs = 5000);
	TWINKIEX_API void ShowNotification(const std::string& Header, const std::string& Text, const ImVec4& Background, int32_t TimeMs = 5000);

	TWINKIEX_API void Markdown(const std::string& Text);
	TWINKIEX_API std::string InputText(const std::string& Label, const std::string& Text, ImGuiInputTextFlags Flags = ImGuiInputTextFlags_None, InputTextCallback Callback = nullptr);
	TWINKIEX_API std::string InputText(const std::string& Label, const std::string& Text, bool& Changed, ImGuiInputTextFlags Flags = ImGuiInputTextFlags_None, InputTextCallback Callback = nullptr);
	TWINKIEX_API std::string InputTextMultiline(const std::string& Label, const std::string& Text, const ImVec2& Size = ImVec2(0.0f, 0.0f), ImGuiInputTextFlags Flags = ImGuiInputTextFlags_None, InputTextCallback Callback = nullptr);
	TWINKIEX_API std::string InputTextMultiline(const std::string& Label, const std::string& Text, bool& Changed, const ImVec2& Size = ImVec2(0.0f, 0.0f), ImGuiInputTextFlags Flags = ImGuiInputTextFlags_None, InputTextCallback Callback = nullptr);
	TWINKIEX_API bool ButtonColored(const std::string& Label, float H, float S = 0.6f, float V = 0.6f, const ImVec2& Size = ImVec2(0.0f, 0.0f));
	TWINKIEX_API void TreeAdvanceToLabelPos();
	TWINKIEX_API void SeparatorTextOpenplanet(const std::string& Label);
	TWINKIEX_API void TextAligned(float AlignX, float SizeX, const std::string& Text);
	TWINKIEX_API void TextWrappedWindow(const std::string& Text, float NewLinePadding = 0.0f, float ExtraWrapSize = 0.0f);
	TWINKIEX_API void BeginFormattingGroup();
	TWINKIEX_API void EndFormattingGroup();
	TWINKIEX_API float GetWindowContentRegionWidth();
	TWINKIEX_API ImVec2 GetWindowContentRegionMin();
	TWINKIEX_API ImVec2 GetWindowContentRegionMax();
	TWINKIEX_API ImVec2 GetContentRegionMax();
	TWINKIEX_API ImVec4 HSV(float H, float S, float V);
	TWINKIEX_API std::array<float, 3> ToHSV(float R, float G, float B);
	TWINKIEX_API void NodTree(CMwNod* Nod, NodTreeMemberCallback MemberCallback = nullptr);
}
