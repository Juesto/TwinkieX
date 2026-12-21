
#include "pch.h"
#include <unordered_map>
#include <unordered_set>
#include <Gecko/Exports/GeckoAutoExport.h>
#include "ExportImgui.h"
#include "Texture/Texture.h"
#include "Font/Font.h"
#include <Gecko/Exports/Global/MemoryBuffer/MemoryBuffer.h>
#include <Gecko/Exports/Math/Math.h>
#include <Twinkie/TwinkUi/TwinkUi.h>
#include <Twinkie/Twinkie.h>
#include <ModuleApi/UI.h>
#include <memory>

#define Gecko_Exports_ImGui_GuardNonRender(...) if (!Gecko::TheScriptManager->IsExecutingRenderCallback()) { ::Gecko::Exports::ImGui::UiError("UI functions can only be called from render callbacks"); return __VA_ARGS__; } (void)0

namespace Gecko::Exports::ImGui
{
	using namespace ::ImGui;

	static std::vector<GeckoExport> s_Exports;

	static ImGuiErrorRecoveryState s_StackBase;
	static ImGuiWindow* s_StackBaseWindow = nullptr;
	static ImGuiTable* s_StackBaseTable = nullptr;
	static ImGuiTabBar* s_StackBaseTabBar = nullptr;
	static ImGuiMultiSelectTempData* s_StackBaseMultiSelect = nullptr;
	static bool s_StackBaseMenuBarAppending = false;

	struct HostErrorConfig
	{
		ImGuiErrorCallback Callback = nullptr;
		void* CallbackUserData = nullptr;
		bool Assert = true;
		bool DebugLog = true;
		bool Tooltip = true;
		bool Active = false;
	};
	static HostErrorConfig s_HostErrorConfig;
	static std::unordered_set<std::string> s_ReportedUiErrors;

	struct UiStackItem
	{
		UiItem Type = UiItem::None;
		UiEnd End = nullptr;
		std::string Section;
		int Line = 0;
	};
	static std::vector<UiStackItem> s_Items;
	static size_t s_ItemsBase = 0;
	static bool s_StackBroken = false;

	static std::string ActiveOwner()
	{
		Script* Active = TheScriptManager ? TheScriptManager->GetActiveScript() : nullptr;
		return Active ? std::string((const char*)Active->Id.c_str()) : std::string("Twinkie");
	}

	static const char* UiItemName(UiItem Type)
	{
		static constexpr const char* Names[] = { "??", "Window", "Group", "FormattingGroup", "StyleColor", "StyleVar", "ID", "Font", "FontNull", "MenuBar", "Menu", "Tree", "Tooltip", "Popup", "Combo", "Child", "TabBar", "TabItem", "Table", "ListBox", "TextWrap", "ItemWidth", "Disabled", "Plot", "Plot::Colormap" };
		size_t Idx = (size_t)Type;
		return Idx < std::size(Names) ? Names[Idx] : "??";
	}

	void PushItem(UiItem Type, UiEnd End)
	{
		UiStackItem Item{ Type, End, {}, 0 };
		if (asIScriptContext* Ctx = asGetActiveContext())
		{
			const char* Section = nullptr;
			Item.Line = Ctx->GetLineNumber(0, nullptr, &Section);
			if (Section) Item.Section = Section;
		}
		s_Items.push_back(std::move(Item));
	}

	bool PopItem(UiItem Type, UiItem Alternative)
	{
		if (s_Items.size() <= s_ItemsBase)
		{
			s_StackBroken = true;
			UiError("UI stack was empty, but script tried to pop!");
			return false;
		}
		UiItem Top = s_Items.back().Type;
		if (Top != Type and Top != Alternative)
		{
			s_StackBroken = true;
			UiError(std::format("Tried popping from UI stack with type {} ({}), but the top item was {} ({})!", UiItemName(Type), (int)Type, UiItemName(Top), (int)Top).c_str());
			return false;
		}
		UiEnd End = s_Items.back().End;
		s_Items.pop_back();
		if (End) End();
		return true;
	}

	bool PopItems(UiItem Type, int Count, const char* What)
	{
		if (Count < 0)
		{
			UiError(std::format("{} can't pop a negative amount", What).c_str());
			return false;
		}
		for (int i = 0; i < Count; i++)
		{
			if (not PopItem(Type)) return false;
		}
		return true;
	}

	static void ReportUiError(const char* Message)
	{
		std::string Owner = ActiveOwner();
		if (not s_ReportedUiErrors.insert(Owner + "\n" + Message).second) return;
		LoggertAngelscript.warn(LogFormat("[{}] UI error: {} (the UI stack was unwound)", Owner, Message));
	}

	static void OnImGuiError(ImGuiContext*, void*, const char* Message)
	{
		ReportUiError(Message);
	}

	void CaptureStackBase()
	{
		s_ItemsBase = s_Items.size();
		s_StackBroken = false;
		if (not ::ImGui::GetCurrentContext()) return;
		ImGuiContext& g = *GImGui;
		::ImGui::ErrorRecoveryStoreState(&s_StackBase);
		s_StackBaseWindow = g.CurrentWindow;
		s_StackBaseTable = g.CurrentTable;
		s_StackBaseTabBar = g.CurrentTabBar;
		s_StackBaseMultiSelect = g.CurrentMultiSelect;
		s_StackBaseMenuBarAppending = g.CurrentWindow and g.CurrentWindow->DC.MenuBarAppending;

		if (s_HostErrorConfig.Active) return;
		s_HostErrorConfig = { g.ErrorCallback, g.ErrorCallbackUserData, g.IO.ConfigErrorRecoveryEnableAssert, g.IO.ConfigErrorRecoveryEnableDebugLog, g.IO.ConfigErrorRecoveryEnableTooltip, true };
		g.ErrorCallback = OnImGuiError;
		g.ErrorCallbackUserData = nullptr;
		g.IO.ConfigErrorRecoveryEnableAssert = false;
		g.IO.ConfigErrorRecoveryEnableDebugLog = false;
		g.IO.ConfigErrorRecoveryEnableTooltip = false;
	}

	static void RecoverWindowStack()
	{
		ImGuiContext& g = *GImGui;
		while (g.CurrentWindowStack.Size > s_StackBase.SizeOfWindowStack)
		{
			ImGuiWindow* Window = g.CurrentWindow;
			if ((Window->Flags & ImGuiWindowFlags_ChildWindow) and g.CurrentTable and g.CurrentTable->InnerWindow == Window)
			{
				ReportUiError("Missing EndTable()");
				EndTable();
			}
			else if (Window->Flags & ImGuiWindowFlags_ChildWindow)
			{
				ReportUiError("Missing EndChild()");
				EndChild();
			}
			else
			{
				if (Window->Flags & ImGuiWindowFlags_Tooltip) ReportUiError("Missing EndTooltip()");
				else if (Window->Flags & ImGuiWindowFlags_ChildMenu) ReportUiError("Missing EndMenu()");
				else if (Window->Flags & ImGuiWindowFlags_Popup) ReportUiError("Missing EndPopup() or EndCombo()");
				else ReportUiError("Missing End()");
				End();
			}
		}
	}

	static void RecoverBaseWindowState()
	{
		ImGuiContext& g = *GImGui;
		ImGuiWindow* Window = g.CurrentWindow;
		while (g.CurrentTable and g.CurrentTable != s_StackBaseTable and g.CurrentTable->InnerWindow == Window)
		{
			ReportUiError("Missing EndTable()");
			EndTable();
		}
		while (g.CurrentTabBar and g.CurrentTabBar != s_StackBaseTabBar and g.CurrentTabBar->Window == Window)
		{
			ReportUiError("Missing EndTabBar()");
			EndTabBar();
		}
		while (g.CurrentMultiSelect and g.CurrentMultiSelect != s_StackBaseMultiSelect and g.CurrentMultiSelect->Storage->Window == Window)
		{
			ReportUiError("Missing EndMultiSelect()");
			EndMultiSelect();
		}
		if (Window->DC.MenuBarAppending and not s_StackBaseMenuBarAppending)
		{
			ReportUiError("Missing EndMenuBar()");
			EndMenuBar();
		}
		while (Window->DC.TreeDepth > s_StackBase.SizeOfTreeStack)
		{
			ReportUiError("Missing TreePop()");
			TreePop();
		}
		while (g.GroupStack.Size > s_StackBase.SizeOfGroupStack)
		{
			ReportUiError("Missing EndGroup()");
			EndGroup();
		}
		while (Window->IDStack.Size > s_StackBase.SizeOfIDStack)
		{
			ReportUiError("Missing PopID()");
			PopID();
		}
		while (g.DisabledStackSize > s_StackBase.SizeOfDisabledStack)
		{
			ReportUiError("Missing EndDisabled()");
			if (g.CurrentItemFlags & ImGuiItemFlags_Disabled)
			{
				EndDisabled();
			}
			else
			{
				EndDisabledOverrideReenable();
				g.CurrentWindowStack.back().DisabledOverrideReenable = false;
			}
		}
		while (g.ColorStack.Size > s_StackBase.SizeOfColorStack)
		{
			ReportUiError("Missing PopStyleColor()");
			PopStyleColor();
		}
		while (g.ItemFlagsStack.Size > s_StackBase.SizeOfItemFlagsStack)
		{
			ReportUiError("Missing PopItemFlag()");
			PopItemFlag();
		}
		while (g.StyleVarStack.Size > s_StackBase.SizeOfStyleVarStack)
		{
			ReportUiError("Missing PopStyleVar()");
			PopStyleVar();
		}
		while (g.FontStack.Size > s_StackBase.SizeOfFontStack)
		{
			ReportUiError("Missing PopFont()");
			PopFont();
		}
		while (g.FocusScopeStack.Size > s_StackBase.SizeOfFocusScopeStack)
		{
			ReportUiError("Missing PopFocusScope()");
			PopFocusScope();
		}
	}

	bool RecoverStack()
	{
		bool Broken = s_StackBroken;
		s_StackBroken = false;
		bool HasContext = ::ImGui::GetCurrentContext() != nullptr;
		while (s_Items.size() > s_ItemsBase)
		{
			UiStackItem Item = std::move(s_Items.back());
			s_Items.pop_back();
			Broken = true;
			LoggertAngelscript.warn(LogFormat("[{}] Unrolling dangling script UI stack: {} line {}", ActiveOwner(), Item.Section, Item.Line));
			if (Item.End and HasContext) Item.End();
		}
		if (not HasContext) return Broken;
		ImGuiContext& g = *GImGui;

		RecoverWindowStack();
		if (g.CurrentWindowStack.Size == s_StackBase.SizeOfWindowStack and g.CurrentWindow == s_StackBaseWindow) RecoverBaseWindowState();

		if (not s_HostErrorConfig.Active) return Broken;
		g.ErrorCallback = s_HostErrorConfig.Callback;
		g.ErrorCallbackUserData = s_HostErrorConfig.CallbackUserData;
		g.IO.ConfigErrorRecoveryEnableAssert = s_HostErrorConfig.Assert;
		g.IO.ConfigErrorRecoveryEnableDebugLog = s_HostErrorConfig.DebugLog;
		g.IO.ConfigErrorRecoveryEnableTooltip = s_HostErrorConfig.Tooltip;
		s_HostErrorConfig.Active = false;
		return Broken;
	}

	void UiError(const char* Message)
	{
		if (auto Ctx = asGetActiveContext()) Ctx->SetException(Message);
	}

#define UI_EXPORT(Decl, Fn) GECKO_EXPORT_FN(s_Exports, "UI", Decl, Fn)
#define Gecko_Exports_ImGui_MakeEndFn(Fn) void End##Fn##As() { \
			Gecko_Exports_ImGui_GuardNonRender(); \
			PopItem(UiItem::Fn); \
		} UI_EXPORT("void End" #Fn "()", End##Fn##As)
#define Gecko_Exports_ImGui_MakeTrivialFn(Fn) void Fn##As() { \
			Gecko_Exports_ImGui_GuardNonRender(); \
			Fn(); \
		} UI_EXPORT("void " #Fn "()", Fn##As)
#define Gecko_Exports_ImGui_MakeTrivialReturnFn(Fn, ReturnType) decltype(Fn()) Fn##As() { \
			Gecko_Exports_ImGui_GuardNonRender(decltype(Fn()){}); \
			return Fn(); \
		} UI_EXPORT(#ReturnType " " #Fn "()", Fn##As)

	// UI::Texture
	namespace
	{
		/*
		!CompatMeta
		for     UI
		with    Texture@ LoadTexture(const string&in filename)
		as      Texture@ LoadTexture(const string&in filename)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Texture* LoadTextureAs_File(std::u8string& FileName)
		{
			Texture* Tex = new Texture();
			if (!Tex->From(std::filesystem::path(FileName)))
			{
				delete Tex;
				return nullptr;
			}
			return Tex;
		}
		UI_EXPORT("Texture@+ LoadTexture(const string&in filename)", LoadTextureAs_File);

		Texture* TextureFromMemory(void* Memory, size_t Size)
		{
			Texture* Tex = new Texture();
			if (!Tex->From(Memory, Size))
			{
				delete Tex;
				return nullptr;
			}
			return Tex;
		}

		/*
		!CompatMeta
		for     UI
		with    Texture@ LoadTexture(MemoryBuffer&in buffer)
		as      Texture@ LoadTexture(MemoryBuffer&in buffer)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Texture* LoadTextureAs_Buffer(MemoryBuffer& Buffer)
		{
			if (!Buffer.GetSize()) return nullptr;

			uint64_t Position = Buffer.GetPosition();
			Buffer.Seek(0);
			std::u8string Bytes = Buffer.ReadString(Buffer.GetSize());
			Buffer.Seek(Position);

			return TextureFromMemory(Bytes.data(), Bytes.size());
		}
		UI_EXPORT("Texture@+ LoadTexture(MemoryBuffer&in buffer)", LoadTextureAs_Buffer);
	}

	// UI::Font
	namespace
	{
		std::vector<ImWchar> RangesFrom(const std::vector<uint32_t>& Ranges)
		{
			std::vector<ImWchar> Out;
			for (uint32_t Char : Ranges)
			{
				if (Char == 0) break;
				Out.push_back((ImWchar)(std::min)(Char, (uint32_t)IM_UNICODE_CODEPOINT_MAX));
			}
			if (Out.size() % 2) Out.pop_back();
			return Out;
		}

		// Glyph ranges from a script: pairs of first and last characters, optionally ending with 0
		std::vector<ImWchar> RangesFrom(const CScriptArray* Ranges)
		{
			if (!Ranges) return {};

			std::vector<uint32_t> Chars;
			for (asUINT i = 0; i < Ranges->GetSize(); i++)
			{
				Chars.push_back(*(const uint32_t*)Ranges->At(i));
			}
			return RangesFrom(Chars);
		}

		ImWchar ClampGlyph(int Char)
		{
			return (ImWchar)(std::max)(1, (std::min)(Char, (int)IM_UNICODE_CODEPOINT_MAX));
		}

		std::string ToStr(const std::u8string& Str)
		{
			return std::string(Str.begin(), Str.end());
		}

		/*
		!CompatMeta
		for     UI
		with    float get_FontSize()
		as      float get_FontSize() const property
		being   method
		of      Font
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		float FontGetFontSize(const ScriptFont* Font)
		{
			return Font->Size;
		}
		GECKO_EXPORT_METHOD(s_Exports, "UI", "Font", "float get_FontSize() const property", asFUNCTION(FontGetFontSize), asCALL_CDECL_OBJLAST);

		/*
		!CompatMeta
		for     UI::Font
		with    UI::Font@ get_Default()
		with    UI::Font@ get_DefaultBold()
		with    UI::Font@ get_DefaultMono()
		as      UI::Font@ get_Default() property
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		GECKO_EXPORT_FN(s_Exports, "UI::Font", "UI::Font@+ get_Default() property", ScriptFont::GetDefault);
		GECKO_EXPORT_FN(s_Exports, "UI::Font", "UI::Font@+ get_DefaultBold() property", ScriptFont::GetDefaultBold);
		GECKO_EXPORT_FN(s_Exports, "UI::Font", "UI::Font@+ get_DefaultMono() property", ScriptFont::GetDefaultMono);

		/*
		!CompatMeta
		for     UI
		with    Font@ LoadFont(const string&in filename, float size = 16.0f)
		as      Font@ LoadFont(const string&in filename, float size = 16.0f)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		ScriptFont* LoadFontAs(std::u8string& Filename, float Size)
		{
			return ScriptFont::Load(ToStr(Filename), Size);
		}
		UI_EXPORT("Font@+ LoadFont(const string&in filename, float size = 16.0f)", LoadFontAs);

		/*
		!CompatMeta
		for     UI
		with    Font@ LoadFont(const string&in filename, float size, const uint[]@, bool ba = false, bool bb = false, bool bc = false)
		as      Font@ LoadFont(const string&in filename, float size, const uint[]@ ranges, bool ba = false, bool bb = false, bool bc = false)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		ScriptFont* LoadFontAs_Ranges(std::u8string& Filename, float Size, CScriptArray* Ranges, bool, bool, bool)
		{
			return ScriptFont::Load(ToStr(Filename), Size, RangesFrom(Ranges));
		}
		UI_EXPORT("Font@+ LoadFont(const string&in filename, float size, const uint[]@+ ranges, bool ba = false, bool bb = false, bool bc = false)", LoadFontAs_Ranges);

		/*
		!CompatMeta
		for     UI
		with    Font@ LoadFont(const string&in filename, float size, int minChars, int maxChars, bool = false, bool = false, bool = false)
		as      Font@ LoadFont(const string&in filename, float size, int minChars, int maxChars, bool = false, bool = false, bool = false)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		ScriptFont* LoadFontAs_MinMax(std::u8string& Filename, float Size, int MinChars, int MaxChars, bool, bool, bool)
		{
			return ScriptFont::Load(ToStr(Filename), Size, { ClampGlyph(MinChars), ClampGlyph(MaxChars) });
		}
		UI_EXPORT("Font@+ LoadFont(const string&in filename, float size, int minChars, int maxChars, bool = false, bool = false, bool = false)", LoadFontAs_MinMax);

		/*
		!CompatMeta
		for     UI
		with    Font@ LoadSystemFont(const string&in filename)
		as      Font@ LoadSystemFont(const string&in filename)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		ScriptFont* LoadSystemFontAs(std::u8string& Filename)
		{
			return ScriptFont::LoadSystem(ToStr(Filename));
		}
		UI_EXPORT("Font@+ LoadSystemFont(const string&in filename)", LoadSystemFontAs);

		/*
		!CompatMeta
		for     UI
		with    void PushFont(Font@ font)
		as      void PushFont(Font@ font)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void PushFontAs(ScriptFont* Font)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PushFont(Font ? Font->Get() : nullptr, Font ? Font->Size : 0.0f);
			PushItem(Font ? UiItem::Font : UiItem::FontNull, [] { ::ImGui::PopFont(); });
		}
		UI_EXPORT("void PushFont(Font@+ font)", PushFontAs);

		/*
		!CompatMeta
		for     UI
		with    void PushFont(Font@ font, float size)
		as      void PushFont(Font@ font, float size)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void PushFontAs_Size(ScriptFont* Font, float Size)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PushFont(Font ? Font->Get() : nullptr, Size);
			PushItem(Font ? UiItem::Font : UiItem::FontNull, [] { ::ImGui::PopFont(); });
		}
		UI_EXPORT("void PushFont(Font@+ font, float size)", PushFontAs_Size);

		/*
		!CompatMeta
		for     UI
		with    void PopFont()
		as      void PopFont()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void PopFontAs()
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PopItem(UiItem::Font, UiItem::FontNull);
		}
		UI_EXPORT("void PopFont()", PopFontAs);

		/*
		!CompatMeta
		for     UI
		with    void PushFontSize(float size)
		as      void PushFontSize(float size)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void PushFontSizeAs(float Size)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PushFont(nullptr, Size);
			PushItem(UiItem::Font, [] { ::ImGui::PopFont(); });
		}
		UI_EXPORT("void PushFontSize(float size)", PushFontSizeAs);

		/*
		!CompatMeta
		for     UI
		with    void PopFontSize()
		as      void PopFontSize()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void PopFontSizeAs()
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PopItem(UiItem::Font, UiItem::FontNull);
		}
		UI_EXPORT("void PopFontSize()", PopFontSizeAs);

		/*
		!CompatMeta
		for     UI
		with    float GetFontSize()
		as      float GetFontSize()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Gecko_Exports_ImGui_MakeTrivialReturnFn(GetFontSize, float);

		/*
		!CompatMeta
		for     UI
		with    int CalcWordWrapPosition(float size, const string&in text, float wrap_width, int text_offset = 0, Font@ font = null)
		as      int CalcWordWrapPosition(float size, const string&in text, float wrap_width, int text_offset = 0, Font@ font = null)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		int CalcWordWrapPositionAs(float Size, std::u8string& Text, float WrapWidth, int TextOffset, ScriptFont* Font)
		{
			if (not ::ImGui::GetCurrentContext()) return 0;

			ImFont* Using = Font ? Font->Get() : nullptr;
			if (!Using) Using = GetFont();

			const char* Begin = (const char*)Text.c_str();
			const char* End = Begin + Text.size();
			const char* From = Begin + std::clamp(TextOffset, 0, (int)Text.size());
			return (int)(Using->CalcWordWrapPosition(Size, From, End, WrapWidth) - Begin);
		}
		UI_EXPORT("int CalcWordWrapPosition(float size, const string&in text, float wrap_width, int text_offset = 0, Font@+ font = null)", CalcWordWrapPositionAs);

		/*
		!CompatMeta
		for     UI
		with    vec2 MeasureString(const string&in str, Font@ font = null, float size = 0.0f, float wrapWidth = 0.0f)
		as      vec2 MeasureString(const string&in str, Font@ font = null, float size = 0.0f, float wrapWidth = 0.0f)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Math::vec2 MeasureStringAs(std::u8string& Str, ScriptFont* Font, float Size, float WrapWidth)
		{
			if (not ::ImGui::GetCurrentContext()) return {};

			ImFont* Using = Font ? Font->Get() : nullptr;
			if (!Using) Using = GetFont();
			if (Size <= 0.0f) Size = Font ? Font->Size : GetFontSize();

			const char* Begin = (const char*)Str.c_str();
			ImVec2 Measured = Using->CalcTextSizeA(Size, FLT_MAX, WrapWidth, Begin, Begin + Str.size());

			return { ceilf(Measured.x), Measured.y};
		}
		UI_EXPORT("vec2 MeasureString(const string&in str, Font@+ font = null, float size = 0.0f, float wrapWidth = 0.0f)", MeasureStringAs);
	}

	// Begin/End functions
	namespace
	{
		/*
		!CompatMeta
		for     UI
		with    bool Begin(const string&in title, int flags = UI::GetDefaultWindowFlags())
		as      bool Begin(const string&in title, int flags = UI::GetDefaultWindowFlags())
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool BeginAs_NoOpen(std::u8string& title, int flags)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			bool Shown = Begin((const char*)title.c_str(), nullptr, flags);
			PushItem(UiItem::Window, [] { ::ImGui::End(); });
			return Shown;
		}
		UI_EXPORT("bool Begin(const string&in title, int flags = UI::GetDefaultWindowFlags())", BeginAs_NoOpen);

		/*
		!CompatMeta
		for     UI
		with    bool Begin(const string&in title, bool&out open, int flags = UI::GetDefaultWindowFlags())
		as      bool Begin(const string&in title, bool&out open, int flags = UI::GetDefaultWindowFlags())
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool BeginAs_Open(std::u8string& title, bool* open, int flags)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			bool Shown = Begin((const char*)title.c_str(), open, flags);
			PushItem(UiItem::Window, [] { ::ImGui::End(); });
			return Shown;
		}
		UI_EXPORT("bool Begin(const string&in title, bool&out open, int flags = UI::GetDefaultWindowFlags())", BeginAs_Open);

		/*
		!CompatMeta
		for     UI
		with    int GetDefaultWindowFlags()
		as      int GetDefaultWindowFlags()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		int GetDefaultWindowFlagsAs()
		{
			return TwinkUiState::DefaultWindowFlags();
		}
		UI_EXPORT("int GetDefaultWindowFlags()", GetDefaultWindowFlagsAs);

		/*
		!CompatMeta
		for     UI
		with    void End()
		as      void End()
		being   function
		declare full
		since   v0.1.0
		!CompatMeta
		*/
		void EndAs()
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PopItem(UiItem::Window);
		}
		UI_EXPORT("void End()", EndAs);

		/*
		!CompatMeta
		for     UI
		with    bool BeginCombo(const string&in label, const string&in current, int flags = UI::ComboFlags::None)
		as      bool BeginCombo(const string&in label, const string&in current, int flags = UI::ComboFlags::None)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool BeginComboAs(std::u8string& label, std::u8string& current, int flags)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			if (not BeginCombo((const char*)label.c_str(), (const char*)current.c_str(), flags)) return false;
			PushItem(UiItem::Combo, [] { ::ImGui::EndCombo(); });
			return true;
		}
		UI_EXPORT("bool BeginCombo(const string&in label, const string&in current, int flags = UI::ComboFlags::None)", BeginComboAs);

		/*
		!CompatMeta
		for     UI
		with    void EndCombo()
		as      void EndCombo()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Gecko_Exports_ImGui_MakeEndFn(Combo);

		/*
		!CompatMeta
		for     UI
		with    void BeginDisabled(bool disabled = true)
		as      void BeginDisabled(bool disabled = true)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void BeginDisabledAs(bool disabled)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			BeginDisabled(disabled);
			PushItem(UiItem::Disabled, [] { ::ImGui::EndDisabled(); });
		}
		UI_EXPORT("void BeginDisabled(bool disabled = true)", BeginDisabledAs);

		/*
		!CompatMeta
		for     UI
		with    void EndDisabled()
		as      void EndDisabled()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Gecko_Exports_ImGui_MakeEndFn(Disabled);

		/*
		!CompatMeta
		for     UI
		with    bool BeginTabBar(const string&in id, int flags = UI::TabBarFlags::None)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool BeginTabBarAs(std::u8string& id, int flags)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			bool Open = BeginTabBar((const char*)id.c_str(), flags);
			PushItem(UiItem::TabBar, Open ? UiEnd([] { ::ImGui::EndTabBar(); }) : nullptr);
			return Open;
		}
		UI_EXPORT("bool BeginTabBar(const string&in id, int flags = UI::TabBarFlags::None)", BeginTabBarAs);

		/*
		!CompatMeta
		for     UI
		with    void EndTabBar()
		as      void EndTabBar()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Gecko_Exports_ImGui_MakeEndFn(TabBar);

		/*
		!CompatMeta
		for     UI
		with    bool BeginTabItem(const string&in label, int flags = UI::TabItemFlags::None)
		as      bool BeginTabItem(const string&in label, int flags = UI::TabItemFlags::None)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool BeginTabItemAs_NoOpen(std::u8string& label, int flags)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			if (not BeginTabItem((const char*)label.c_str(), nullptr, flags)) return false;
			PushItem(UiItem::TabItem, [] { ::ImGui::EndTabItem(); });
			return true;
		}
		UI_EXPORT("bool BeginTabItem(const string&in label, int flags = UI::TabItemFlags::None)", BeginTabItemAs_NoOpen);

		/*
		!CompatMeta
		for     UI
		with    bool BeginTabItem(const string&in label, bool&out open, int flags = UI::TabItemFlags::None)
		as      bool BeginTabItem(const string&in label, bool&out open, int flags = UI::TabItemFlags::None)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool BeginTabItemAs_Open(std::u8string& label, bool* open, int flags)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			if (not BeginTabItem((const char*)label.c_str(), open, flags)) return false;
			PushItem(UiItem::TabItem, [] { ::ImGui::EndTabItem(); });
			return true;
		}
		UI_EXPORT("bool BeginTabItem(const string&in label, bool&out open, int flags = UI::TabItemFlags::None)", BeginTabItemAs_Open);

		/*
		!CompatMeta
		for     UI
		with    void EndTabItem()
		as      void EndTabItem()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Gecko_Exports_ImGui_MakeEndFn(TabItem);

		/*
		!CompatMeta
		for     UI
		with    bool BeginTable(const string&in id, int columns, int flags = UI::TableFlags::None, const vec2&in outer_size = vec2(), float inner_width = 0.0f)
		as      bool BeginTable(const string&in id, int columns, int flags = UI::TableFlags::None, const vec2&in outer_size = vec2(), float inner_width = 0.0f)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool BeginTableAs(std::u8string& id, int columns, int flags, const Math::vec2& outer_size, float inner_width)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			if (not BeginTable((const char*)id.c_str(), columns, flags, ImVec2(outer_size.x, outer_size.y), inner_width)) return false;
			PushItem(UiItem::Table, [] { ::ImGui::EndTable(); });
			return true;
		}
		UI_EXPORT("bool BeginTable(const string&in id, int columns, int flags = UI::TableFlags::None, const vec2&in outer_size = vec2(), float inner_width = 0.0f)", BeginTableAs);

		/*
		!CompatMeta
		for     UI
		with    void EndTable()
		as      void EndTable()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Gecko_Exports_ImGui_MakeEndFn(Table);

		/*
		!CompatMeta
		for     UI
		with    void BeginTooltip()
		as      void BeginTooltip()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void BeginTooltipAs()
		{
			Gecko_Exports_ImGui_GuardNonRender();
			bool Open = BeginTooltip();
			PushItem(UiItem::Tooltip, Open ? UiEnd([] { ::ImGui::EndTooltip(); }) : nullptr);
		}
		UI_EXPORT("void BeginTooltip()", BeginTooltipAs);

		/*
		!CompatMeta
		for     UI
		with    bool BeginItemTooltip()
		as      bool BeginItemTooltip()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool BeginItemTooltipAs()
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			if (not BeginItemTooltip()) return false;
			PushItem(UiItem::Tooltip, [] { ::ImGui::EndTooltip(); });
			return true;
		}
		UI_EXPORT("bool BeginItemTooltip()", BeginItemTooltipAs);

		/*
		!CompatMeta
		for     UI
		with    void EndTooltip()
		as      void EndTooltip()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Gecko_Exports_ImGui_MakeEndFn(Tooltip);
	}

	// General widgets
	namespace
	{
		/*
		!CompatMeta
		for     UI
		with    void Text(const string&in text, int length = -1)
		as      void Text(const string&in text, int length = -1)
		being   function
		declare full
		since   v0.1.0
		!CompatMeta
		*/
		void TextAs(std::u8string& s, int length)
		{
			Gecko_Exports_ImGui_GuardNonRender();

			if (length != -1)
			{
				std::u8string_view vu(s);
				vu = vu.substr(0, length);
				Text("%.*s", vu.length(), (const char*)vu.data());
			}
			else
			{
				Text((const char*)s.c_str());
			}
		}
		UI_EXPORT("void Text(const string&in text, int length = -1)", TextAs);

		/*
		!CompatMeta
		for     UI
		with    void TextWrapped(const string&in text)
		as      void TextWrapped(const string&in text)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void TextWrappedAs(std::u8string& s)
		{
			Gecko_Exports_ImGui_GuardNonRender();

			TextWrapped((const char*)s.c_str());
		}
		UI_EXPORT("void TextWrapped(const string&in text)", TextWrappedAs);

		/*
		!CompatMeta
		for     UI
		with    void TextDisabled(const string&in text)
		as      void TextDisabled(const string&in text)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void TextDisabledAs(std::u8string& s)
		{
			Gecko_Exports_ImGui_GuardNonRender();

			TextDisabled((const char*)s.c_str());
		}
		UI_EXPORT("void TextDisabled(const string&in text)", TextDisabledAs);

		/*
		!CompatMeta
		for     UI
		with    bool TextLink(const string&in label)
		as      bool TextLink(const string&in label)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool TextLinkAs(std::u8string& s)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);

			return TextLink((const char*)s.c_str());
		}
		UI_EXPORT("bool TextLink(const string&in label)", TextLinkAs);

		/*
		!CompatMeta
		for     UI
		with    void TextLinkOpenURL(const string&in label, const string&in url)
		as      void TextLinkOpenURL(const string&in label, const string&in url)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void TextLinkOpenURLAs(std::u8string& l, std::u8string& t)
		{
			Gecko_Exports_ImGui_GuardNonRender();

			TextLinkOpenURL((const char*)l.c_str(), (const char*)t.c_str());
		}
		UI_EXPORT("void TextLinkOpenURL(const string&in label, const string&in text)", TextLinkOpenURLAs);

		/*
		!CompatMeta
		for     UI
		with    void LabelText(const string&in label, const string&in text)
		as      void LabelText(const string&in label, const string&in text)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void LabelTextAs(std::u8string& l, std::u8string& t)
		{
			Gecko_Exports_ImGui_GuardNonRender();

			LabelText((const char*)l.c_str(), (const char*)t.c_str());
		}
		UI_EXPORT("void LabelText(const string&in label, const string&in text)", LabelTextAs);

		/*
		!CompatMeta
		for     UI
		with    bool Button(const string&in label, const vec2&in size = vec2())
		as      bool Button(const string&in label, const vec2&in size = vec2())
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool ButtonAs(std::u8string& s, const Math::vec2& size)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			return Button((const char*)s.c_str(), ImVec2(size.x, size.y));
		}
		UI_EXPORT("bool Button(const string&in label, const vec2&in size = vec2())", ButtonAs);

		/*
		!CompatMeta
		for     UI
		with    bool Checkbox(const string&in label, bool value)
		as      bool Checkbox(const string&in label, bool value)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool CheckboxAs(std::u8string& s, bool value)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			Checkbox((const char*)s.c_str(), &value);
			return value;
		}
		UI_EXPORT("bool Checkbox(const string&in label, bool value)", CheckboxAs);


		/*
		!CompatMeta
		for     UI
		with    void Image(Texture@ texture)
		as      void Image(Texture@ texture)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void ImageAs(Texture* Tex)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (!Tex) return;
			Image(Tex->Get(), Tex->GetSize());
		}
		UI_EXPORT("void Image(Texture@+ texture)", ImageAs);

		/*
		!CompatMeta
		for     UI
		with    void Image(Texture@ texture, const vec2&in size, const vec2&in uv0 = vec2(0, 0), const vec2&in uv1 = vec2(1, 1))
		as      void Image(Texture@ texture, const vec2&in size, const vec2&in uv0 = vec2(0, 0), const vec2&in uv1 = vec2(1, 1))
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void ImageSizedAs(Texture* Tex, const Math::vec2& size, const Math::vec2& uv0, const Math::vec2& uv1)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (!Tex) return;
			Image(Tex->Get(), ImVec2(size.x, size.y), ImVec2(uv0.x, uv0.y), ImVec2(uv1.x, uv1.y));
		}
		UI_EXPORT("void Image(Texture@+ texture, const vec2&in size, const vec2&in uv0 = vec2(0, 0), const vec2&in uv1 = vec2(1, 1))", ImageSizedAs);

		/*
		!CompatMeta
		for     UI
		with    vec2 GetSize()
		as      vec2 GetSize()
		being   method
		of      Texture
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Math::vec2 TextureGetSize(Texture* Tex)
		{
			ImVec2 Size = Tex->GetSize();
			return { Size.x, Size.y };
		}
		GECKO_EXPORT_METHOD(s_Exports, "UI", "Texture", "vec2 GetSize()", asFUNCTION(TextureGetSize), asCALL_CDECL_OBJLAST);
	}

	// Flags and state
	namespace 
	{
		/*
		!CompatMeta
		for     UI
		with    bool IsItemHovered(int flags = UI::HoveredFlags::None)
		as      bool IsItemHovered(int flags = UI::HoveredFlags::None)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool IsItemHoveredAs(int flags)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			return IsItemHovered(flags);
		}
		UI_EXPORT("bool IsItemHovered(int flags = UI::HoveredFlags::None)", IsItemHoveredAs);

		/*
		!CompatMeta
		for     UI
		with    bool IsItemActive()
		as      bool IsItemActive()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Gecko_Exports_ImGui_MakeTrivialReturnFn(IsItemActive, bool);

		/*
		!CompatMeta
		for     UI
		with    bool IsItemFocused()
		as      bool IsItemFocused()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Gecko_Exports_ImGui_MakeTrivialReturnFn(IsItemFocused, bool);

		/*
		!CompatMeta
		for     UI
		with    void PushID(const string&in id)
		as      void PushID(const string&in id)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void PushIDAs(std::u8string& id)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PushID((const char*)id.c_str());
			PushItem(UiItem::ID, [] { ::ImGui::PopID(); });
		}
		UI_EXPORT("void PushID(const string&in id)", PushIDAs);

		/*
		!CompatMeta
		for     UI
		with    void PopID()
		as      void PopID()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void PopIDAs()
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PopItem(UiItem::ID);
		}
		UI_EXPORT("void PopID()", PopIDAs);

		/*
		!CompatMeta
		for     UI
		with    void PushItemWidth(float item_width)
		as      void PushItemWidth(float item_width)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void PushItemWidthAs(float w)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PushItemWidth(w);
			PushItem(UiItem::ItemWidth, [] { ::ImGui::PopItemWidth(); });
		}
		UI_EXPORT("void PushItemWidth(float item_width)", PushItemWidthAs);

		/*
		!CompatMeta
		for     UI
		with    void PopItemWidth()
		as      void PopItemWidth()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void PopItemWidthAs()
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PopItem(UiItem::ItemWidth);
		}
		UI_EXPORT("void PopItemWidth()", PopItemWidthAs);

		/*
		!CompatMeta
		for     UI
		with    void SameLine(float offset_from_start_x = 0.0f, float spacing = -1.0f)
		as      void SameLine(float offset_from_start_x = 0.0f, float spacing = -1.0f)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void SameLineAs(float ox, float sp)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SameLine(ox, sp);
		}
		UI_EXPORT("void SameLine(float offset_from_start_x = 0.0f, float spacing = -1.0f)", SameLineAs);

		/*
		!CompatMeta
		for     UI
		with    void Separator()
		with    void Separator(int flags, float thickness = 1.0f)
		as      void Separator()
		as      void Separator(int flags, float thickness = 1.0f)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Gecko_Exports_ImGui_MakeTrivialFn(Separator);

		void SeparatorExAs(int flags, float thickness)
		{
			Gecko_Exports_ImGui_GuardNonRender();

			// Dear ImGui asserts on a separator that's neither horizontal nor vertical
			if (not (flags & (ImGuiSeparatorFlags_Horizontal | ImGuiSeparatorFlags_Vertical))) flags |= ImGuiSeparatorFlags_Horizontal;
			SeparatorEx(flags, thickness);
		}
		UI_EXPORT("void Separator(int flags, float thickness = 1.0f)", SeparatorExAs);
	}

	namespace
	{
		using Math::vec2;
		using Math::vec4;

		void ScriptError(const char* Message)
		{
			if (auto Ctx = asGetActiveContext()) Ctx->SetException(Message);
		}

		ImVec2 ToIm(const vec2& V) { return { V.x, V.y }; }
		ImVec4 ToIm(const vec4& V) { return { V.x, V.y, V.z, V.w }; }
		vec2 FromIm(const ImVec2& V) { return { V.x, V.y }; }
		vec4 FromIm(const ImVec4& V) { return { V.x, V.y, V.z, V.w }; }

		/*
		!CompatMeta
		for     UI
		with    void PushStyleColor(Col idx, const vec4&in col)
		with    void PopStyleColor(int count = 1)
		with    vec4 GetStyleColor(Col idx)
		with    void PushStyleVar(StyleVar var, float value)
		with    void PushStyleVar(StyleVar var, const vec2&in value)
		with    void PopStyleVar(int count = 1)
		with    float GetStyleVarFloat(StyleVar var)
		with    vec2 GetStyleVarVec2(StyleVar var)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool ValidCol(int Idx) { return Idx >= 0 and Idx < ImGuiCol_COUNT; }

		const ImGuiStyleVarInfo* StyleVarInfo(int Var, int Count)
		{
			if (Var < 0 or Var >= ImGuiStyleVar_COUNT) return nullptr;
			const ImGuiStyleVarInfo* Info = GetStyleVarInfo(Var);
			return Info->DataType == ImGuiDataType_Float and (int)Info->Count == Count ? Info : nullptr;
		}

		void PushStyleColorAs(int Idx, const vec4& Col)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (not ValidCol(Idx))
			{
				ScriptError("Invalid UI::Col");
				return;
			}
			PushStyleColor(Idx, ToIm(Col));
			PushItem(UiItem::StyleColor, [] { ::ImGui::PopStyleColor(); });
		}
		UI_EXPORT("void PushStyleColor(Col idx, const vec4&in col)", PushStyleColorAs);

		void PopStyleColorAs(int Count)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PopItems(UiItem::StyleColor, Count, "PopStyleColor");
		}
		UI_EXPORT("void PopStyleColor(int count = 1)", PopStyleColorAs);

		vec4 GetStyleColorAs(int Idx)
		{
			if (not ::ImGui::GetCurrentContext()) return {};
			if (not ValidCol(Idx))
			{
				ScriptError("Invalid UI::Col");
				return {};
			}
			return FromIm(GetStyle().Colors[Idx]);
		}
		UI_EXPORT("vec4 GetStyleColor(Col idx)", GetStyleColorAs);

		void PushStyleVarFloatAs(int Var, float Value)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (not StyleVarInfo(Var, 1))
			{
				ScriptError("This style variable isn't a float");
				return;
			}
			PushStyleVar(Var, Value);
			PushItem(UiItem::StyleVar, [] { ::ImGui::PopStyleVar(); });
		}
		UI_EXPORT("void PushStyleVar(StyleVar var, float value)", PushStyleVarFloatAs);

		void PushStyleVarVec2As(int Var, const vec2& Value)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (not StyleVarInfo(Var, 2))
			{
				ScriptError("This style variable isn't a vec2");
				return;
			}
			PushStyleVar(Var, ToIm(Value));
			PushItem(UiItem::StyleVar, [] { ::ImGui::PopStyleVar(); });
		}
		UI_EXPORT("void PushStyleVar(StyleVar var, const vec2&in value)", PushStyleVarVec2As);

		void PopStyleVarAs(int Count)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PopItems(UiItem::StyleVar, Count, "PopStyleVar");
		}
		UI_EXPORT("void PopStyleVar(int count = 1)", PopStyleVarAs);

		float GetStyleVarFloatAs(int Var)
		{
			if (not ::ImGui::GetCurrentContext()) return 0.0f;
			auto Info = StyleVarInfo(Var, 1);
			if (not Info) ScriptError("This style variable isn't a float");
			return Info ? *(float*)Info->GetVarPtr(&GetStyle()) : 0.0f;
		}
		UI_EXPORT("float GetStyleVarFloat(StyleVar var)", GetStyleVarFloatAs);

		vec2 GetStyleVarVec2As(int Var)
		{
			if (not ::ImGui::GetCurrentContext()) return {};
			auto Info = StyleVarInfo(Var, 2);
			if (not Info) ScriptError("This style variable isn't a vec2");
			return Info ? FromIm(*(ImVec2*)Info->GetVarPtr(&GetStyle())) : vec2{};
		}
		UI_EXPORT("vec2 GetStyleVarVec2(StyleVar var)", GetStyleVarVec2As);

		/*
		!CompatMeta
		for     UI
		with    void SetNextWindowSize(int w, int h, Cond cond = UI::Cond::Appearing)
		with    void SetNextWindowPos(int x, int y, Cond cond = UI::Cond::Appearing, float pivotx = 0.0f, float pivoty = 0.0f)
		with    void SetNextWindowContentSize(int w, int h = 0)
		with    void SetNextWindowSizeConstraints(int min_width, int min_height, int max_width, int max_height)
		with    void SetNextWindowCollapsed(bool collapsed, Cond cond = UI::Cond::None)
		with    void SetNextWindowBgAlpha(float alpha)
		with    bool IsWindowAppearing()
		with    vec2 GetWindowPos()
		with    void SetWindowPos(const vec2&in size, Cond cond = UI::Cond::None)
		with    vec2 GetWindowSize()
		with    void SetWindowSize(const vec2&in size, Cond cond = UI::Cond::None)
		with    bool IsWindowFocused(int flags = UI::FocusedFlags::None)
		with    vec2 GetContentRegionAvail()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void SetNextWindowSizeAs(int W, int H, int Cond)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SetNextWindowSize(ImVec2((float)W, (float)H), Cond);
		}
		UI_EXPORT("void SetNextWindowSize(int w, int h, Cond cond = UI::Cond::Appearing)", SetNextWindowSizeAs);

		void SetNextWindowPosAs(int X, int Y, int Cond, float PivotX, float PivotY)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SetNextWindowPos(ImVec2((float)X, (float)Y), Cond, ImVec2(PivotX, PivotY));
		}
		UI_EXPORT("void SetNextWindowPos(int x, int y, Cond cond = UI::Cond::Appearing, float pivotx = 0.0f, float pivoty = 0.0f)", SetNextWindowPosAs);

		void SetNextWindowContentSizeAs(int W, int H)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SetNextWindowContentSize(ImVec2((float)W, (float)H));
		}
		UI_EXPORT("void SetNextWindowContentSize(int w, int h = 0)", SetNextWindowContentSizeAs);

		void SetNextWindowSizeConstraintsAs(int MinW, int MinH, int MaxW, int MaxH)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SetNextWindowSizeConstraints(ImVec2((float)MinW, (float)MinH), ImVec2((float)MaxW, (float)MaxH));
		}
		UI_EXPORT("void SetNextWindowSizeConstraints(int min_width, int min_height, int max_width, int max_height)", SetNextWindowSizeConstraintsAs);

		void SetNextWindowCollapsedAs(bool Collapsed, int Cond)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SetNextWindowCollapsed(Collapsed, Cond);
		}
		UI_EXPORT("void SetNextWindowCollapsed(bool collapsed, Cond cond = UI::Cond::None)", SetNextWindowCollapsedAs);

		void SetNextWindowBgAlphaAs(float Alpha)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SetNextWindowBgAlpha(Alpha);
		}
		UI_EXPORT("void SetNextWindowBgAlpha(float alpha)", SetNextWindowBgAlphaAs);

		Gecko_Exports_ImGui_MakeTrivialReturnFn(IsWindowAppearing, bool);

		vec2 GetWindowPosAs()
		{
			Gecko_Exports_ImGui_GuardNonRender(vec2{});
			return FromIm(GetWindowPos());
		}
		UI_EXPORT("vec2 GetWindowPos()", GetWindowPosAs);

		void SetWindowPosAs(const vec2& Pos, int Cond)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SetWindowPos(ToIm(Pos), Cond);
		}
		UI_EXPORT("void SetWindowPos(const vec2&in size, Cond cond = UI::Cond::None)", SetWindowPosAs);

		vec2 GetWindowSizeAs()
		{
			Gecko_Exports_ImGui_GuardNonRender(vec2{});
			return FromIm(GetWindowSize());
		}
		UI_EXPORT("vec2 GetWindowSize()", GetWindowSizeAs);

		void SetWindowSizeAs(const vec2& Size, int Cond)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SetWindowSize(ToIm(Size), Cond);
		}
		UI_EXPORT("void SetWindowSize(const vec2&in size, Cond cond = UI::Cond::None)", SetWindowSizeAs);

		bool IsWindowFocusedAs(int Flags)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			return IsWindowFocused(Flags);
		}
		UI_EXPORT("bool IsWindowFocused(int flags = UI::FocusedFlags::None)", IsWindowFocusedAs);

		vec2 GetContentRegionAvailAs()
		{
			Gecko_Exports_ImGui_GuardNonRender(vec2{});
			return FromIm(GetContentRegionAvail());
		}
		UI_EXPORT("vec2 GetContentRegionAvail()", GetContentRegionAvailAs);

		/*
		!CompatMeta
		for     UI
		with    void Dummy(const vec2&in size)
		with    void Dummy(const vec2&in size, float text_baseline_y)
		with    void PushTextWrapPos(float wrap_local_pos_x = 0.0f)
		with    void PopTextWrapPos()
		with    vec2 GetCursorPos()
		with    void SetCursorPos(const vec2&in pos)
		with    void SetCursorPosX(float x)
		with    void SetCursorPosY(float y)
		with    vec2 GetCursorScreenPos()
		with    void SetCursorScreenPos(const vec2&in pos)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		void DummyAs(const vec2& Size)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Dummy(ToIm(Size));
		}
		UI_EXPORT("void Dummy(const vec2&in size)", DummyAs);

		void DummyBaseline(const ImVec2& Size, float TextBaselineY)
		{
			ImGuiWindow* Window = GetCurrentWindow();
			if (Window->SkipItems) return;

			const ImRect Bb(Window->DC.CursorPos, Window->DC.CursorPos + Size);
			ItemSize(Size, TextBaselineY);
			ItemAdd(Bb, 0);
		}

		void DummyBaselineAs(const vec2& Size, float TextBaselineY)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			DummyBaseline(ToIm(Size), TextBaselineY);
		}
		UI_EXPORT("void Dummy(const vec2&in size, float text_baseline_y)", DummyBaselineAs);

		void PushTextWrapPosAs(float WrapLocalPosX)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PushTextWrapPos(WrapLocalPosX);
			PushItem(UiItem::TextWrap, [] { ::ImGui::PopTextWrapPos(); });
		}
		UI_EXPORT("void PushTextWrapPos(float wrap_local_pos_x = 0.0f)", PushTextWrapPosAs);

		void PopTextWrapPosAs()
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PopItem(UiItem::TextWrap);
		}
		UI_EXPORT("void PopTextWrapPos()", PopTextWrapPosAs);

		vec2 GetCursorPosAs()
		{
			Gecko_Exports_ImGui_GuardNonRender(vec2{});
			return FromIm(GetCursorPos());
		}
		UI_EXPORT("vec2 GetCursorPos()", GetCursorPosAs);

		void SetCursorPosAs(const vec2& Pos)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SetCursorPos(ToIm(Pos));
		}
		UI_EXPORT("void SetCursorPos(const vec2&in pos)", SetCursorPosAs);

		void SetCursorPosXAs(float X)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SetCursorPosX(X);
		}
		UI_EXPORT("void SetCursorPosX(float x)", SetCursorPosXAs);

		void SetCursorPosYAs(float Y)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SetCursorPosY(Y);
		}
		UI_EXPORT("void SetCursorPosY(float y)", SetCursorPosYAs);

		vec2 GetCursorScreenPosAs()
		{
			Gecko_Exports_ImGui_GuardNonRender(vec2{});
			return FromIm(GetCursorScreenPos());
		}
		UI_EXPORT("vec2 GetCursorScreenPos()", GetCursorScreenPosAs);

		void SetCursorScreenPosAs(const vec2& Pos)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			SetCursorScreenPos(ToIm(Pos));
		}
		UI_EXPORT("void SetCursorScreenPos(const vec2&in pos)", SetCursorScreenPosAs);

		/*
		!CompatMeta
		for     UI
		with    bool BeginMenuBar()
		with    void EndMenuBar()
		with    bool BeginMenu(const string&in label, bool enabled = true)
		with    void EndMenu()
		with    bool MenuItem(const string&in label, const string&in shortcut = "", bool selected = false, bool enabled = true)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool BeginMenuBarAs()
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			if (not BeginMenuBar()) return false;
			PushItem(UiItem::MenuBar, [] { ::ImGui::EndMenuBar(); });
			return true;
		}
		UI_EXPORT("bool BeginMenuBar()", BeginMenuBarAs);
		Gecko_Exports_ImGui_MakeEndFn(MenuBar);

		bool BeginMenuAs(std::u8string& Label, bool Enabled)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			if (not BeginMenu((const char*)Label.c_str(), Enabled)) return false;
			PushItem(UiItem::Menu, [] { ::ImGui::EndMenu(); });
			return true;
		}
		UI_EXPORT("bool BeginMenu(const string&in label, bool enabled = true)", BeginMenuAs);

		void EndMenuAs()
		{
			Gecko_Exports_ImGui_GuardNonRender();
			PopItem(UiItem::Menu);
		}
		UI_EXPORT("void EndMenu()", EndMenuAs);

		bool MenuItemAs(std::u8string& Label, std::u8string& Shortcut, bool Selected, bool Enabled)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			return MenuItem((const char*)Label.c_str(), Shortcut.empty() ? nullptr : (const char*)Shortcut.c_str(), Selected, Enabled);
		}
		UI_EXPORT("bool MenuItem(const string&in label, const string&in shortcut = \"\", bool selected = false, bool enabled = true)", MenuItemAs);

		/*
		!CompatMeta
		for     UI
		with    void TableNextRow(int flags = UI::TableRowFlags::None, float min_height = 0.0f)
		with    bool TableNextColumn()
		with    bool TableSetColumnIndex(int index)
		with    void TableSetupColumn(const string&in label, int flags = UI::TableColumnFlags::None, float init_width_or_weight = 0.0f, uint user_id = 0)
		with    void TableSetupScrollFreeze(int cols, int rows)
		with    void TableHeadersRow()
		with    void TableHeader(const string&in label)
		with    int TableGetColumnCount()
		with    int TableGetColumnIndex()
		with    int TableGetRowIndex()
		with    void TableSetBgColor(TableBgTarget target, const vec4&in color, int column_n = -1)
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool InTable() { return GetCurrentTable() != nullptr; }

		void TableNextRowAs(int Flags, float MinHeight)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (InTable()) TableNextRow(Flags, MinHeight);
		}
		UI_EXPORT("void TableNextRow(int flags = UI::TableRowFlags::None, float min_height = 0.0f)", TableNextRowAs);

		bool TableNextColumnAs()
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			return InTable() and TableNextColumn();
		}
		UI_EXPORT("bool TableNextColumn()", TableNextColumnAs);

		bool TableSetColumnIndexAs(int Index)
		{
			Gecko_Exports_ImGui_GuardNonRender(false);
			if (not InTable()) return false;
			if (Index < 0 or Index >= TableGetColumnCount())
			{
				UiError("Column index out of range");
				return false;
			}
			return TableSetColumnIndex(Index);
		}
		UI_EXPORT("bool TableSetColumnIndex(int index)", TableSetColumnIndexAs);

		void TableSetupColumnAs(std::u8string& Label, int Flags, float InitWidthOrWeight, uint32_t UserId)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			ImGuiTable* Table = GetCurrentTable();

			if (not Table)
			{
				UiError("TableSetupColumn was called outside a table");
				return;
			}
			if (Table->DeclColumnsCount >= Table->ColumnsCount)
			{
				UiError("TableSetupColumn was called more times than the table has columns");
				return;
			}
			TableSetupColumn((const char*)Label.c_str(), Flags, InitWidthOrWeight, UserId);
		}
		UI_EXPORT("void TableSetupColumn(const string&in label, int flags = UI::TableColumnFlags::None, float init_width_or_weight = 0.0f, uint user_id = 0)", TableSetupColumnAs);

		void TableSetupScrollFreezeAs(int Cols, int Rows)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (InTable()) TableSetupScrollFreeze(Cols, Rows);
		}
		UI_EXPORT("void TableSetupScrollFreeze(int cols, int rows)", TableSetupScrollFreezeAs);

		void TableHeadersRowAs()
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (InTable()) TableHeadersRow();
		}
		UI_EXPORT("void TableHeadersRow()", TableHeadersRowAs);

		void TableHeaderAs(std::u8string& Label)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (InTable()) TableHeader((const char*)Label.c_str());
		}
		UI_EXPORT("void TableHeader(const string&in label)", TableHeaderAs);

		Gecko_Exports_ImGui_MakeTrivialReturnFn(TableGetColumnCount, int);
		Gecko_Exports_ImGui_MakeTrivialReturnFn(TableGetColumnIndex, int);
		Gecko_Exports_ImGui_MakeTrivialReturnFn(TableGetRowIndex, int);

		void TableSetBgColorAs(int Target, const vec4& Color, int Column)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (InTable()) TableSetBgColor(Target, ColorConvertFloat4ToU32(ToIm(Color)), Column);
		}
		UI_EXPORT("void TableSetBgColor(TableBgTarget target, const vec4&in color, int column_n = -1)", TableSetBgColorAs);

		/*
		!CompatMeta
		for     UI
		with    bool IsOverlayShown()
		with    void ShowOverlay()
		with    void HideOverlay()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool IsOverlayShownAs() { return TwinkUiState::RenderUi; }
		UI_EXPORT("bool IsOverlayShown()", IsOverlayShownAs);

		void ShowOverlayAs() { TwinkUiState::RenderUi = true; }
		UI_EXPORT("void ShowOverlay()", ShowOverlayAs);

		void HideOverlayAs() { TwinkUiState::RenderUi = false; }
		UI_EXPORT("void HideOverlay()", HideOverlayAs);

		/*
		!CompatMeta
		for     UI
		with    bool IsGameUIVisible()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool IsGameUIVisibleAs()
		{
#ifdef X64
			TwinkTrackmania& Tm = gTwinkie.TrackmaniaMgr;
			CMwNod* Playground = Tm.ParamGet<CMwNod*>(Tm.GetApp(), "CurrentPlayground");
			if (!Playground) return true;
			CMwNod* Interface = Tm.ParamGet<CMwNod*>(Playground, "Interface");
			if (!TwinkTrackmania::IsNodKindOf(Interface, "CGamePlaygroundInterface")) return true;
			return ReadAddr(int32_t, (uintptr_t)Interface + O_M_CGAMEPLAYGROUNDINTERFACE_DISPLAYMODE_TMCN) != 0;
#else
			TwinkTrackmania& Tm = gTwinkie.TrackmaniaMgr;
			if (IsGame(EGame::Trackmania1)) return true;
			CMwNod* Race = Tm.ParamGet<CMwNod*>(Tm.GetApp(), "CurrentRace");
			if (!TwinkTrackmania::IsNodKindOf(Race, "CTrackManiaRace")) return true;
			uintptr_t RaceAddr = (uintptr_t)Race;
			if (IsGame(EGame::TrackmaniaOriginal))
				return ReadAddr(int32_t, RaceAddr + O_M_CTRACKMANIARACE_INTERFACEVISIBLE_TMO) != 0;
			if (IsGame(EGame::TrackmaniaSunriseExtreme))
				return ReadAddr(int32_t, RaceAddr + O_M_CTRACKMANIARACE_INTERFACEVISIBLE_TMSX) != 0;
			if (IsGame(EGame::TrackmaniaNationsESWC))
				return ReadAddr(int32_t, RaceAddr + O_M_CTRACKMANIARACE_INTERFACEHIDDEN_ESWC) == 0;
			if (IsGame(EGame::TrackmaniaUnited))
			{
				uintptr_t Visibility = ReadAddr(uintptr_t, RaceAddr + O_M_CTRACKMANIARACE_INTERFACEVISIBILITY_TMU);
				if (!Visibility) return true;
				return ReadAddr(int32_t, Visibility + O_M_INTERFACEVISIBILITY_USERVISIBLE_TMU) != 0;
			}
			return true;
#endif
		}
		UI_EXPORT("bool IsGameUIVisible()", IsGameUIVisibleAs);

		/*
		!CompatMeta
		for     UI
		with    bool IsDockingEnabled()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		bool IsDockingEnabledAs() { return GetCurrentContext() && (GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable); }
		UI_EXPORT("bool IsDockingEnabled()", IsDockingEnabledAs);
	}

	// UI::DrawList
	namespace
	{
		using Math::vec2;
		using Math::vec4;

#define DRAWLIST_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "UI", "DrawList", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)

		ImU32 Col(const vec4& C) { return ColorConvertFloat4ToU32(ImVec4(C.x, C.y, C.z, C.w)); }
		ImVec2 Min(const vec4& Rect) { return { Rect.x, Rect.y }; }
		ImVec2 Max(const vec4& Rect) { return { Rect.x + Rect.z, Rect.y + Rect.w }; }

		ImU32 ColRgba(uint32_t C) { return IM_COL32((C >> 24) & 0xFF, (C >> 16) & 0xFF, (C >> 8) & 0xFF, C & 0xFF); }

		/*
		!CompatMeta
		for     UI
		with    DrawList@ GetBackgroundDrawList()
		with    DrawList@ GetForegroundDrawList()
		with    DrawList@ GetWindowDrawList()
		being   function
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		ImDrawList* GetBackgroundDrawListAs()
		{
			Gecko_Exports_ImGui_GuardNonRender(nullptr);
			return GetBackgroundDrawList();
		}
		UI_EXPORT("DrawList@ GetBackgroundDrawList()", GetBackgroundDrawListAs);

		ImDrawList* GetForegroundDrawListAs()
		{
			Gecko_Exports_ImGui_GuardNonRender(nullptr);
			return GetForegroundDrawList();
		}
		UI_EXPORT("DrawList@ GetForegroundDrawList()", GetForegroundDrawListAs);

		ImDrawList* GetWindowDrawListAs()
		{
			Gecko_Exports_ImGui_GuardNonRender(nullptr);
			return GetWindowDrawList();
		}
		UI_EXPORT("DrawList@ GetWindowDrawList()", GetWindowDrawListAs);

		static int& DL_ClipRectPushes(ImDrawList* Self)
		{
			static std::unordered_map<ImDrawList*, int> Pushes;
			static int Frame = -1;
			if (Frame != GetFrameCount())
			{
				Pushes.clear();
				Frame = GetFrameCount();
			}
			return Pushes[Self];
		}

		void DL_PushClipRect(const vec4& Rect, bool Intersect, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->PushClipRect(Min(Rect), Max(Rect), Intersect);
			DL_ClipRectPushes(Self)++;
		}

		void DL_PushClipRectFullScreen(ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->PushClipRectFullScreen();
			DL_ClipRectPushes(Self)++;
		}

		void DL_PopClipRect(ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			int& Pushes = DL_ClipRectPushes(Self);
			if (Pushes <= 0 || Self->_ClipRectStack.Size <= 1)
			{
				UiError("PopClipRect popped more than was pushed");
				return;
			}
			Self->PopClipRect();
			Pushes--;
		}

		void DL_AddRect(const vec4& Rect, const vec4& Color, float Rounding, float Thickness, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->AddRect(Min(Rect), Max(Rect), Col(Color), Rounding, 0, Thickness);
		}

		void DL_AddRectFilled(const vec4& Rect, const vec4& Color, float Rounding, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->AddRectFilled(Min(Rect), Max(Rect), Col(Color), Rounding);
		}

		void DL_AddRectFilledMultiColor(const vec4& Rect, const vec4& UL, const vec4& UR, const vec4& BL, const vec4& BR, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->AddRectFilledMultiColor(Min(Rect), Max(Rect), Col(UL), Col(UR), Col(BR), Col(BL));
		}

		void DL_AddQuad(const vec2& TL, const vec2& TR, const vec2& BR, const vec2& BL, const vec4& Color, float Thickness, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->AddQuad(ToIm(TL), ToIm(TR), ToIm(BR), ToIm(BL), Col(Color), Thickness);
		}

		void DL_AddQuadFilled(const vec2& TL, const vec2& TR, const vec2& BR, const vec2& BL, const vec4& Color, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->AddQuadFilled(ToIm(TL), ToIm(TR), ToIm(BR), ToIm(BL), Col(Color));
		}

		void DL_AddTriangle(const vec2& P1, const vec2& P2, const vec2& P3, const vec4& Color, float Thickness, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->AddTriangle(ToIm(P1), ToIm(P2), ToIm(P3), Col(Color), Thickness);
		}

		void DL_AddTriangleFilled(const vec2& P1, const vec2& P2, const vec2& P3, const vec4& Color, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->AddTriangleFilled(ToIm(P1), ToIm(P2), ToIm(P3), Col(Color));
		}

		void DL_AddCircle(const vec2& Pos, float Radius, const vec4& Color, int Segments, float Thickness, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->AddCircle(ToIm(Pos), Radius, Col(Color), Segments, Thickness);
		}

		void DL_AddCircleFilled(const vec2& Pos, float Radius, const vec4& Color, int Segments, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->AddCircleFilled(ToIm(Pos), Radius, Col(Color), Segments);
		}

		void DL_AddNgon(const vec2& Pos, float Radius, const vec4& Color, int Segments, float Thickness, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (Segments > 2) Self->AddNgon(ToIm(Pos), Radius, Col(Color), Segments, Thickness);
		}

		void DL_AddNgonFilled(const vec2& Pos, float Radius, const vec4& Color, int Segments, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (Segments > 2) Self->AddNgonFilled(ToIm(Pos), Radius, Col(Color), Segments);
		}

		void DL_AddLine(const vec2& A, const vec2& B, const vec4& Color, float Thickness, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->AddLine(ToIm(A), ToIm(B), Col(Color), Thickness);
		}

		void DL_AddBezierCubic(const vec2& P1, const vec2& P2, const vec2& P3, const vec2& P4, const vec4& Color, float Thickness, int Segments, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->AddBezierCubic(ToIm(P1), ToIm(P2), ToIm(P3), ToIm(P4), Col(Color), Thickness, Segments);
		}

		void DL_AddBezierQuadratic(const vec2& P1, const vec2& P2, const vec2& P3, const vec4& Color, float Thickness, int Segments, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			Self->AddBezierQuadratic(ToIm(P1), ToIm(P2), ToIm(P3), Col(Color), Thickness, Segments);
		}

		void AddTextWithFont(ImDrawList* Self, const ImVec2& Pos, ImU32 Color, const char* Begin, const char* End, ScriptFont* Font, float Size, float WrapWidth)
		{
			ImFont* Using = Font ? Font->Get() : nullptr;
			if (!Using) Using = GetFont();
			if (Size <= 0.0f) Size = Font ? Font->Size : GetFontSize();

			Self->AddText(Using, Size, Pos, Color, Begin, End, WrapWidth);
		}

		void DL_AddText(const vec2& Pos, const vec4& Color, std::u8string& Str, ScriptFont* Font, float Size, float WrapWidth, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();

			const char* Begin = (const char*)Str.c_str();
			AddTextWithFont(Self, ToIm(Pos), Col(Color), Begin, Begin + Str.size(), Font, Size, WrapWidth);
		}

		void DL_AddImageUv(Texture* Tex, const vec2& Pos, const vec2& Size, ImU32 Color, ImVec2 Uv0, ImVec2 Uv1, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (Tex) Self->AddImage(Tex->Get(), ToIm(Pos), ToIm(Pos) + ToIm(Size), Uv0, Uv1, Color);
		}

		void DL_AddImage(Texture* Tex, const vec2& Pos, ImDrawList* Self)
		{
			if (Tex) DL_AddImageUv(Tex, Pos, FromIm(Tex->GetSize()), IM_COL32_WHITE, { 0, 0 }, { 1, 1 }, Self);
		}

		void DL_AddImageSized(Texture* Tex, const vec2& Pos, const vec2& Size, ImDrawList* Self)
		{
			DL_AddImageUv(Tex, Pos, Size, IM_COL32_WHITE, { 0, 0 }, { 1, 1 }, Self);
		}

		void DL_AddImageColored(Texture* Tex, const vec2& Pos, const vec2& Size, uint32_t Color, ImDrawList* Self)
		{
			DL_AddImageUv(Tex, Pos, Size, ColRgba(Color), { 0, 0 }, { 1, 1 }, Self);
		}

		void AddImageRotatedCore(ImDrawList* Self, ImTextureID Id, const ImVec2& TopLeft, const ImVec2& Size, ImU32 Color, float Rotation, const ImVec2& Origin)
		{
			ImVec2 Pivot = TopLeft + Origin;
			float Cos = cosf(Rotation);
			float Sin = sinf(Rotation);
			auto Rotate = [&](ImVec2 Point)
			{
				ImVec2 Delta = Point - Pivot;
				return ImVec2(Pivot.x + Delta.x * Cos - Delta.y * Sin, Pivot.y + Delta.x * Sin + Delta.y * Cos);
			};

			ImVec2 BottomRight = TopLeft + Size;
			Self->AddImageQuad(Id,
				Rotate(TopLeft), Rotate(ImVec2(BottomRight.x, TopLeft.y)), Rotate(BottomRight), Rotate(ImVec2(TopLeft.x, BottomRight.y)),
				ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1), Color);
		}

		void DL_AddImageRotated(Texture* Tex, const vec2& Pos, const vec2& Size, uint32_t Color, float Rotation, const vec2& Origin, ImDrawList* Self)
		{
			Gecko_Exports_ImGui_GuardNonRender();
			if (!Tex) return;

			AddImageRotatedCore(Self, Tex->Get(), ToIm(Pos), ToIm(Size), ColRgba(Color), Rotation, ToIm(Origin));
		}

		void DL_AddImagePart(Texture* Tex, const vec2& Pos, const vec2& Size, uint32_t Color, const vec4& Uv, ImDrawList* Self)
		{
			if (!Tex) return;
			ImVec2 TexSize = Tex->GetSize();
			if (TexSize.x <= 0 or TexSize.y <= 0) return;
			DL_AddImageUv(Tex, Pos, Size, ColRgba(Color), Min(Uv) / TexSize, Max(Uv) / TexSize, Self);
		}

		/*
		!CompatMeta
		for     UI
		with    void PushClipRect(const vec4&in rect, bool intersectWithCurrentClipRect = false)
		with    void PushClipRectFullScreen()
		with    void PopClipRect()
		with    void AddRect(const vec4&in rect, const vec4&in color, float rounding = 0.0f, float thickness = 1.0f)
		with    void AddRectFilled(const vec4&in rect, const vec4&in color, float rounding = 0.0f)
		with    void AddRectFilledMultiColor(const vec4&in rect, const vec4&in colUL, const vec4&in colUR, const vec4&in colBL, const vec4&in colBR)
		with    void AddQuad(const vec2&in topLeft, const vec2&in topRight, const vec2&in bottomRight, const vec2&in bottomLeft, const vec4&in color, float thickness = 1.0f)
		with    void AddQuadFilled(const vec2&in topLeft, const vec2&in topRight, const vec2&in bottomRight, const vec2&in bottomLeft, const vec4&in color)
		with    void AddTriangle(const vec2&in p1, const vec2&in p2, const vec2&in p3, const vec4&in color, float thickness = 1.0f)
		with    void AddQuadFilled(const vec2&in p1, const vec2&in p2, const vec2&in p3, const vec4&in color)
		with    void AddCircle(const vec2&in pos, float radius, const vec4&in color, int segments = 0, float thickness = 1.0f)
		with    void AddCircleFilled(const vec2&in pos, float radius, const vec4&in color, int segments = 0)
		with    void AddNgon(const vec2&in pos, float radius, const vec4&in color, int segments, float thickness = 1.0f)
		with    void AddNgonFilled(const vec2&in pos, float radius, const vec4&in color, int segments)
		with    void AddLine(const vec2&in a, const vec2&in b, const vec4&in color, float thickness = 1.0f)
		with    void AddBezierCubic(const vec2&in p1, const vec2&in p2, const vec2&in p3, const vec2&in p4, const vec4&in color, float thickness = 1.0f, int segments = 0)
		with    void AddBezierQuadratic(const vec2&in p1, const vec2&in p2, const vec2&in p3, const vec4&in color, float thickness = 1.0f, int segments = 0)
		with    void AddText(const vec2&in pos, const vec4&in color, const string&in str, UI::Font@ font = null, float size = 0.0f, float wrapWidth = 0.0f)
		with    void AddImage(UI::Texture@ texture, const vec2&in pos)
		with    void AddImage(UI::Texture@ texture, const vec2&in pos, const vec2&in size)
		with    void AddImage(UI::Texture@ texture, const vec2&in pos, const vec2&in size, uint color)
		with    void AddImage(UI::Texture@ texture, const vec2&in pos, const vec2&in size, uint color, const vec4&in uv)
		being   method
		of      DrawList
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		DRAWLIST_METHOD("void PushClipRect(const vec4&in rect, bool intersectWithCurrentClipRect = false)", DL_PushClipRect);
		DRAWLIST_METHOD("void PushClipRectFullScreen()", DL_PushClipRectFullScreen);
		DRAWLIST_METHOD("void PopClipRect()", DL_PopClipRect);
		DRAWLIST_METHOD("void AddRect(const vec4&in rect, const vec4&in color, float rounding = 0.0f, float thickness = 1.0f)", DL_AddRect);
		DRAWLIST_METHOD("void AddRectFilled(const vec4&in rect, const vec4&in color, float rounding = 0.0f)", DL_AddRectFilled);
		DRAWLIST_METHOD("void AddRectFilledMultiColor(const vec4&in rect, const vec4&in colUL, const vec4&in colUR, const vec4&in colBL, const vec4&in colBR)", DL_AddRectFilledMultiColor);
		DRAWLIST_METHOD("void AddQuad(const vec2&in topLeft, const vec2&in topRight, const vec2&in bottomRight, const vec2&in bottomLeft, const vec4&in color, float thickness = 1.0f)", DL_AddQuad);
		DRAWLIST_METHOD("void AddQuadFilled(const vec2&in topLeft, const vec2&in topRight, const vec2&in bottomRight, const vec2&in bottomLeft, const vec4&in color)", DL_AddQuadFilled);
		DRAWLIST_METHOD("void AddTriangle(const vec2&in p1, const vec2&in p2, const vec2&in p3, const vec4&in color, float thickness = 1.0f)", DL_AddTriangle);
		DRAWLIST_METHOD("void AddQuadFilled(const vec2&in p1, const vec2&in p2, const vec2&in p3, const vec4&in color)", DL_AddTriangleFilled);
		DRAWLIST_METHOD("void AddCircle(const vec2&in pos, float radius, const vec4&in color, int segments = 0, float thickness = 1.0f)", DL_AddCircle);
		DRAWLIST_METHOD("void AddCircleFilled(const vec2&in pos, float radius, const vec4&in color, int segments = 0)", DL_AddCircleFilled);
		DRAWLIST_METHOD("void AddNgon(const vec2&in pos, float radius, const vec4&in color, int segments, float thickness = 1.0f)", DL_AddNgon);
		DRAWLIST_METHOD("void AddNgonFilled(const vec2&in pos, float radius, const vec4&in color, int segments)", DL_AddNgonFilled);
		DRAWLIST_METHOD("void AddLine(const vec2&in a, const vec2&in b, const vec4&in color, float thickness = 1.0f)", DL_AddLine);
		DRAWLIST_METHOD("void AddBezierCubic(const vec2&in p1, const vec2&in p2, const vec2&in p3, const vec2&in p4, const vec4&in color, float thickness = 1.0f, int segments = 0)", DL_AddBezierCubic);
		DRAWLIST_METHOD("void AddBezierQuadratic(const vec2&in p1, const vec2&in p2, const vec2&in p3, const vec4&in color, float thickness = 1.0f, int segments = 0)", DL_AddBezierQuadratic);
		DRAWLIST_METHOD("void AddText(const vec2&in pos, const vec4&in color, const string&in str, Font@+ font = null, float size = 0.0f, float wrapWidth = 0.0f)", DL_AddText);
		DRAWLIST_METHOD("void AddImage(Texture@+ texture, const vec2&in pos)", DL_AddImage);
		DRAWLIST_METHOD("void AddImage(Texture@+ texture, const vec2&in pos, const vec2&in size)", DL_AddImageSized);
		DRAWLIST_METHOD("void AddImage(Texture@+ texture, const vec2&in pos, const vec2&in size, uint color)", DL_AddImageColored);
		DRAWLIST_METHOD("void AddImage(Texture@+ texture, const vec2&in pos, const vec2&in size, uint color, const vec4&in uv)", DL_AddImagePart);

		/*
		!CompatMeta
		for     UI
		with    void AddImage(UI::Texture@ texture, const vec2&in pos, const vec2&in size, uint color, float rotation, const vec2&in origin = vec2(0, 0))
		being   method
		of      DrawList
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		DRAWLIST_METHOD("void AddImage(Texture@+ texture, const vec2&in pos, const vec2&in size, uint color, float rotation, const vec2&in origin = vec2(0, 0))", DL_AddImageRotated);
	}

	bool IsGameUiVisible()
	{
		return IsGameUIVisibleAs();
	}

	void Registrar(asIScriptEngine* Engine)
	{
		// First, since some functions' default arguments use them
		RegisterEnums(Engine);

		Engine->SetDefaultNamespace("UI");
		Engine->RegisterObjectType("Texture", sizeof(Texture), asOBJ_REF);

		/*
		!CompatMeta
		for     UI
		with    void $beh5()
		as      void $beh5()
		being   behavior
		of      Texture
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Engine->RegisterObjectBehaviour("Texture", asBEHAVE_ADDREF, "void f()", asMETHOD(Texture, AddRef), asCALL_THISCALL);

		/*
		!CompatMeta
		for     UI
		with    void $beh6()
		as      void $beh6()
		being   behavior
		of      Texture
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Engine->RegisterObjectBehaviour("Texture", asBEHAVE_RELEASE, "void f()", asMETHOD(Texture, RemoveRef), asCALL_THISCALL);

		Engine->RegisterObjectType("Font", 0, asOBJ_REF);
		Engine->RegisterObjectBehaviour("Font", asBEHAVE_ADDREF, "void f()", asMETHOD(ScriptFont, AddRef), asCALL_THISCALL);
		Engine->RegisterObjectBehaviour("Font", asBEHAVE_RELEASE, "void f()", asMETHOD(ScriptFont, RemoveRef), asCALL_THISCALL);

		Engine->RegisterObjectType("DrawList", 0, asOBJ_REF | asOBJ_NOCOUNT);
		Engine->SetDefaultNamespace("");

		RegisterAll(Engine, s_Exports);
		RegisterWidgets(Engine);
		RegisterPlot(Engine);
	}
}

namespace TwinkieX::UI
{
	namespace GI = Gecko::Exports::ImGui;

	using TextureRef = std::shared_ptr<::Texture>;
	using FontRef = std::shared_ptr<ScriptFont>;

	static bool InFrame()
	{
		ImGuiContext* Context = ::ImGui::GetCurrentContext();
		return Context and Context->WithinFrameScope and Context->CurrentWindow;
	}

	static bool HasFont()
	{
		ImGuiContext* Context = ::ImGui::GetCurrentContext();
		return Context and Context->Font;
	}

	static TextureRef* TextureOf(void* Impl)
	{
		return (TextureRef*)Impl;
	}

	static FontRef* FontOf(void* Impl)
	{
		return (FontRef*)Impl;
	}

	static std::u8string ToUtf8(const std::string& Text)
	{
		return std::u8string((const char8_t*)Text.data(), Text.size());
	}

	struct TextureAccess
	{
		static ::Texture* Get(const Texture& Target)
		{
			return Target.Impl ? TextureOf(Target.Impl)->get() : nullptr;
		}

		static Texture Make(::Texture* Owned)
		{
			Texture Result;
			if (Owned) Result.Impl = new TextureRef(Owned);
			return Result;
		}
	};

	struct FontAccess
	{
		static ScriptFont* Get(const Font* Target)
		{
			return Target and Target->Impl ? FontOf(Target->Impl)->get() : nullptr;
		}

		static Font MakeOwned(ScriptFont* Owned)
		{
			Font Result;
			if (Owned) Result.Impl = new FontRef(Owned);
			return Result;
		}

		static Font MakeShared(ScriptFont* Shared)
		{
			Font Result;
			if (Shared) Result.Impl = new FontRef(Shared, [](ScriptFont*) {});
			return Result;
		}
	};

	Texture::Texture() : Impl(nullptr) {}

	Texture::Texture(const Texture& Other) : Impl(Other.Impl ? new TextureRef(*TextureOf(Other.Impl)) : nullptr) {}

	Texture::Texture(Texture&& Other) noexcept : Impl(Other.Impl)
	{
		Other.Impl = nullptr;
	}

	Texture& Texture::operator=(const Texture& Other)
	{
		if (this == &Other) return *this;
		TextureRef* Copy = Other.Impl ? new TextureRef(*TextureOf(Other.Impl)) : nullptr;
		delete TextureOf(Impl);
		Impl = Copy;
		return *this;
	}

	Texture& Texture::operator=(Texture&& Other) noexcept
	{
		if (this == &Other) return *this;
		delete TextureOf(Impl);
		Impl = Other.Impl;
		Other.Impl = nullptr;
		return *this;
	}

	Texture::~Texture()
	{
		delete TextureOf(Impl);
	}

	bool Texture::IsValid() const { return Impl != nullptr; }
	Texture::operator bool() const { return IsValid(); }

	ImTextureID Texture::GetID() const
	{
		::Texture* From = TextureAccess::Get(*this);
		return From ? From->Get() : ImTextureID_Invalid;
	}

	ImVec2 Texture::GetSize() const
	{
		::Texture* From = TextureAccess::Get(*this);
		return From ? From->GetSize() : ImVec2(0.0f, 0.0f);
	}

	Font::Font() : Impl(nullptr) {}

	Font::Font(const Font& Other) : Impl(Other.Impl ? new FontRef(*FontOf(Other.Impl)) : nullptr) {}

	Font::Font(Font&& Other) noexcept : Impl(Other.Impl)
	{
		Other.Impl = nullptr;
	}

	Font& Font::operator=(const Font& Other)
	{
		if (this == &Other) return *this;
		FontRef* Copy = Other.Impl ? new FontRef(*FontOf(Other.Impl)) : nullptr;
		delete FontOf(Impl);
		Impl = Copy;
		return *this;
	}

	Font& Font::operator=(Font&& Other) noexcept
	{
		if (this == &Other) return *this;
		delete FontOf(Impl);
		Impl = Other.Impl;
		Other.Impl = nullptr;
		return *this;
	}

	Font::~Font()
	{
		delete FontOf(Impl);
	}

	bool Font::IsValid() const { return Impl != nullptr; }
	Font::operator bool() const { return IsValid(); }

	ImFont* Font::Get() const
	{
		ScriptFont* From = FontAccess::Get(this);
		return From ? From->Get() : nullptr;
	}

	float Font::GetFontSize() const
	{
		ScriptFont* From = FontAccess::Get(this);
		return From ? From->Size : 0.0f;
	}

	Texture LoadTexture(const std::string& Path)
	{
		if (not TwinkUiState::Device) return {};
		try
		{
			std::u8string Name = ToUtf8(Path);
			return TextureAccess::Make(GI::LoadTextureAs_File(Name));
		}
		catch (...)
		{
			return {};
		}
	}

	Texture LoadTexture(const std::vector<uint8_t>& Data)
	{
		if (not TwinkUiState::Device or Data.empty()) return {};
		std::vector<uint8_t> Bytes = Data;
		return TextureAccess::Make(GI::TextureFromMemory(Bytes.data(), Bytes.size()));
	}

	Font LoadFont(const std::string& Path, float Size)
	{
		try
		{
			return FontAccess::MakeOwned(ScriptFont::Load(Path, Size));
		}
		catch (...)
		{
			return {};
		}
	}

	Font LoadFont(const std::string& Path, float Size, const std::vector<uint32_t>& Ranges)
	{
		try
		{
			return FontAccess::MakeOwned(ScriptFont::Load(Path, Size, GI::RangesFrom(Ranges)));
		}
		catch (...)
		{
			return {};
		}
	}

	Font LoadFont(const std::string& Path, float Size, int32_t MinChar, int32_t MaxChar)
	{
		try
		{
			return FontAccess::MakeOwned(ScriptFont::Load(Path, Size, { GI::ClampGlyph(MinChar), GI::ClampGlyph(MaxChar) }));
		}
		catch (...)
		{
			return {};
		}
	}

	Font LoadSystemFont(const std::string& Filename)
	{
		try
		{
			return FontAccess::MakeOwned(ScriptFont::LoadSystem(Filename));
		}
		catch (...)
		{
			return {};
		}
	}

	Font DefaultFont() { return FontAccess::MakeShared(ScriptFont::GetDefault()); }
	Font DefaultBoldFont() { return FontAccess::MakeShared(ScriptFont::GetDefaultBold()); }
	Font DefaultMonoFont() { return FontAccess::MakeShared(ScriptFont::GetDefaultMono()); }

	void PushFont(const Font& Using)
	{
		if (not InFrame()) return;
		ScriptFont* From = FontAccess::Get(&Using);
		::ImGui::PushFont(From ? From->Get() : nullptr, From ? From->Size : 0.0f);
	}

	void PushFont(const Font& Using, float Size)
	{
		if (not InFrame()) return;
		ScriptFont* From = FontAccess::Get(&Using);
		::ImGui::PushFont(From ? From->Get() : nullptr, Size);
	}

	int32_t CalcWordWrapPosition(float Size, const std::string& Text, float WrapWidth, int32_t TextOffset, const Font* Using)
	{
		if (not HasFont()) return 0;
		std::u8string Utf8 = ToUtf8(Text);
		return GI::CalcWordWrapPositionAs(Size, Utf8, WrapWidth, TextOffset, FontAccess::Get(Using));
	}

	ImVec2 MeasureString(const std::string& Text, const Font* Using, float Size, float WrapWidth)
	{
		if (not HasFont()) return ImVec2(0.0f, 0.0f);
		std::u8string Utf8 = ToUtf8(Text);
		auto Measured = GI::MeasureStringAs(Utf8, FontAccess::Get(Using), Size, WrapWidth);
		return ImVec2(Measured.x, Measured.y);
	}

	void AddText(ImDrawList* DrawList, const ImVec2& Pos, ImU32 Color, const std::string& Text, const Font* Using, float Size, float WrapWidth)
	{
		if (not DrawList or not InFrame()) return;
		GI::AddTextWithFont(DrawList, Pos, Color, Text.data(), Text.data() + Text.size(), FontAccess::Get(Using), Size, WrapWidth);
	}

	void AddImageRotated(ImDrawList* DrawList, const Texture& Tex, const ImVec2& Pos, const ImVec2& Size, ImU32 Color, float Rotation, const ImVec2& Origin)
	{
		::Texture* From = TextureAccess::Get(Tex);
		if (not DrawList or not From or not InFrame()) return;
		GI::AddImageRotatedCore(DrawList, From->Get(), Pos, Size, Color, Rotation, Origin);
	}

	void Dummy(const ImVec2& Size, float TextBaselineY)
	{
		if (InFrame()) GI::DummyBaseline(Size, TextBaselineY);
	}

	ImGuiWindowFlags GetDefaultWindowFlags() { return GI::GetDefaultWindowFlagsAs(); }
	bool IsOverlayShown() { return GI::IsOverlayShownAs(); }
	void ShowOverlay() { GI::ShowOverlayAs(); }
	void HideOverlay() { GI::HideOverlayAs(); }
	bool IsGameUIVisible() { return GI::IsGameUiVisible(); }
	bool IsDockingEnabled() { return GI::IsDockingEnabledAs(); }
}
