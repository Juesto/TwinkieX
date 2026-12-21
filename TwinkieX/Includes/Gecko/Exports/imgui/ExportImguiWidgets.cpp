#include "pch.h"
#include "ExportImgui.h"
#include "Texture/Texture.h"
#include "Font/Font.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <Gecko/Exports/Math/Math.h>
#include <Twinkie/TwinkUi/TwinkUi.h>
#include <Modules/NodExplorerModule/NodExplorerModule.h>
#include <Twinkie/TwinkNotifications/TwinkNotifications.h>
#include <Twinkie/Twinkie.h>
#include <Gecko/Exports/Trackmania/Trackmania.h>
#include <ModuleApi/UI.h>
#include <limits>
#include <cctype>

namespace Gecko::Exports::ImGui
{
	using Math::vec2;
	using Math::vec3;
	using Math::vec4;

	static std::vector<GeckoExport> s_WidgetExports;

#define WIDGET_EXPORT(Decl_, Fn_) GECKO_EXPORT_FN(s_WidgetExports, "UI", Decl_, Fn_)
#define WIDGET_METHOD(Class_, Decl_, Fn_) GECKO_EXPORT_METHOD(s_WidgetExports, "UI", Class_, Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define WIDGET_BEHAVIOUR(Class_, Beh_, Decl_, Fn_) GECKO_EXPORT_BEHAVIOUR(s_WidgetExports, "UI", Class_, Beh_, Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define WIDGET_PROP(Class_, Decl_, Offset_) GECKO_EXPORT_PROP(s_WidgetExports, "UI", Class_, Decl_, Offset_)

	static bool Fail(const char* Message)
	{
		UiError(Message);
		return false;
	}

	static bool HasContext() { return ::ImGui::GetCurrentContext() != nullptr; }
	static bool CanRender()
	{
		if (not TheScriptManager or not TheScriptManager->IsExecutingRenderCallback()) return Fail("UI functions can only be called from render callbacks");
		return HasContext();
	}
	static const char* Str(const std::u8string& S) { return (const char*)S.c_str(); }
	static ImVec2 Im(const vec2& V) { return { V.x, V.y }; }
	static ImVec4 Im(const vec4& V) { return { V.x, V.y, V.z, V.w }; }
	static vec2 Vec(const ImVec2& V) { return { V.x, V.y }; }
	static bool ValidKey(int Key) { return ::ImGui::IsNamedKeyOrMod((ImGuiKey)Key) or Fail("Invalid UI::Key"); }
	static bool ValidMouseButton(int Button) { return (Button >= 0 and Button < ImGuiMouseButton_COUNT) or Fail("Invalid UI::MouseButton"); }
	static bool ValidCond(int Cond) { return (Cond & (Cond - 1)) == 0 or Fail("Invalid UI::Cond, only one condition can be used"); }
	static ImGuiWindow* CurrentWindow() { return ::ImGui::GetCurrentContext()->CurrentWindow; }

	static void CallScriptFunction(asIScriptFunction* Function, const std::function<void(asIScriptContext*)>& SetArgs)
	{
		if (not Function or not TheScriptManager) return;
		Script* Active = TheScriptManager->GetActiveScript();
		if (Active) TheScriptManager->CallFunction(*Active, Function, TheScriptManager->ActiveCallbackType, SetArgs);
	}

	// Windows, children and popups
	/*
	!CompatMeta
	for     UI
	with    bool BeginChild(const string&in id, const vec2&in size = vec2(), int childFlags = UI::ChildFlags::None, int flags = UI::WindowFlags::None)
	with    bool BeginChild(const string&in id, const vec2&in size, bool border, int flags = UI::WindowFlags::None)
	with    void EndChild()
	with    bool BeginListBox(const string&in id, const vec2&in size = vec2())
	with    void EndListBox()
	with    bool BeginPopup(const string&in id, int flags = UI::WindowFlags::None)
	with    bool BeginPopupContextItem(const string&in id)
	with    bool BeginPopupModal(const string&in id, bool&out open, int flags = UI::WindowFlags::None)
	with    bool BeginPopupModal(const string&in id, int flags = UI::WindowFlags::None)
	with    void EndPopup()
	with    void OpenPopup(const string&in id)
	with    void CloseCurrentPopup()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static bool BeginChildAs(const std::u8string& Id, const vec2& Size, int ChildFlags, int Flags)
	{
		if (not CanRender()) return false;
		bool Shown = ::ImGui::BeginChild(Str(Id), Im(Size), ChildFlags, Flags);
		PushItem(UiItem::Child, [] { ::ImGui::EndChild(); });
		return Shown;
	}
	WIDGET_EXPORT("bool BeginChild(const string&in id, const vec2&in size = vec2(), int childFlags = UI::ChildFlags::None, int flags = UI::WindowFlags::None)", BeginChildAs);

	static bool BeginChildBorderAs(const std::u8string& Id, const vec2& Size, bool Border, int Flags)
	{
		return BeginChildAs(Id, Size, Border ? ImGuiChildFlags_Borders : ImGuiChildFlags_None, Flags);
	}
	WIDGET_EXPORT("bool BeginChild(const string&in id, const vec2&in size, bool border, int flags = UI::WindowFlags::None)", BeginChildBorderAs);

	static bool PushIfOpen(bool Open, UiItem Type, UiEnd End)
	{
		if (Open and Type != UiItem::None) PushItem(Type, End);
		return Open;
	}

	static void EndChildAs()
	{
		if (CanRender()) PopItem(UiItem::Child);
	}
	WIDGET_EXPORT("void EndChild()", EndChildAs);

	static bool BeginListBoxAs(const std::u8string& Id, const vec2& Size)
	{
		if (not CanRender()) return false;
		return PushIfOpen(::ImGui::BeginListBox(Str(Id), Im(Size)), UiItem::ListBox, [] { ::ImGui::EndListBox(); });
	}
	WIDGET_EXPORT("bool BeginListBox(const string&in id, const vec2&in size = vec2())", BeginListBoxAs);

	static void EndListBoxAs()
	{
		if (CanRender()) PopItem(UiItem::ListBox);
	}
	WIDGET_EXPORT("void EndListBox()", EndListBoxAs);

	static bool BeginPopupAs(const std::u8string& Id, int Flags)
	{
		if (not CanRender()) return false;
		return PushIfOpen(::ImGui::BeginPopup(Str(Id), Flags), UiItem::Popup, [] { ::ImGui::EndPopup(); });
	}
	WIDGET_EXPORT("bool BeginPopup(const string&in id, int flags = UI::WindowFlags::None)", BeginPopupAs);

	static bool BeginPopupContextItemAs(const std::u8string& Id)
	{
		if (not CanRender()) return false;
		return PushIfOpen(::ImGui::BeginPopupContextItem(Str(Id)), UiItem::Popup, [] { ::ImGui::EndPopup(); });
	}
	WIDGET_EXPORT("bool BeginPopupContextItem(const string&in id)", BeginPopupContextItemAs);

	static bool BeginPopupModalOpenAs(const std::u8string& Id, bool* Open, int Flags)
	{
		*Open = true;
		if (not CanRender()) return false;
		return PushIfOpen(::ImGui::BeginPopupModal(Str(Id), Open, Flags), UiItem::Popup, [] { ::ImGui::EndPopup(); });
	}
	WIDGET_EXPORT("bool BeginPopupModal(const string&in id, bool&out open, int flags = UI::WindowFlags::None)", BeginPopupModalOpenAs);

	static bool BeginPopupModalAs(const std::u8string& Id, int Flags)
	{
		if (not CanRender()) return false;
		return PushIfOpen(::ImGui::BeginPopupModal(Str(Id), nullptr, Flags), UiItem::Popup, [] { ::ImGui::EndPopup(); });
	}
	WIDGET_EXPORT("bool BeginPopupModal(const string&in id, int flags = UI::WindowFlags::None)", BeginPopupModalAs);

	static void EndPopupAs()
	{
		if (CanRender()) PopItem(UiItem::Popup);
	}
	WIDGET_EXPORT("void EndPopup()", EndPopupAs);

	static void OpenPopupAs(const std::u8string& Id)
	{
		if (CanRender()) ::ImGui::OpenPopup(Str(Id));
	}
	WIDGET_EXPORT("void OpenPopup(const string&in id)", OpenPopupAs);

	static void CloseCurrentPopupAs()
	{
		if (CanRender()) ::ImGui::CloseCurrentPopup();
	}
	WIDGET_EXPORT("void CloseCurrentPopup()", CloseCurrentPopupAs);

	// Buttons and simple widgets
	/*
	!CompatMeta
	for     UI
	with    bool ButtonColored(const string&in label, float h, float s = 0.6f, float v = 0.6f, const vec2&in size = vec2())
	with    bool CollapsingHeader(const string&in label)
	with    bool InvisibleButton(const string&in id, const vec2&in size, int flags = UI::ButtonFlags::None)
	with    bool RadioButton(const string&in label, bool active)
	with    bool Selectable(const string&in label, bool selected, int flags = UI::SelectableFlags::None)
	with    bool TreeNode(const string&in text, int flags = UI::TreeNodeFlags::None)
	with    void TreePop()
	with    void TreeAdvanceToLabelPos()
	with    void SetNextItemOpen(bool is_open, Cond cond = UI::Cond::None)
	with    void ProgressBar(float fraction, const vec2&in size = vec2(-1, 0), const string&in overlay = "")
	with    void ImageWithBg(Texture@ texture, const vec2&in size, const vec2&in uv0 = vec2(0, 0), const vec2&in uv1 = vec2(1, 1), const vec4&in bg_col = vec4(), const vec4&in tint_col = vec4(1, 1, 1, 1))
	with    void PlotHistogram(const string&in label, const float[]&in values, int offset = 0, float height = 0.0f)
	with    void PlotLines(const string&in label, const float[]&in values, int offset = 0, float height = 0.0f)
	with    vec3 InputColor3(const string&in label, const vec3&in color, int flags = UI::ColorEditFlags::None)
	with    vec4 InputColor4(const string&in label, const vec4&in color, int flags = UI::ColorEditFlags::None)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static bool ButtonColoredImpl(const char* Label, float H, float S, float V, const ImVec2& Size)
	{
		::ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(H, S, V));
		::ImGui::PushStyleColor(ImGuiCol_ButtonHovered, (ImVec4)ImColor::HSV(H, ImMin(S + 0.1f, 1.0f), ImMin(V + 0.1f, 1.0f)));
		::ImGui::PushStyleColor(ImGuiCol_ButtonActive, (ImVec4)ImColor::HSV(H, ImMin(S + 0.2f, 1.0f), ImMin(V + 0.2f, 1.0f)));
		bool Pressed = ::ImGui::Button(Label, Size);
		::ImGui::PopStyleColor(3);
		return Pressed;
	}

	static bool ButtonColoredAs(const std::u8string& Label, float H, float S, float V, const vec2& Size)
	{
		if (not CanRender()) return false;
		return ButtonColoredImpl(Str(Label), H, S, V, Im(Size));
	}
	WIDGET_EXPORT("bool ButtonColored(const string&in label, float h, float s = 0.6f, float v = 0.6f, const vec2&in size = vec2())", ButtonColoredAs);

	static bool CollapsingHeaderAs(const std::u8string& Label)
	{
		if (not CanRender()) return false;
		return ::ImGui::CollapsingHeader(Str(Label));
	}
	WIDGET_EXPORT("bool CollapsingHeader(const string&in label)", CollapsingHeaderAs);

	static bool InvisibleButtonAs(const std::u8string& Id, const vec2& Size, int Flags)
	{
		if (not CanRender()) return false;
		if (Size.x == 0.0f or Size.y == 0.0f) return Fail("InvisibleButton needs a size that isn't zero");
		return ::ImGui::InvisibleButton(Str(Id), Im(Size), Flags);
	}
	WIDGET_EXPORT("bool InvisibleButton(const string&in id, const vec2&in size, int flags = UI::ButtonFlags::None)", InvisibleButtonAs);

	static bool RadioButtonAs(const std::u8string& Label, bool Active)
	{
		if (not CanRender()) return false;
		return ::ImGui::RadioButton(Str(Label), Active);
	}
	WIDGET_EXPORT("bool RadioButton(const string&in label, bool active)", RadioButtonAs);

	static bool SelectableAs(const std::u8string& Label, bool Selected, int Flags)
	{
		if (not CanRender()) return false;
		return ::ImGui::Selectable(Str(Label), Selected, Flags);
	}
	WIDGET_EXPORT("bool Selectable(const string&in label, bool selected, int flags = UI::SelectableFlags::None)", SelectableAs);

	static bool TreeNodeAs(const std::u8string& Text, int Flags)
	{
		if (not CanRender()) return false;
		return PushIfOpen(::ImGui::TreeNodeEx(Str(Text), Flags), (Flags & ImGuiTreeNodeFlags_NoTreePushOnOpen) ? UiItem::None : UiItem::Tree, [] { ::ImGui::TreePop(); });
	}
	WIDGET_EXPORT("bool TreeNode(const string&in text, int flags = UI::TreeNodeFlags::None)", TreeNodeAs);

	static void TreePopAs()
	{
		if (CanRender()) PopItem(UiItem::Tree);
	}
	WIDGET_EXPORT("void TreePop()", TreePopAs);

	static void AdvanceToLabelPos()
	{
		::ImGui::SetCursorPosX(::ImGui::GetCursorPosX() + ::ImGui::GetTreeNodeToLabelSpacing());
	}

	static void TreeAdvanceToLabelPosAs()
	{
		if (CanRender()) AdvanceToLabelPos();
	}
	WIDGET_EXPORT("void TreeAdvanceToLabelPos()", TreeAdvanceToLabelPosAs);

	static void SetNextItemOpenAs(bool IsOpen, int Cond)
	{
		if (CanRender() and ValidCond(Cond)) ::ImGui::SetNextItemOpen(IsOpen, Cond);
	}
	WIDGET_EXPORT("void SetNextItemOpen(bool is_open, Cond cond = UI::Cond::None)", SetNextItemOpenAs);

	static void ProgressBarAs(float Fraction, const vec2& Size, const std::u8string& Overlay)
	{
		if (CanRender()) ::ImGui::ProgressBar(Fraction, Im(Size), Overlay.empty() ? nullptr : Str(Overlay));
	}
	WIDGET_EXPORT("void ProgressBar(float fraction, const vec2&in size = vec2(-1, 0), const string&in overlay = \"\")", ProgressBarAs);

	static void ImageWithBgAs(Texture* Tex, const vec2& Size, const vec2& Uv0, const vec2& Uv1, const vec4& BgCol, const vec4& TintCol)
	{
		if (CanRender() and Tex) ::ImGui::ImageWithBg(Tex->Get(), Im(Size), Im(Uv0), Im(Uv1), Im(BgCol), Im(TintCol));
	}
	WIDGET_EXPORT("void ImageWithBg(Texture@+ texture, const vec2&in size, const vec2&in uv0 = vec2(0, 0), const vec2&in uv1 = vec2(1, 1), const vec4&in bg_col = vec4(), const vec4&in tint_col = vec4(1, 1, 1, 1))", ImageWithBgAs);

	static void PlotAs(bool Histogram, const std::u8string& Label, const CScriptArray& Values, int Offset, float Height)
	{
		if (not CanRender()) return;
		int Count = (int)Values.GetSize();
		Offset = Count > 0 ? ((Offset % Count) + Count) % Count : 0;
		const float* Data = Count > 0 ? (const float*)Values.At(0) : nullptr;
		if (Histogram) ::ImGui::PlotHistogram(Str(Label), Data, Count, Offset, nullptr, FLT_MAX, FLT_MAX, ImVec2(0.0f, Height));
		else ::ImGui::PlotLines(Str(Label), Data, Count, Offset, nullptr, FLT_MAX, FLT_MAX, ImVec2(0.0f, Height));
	}

	static void PlotHistogramAs(const std::u8string& Label, const CScriptArray& Values, int Offset, float Height) { PlotAs(true, Label, Values, Offset, Height); }
	WIDGET_EXPORT("void PlotHistogram(const string&in label, const float[]&in values, int offset = 0, float height = 0.0f)", PlotHistogramAs);

	static void PlotLinesAs(const std::u8string& Label, const CScriptArray& Values, int Offset, float Height) { PlotAs(false, Label, Values, Offset, Height); }
	WIDGET_EXPORT("void PlotLines(const string&in label, const float[]&in values, int offset = 0, float height = 0.0f)", PlotLinesAs);

	static vec3 InputColor3As(const std::u8string& Label, const vec3& Color, int Flags)
	{
		vec3 Result = Color;
		if (CanRender()) ::ImGui::ColorEdit3(Str(Label), &Result.x, Flags);
		return Result;
	}
	WIDGET_EXPORT("vec3 InputColor3(const string&in label, const vec3&in color, int flags = UI::ColorEditFlags::None)", InputColor3As);

	static vec4 InputColor4As(const std::u8string& Label, const vec4& Color, int Flags)
	{
		vec4 Result = Color;
		if (CanRender()) ::ImGui::ColorEdit4(Str(Label), &Result.x, Flags);
		return Result;
	}
	WIDGET_EXPORT("vec4 InputColor4(const string&in label, const vec4&in color, int flags = UI::ColorEditFlags::None)", InputColor4As);

	// Item and input state
	/*
	!CompatMeta
	for     UI
	with    bool IsItemClicked(MouseButton button = UI::MouseButton::Left)
	with    bool IsItemDeactivated()
	with    bool IsItemDeactivatedAfterEdit()
	with    vec4 GetItemRect()
	with    bool IsKeyDown(Key key)
	with    bool IsKeyPressed(Key key)
	with    bool IsKeyReleased(Key key)
	with    bool IsMouseClicked(MouseButton button = UI::MouseButton::Left, bool repeat = false)
	with    bool IsMouseDoubleClicked(MouseButton button = UI::MouseButton::Left)
	with    bool IsMouseDown(MouseButton button = UI::MouseButton::Left)
	with    bool IsMouseDragging(MouseButton button = UI::MouseButton::Left, float lock_threshold = -1)
	with    bool IsMouseReleased(MouseButton button = UI::MouseButton::Left)
	with    bool IsMouseHoveringRect(const vec2&in r_min, const vec2&in r_max, bool clip = true)
	with    vec2 GetMouseDragDelta(MouseButton button = UI::MouseButton::Left, float lock_threshold = -1)
	with    vec2 GetMousePos()
	with    float GetMouseWheelDelta()
	with    float GetMouseWheelDeltaHor()
	with    bool WantCaptureKeyboard()
	with    bool WantCaptureMouse()
	with    void SetMouseCursor(MouseCursor cursor)
	with    bool Shortcut(int key_chord, int flags = UI::InputFlags::None)
	with    void SetNextItemShortcut(int key_chord, int flags = UI::InputFlags::None)
	with    void SetItemKeyOwner(Key key, int flags = UI::InputFlags::None)
	with    void SetItemDefaultFocus()
	with    void SetKeyboardFocusHere(int offset = 0)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static bool IsItemClickedAs(int Button)
	{
		if (not CanRender() or not ValidMouseButton(Button)) return false;
		return ::ImGui::IsItemClicked(Button);
	}
	WIDGET_EXPORT("bool IsItemClicked(MouseButton button = UI::MouseButton::Left)", IsItemClickedAs);

	static bool IsItemDeactivatedAs() { return CanRender() and ::ImGui::IsItemDeactivated(); }
	WIDGET_EXPORT("bool IsItemDeactivated()", IsItemDeactivatedAs);

	static bool IsItemDeactivatedAfterEditAs() { return CanRender() and ::ImGui::IsItemDeactivatedAfterEdit(); }
	WIDGET_EXPORT("bool IsItemDeactivatedAfterEdit()", IsItemDeactivatedAfterEditAs);

	static vec4 GetItemRectAs()
	{
		if (not CanRender()) return {};
		ImVec2 Min = ::ImGui::GetItemRectMin();
		ImVec2 Size = ::ImGui::GetItemRectSize();
		return { Min.x, Min.y, Size.x, Size.y };
	}
	WIDGET_EXPORT("vec4 GetItemRect()", GetItemRectAs);

	static bool IsKeyDownAs(int Key) { return HasContext() and ValidKey(Key) and ::ImGui::IsKeyDown((ImGuiKey)Key); }
	WIDGET_EXPORT("bool IsKeyDown(Key key)", IsKeyDownAs);

	static bool IsKeyPressedAs(int Key) { return HasContext() and ValidKey(Key) and ::ImGui::IsKeyPressed((ImGuiKey)Key); }
	WIDGET_EXPORT("bool IsKeyPressed(Key key)", IsKeyPressedAs);

	static bool IsKeyReleasedAs(int Key) { return HasContext() and ValidKey(Key) and ::ImGui::IsKeyReleased((ImGuiKey)Key); }
	WIDGET_EXPORT("bool IsKeyReleased(Key key)", IsKeyReleasedAs);

	static bool IsMouseClickedAs(int Button, bool Repeat) { return HasContext() and ValidMouseButton(Button) and ::ImGui::IsMouseClicked(Button, Repeat); }
	WIDGET_EXPORT("bool IsMouseClicked(MouseButton button = UI::MouseButton::Left, bool repeat = false)", IsMouseClickedAs);

	static bool IsMouseDoubleClickedAs(int Button) { return HasContext() and ValidMouseButton(Button) and ::ImGui::IsMouseDoubleClicked(Button); }
	WIDGET_EXPORT("bool IsMouseDoubleClicked(MouseButton button = UI::MouseButton::Left)", IsMouseDoubleClickedAs);

	static bool IsMouseDownAs(int Button) { return HasContext() and ValidMouseButton(Button) and ::ImGui::IsMouseDown(Button); }
	WIDGET_EXPORT("bool IsMouseDown(MouseButton button = UI::MouseButton::Left)", IsMouseDownAs);

	static bool IsMouseDraggingAs(int Button, float LockThreshold) { return HasContext() and ValidMouseButton(Button) and ::ImGui::IsMouseDragging(Button, LockThreshold); }
	WIDGET_EXPORT("bool IsMouseDragging(MouseButton button = UI::MouseButton::Left, float lock_threshold = -1)", IsMouseDraggingAs);

	static bool IsMouseReleasedAs(int Button) { return HasContext() and ValidMouseButton(Button) and ::ImGui::IsMouseReleased(Button); }
	WIDGET_EXPORT("bool IsMouseReleased(MouseButton button = UI::MouseButton::Left)", IsMouseReleasedAs);

	static bool IsMouseHoveringRectAs(const vec2& Min, const vec2& Max, bool Clip) { return CanRender() and ::ImGui::IsMouseHoveringRect(Im(Min), Im(Max), Clip); }
	WIDGET_EXPORT("bool IsMouseHoveringRect(const vec2&in r_min, const vec2&in r_max, bool clip = true)", IsMouseHoveringRectAs);

	static vec2 GetMouseDragDeltaAs(int Button, float LockThreshold)
	{
		if (not HasContext() or not ValidMouseButton(Button)) return {};
		return Vec(::ImGui::GetMouseDragDelta(Button, LockThreshold));
	}
	WIDGET_EXPORT("vec2 GetMouseDragDelta(MouseButton button = UI::MouseButton::Left, float lock_threshold = -1)", GetMouseDragDeltaAs);

	static vec2 GetMousePosAs() { return HasContext() ? Vec(::ImGui::GetMousePos()) : vec2{}; }
	WIDGET_EXPORT("vec2 GetMousePos()", GetMousePosAs);

	static float GetMouseWheelDeltaAs() { return HasContext() ? ::ImGui::GetIO().MouseWheel : 0.0f; }
	WIDGET_EXPORT("float GetMouseWheelDelta()", GetMouseWheelDeltaAs);

	static float GetMouseWheelDeltaHorAs() { return HasContext() ? ::ImGui::GetIO().MouseWheelH : 0.0f; }
	WIDGET_EXPORT("float GetMouseWheelDeltaHor()", GetMouseWheelDeltaHorAs);

	static bool WantCaptureKeyboardAs() { return HasContext() and ::ImGui::GetIO().WantCaptureKeyboard; }
	WIDGET_EXPORT("bool WantCaptureKeyboard()", WantCaptureKeyboardAs);

	static bool WantCaptureMouseAs() { return HasContext() and ::ImGui::GetIO().WantCaptureMouse; }
	WIDGET_EXPORT("bool WantCaptureMouse()", WantCaptureMouseAs);

	static void SetMouseCursorAs(int Cursor)
	{
		if (Cursor < ImGuiMouseCursor_None or Cursor >= ImGuiMouseCursor_COUNT) Fail("Invalid UI::MouseCursor");
		else if (HasContext()) ::ImGui::SetMouseCursor(Cursor);
	}
	WIDGET_EXPORT("void SetMouseCursor(MouseCursor cursor)", SetMouseCursorAs);

	static bool ValidChord(int Chord, int Flags)
	{
		if (Chord == 0) return Fail("The key chord is empty");
		int Key = Chord & ~(int)ImGuiMod_Mask_;
		if (Key != ImGuiKey_None and not ::ImGui::IsNamedKey((ImGuiKey)Key)) return Fail("The key chord has an invalid key");
		int Route = Flags & (int)ImGuiInputFlags_RouteTypeMask_;
		return (Route & (Route - 1)) == 0 or Fail("Only one UI::InputFlags::Route flag can be used");
	}

	static bool ShortcutAs(int Chord, int Flags)
	{
		if (not CanRender() or not ValidChord(Chord, Flags)) return false;
		return ::ImGui::Shortcut(Chord, Flags & (int)ImGuiInputFlags_SupportedByShortcut);
	}
	WIDGET_EXPORT("bool Shortcut(int key_chord, int flags = UI::InputFlags::None)", ShortcutAs);

	static void SetNextItemShortcutAs(int Chord, int Flags)
	{
		if (CanRender() and ValidChord(Chord, Flags)) ::ImGui::SetNextItemShortcut(Chord, Flags & (int)ImGuiInputFlags_SupportedBySetNextItemShortcut);
	}
	WIDGET_EXPORT("void SetNextItemShortcut(int key_chord, int flags = UI::InputFlags::None)", SetNextItemShortcutAs);

	static void SetItemKeyOwnerAs(int Key, int Flags)
	{
		if (CanRender() and ValidKey(Key)) ::ImGui::SetItemKeyOwner((ImGuiKey)Key, Flags & (int)ImGuiInputFlags_SupportedBySetItemKeyOwner);
	}
	WIDGET_EXPORT("void SetItemKeyOwner(Key key, int flags = UI::InputFlags::None)", SetItemKeyOwnerAs);

	static void SetItemDefaultFocusAs()
	{
		if (CanRender()) ::ImGui::SetItemDefaultFocus();
	}
	WIDGET_EXPORT("void SetItemDefaultFocus()", SetItemDefaultFocusAs);

	static void SetKeyboardFocusHereAs(int Offset)
	{
		if (Offset < -1) Fail("SetKeyboardFocusHere's offset can't be below -1");
		else if (CanRender()) ::ImGui::SetKeyboardFocusHere(Offset);
	}
	WIDGET_EXPORT("void SetKeyboardFocusHere(int offset = 0)", SetKeyboardFocusHereAs);

	// Layout, scrolling and sizes
	/*
	!CompatMeta
	for     UI
	with    void AlignTextToFramePadding()
	with    void BeginGroup()
	with    void EndGroup()
	with    void Columns(int count, const string&in id = "", bool border = true)
	with    void NextColumn()
	with    void NewLine()
	with    void Indent(float w = 0.0f)
	with    void Unindent(float w = 0.0f)
	with    void SetNextItemWidth(float w)
	with    void PushID(const ?&in)
	with    void PushID(int id)
	with    float GetFrameHeight()
	with    float GetFrameHeightWithSpacing()
	with    float GetTextLineHeight()
	with    float GetTextLineHeightWithSpacing()
	with    float GetScrollMaxX()
	with    float GetScrollMaxY()
	with    float GetScrollX()
	with    float GetScrollY()
	with    void SetScrollX(float x)
	with    void SetScrollY(float y)
	with    void SetScrollHereX(float center_x_ratio = 0.5f)
	with    void SetScrollHereY(float center_y_ratio = 0.5f)
	with    void SetScrollFromPosX(float local_x, float center_x_ratio = 0.5f)
	with    void SetScrollFromPosY(float local_y, float center_y_ratio = 0.5f)
	with    float GetWindowContentRegionWidth()
	with    vec2 GetWindowContentRegionMin()
	with    vec2 GetWindowContentRegionMax()
	with    vec2 GetContentRegionMax()
	with    vec2 CalcItemSize(const vec2&in size, float w, float h)
	with    float GetScale()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void AlignTextToFramePaddingAs() { if (CanRender()) ::ImGui::AlignTextToFramePadding(); }
	WIDGET_EXPORT("void AlignTextToFramePadding()", AlignTextToFramePaddingAs);

	static void BeginGroupAs()
	{
		if (not CanRender()) return;
		::ImGui::BeginGroup();
		PushItem(UiItem::Group, [] { ::ImGui::EndGroup(); });
	}
	WIDGET_EXPORT("void BeginGroup()", BeginGroupAs);

	static void EndGroupAs() { if (CanRender()) PopItem(UiItem::Group); }
	WIDGET_EXPORT("void EndGroup()", EndGroupAs);

	static void ColumnsAs(int Count, const std::u8string& Id, bool Border)
	{
		if (Count < 1 or Count > 64) Fail("Columns' count must be between 1 and 64");
		else if (CanRender()) ::ImGui::Columns(Count, Id.empty() ? nullptr : Str(Id), Border);
	}
	WIDGET_EXPORT("void Columns(int count, const string&in id = \"\", bool border = true)", ColumnsAs);

	static void NextColumnAs() { if (CanRender()) ::ImGui::NextColumn(); }
	WIDGET_EXPORT("void NextColumn()", NextColumnAs);

	static void NewLineAs() { if (CanRender()) ::ImGui::NewLine(); }
	WIDGET_EXPORT("void NewLine()", NewLineAs);

	static void IndentAs(float W) { if (CanRender()) ::ImGui::Indent(W); }
	WIDGET_EXPORT("void Indent(float w = 0.0f)", IndentAs);

	static void UnindentAs(float W) { if (CanRender()) ::ImGui::Unindent(W); }
	WIDGET_EXPORT("void Unindent(float w = 0.0f)", UnindentAs);

	static void SetNextItemWidthAs(float W) { if (CanRender()) ::ImGui::SetNextItemWidth(W); }
	WIDGET_EXPORT("void SetNextItemWidth(float w)", SetNextItemWidthAs);

	static void PushAnyID(void* Ref, int TypeId)
	{
		asIScriptContext* Ctx = asGetActiveContext();
		asIScriptEngine* Engine = Ctx ? Ctx->GetEngine() : nullptr;
		if (not Engine or not Ref)
		{
			::ImGui::PushID(0);
			return;
		}

		if (TypeId & asTYPEID_OBJHANDLE)
		{
			::ImGui::PushID(*(void**)Ref);
			return;
		}

		if (TypeId == Engine->GetTypeIdByDecl("string"))
		{
			const std::string& Text = *(const std::string*)Ref;
			::ImGui::PushID(Text.c_str(), Text.c_str() + Text.size());
			return;
		}

		if (TypeId & asTYPEID_MASK_OBJECT)
		{
			asITypeInfo* Type = Engine->GetTypeInfoById(TypeId);
			if (Type and (Type->GetFlags() & asOBJ_VALUE) and (Type->GetFlags() & asOBJ_POD) and Type->GetSize() > 0)
			{
				::ImGui::PushID((const char*)Ref, (const char*)Ref + Type->GetSize());
			}
			else
			{
				::ImGui::PushID(Ref);
			}
			return;
		}

		if (TypeId == asTYPEID_INT32 or TypeId == asTYPEID_UINT32 or TypeId > asTYPEID_DOUBLE)
		{
			::ImGui::PushID(*(const int*)Ref);
			return;
		}

		int Size = Engine->GetSizeOfPrimitiveType(TypeId);
		if (Size > 0) ::ImGui::PushID((const char*)Ref, (const char*)Ref + Size);
		else ::ImGui::PushID(0);
	}

	static void PushIDAnyAs(void* Ref, int TypeId)
	{
		if (not CanRender()) return;
		PushAnyID(Ref, TypeId);
		PushItem(UiItem::ID, [] { ::ImGui::PopID(); });
	}
	WIDGET_EXPORT("void PushID(const ?&in)", PushIDAnyAs);

	static void PushIDIntAs(int Id)
	{
		if (not CanRender()) return;
		::ImGui::PushID(Id);
		PushItem(UiItem::ID, [] { ::ImGui::PopID(); });
	}
	WIDGET_EXPORT("void PushID(int id)", PushIDIntAs);

	static float GetFrameHeightAs() { return HasContext() ? ::ImGui::GetFrameHeight() : 0.0f; }
	WIDGET_EXPORT("float GetFrameHeight()", GetFrameHeightAs);

	static float GetFrameHeightWithSpacingAs() { return HasContext() ? ::ImGui::GetFrameHeightWithSpacing() : 0.0f; }
	WIDGET_EXPORT("float GetFrameHeightWithSpacing()", GetFrameHeightWithSpacingAs);

	static float GetTextLineHeightAs() { return HasContext() ? ::ImGui::GetTextLineHeight() : 0.0f; }
	WIDGET_EXPORT("float GetTextLineHeight()", GetTextLineHeightAs);

	static float GetTextLineHeightWithSpacingAs() { return HasContext() ? ::ImGui::GetTextLineHeightWithSpacing() : 0.0f; }
	WIDGET_EXPORT("float GetTextLineHeightWithSpacing()", GetTextLineHeightWithSpacingAs);

	static float GetScrollMaxXAs() { return CanRender() ? ::ImGui::GetScrollMaxX() : 0.0f; }
	WIDGET_EXPORT("float GetScrollMaxX()", GetScrollMaxXAs);

	static float GetScrollMaxYAs() { return CanRender() ? ::ImGui::GetScrollMaxY() : 0.0f; }
	WIDGET_EXPORT("float GetScrollMaxY()", GetScrollMaxYAs);

	static float GetScrollXAs() { return CanRender() ? ::ImGui::GetScrollX() : 0.0f; }
	WIDGET_EXPORT("float GetScrollX()", GetScrollXAs);

	static float GetScrollYAs() { return CanRender() ? ::ImGui::GetScrollY() : 0.0f; }
	WIDGET_EXPORT("float GetScrollY()", GetScrollYAs);

	static void SetScrollXAs(float X) { if (CanRender()) ::ImGui::SetScrollX(X); }
	WIDGET_EXPORT("void SetScrollX(float x)", SetScrollXAs);

	static void SetScrollYAs(float Y) { if (CanRender()) ::ImGui::SetScrollY(Y); }
	WIDGET_EXPORT("void SetScrollY(float y)", SetScrollYAs);

	static void SetScrollHereXAs(float Ratio) { if (CanRender()) ::ImGui::SetScrollHereX(Ratio); }
	WIDGET_EXPORT("void SetScrollHereX(float center_x_ratio = 0.5f)", SetScrollHereXAs);

	static void SetScrollHereYAs(float Ratio) { if (CanRender()) ::ImGui::SetScrollHereY(Ratio); }
	WIDGET_EXPORT("void SetScrollHereY(float center_y_ratio = 0.5f)", SetScrollHereYAs);

	static void SetScrollFromPosXAs(float LocalX, float Ratio) { if (CanRender()) ::ImGui::SetScrollFromPosX(LocalX, Ratio); }
	WIDGET_EXPORT("void SetScrollFromPosX(float local_x, float center_x_ratio = 0.5f)", SetScrollFromPosXAs);

	static void SetScrollFromPosYAs(float LocalY, float Ratio) { if (CanRender()) ::ImGui::SetScrollFromPosY(LocalY, Ratio); }
	WIDGET_EXPORT("void SetScrollFromPosY(float local_y, float center_y_ratio = 0.5f)", SetScrollFromPosYAs);

	static float WindowContentRegionWidth()
	{
		return CurrentWindow()->ContentRegionRect.GetWidth();
	}

	static ImVec2 WindowContentRegionMin()
	{
		ImGuiWindow* Window = CurrentWindow();
		return Window->ContentRegionRect.Min - Window->Pos;
	}

	static ImVec2 WindowContentRegionMax()
	{
		ImGuiWindow* Window = CurrentWindow();
		return Window->ContentRegionRect.Max - Window->Pos;
	}

	static ImVec2 ContentRegionMax()
	{
		ImGuiWindow* Window = CurrentWindow();
		bool InLayout = Window->DC.CurrentColumns or ::ImGui::GetCurrentContext()->CurrentTable;
		return (InLayout ? Window->WorkRect.Max : Window->ContentRegionRect.Max) - Window->Pos;
	}

	static float GetWindowContentRegionWidthAs()
	{
		if (not CanRender()) return 0.0f;
		return WindowContentRegionWidth();
	}
	WIDGET_EXPORT("float GetWindowContentRegionWidth()", GetWindowContentRegionWidthAs);

	static vec2 GetWindowContentRegionMinAs()
	{
		if (not CanRender()) return {};
		return Vec(WindowContentRegionMin());
	}
	WIDGET_EXPORT("vec2 GetWindowContentRegionMin()", GetWindowContentRegionMinAs);

	static vec2 GetWindowContentRegionMaxAs()
	{
		if (not CanRender()) return {};
		return Vec(WindowContentRegionMax());
	}
	WIDGET_EXPORT("vec2 GetWindowContentRegionMax()", GetWindowContentRegionMaxAs);

	static vec2 GetContentRegionMaxAs()
	{
		if (not CanRender()) return {};
		return Vec(ContentRegionMax());
	}
	WIDGET_EXPORT("vec2 GetContentRegionMax()", GetContentRegionMaxAs);

	static vec2 CalcItemSizeAs(const vec2& Size, float W, float H)
	{
		if (not CanRender()) return Size;
		return Vec(::ImGui::CalcItemSize(Im(Size), W, H));
	}
	WIDGET_EXPORT("vec2 CalcItemSize(const vec2&in size, float w, float h)", CalcItemSizeAs);

	static float GetScaleAs() { return TwinkUiState::UiMgr ? TwinkUiState::UiMgr->UiScale : 1.0f; }
	WIDGET_EXPORT("float GetScale()", GetScaleAs);

	// Text
	/*
	!CompatMeta
	for     UI
	with    void SeparatorText(const string&in label)
	with    void SeparatorTextOpenplanet(const string&in label)
	with    void SetTooltip(const string&in text)
	with    void SetItemTooltip(const string&in text)
	with    void TextAligned(float align_x, float size_x, const string&in text)
	with    void TextWrappedWindow(const string&in text, float new_line_padding = 0, float extra_wrap_size = 0)
	with    void BeginFormattingGroup()
	with    void EndFormattingGroup()
	with    string GetStyleColorName(Col idx)
	with    vec4 HSV(float h, float s, float v)
	with    vec3 ToHSV(float r, float g, float b)
	with    bool IsRendering()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void SeparatorTextAs(const std::u8string& Label) { if (CanRender()) ::ImGui::SeparatorText(Str(Label)); }
	WIDGET_EXPORT("void SeparatorText(const string&in label)", SeparatorTextAs);

	static void SeparatorTextOpenplanetImpl(const char* Label)
	{
		::ImGui::PushStyleColor(ImGuiCol_Text, ::ImGui::GetStyleColorVec4(ImGuiCol_Separator));
		::ImGui::SeparatorText(Label);
		::ImGui::PopStyleColor();
	}

	static void SeparatorTextOpenplanetAs(const std::u8string& Label)
	{
		if (not CanRender()) return;
		SeparatorTextOpenplanetImpl(Str(Label));
	}
	WIDGET_EXPORT("void SeparatorTextOpenplanet(const string&in label)", SeparatorTextOpenplanetAs);

	static void SetTooltipAs(const std::u8string& Text) { if (CanRender()) ::ImGui::SetTooltip("%s", Str(Text)); }
	WIDGET_EXPORT("void SetTooltip(const string&in text)", SetTooltipAs);

	static void SetItemTooltipAs(const std::u8string& Text) { if (CanRender()) ::ImGui::SetItemTooltip("%s", Str(Text)); }
	WIDGET_EXPORT("void SetItemTooltip(const string&in text)", SetItemTooltipAs);

	static void TextAlignedImpl(float AlignX, float SizeX, const char* Begin, const char* End)
	{
		if (SizeX <= 0.0f) SizeX = ::ImGui::GetContentRegionAvail().x;
		float Offset = (SizeX - ::ImGui::CalcTextSize(Begin, End).x) * AlignX;
		if (Offset > 0.0f) ::ImGui::SetCursorPosX(::ImGui::GetCursorPosX() + Offset);
		::ImGui::TextUnformatted(Begin, End);
	}

	static void TextAlignedAs(float AlignX, float SizeX, const std::u8string& Text)
	{
		if (not CanRender()) return;
		const char* Begin = Str(Text);
		TextAlignedImpl(AlignX, SizeX, Begin, Begin + Text.size());
	}
	WIDGET_EXPORT("void TextAligned(float align_x, float size_x, const string&in text)", TextAlignedAs);

	static void TextWrappedWindowImpl(const char* Cursor, const char* End, float NewLinePadding, float ExtraWrapSize)
	{
		ImGuiWindow* Window = CurrentWindow();
		if (Window->SkipItems) return;

		if (Cursor == End)
		{
			::ImGui::NewLine();
			return;
		}

		ImFont* Font = ::ImGui::GetFont();
		float FontSize = ::ImGui::GetFontSize();
		float Left = Window->ContentRegionRect.Min.x - Window->Pos.x;
		float Right = Window->ContentRegionRect.Max.x - Window->Pos.x + ExtraWrapSize;

		bool OwnGroup = not ::ImGui::GetFormatGroup().Active;
		if (OwnGroup) ::ImGui::BeginFormattingGroup();

		bool FirstLine = true;
		while (Cursor < End)
		{
			if (not FirstLine) ::ImGui::SetCursorPosX(Left + NewLinePadding);
			float Avail = ImMax(Right - ::ImGui::GetCursorPosX(), 1.0f);

			const char* LineEnd = Font->CalcWordWrapPosition(FontSize, Cursor, End, Avail);
			const char* NewLine = (const char*)memchr(Cursor, '\n', (size_t)(End - Cursor));
			if (NewLine and NewLine < LineEnd) LineEnd = NewLine;
			if (LineEnd == Cursor and Cursor[0] != '\n')
			{
				unsigned int Char = 0;
				LineEnd = Cursor + ImTextCharFromUtf8(&Char, Cursor, End);
			}

			::ImGui::TextUnformatted(Cursor, LineEnd);
			Cursor = LineEnd;
			if (Cursor < End and Cursor[0] == '\n') Cursor++;
			else while (Cursor < End and Cursor[0] == ' ') Cursor++;
			FirstLine = false;
		}

		if (OwnGroup) ::ImGui::EndFormattingGroup();
	}

	static void TextWrappedWindowAs(const std::u8string& Text, float NewLinePadding, float ExtraWrapSize)
	{
		if (not CanRender()) return;
		const char* Begin = Str(Text);
		TextWrappedWindowImpl(Begin, Begin + Text.size(), NewLinePadding, ExtraWrapSize);
	}
	WIDGET_EXPORT("void TextWrappedWindow(const string&in text, float new_line_padding = 0, float extra_wrap_size = 0)", TextWrappedWindowAs);

	static void BeginFormattingGroupAs()
	{
		if (not CanRender()) return;
		::ImGui::BeginFormattingGroup();
		PushItem(UiItem::FormattingGroup, [] { ::ImGui::EndFormattingGroup(); });
	}
	WIDGET_EXPORT("void BeginFormattingGroup()", BeginFormattingGroupAs);

	static void EndFormattingGroupAs() { if (CanRender()) PopItem(UiItem::FormattingGroup); }
	WIDGET_EXPORT("void EndFormattingGroup()", EndFormattingGroupAs);

	static std::string GetStyleColorNameAs(int Idx)
	{
		if (Idx < 0 or Idx >= ImGuiCol_COUNT)
		{
			Fail("Invalid UI::Col");
			return {};
		}
		return ::ImGui::GetStyleColorName(Idx);
	}
	WIDGET_EXPORT("string GetStyleColorName(Col idx)", GetStyleColorNameAs);

	static vec4 HSVAs(float H, float S, float V)
	{
		float R = 0.0f, G = 0.0f, B = 0.0f;
		::ImGui::ColorConvertHSVtoRGB(H, S, V, R, G, B);
		return { R, G, B, 1.0f };
	}
	WIDGET_EXPORT("vec4 HSV(float h, float s, float v)", HSVAs);

	static vec3 ToHSVAs(float R, float G, float B)
	{
		float H = 0.0f, S = 0.0f, V = 0.0f;
		::ImGui::ColorConvertRGBtoHSV(R, G, B, H, S, V);
		return { H, S, V };
	}
	WIDGET_EXPORT("vec3 ToHSV(float r, float g, float b)", ToHSVAs);

	static bool IsRenderingAs() { return true; }
	WIDGET_EXPORT("bool IsRendering()", IsRenderingAs);

	/*
	!CompatMeta
	for     UI
	with    string CurrentActionMap()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string CurrentActionMapAs()
	{
		TwinkTrackmania& Tm = gTwinkie.TrackmaniaMgr;
		CMwNod* App = Tm.GetApp();
		CMwNod* Port = App ? Tm.ParamGet<CMwNod*>(App, "InputPort") : nullptr;
		return Port ? Trackmania::ToUtf8(Trackmania::ReadNodText(Port, "CurrentActionMap")) : std::string();
	}
	WIDGET_EXPORT("string CurrentActionMap()", CurrentActionMapAs);

	/*
	!CompatMeta
	for     UI
	with    void Markdown(const string&in str)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	struct MarkdownSpan
	{
		std::string Text;
		std::string Url;
		bool Bold = false;
		bool Italic = false;
		bool Code = false;
	};

	static bool IsWordChar(char Char)
	{
		return (Char >= '0' and Char <= '9') or (Char >= 'a' and Char <= 'z') or (Char >= 'A' and Char <= 'Z') or (unsigned char)Char >= 0x80;
	}

	static std::vector<MarkdownSpan> ParseInlineMarkdown(std::string_view Line)
	{
		std::vector<MarkdownSpan> Spans;
		bool Bold = false;
		bool Italic = false;
		MarkdownSpan Current;
		auto Flush = [&]()
		{
			if (not Current.Text.empty()) Spans.push_back(std::move(Current));
			Current = MarkdownSpan();
			Current.Bold = Bold;
			Current.Italic = Italic;
		};

		for (size_t Idx = 0; Idx < Line.size(); Idx++)
		{
			char Char = Line[Idx];
			char Next = Idx + 1 < Line.size() ? Line[Idx + 1] : '\0';
			char Prev = Idx > 0 ? Line[Idx - 1] : '\0';

			if (Char == '\\' and Next != '\0' and std::ispunct((unsigned char)Next))
			{
				Current.Text.push_back(Next);
				Idx++;
				continue;
			}

			if (Char == '`')
			{
				size_t Ticks = Line.find_first_not_of('`', Idx) - Idx;
				if (Idx + Ticks > Line.size()) Ticks = Line.size() - Idx;
				size_t Close = Line.find(Line.substr(Idx, Ticks), Idx + Ticks);
				if (Close != std::string_view::npos)
				{
					Flush();
					MarkdownSpan Code;
					Code.Code = true;
					std::string_view Inner = Line.substr(Idx + Ticks, Close - Idx - Ticks);
					if (Inner.size() >= 2 and Inner.front() == ' ' and Inner.back() == ' ') Inner = Inner.substr(1, Inner.size() - 2);
					Code.Text = Inner;
					Spans.push_back(std::move(Code));
					Idx = Close + Ticks - 1;
					continue;
				}
			}

			if (Char == '[' or (Char == '!' and Next == '['))
			{
				size_t Open = Char == '!' ? Idx + 1 : Idx;
				size_t Middle = Line.find("](", Open);
				size_t Close = Middle == std::string_view::npos ? std::string_view::npos : Line.find(')', Middle + 2);
				if (Close != std::string_view::npos)
				{
					Flush();
					MarkdownSpan Link;
					Link.Bold = Bold;
					Link.Italic = Italic;
					Link.Text = Line.substr(Open + 1, Middle - Open - 1);
					std::string_view Url = Line.substr(Middle + 2, Close - Middle - 2);
					size_t Title = Url.find(' ');
					if (Title != std::string_view::npos) Url = Url.substr(0, Title);
					Link.Url = Url;
					if (Link.Text.empty()) Link.Text = Link.Url;
					Spans.push_back(std::move(Link));
					Idx = Close;
					continue;
				}
			}

			if (Char == '<')
			{
				size_t Close = Line.find('>', Idx);
				std::string_view Inner = Close == std::string_view::npos ? std::string_view() : Line.substr(Idx + 1, Close - Idx - 1);
				if ((Inner.starts_with("http://") or Inner.starts_with("https://")) and Inner.find(' ') == std::string_view::npos)
				{
					Flush();
					MarkdownSpan Link;
					Link.Bold = Bold;
					Link.Italic = Italic;
					Link.Text = Inner;
					Link.Url = Inner;
					Spans.push_back(std::move(Link));
					Idx = Close;
					continue;
				}
			}

			if (Char == '*' or Char == '_')
			{
				bool Double = Next == Char;
				size_t Length = Double ? 2 : 1;
				std::string_view Delimiter = Line.substr(Idx, Length);
				char After = Idx + Length < Line.size() ? Line[Idx + Length] : '\0';
				bool& Flag = Double ? Bold : Italic;
				bool Valid;
				if (Flag) Valid = Prev != ' ' and Prev != '\0' and not (Char == '_' and IsWordChar(After));
				else Valid = After != ' ' and After != '\0' and not (Char == '_' and IsWordChar(Prev)) and Line.find(Delimiter, Idx + Length + 1) != std::string_view::npos;
				if (Valid)
				{
					Flag = not Flag;
					Flush();
					Idx += Length - 1;
					continue;
				}
			}

			Current.Text.push_back(Char);
		}
		Flush();
		return Spans;
	}

	static void RenderInlineMarkdown(std::string_view Line)
	{
		ImGuiWindow* Window = ::ImGui::GetCurrentWindow();
		if (Window->SkipItems) return;

		std::vector<MarkdownSpan> Spans = ParseInlineMarkdown(Line);
		ImDrawList* DrawList = Window->DrawList;
		const ImGuiStyle& Style = ::ImGui::GetStyle();
		ImFont* BoldFont = ScriptFont::GetDefaultBold()->Get();
		ImFont* MonoFont = ScriptFont::GetDefaultMono()->Get();

		ImVec2 Start = ::ImGui::GetCursorScreenPos();
		float WrapRight = Start.x + (std::max)(::ImGui::GetContentRegionAvail().x, 1.0f);
		float LineHeight = ::ImGui::GetTextLineHeight();
		ImVec2 Pos = Start;
		float MaxX = Start.x;
		bool WindowHovered = ::ImGui::IsWindowHovered();

		for (const MarkdownSpan& Span : Spans)
		{
			ImFont* Font = Span.Code ? MonoFont : Span.Bold ? BoldFont : nullptr;
			bool FakeBold = Span.Bold and not Span.Code and not Font;
			if (Font) ::ImGui::PushFont(Font, 0.0f);

			bool IsLink = not Span.Url.empty();
			ImU32 Color = ::ImGui::GetColorU32(IsLink ? ImGuiCol_TextLink : ImGuiCol_Text);
			float Ascent = ::ImGui::GetTextLineHeight();

			std::string_view Text = Span.Text;
			size_t Idx = 0;
			while (Idx < Text.size())
			{
				size_t WordEnd = Text.find(' ', Idx);
				if (WordEnd == std::string_view::npos) WordEnd = Text.size();
				size_t SpaceEnd = Text.find_first_not_of(' ', WordEnd);
				if (SpaceEnd == std::string_view::npos) SpaceEnd = Text.size();

				const char* WordBegin = Text.data() + Idx;
				const char* WordStop = Text.data() + WordEnd;
				const char* SpacesStop = Text.data() + SpaceEnd;
				float WordWidth = ::ImGui::CalcTextSize(WordBegin, WordStop).x;
				float TotalWidth = ::ImGui::CalcTextSize(WordBegin, SpacesStop).x;

				if (Pos.x > Start.x and Pos.x + WordWidth > WrapRight)
				{
					Pos.x = Start.x;
					Pos.y += LineHeight;
					if (WordBegin == WordStop)
					{
						Idx = SpaceEnd;
						continue;
					}
				}

				ImVec2 Min = Pos;
				ImVec2 Max(Pos.x + (Span.Code ? TotalWidth : WordWidth), Pos.y + Ascent);
				if (Span.Code) DrawList->AddRectFilled(ImVec2(Min.x - 1.0f, Min.y), ImVec2(Max.x + 1.0f, Max.y), ::ImGui::GetColorU32(ImGuiCol_FrameBg), Style.FrameRounding * 0.5f);

				int VtxStart = DrawList->VtxBuffer.Size;
				DrawList->AddText(Pos, Color, WordBegin, SpacesStop);
				if (FakeBold) DrawList->AddText(ImVec2(Pos.x + 1.0f, Pos.y), Color, WordBegin, SpacesStop);
				if (Span.Italic)
				{
					float Baseline = Pos.y + Ascent;
					for (int Vtx = VtxStart; Vtx < DrawList->VtxBuffer.Size; Vtx++) DrawList->VtxBuffer[Vtx].pos.x += (Baseline - DrawList->VtxBuffer[Vtx].pos.y) * 0.2f;
				}

				if (IsLink and WordBegin != WordStop)
				{
					bool Hovered = WindowHovered and ::ImGui::IsMouseHoveringRect(Min, Max);
					if (Hovered)
					{
						DrawList->AddLine(ImVec2(Min.x, Max.y - 1.0f), ImVec2(Max.x, Max.y - 1.0f), Color);
						::ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
						::ImGui::SetTooltip("%s", Span.Url.c_str());
						if (::ImGui::IsMouseClicked(ImGuiMouseButton_Left))
						{
							ImGuiPlatformIO& Platform = ::ImGui::GetPlatformIO();
							if (Platform.Platform_OpenInShellFn) Platform.Platform_OpenInShellFn(::ImGui::GetCurrentContext(), Span.Url.c_str());
						}
					}
				}

				Pos.x += TotalWidth;
				MaxX = (std::max)(MaxX, Pos.x);
				Idx = SpaceEnd;
			}

			if (Font) ::ImGui::PopFont();
		}

		ImRect Bounds(Start, ImVec2((std::max)(MaxX, Start.x), Pos.y + LineHeight));
		::ImGui::ItemSize(Bounds);
		::ImGui::ItemAdd(Bounds, 0);
	}

	static void MarkdownWrapped(std::string_view Line)
	{
		RenderInlineMarkdown(Line);
	}

	static void RenderMarkdownLine(std::string_view Line, bool& InCode)
	{
		size_t Leading = Line.find_first_not_of(' ');
		std::string_view Trimmed = Leading == std::string_view::npos ? std::string_view() : Line.substr(Leading);

		if (Trimmed.starts_with("```"))
		{
			InCode = not InCode;
			return;
		}

		if (InCode)
		{
			::ImGui::PushStyleColor(ImGuiCol_Text, ::ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
			::ImGui::TextUnformatted(Line.data(), Line.data() + Line.size());
			::ImGui::PopStyleColor();
			return;
		}

		if (Trimmed.empty())
		{
			::ImGui::Spacing();
			return;
		}

		if (Trimmed == "---" or Trimmed == "***" or Trimmed == "___")
		{
			::ImGui::Separator();
			return;
		}

		size_t Hashes = 0;
		while (Hashes < Trimmed.size() and Trimmed[Hashes] == '#') Hashes++;
		if (Hashes > 0 and Hashes <= 6 and Hashes < Trimmed.size() and Trimmed[Hashes] == ' ')
		{
			static constexpr float HeadingScales[] = { 1.6f, 1.4f, 1.2f, 1.1f, 1.0f, 1.0f };
			::ImGui::PushFont(nullptr, ::ImGui::GetCurrentContext()->FontSizeBase * HeadingScales[Hashes - 1]);
			MarkdownWrapped(Trimmed.substr(Hashes + 1));
			::ImGui::PopFont();
			if (Hashes <= 2) ::ImGui::Separator();
			return;
		}

		float IndentWidth = (float)(Leading / 2) * ::ImGui::GetStyle().IndentSpacing;
		if (IndentWidth > 0.0f) ::ImGui::Indent(IndentWidth);

		size_t Digits = 0;
		while (Digits < Trimmed.size() and Trimmed[Digits] >= '0' and Trimmed[Digits] <= '9') Digits++;

		if (Trimmed.size() >= 2 and (Trimmed[0] == '-' or Trimmed[0] == '*' or Trimmed[0] == '+') and Trimmed[1] == ' ')
		{
			::ImGui::Bullet();
			MarkdownWrapped(Trimmed.substr(2));
		}
		else if (Digits > 0 and Digits + 1 < Trimmed.size() and Trimmed[Digits] == '.' and Trimmed[Digits + 1] == ' ')
		{
			::ImGui::Text("%.*s", (int)(Digits + 1), Trimmed.data());
			::ImGui::SameLine();
			MarkdownWrapped(Trimmed.substr(Digits + 2));
		}
		else if (Trimmed[0] == '>')
		{
			std::string_view Quote = Trimmed.substr(1);
			if (not Quote.empty() and Quote[0] == ' ') Quote.remove_prefix(1);
			::ImGui::Indent();
			::ImGui::PushStyleColor(ImGuiCol_Text, ::ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
			MarkdownWrapped(Quote);
			::ImGui::PopStyleColor();
			::ImGui::Unindent();
		}
		else
		{
			MarkdownWrapped(Trimmed);
		}

		if (IndentWidth > 0.0f) ::ImGui::Unindent(IndentWidth);
	}

	static void RenderMarkdown(std::string_view All)
	{
		bool InCode = false;
		size_t Start = 0;
		while (Start <= All.size())
		{
			size_t End = All.find('\n', Start);
			if (End == std::string_view::npos) End = All.size();
			std::string_view Line = All.substr(Start, End - Start);
			if (not Line.empty() and Line.back() == '\r') Line.remove_suffix(1);
			RenderMarkdownLine(Line, InCode);
			Start = End + 1;
		}
	}

	static void MarkdownAs(const std::u8string& Text)
	{
		if (not CanRender()) return;
		RenderMarkdown(std::string_view(Str(Text), Text.size()));
	}
	WIDGET_EXPORT("void Markdown(const string&in str)", MarkdownAs);

	// Notifications
	/*
	!CompatMeta
	for     UI
	with    void ShowNotification(const string&in text, int time = 5000)
	with    void ShowNotification(const string&in header, const string&in text, int time = 5000)
	with    void ShowNotification(const string&in header, const string&in text, const vec4&in colBackground, int time = 5000)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void ShowNotificationAs(const std::u8string& Header, int Time) { ::ShowNotification(Str(Header), Time); }
	WIDGET_EXPORT("void ShowNotification(const string&in text, int time = 5000)", ShowNotificationAs);

	static void ShowNotificationHeaderAs(const std::u8string& Header, const std::u8string& Text, int Time) { ::ShowNotification(Str(Header), Str(Text), Time); }
	WIDGET_EXPORT("void ShowNotification(const string&in header, const string&in text, int time = 5000)", ShowNotificationHeaderAs);

	static void ShowNotificationColoredAs(const std::u8string& Header, const std::u8string& Text, const vec4& Background, int Time) { ::ShowNotification(Str(Header), Str(Text), Im(Background), Time); }
	WIDGET_EXPORT("void ShowNotification(const string&in header, const string&in text, const vec4&in colBackground, int time = 5000)", ShowNotificationColoredAs);

	// Drags, sliders and inputs
	template<typename T> struct DataType;
	template<> struct DataType<int32_t> { static constexpr ImGuiDataType Value = ImGuiDataType_S32; };
	template<> struct DataType<uint32_t> { static constexpr ImGuiDataType Value = ImGuiDataType_U32; };
	template<> struct DataType<int64_t> { static constexpr ImGuiDataType Value = ImGuiDataType_S64; };
	template<> struct DataType<uint64_t> { static constexpr ImGuiDataType Value = ImGuiDataType_U64; };
	template<> struct DataType<float> { static constexpr ImGuiDataType Value = ImGuiDataType_Float; };
	template<> struct DataType<double> { static constexpr ImGuiDataType Value = ImGuiDataType_Double; };

	template<typename T>
	static std::string FormatFor(const std::u8string& Format)
	{
		std::string Result = Str(Format);
		std::string_view Replacement;
		if constexpr (std::is_same_v<T, int64_t>) Replacement = "%lld";
		else if constexpr (std::is_same_v<T, uint64_t>) Replacement = "%llu";
		else if constexpr (std::is_same_v<T, uint32_t>) Replacement = "%u";

		size_t Pos = Replacement.empty() ? std::string::npos : Result.find("%d");
		if (Pos != std::string::npos) Result.replace(Pos, 2, Replacement);
		return Result;
	}

	template<typename T>
	static void ClampSliderRange(T& Min, T& Max)
	{
		const T Low = std::numeric_limits<T>::lowest() / 2;
		const T High = (std::numeric_limits<T>::max)() / 2;
		Min = std::clamp(Min, Low, High);
		Max = std::clamp(Max, Low, High);
	}

	static int SliderFlags(int Flags) { return Flags & ~(int)ImGuiSliderFlags_InvalidMask_; }

	static int ScalarInputFlags(int Flags)
	{
		return Flags & ~((int)ImGuiInputTextFlags_CallbackCompletion | (int)ImGuiInputTextFlags_CallbackHistory | (int)ImGuiInputTextFlags_CallbackAlways | (int)ImGuiInputTextFlags_CallbackCharFilter | (int)ImGuiInputTextFlags_CallbackEdit | (int)ImGuiInputTextFlags_CallbackResize | (int)ImGuiInputTextFlags_Multiline);
	}

	template<typename T>
	static T DragAs(const std::u8string& Label, T Num, float Speed, T Min, T Max, const std::u8string& Format, int Flags)
	{
		if (not CanRender()) return Num;
		std::string Fmt = FormatFor<T>(Format);
		::ImGui::DragScalar(Str(Label), DataType<T>::Value, &Num, Speed, &Min, &Max, Fmt.c_str(), SliderFlags(Flags));
		return Num;
	}

	template<typename T>
	static T SliderAs(const std::u8string& Label, T Num, T Min, T Max, const std::u8string& Format, int Flags)
	{
		if (not CanRender()) return Num;
		ClampSliderRange(Min, Max);
		std::string Fmt = FormatFor<T>(Format);
		::ImGui::SliderScalar(Str(Label), DataType<T>::Value, &Num, &Min, &Max, Fmt.c_str(), SliderFlags(Flags));
		return Num;
	}

	template<typename T>
	static T VSliderAs(const std::u8string& Label, const vec2& Size, T Num, T Min, T Max, const std::u8string& Format, int Flags)
	{
		if (not CanRender()) return Num;
		ClampSliderRange(Min, Max);
		std::string Fmt = FormatFor<T>(Format);
		::ImGui::VSliderScalar(Str(Label), Im(Size), DataType<T>::Value, &Num, &Min, &Max, Fmt.c_str(), SliderFlags(Flags));
		return Num;
	}

	template<typename T>
	static T InputStepAs(const std::u8string& Label, T Num, T Step, T StepFast, const std::u8string& Format, int Flags)
	{
		if (not CanRender()) return Num;
		std::string Fmt = FormatFor<T>(Format);
		::ImGui::InputScalar(Str(Label), DataType<T>::Value, &Num, Step > 0 ? &Step : nullptr, StepFast > 0 ? &StepFast : nullptr, Fmt.c_str(), ScalarInputFlags(Flags));
		return Num;
	}

	template<typename T>
	static T InputIntegerAs(const std::u8string& Label, T Num, T Step)
	{
		if (not CanRender()) return Num;
		T StepFast = (T)(Step * 100);
		::ImGui::InputScalar(Str(Label), DataType<T>::Value, &Num, Step > 0 ? &Step : nullptr, Step > 0 ? &StepFast : nullptr);
		return Num;
	}

	template<typename V>
	static V DragFloatNAs(const std::u8string& Label, const V& Value, float Speed, float Min, float Max, const std::u8string& Format, int Flags)
	{
		V Result = Value;
		if (CanRender()) ::ImGui::DragScalarN(Str(Label), ImGuiDataType_Float, &Result.x, (int)(sizeof(V) / sizeof(float)), Speed, &Min, &Max, Str(Format), SliderFlags(Flags));
		return Result;
	}

	template<typename V>
	static V SliderFloatNAs(const std::u8string& Label, const V& Value, float Min, float Max, const std::u8string& Format, int Flags)
	{
		V Result = Value;
		if (not CanRender()) return Result;
		ClampSliderRange(Min, Max);
		::ImGui::SliderScalarN(Str(Label), ImGuiDataType_Float, &Result.x, (int)(sizeof(V) / sizeof(float)), &Min, &Max, Str(Format), SliderFlags(Flags));
		return Result;
	}

	template<typename V>
	static V InputFloatNAs(const std::u8string& Label, const V& Value, const std::u8string& Format, int Flags)
	{
		V Result = Value;
		if (CanRender()) ::ImGui::InputScalarN(Str(Label), ImGuiDataType_Float, &Result.x, (int)(sizeof(V) / sizeof(float)), nullptr, nullptr, Str(Format), ScalarInputFlags(Flags));
		return Result;
	}

	/*
	!CompatMeta
	for     UI
	with    double DragDouble(const string&in label, double num, float speed = 1.0f, double min = 0, double max = 0, const string&in format = "%.3f", int flags = UI::SliderFlags::None)
	with    float DragFloat(const string&in label, float num, float speed = 1.0f, float min = 0, float max = 0, const string&in format = "%.3f", int flags = UI::SliderFlags::None)
	with    int DragInt(const string&in label, int num, float speed = 1.0f, int min = 0, int max = 0, const string&in format = "%d", int flags = UI::SliderFlags::None)
	with    int64 DragInt64(const string&in label, int64 num, float speed = 1.0f, int64 min = 0, int64 max = 0, const string&in format = "%d", int flags = UI::SliderFlags::None)
	with    uint DragUint(const string&in label, uint num, float speed = 1.0f, uint min = 0, uint max = 0, const string&in format = "%d", int flags = UI::SliderFlags::None)
	with    uint64 DragUint64(const string&in label, uint64 num, float speed = 1.0f, uint64 min = 0, uint64 max = 0, const string&in format = "%d", int flags = UI::SliderFlags::None)
	with    vec2 DragFloat2(const string&in label, const vec2&in v, float speed = 1.0f, float min = 0, float max = 0, const string&in format = "%.3f", int flags = UI::SliderFlags::None)
	with    vec3 DragFloat3(const string&in label, const vec3&in v, float speed = 1.0f, float min = 0, float max = 0, const string&in format = "%.3f", int flags = UI::SliderFlags::None)
	with    vec4 DragFloat4(const string&in label, const vec4&in v, float speed = 1.0f, float min = 0, float max = 0, const string&in format = "%.3f", int flags = UI::SliderFlags::None)
	with    double SliderDouble(const string&in label, double num, double min, double max, const string&in format = "%.3f", int flags = UI::SliderFlags::None)
	with    float SliderFloat(const string&in label, float num, float min, float max, const string&in format = "%.3f", int flags = UI::SliderFlags::None)
	with    int SliderInt(const string&in label, int num, int min, int max, const string&in format = "%d", int flags = UI::SliderFlags::None)
	with    int64 SliderInt64(const string&in label, int64 num, int64 min, int64 max, const string&in format = "%lld", int flags = UI::SliderFlags::None)
	with    uint SliderUint(const string&in label, uint num, uint min, uint max, const string&in format = "%u", int flags = UI::SliderFlags::None)
	with    uint64 SliderUint64(const string&in label, uint64 num, uint64 min, uint64 max, const string&in format = "%llu", int flags = UI::SliderFlags::None)
	with    vec2 SliderFloat2(const string&in label, const vec2&in v, float min, float max, const string&in format = "%.3f", int flags = UI::SliderFlags::None)
	with    vec3 SliderFloat3(const string&in label, const vec3&in v, float min, float max, const string&in format = "%.3f", int flags = UI::SliderFlags::None)
	with    vec4 SliderFloat4(const string&in label, const vec4&in v, float min, float max, const string&in format = "%.3f", int flags = UI::SliderFlags::None)
	with    double VSliderDouble(const string&in label, const vec2&in size, double num, double min, double max, const string&in format = "%.3f", int flags = UI::SliderFlags::None)
	with    float VSliderFloat(const string&in label, const vec2&in size, float num, float min, float max, const string&in format = "%.3f", int flags = UI::SliderFlags::None)
	with    int VSliderInt(const string&in label, const vec2&in size, int num, int min, int max, const string&in format = "%d", int flags = UI::SliderFlags::None)
	with    int64 VSliderInt64(const string&in label, const vec2&in size, int64 num, int64 min, int64 max, const string&in format = "%lld", int flags = UI::SliderFlags::None)
	with    uint VSliderUint(const string&in label, const vec2&in size, uint num, uint min, uint max, const string&in format = "%u", int flags = UI::SliderFlags::None)
	with    uint64 VSliderUint64(const string&in label, const vec2&in size, uint64 num, uint64 min, uint64 max, const string&in format = "%llu", int flags = UI::SliderFlags::None)
	with    double InputDouble(const string&in label, double num, double step = 1.0, double step_fast = 1.0, const string&in format = "%.3f", InputTextFlags flags = UI::InputTextFlags::None)
	with    float InputFloat(const string&in label, float num, float step = 1.0f, float step_fast = 1.0f, const string&in format = "%.3f", InputTextFlags flags = UI::InputTextFlags::None)
	with    int InputInt(const string&in label, int num, int step = 1)
	with    int64 InputInt64(const string&in label, int64 num, int64 step = 1)
	with    uint InputUint(const string&in label, uint num, uint step = 1)
	with    uint64 InputUint(const string&in label, uint64 num, uint64 step = 1)
	with    vec2 InputFloat2(const string&in label, const vec2&in v, const string&in format = "%.3f", InputTextFlags flags = UI::InputTextFlags::None)
	with    vec3 InputFloat3(const string&in label, const vec3&in v, const string&in format = "%.3f", InputTextFlags flags = UI::InputTextFlags::None)
	with    vec4 InputFloat4(const string&in label, const vec4&in v, const string&in format = "%.3f", InputTextFlags flags = UI::InputTextFlags::None)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	WIDGET_EXPORT("double DragDouble(const string&in label, double num, float speed = 1.0f, double min = 0, double max = 0, const string&in format = \"%.3f\", int flags = UI::SliderFlags::None)", DragAs<double>);
	WIDGET_EXPORT("float DragFloat(const string&in label, float num, float speed = 1.0f, float min = 0, float max = 0, const string&in format = \"%.3f\", int flags = UI::SliderFlags::None)", DragAs<float>);
	WIDGET_EXPORT("int DragInt(const string&in label, int num, float speed = 1.0f, int min = 0, int max = 0, const string&in format = \"%d\", int flags = UI::SliderFlags::None)", DragAs<int32_t>);
	WIDGET_EXPORT("int64 DragInt64(const string&in label, int64 num, float speed = 1.0f, int64 min = 0, int64 max = 0, const string&in format = \"%d\", int flags = UI::SliderFlags::None)", DragAs<int64_t>);
	WIDGET_EXPORT("uint DragUint(const string&in label, uint num, float speed = 1.0f, uint min = 0, uint max = 0, const string&in format = \"%d\", int flags = UI::SliderFlags::None)", DragAs<uint32_t>);
	WIDGET_EXPORT("uint64 DragUint64(const string&in label, uint64 num, float speed = 1.0f, uint64 min = 0, uint64 max = 0, const string&in format = \"%d\", int flags = UI::SliderFlags::None)", DragAs<uint64_t>);
	WIDGET_EXPORT("vec2 DragFloat2(const string&in label, const vec2&in v, float speed = 1.0f, float min = 0, float max = 0, const string&in format = \"%.3f\", int flags = UI::SliderFlags::None)", DragFloatNAs<vec2>);
	WIDGET_EXPORT("vec3 DragFloat3(const string&in label, const vec3&in v, float speed = 1.0f, float min = 0, float max = 0, const string&in format = \"%.3f\", int flags = UI::SliderFlags::None)", DragFloatNAs<vec3>);
	WIDGET_EXPORT("vec4 DragFloat4(const string&in label, const vec4&in v, float speed = 1.0f, float min = 0, float max = 0, const string&in format = \"%.3f\", int flags = UI::SliderFlags::None)", DragFloatNAs<vec4>);

	WIDGET_EXPORT("double SliderDouble(const string&in label, double num, double min, double max, const string&in format = \"%.3f\", int flags = UI::SliderFlags::None)", SliderAs<double>);
	WIDGET_EXPORT("float SliderFloat(const string&in label, float num, float min, float max, const string&in format = \"%.3f\", int flags = UI::SliderFlags::None)", SliderAs<float>);
	WIDGET_EXPORT("int SliderInt(const string&in label, int num, int min, int max, const string&in format = \"%d\", int flags = UI::SliderFlags::None)", SliderAs<int32_t>);
	WIDGET_EXPORT("int64 SliderInt64(const string&in label, int64 num, int64 min, int64 max, const string&in format = \"%lld\", int flags = UI::SliderFlags::None)", SliderAs<int64_t>);
	WIDGET_EXPORT("uint SliderUint(const string&in label, uint num, uint min, uint max, const string&in format = \"%u\", int flags = UI::SliderFlags::None)", SliderAs<uint32_t>);
	WIDGET_EXPORT("uint64 SliderUint64(const string&in label, uint64 num, uint64 min, uint64 max, const string&in format = \"%llu\", int flags = UI::SliderFlags::None)", SliderAs<uint64_t>);
	WIDGET_EXPORT("vec2 SliderFloat2(const string&in label, const vec2&in v, float min, float max, const string&in format = \"%.3f\", int flags = UI::SliderFlags::None)", SliderFloatNAs<vec2>);
	WIDGET_EXPORT("vec3 SliderFloat3(const string&in label, const vec3&in v, float min, float max, const string&in format = \"%.3f\", int flags = UI::SliderFlags::None)", SliderFloatNAs<vec3>);
	WIDGET_EXPORT("vec4 SliderFloat4(const string&in label, const vec4&in v, float min, float max, const string&in format = \"%.3f\", int flags = UI::SliderFlags::None)", SliderFloatNAs<vec4>);

	WIDGET_EXPORT("double VSliderDouble(const string&in label, const vec2&in size, double num, double min, double max, const string&in format = \"%.3f\", int flags = UI::SliderFlags::None)", VSliderAs<double>);
	WIDGET_EXPORT("float VSliderFloat(const string&in label, const vec2&in size, float num, float min, float max, const string&in format = \"%.3f\", int flags = UI::SliderFlags::None)", VSliderAs<float>);
	WIDGET_EXPORT("int VSliderInt(const string&in label, const vec2&in size, int num, int min, int max, const string&in format = \"%d\", int flags = UI::SliderFlags::None)", VSliderAs<int32_t>);
	WIDGET_EXPORT("int64 VSliderInt64(const string&in label, const vec2&in size, int64 num, int64 min, int64 max, const string&in format = \"%lld\", int flags = UI::SliderFlags::None)", VSliderAs<int64_t>);
	WIDGET_EXPORT("uint VSliderUint(const string&in label, const vec2&in size, uint num, uint min, uint max, const string&in format = \"%u\", int flags = UI::SliderFlags::None)", VSliderAs<uint32_t>);
	WIDGET_EXPORT("uint64 VSliderUint64(const string&in label, const vec2&in size, uint64 num, uint64 min, uint64 max, const string&in format = \"%llu\", int flags = UI::SliderFlags::None)", VSliderAs<uint64_t>);

	WIDGET_EXPORT("double InputDouble(const string&in label, double num, double step = 1.0, double step_fast = 1.0, const string&in format = \"%.3f\", InputTextFlags flags = UI::InputTextFlags::None)", InputStepAs<double>);
	WIDGET_EXPORT("float InputFloat(const string&in label, float num, float step = 1.0f, float step_fast = 1.0f, const string&in format = \"%.3f\", InputTextFlags flags = UI::InputTextFlags::None)", InputStepAs<float>);
	WIDGET_EXPORT("int InputInt(const string&in label, int num, int step = 1)", InputIntegerAs<int32_t>);
	WIDGET_EXPORT("int64 InputInt64(const string&in label, int64 num, int64 step = 1)", InputIntegerAs<int64_t>);
	WIDGET_EXPORT("uint InputUint(const string&in label, uint num, uint step = 1)", InputIntegerAs<uint32_t>);
	WIDGET_EXPORT("uint64 InputUint(const string&in label, uint64 num, uint64 step = 1)", InputIntegerAs<uint64_t>);
	WIDGET_EXPORT("vec2 InputFloat2(const string&in label, const vec2&in v, const string&in format = \"%.3f\", InputTextFlags flags = UI::InputTextFlags::None)", InputFloatNAs<vec2>);
	WIDGET_EXPORT("vec3 InputFloat3(const string&in label, const vec3&in v, const string&in format = \"%.3f\", InputTextFlags flags = UI::InputTextFlags::None)", InputFloatNAs<vec3>);
	WIDGET_EXPORT("vec4 InputFloat4(const string&in label, const vec4&in v, const string&in format = \"%.3f\", InputTextFlags flags = UI::InputTextFlags::None)", InputFloatNAs<vec4>);

	// Text input
	/*
	!CompatMeta
	for     UI
	with    void InputTextCallback(InputTextCallbackData@ data)
	with    void NodTreeMemberCallback(CMwNod@ nod, Reflection::MwMemberInfo@ info)
	being   funcdef
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	using InputTextForward = std::function<void(ImGuiInputTextCallbackData*)>;

	struct InputTextUserData
	{
		std::string* Buffer;
		const InputTextForward* Callback;
	};

	static int InputTextCallbackFn(ImGuiInputTextCallbackData* Data)
	{
		auto User = (InputTextUserData*)Data->UserData;
		if (Data->EventFlag == ImGuiInputTextFlags_CallbackResize)
		{
			User->Buffer->resize((size_t)Data->BufTextLen);
			Data->Buf = User->Buffer->data();
			return 0;
		}

		if (*User->Callback) (*User->Callback)(Data);
		return 0;
	}

	static std::string InputTextCore(const char* Label, const std::string& Text, bool& Edited, int Flags, const InputTextForward& Callback, const ImVec2* MultilineSize)
	{
		std::string Buffer = Text;
		InputTextUserData User{ &Buffer, &Callback };
		int UseFlags = (Flags | ImGuiInputTextFlags_CallbackResize) & ~(int)ImGuiInputTextFlags_Multiline;
		if (MultilineSize)
		{
			UseFlags &= ~(int)ImGuiInputTextFlags_CallbackHistory;
			if (UseFlags & ImGuiInputTextFlags_AllowTabInput) UseFlags &= ~(int)ImGuiInputTextFlags_CallbackCompletion;
			Edited = ::ImGui::InputTextMultiline(Label, Buffer.data(), Buffer.capacity() + 1, *MultilineSize, UseFlags, InputTextCallbackFn, &User);
		}
		else
		{
			Edited = ::ImGui::InputText(Label, Buffer.data(), Buffer.capacity() + 1, UseFlags, InputTextCallbackFn, &User);
		}
		return std::string(Buffer.c_str(), strlen(Buffer.c_str()));
	}

	static std::string InputTextImpl(const std::u8string& Label, const std::u8string& Text, bool* Changed, int Flags, asIScriptFunction* Callback, const ImVec2* MultilineSize)
	{
		std::string Result(Str(Text), Text.size());
		bool Edited = false;

		if (CanRender())
		{
			InputTextForward Forward;
			if (Callback) Forward = [Callback](ImGuiInputTextCallbackData* Data) { CallScriptFunction(Callback, [Data](asIScriptContext* Ctx) { Ctx->SetArgObject(0, Data); }); };
			Result = InputTextCore(Str(Label), Result, Edited, Flags, Forward, MultilineSize);
		}

		if (Callback) Callback->Release();
		if (Changed) *Changed = Edited;
		return Result;
	}

	/*
	!CompatMeta
	for     UI
	with    string InputText(const string&in label, string str, int flags = UI::InputTextFlags::None, InputTextCallback@ callback = null)
	with    string InputText(const string&in label, string str, bool&out changed, int flags = UI::InputTextFlags::None, InputTextCallback@ callback = null)
	with    string InputTextMultiline(const string&in label, string str, const vec2&in size = vec2(0, 0), InputTextFlags flags = UI::InputTextFlags::None, InputTextCallback@ callback = null)
	with    string InputTextMultiline(const string&in label, string str, bool&out changed, const vec2&in size = vec2(0, 0), InputTextFlags flags = UI::InputTextFlags::None, InputTextCallback@ callback = null)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string InputTextAs(const std::u8string& Label, const std::u8string& Text, int Flags, asIScriptFunction* Callback)
	{
		return InputTextImpl(Label, Text, nullptr, Flags, Callback, nullptr);
	}
	WIDGET_EXPORT("string InputText(const string&in label, const string&in str, int flags = UI::InputTextFlags::None, InputTextCallback@ callback = null)", InputTextAs);

	static std::string InputTextChangedAs(const std::u8string& Label, const std::u8string& Text, bool* Changed, int Flags, asIScriptFunction* Callback)
	{
		return InputTextImpl(Label, Text, Changed, Flags, Callback, nullptr);
	}
	WIDGET_EXPORT("string InputText(const string&in label, const string&in str, bool&out changed, int flags = UI::InputTextFlags::None, InputTextCallback@ callback = null)", InputTextChangedAs);

	static std::string InputTextMultilineAs(const std::u8string& Label, const std::u8string& Text, const vec2& Size, int Flags, asIScriptFunction* Callback)
	{
		ImVec2 MultilineSize = Im(Size);
		return InputTextImpl(Label, Text, nullptr, Flags, Callback, &MultilineSize);
	}
	WIDGET_EXPORT("string InputTextMultiline(const string&in label, const string&in str, const vec2&in size = vec2(0, 0), InputTextFlags flags = UI::InputTextFlags::None, InputTextCallback@ callback = null)", InputTextMultilineAs);

	static std::string InputTextMultilineChangedAs(const std::u8string& Label, const std::u8string& Text, bool* Changed, const vec2& Size, int Flags, asIScriptFunction* Callback)
	{
		ImVec2 MultilineSize = Im(Size);
		return InputTextImpl(Label, Text, Changed, Flags, Callback, &MultilineSize);
	}
	WIDGET_EXPORT("string InputTextMultiline(const string&in label, const string&in str, bool&out changed, const vec2&in size = vec2(0, 0), InputTextFlags flags = UI::InputTextFlags::None, InputTextCallback@ callback = null)", InputTextMultilineChangedAs);

	/*
	!CompatMeta
	for     UI
	with    string get_Text()
	with    void set_Text(const string&in text)
	with    void DeleteChars(int pos, int bytes_count)
	with    void InsertChars(int pos, const string&in text)
	with    void SelectAll()
	with    void ClearSelection()
	with    bool HasSelection()
	being   method
	of      InputTextCallbackData
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string CallbackData_GetText(ImGuiInputTextCallbackData* Self)
	{
		return Self->Buf ? std::string(Self->Buf, (size_t)Self->BufTextLen) : std::string();
	}
	WIDGET_METHOD("InputTextCallbackData", "string get_Text() property", CallbackData_GetText);

	static void CallbackData_SetText(const std::u8string& Text, ImGuiInputTextCallbackData* Self)
	{
		if (not Self->Buf)
		{
			Fail("The text can't be changed during this callback event");
			return;
		}
		Self->DeleteChars(0, Self->BufTextLen);
		Self->InsertChars(0, Str(Text), Str(Text) + Text.size());
	}
	WIDGET_METHOD("InputTextCallbackData", "void set_Text(const string&in text) property", CallbackData_SetText);

	static void CallbackData_DeleteChars(int Pos, int Count, ImGuiInputTextCallbackData* Self)
	{
		if (not Self->Buf or Pos < 0 or Count < 0 or Pos + Count > Self->BufTextLen)
		{
			Fail("DeleteChars is out of range");
			return;
		}
		Self->DeleteChars(Pos, Count);
	}
	WIDGET_METHOD("InputTextCallbackData", "void DeleteChars(int pos, int bytes_count)", CallbackData_DeleteChars);

	static void CallbackData_InsertChars(int Pos, const std::u8string& Text, ImGuiInputTextCallbackData* Self)
	{
		if (not Self->Buf or Pos < 0 or Pos > Self->BufTextLen)
		{
			Fail("InsertChars is out of range");
			return;
		}
		Self->InsertChars(Pos, Str(Text), Str(Text) + Text.size());
	}
	WIDGET_METHOD("InputTextCallbackData", "void InsertChars(int pos, const string&in text)", CallbackData_InsertChars);

	static void CallbackData_SelectAll(ImGuiInputTextCallbackData* Self) { Self->SelectAll(); }
	WIDGET_METHOD("InputTextCallbackData", "void SelectAll()", CallbackData_SelectAll);

	static void CallbackData_ClearSelection(ImGuiInputTextCallbackData* Self) { Self->ClearSelection(); }
	WIDGET_METHOD("InputTextCallbackData", "void ClearSelection()", CallbackData_ClearSelection);

	static bool CallbackData_HasSelection(ImGuiInputTextCallbackData* Self) { return Self->HasSelection(); }
	WIDGET_METHOD("InputTextCallbackData", "bool HasSelection()", CallbackData_HasSelection);

	/*
	!CompatMeta
	for     UI
	with    UI::InputTextFlags EventFlag
	with    UI::InputTextFlags Flags
	with    uint EventChar
	with    UI::Key EventKey
	with    int TextLength
	with    int CursorPos
	with    int SelectionStart
	with    int SelectionEnd
	being   prop
	of      InputTextCallbackData
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	WIDGET_PROP("InputTextCallbackData", "InputTextFlags EventFlag", asOFFSET(ImGuiInputTextCallbackData, EventFlag));
	WIDGET_PROP("InputTextCallbackData", "InputTextFlags Flags", asOFFSET(ImGuiInputTextCallbackData, Flags));
	WIDGET_PROP("InputTextCallbackData", "Key EventKey", asOFFSET(ImGuiInputTextCallbackData, EventKey));
	WIDGET_PROP("InputTextCallbackData", "const int TextLength", asOFFSET(ImGuiInputTextCallbackData, BufTextLen));
	WIDGET_PROP("InputTextCallbackData", "int CursorPos", asOFFSET(ImGuiInputTextCallbackData, CursorPos));
	WIDGET_PROP("InputTextCallbackData", "int SelectionStart", asOFFSET(ImGuiInputTextCallbackData, SelectionStart));
	WIDGET_PROP("InputTextCallbackData", "int SelectionEnd", asOFFSET(ImGuiInputTextCallbackData, SelectionEnd));

	static uint32_t CallbackData_GetEventChar(ImGuiInputTextCallbackData* Self) { return Self->EventChar; }
	WIDGET_METHOD("InputTextCallbackData", "uint get_EventChar() property", CallbackData_GetEventChar);

	static void CallbackData_SetEventChar(uint32_t Char, ImGuiInputTextCallbackData* Self) { Self->EventChar = (ImWchar)Char; }
	WIDGET_METHOD("InputTextCallbackData", "void set_EventChar(uint) property", CallbackData_SetEventChar);

	// Tables
	/*
	!CompatMeta
	for     UI
	with    string TableGetColumnName(int column_n = -1)
	with    TableColumnFlags TableGetColumnFlags(int column_n = -1)
	with    int TableGetHoveredColumn()
	with    int TableGetHoveredRow()
	with    void TableSetColumnEnabled(int column_n, bool v)
	with    TableSortSpecs@ TableGetSortSpecs()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static bool ResolveColumn(int& Column, bool NeedsTable)
	{
		ImGuiTable* Table = GImGui->CurrentTable;
		if (not Table) return NeedsTable ? Fail("This must be called inside a table") : false;
		if (Column == -1) Column = Table->CurrentColumn;
		return (Column >= 0 and Column < Table->ColumnsCount) or Fail("Column index out of range");
	}

	static std::string TableGetColumnNameAs(int Column)
	{
		if (not CanRender() or not ResolveColumn(Column, false)) return {};
		const char* Name = ::ImGui::TableGetColumnName(Column);
		return Name ? Name : "";
	}
	WIDGET_EXPORT("string TableGetColumnName(int column_n = -1)", TableGetColumnNameAs);

	static int TableGetColumnFlagsAs(int Column)
	{
		if (not CanRender() or not ResolveColumn(Column, false)) return 0;
		return ::ImGui::TableGetColumnFlags(Column);
	}
	WIDGET_EXPORT("TableColumnFlags TableGetColumnFlags(int column_n = -1)", TableGetColumnFlagsAs);

	static int TableGetHoveredColumnAs()
	{
		if (not CanRender() or not ::ImGui::GetCurrentContext()->CurrentTable) return -1;
		return ::ImGui::TableGetHoveredColumn();
	}
	WIDGET_EXPORT("int TableGetHoveredColumn()", TableGetHoveredColumnAs);

	static int TableGetHoveredRowAs()
	{
		if (not CanRender() or not ::ImGui::GetCurrentContext()->CurrentTable) return -1;
		return ::ImGui::TableGetHoveredRow();
	}
	WIDGET_EXPORT("int TableGetHoveredRow()", TableGetHoveredRowAs);

	static void TableSetColumnEnabledAs(int Column, bool Enabled)
	{
		if (CanRender() and ResolveColumn(Column, true)) ::ImGui::TableSetColumnEnabled(Column, Enabled);
	}
	WIDGET_EXPORT("void TableSetColumnEnabled(int column_n, bool v)", TableSetColumnEnabledAs);

	static ImGuiTableSortSpecs* TableGetSortSpecsAs()
	{
		if (not CanRender()) return nullptr;
		if (not GImGui->CurrentTable)
		{
			Fail("TableGetSortSpecs was called outside a table");
			return nullptr;
		}
		return ::ImGui::TableGetSortSpecs();
	}
	WIDGET_EXPORT("TableSortSpecs@ TableGetSortSpecs()", TableGetSortSpecsAs);

	/*
	!CompatMeta
	for     UI
	with    ~TableColumnSortSpecs()
	with    TableColumnSortSpecs()
	with    TableColumnSortSpecs(const UI::TableColumnSortSpecs&in)
	being   behavior
	of      TableColumnSortSpecs
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void ColumnSortSpecs_Construct(ImGuiTableColumnSortSpecs* Self) { new (Self) ImGuiTableColumnSortSpecs(); }
	static void ColumnSortSpecs_ConstructCopy(const ImGuiTableColumnSortSpecs& Other, ImGuiTableColumnSortSpecs* Self) { new (Self) ImGuiTableColumnSortSpecs(Other); }
	static void ColumnSortSpecs_Destruct(ImGuiTableColumnSortSpecs*) {}
	static ImGuiTableColumnSortSpecs& ColumnSortSpecs_Assign(const ImGuiTableColumnSortSpecs& Other, ImGuiTableColumnSortSpecs* Self) { return *Self = Other; }
	WIDGET_BEHAVIOUR("TableColumnSortSpecs", asBEHAVE_CONSTRUCT, "void f()", ColumnSortSpecs_Construct);
	WIDGET_BEHAVIOUR("TableColumnSortSpecs", asBEHAVE_CONSTRUCT, "void f(const UI::TableColumnSortSpecs&in)", ColumnSortSpecs_ConstructCopy);
	WIDGET_BEHAVIOUR("TableColumnSortSpecs", asBEHAVE_DESTRUCT, "void f()", ColumnSortSpecs_Destruct);
	WIDGET_METHOD("TableColumnSortSpecs", "UI::TableColumnSortSpecs& opAssign(const UI::TableColumnSortSpecs&in)", ColumnSortSpecs_Assign);

	/*
	!CompatMeta
	for     UI
	with    UI::SortDirection get_SortDirection()
	being   method
	of      TableColumnSortSpecs
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static int ColumnSortSpecs_GetSortDirection(const ImGuiTableColumnSortSpecs* Self) { return (int)Self->SortDirection; }
	WIDGET_METHOD("TableColumnSortSpecs", "SortDirection get_SortDirection() const property", ColumnSortSpecs_GetSortDirection);

	/*
	!CompatMeta
	for     UI
	with    uint ColumnUserID
	with    int16 ColumnIndex
	with    int16 SortOrder
	being   prop
	of      TableColumnSortSpecs
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	WIDGET_PROP("TableColumnSortSpecs", "uint ColumnUserID", asOFFSET(ImGuiTableColumnSortSpecs, ColumnUserID));
	WIDGET_PROP("TableColumnSortSpecs", "int16 ColumnIndex", asOFFSET(ImGuiTableColumnSortSpecs, ColumnIndex));
	WIDGET_PROP("TableColumnSortSpecs", "int16 SortOrder", asOFFSET(ImGuiTableColumnSortSpecs, SortOrder));

	/*
	!CompatMeta
	for     UI
	with    UI::TableColumnSortSpecs[]@ get_Specs()
	being   method
	of      TableSortSpecs
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static CScriptArray* SortSpecs_GetSpecs(ImGuiTableSortSpecs* Self)
	{
		asIScriptContext* Ctx = asGetActiveContext();
		if (not Ctx) return nullptr;
		CScriptArray* Array = CScriptArray::Create(Ctx->GetEngine()->GetTypeInfoByDecl("array<UI::TableColumnSortSpecs>"));
		for (int Idx = 0; Idx < Self->SpecsCount; Idx++)
		{
			Array->InsertLast((void*)&Self->Specs[Idx]);
		}
		return Array;
	}
	WIDGET_METHOD("TableSortSpecs", "TableColumnSortSpecs[]@ get_Specs() property", SortSpecs_GetSpecs);

	/*
	!CompatMeta
	for     UI
	with    bool Dirty
	being   prop
	of      TableSortSpecs
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	WIDGET_PROP("TableSortSpecs", "bool Dirty", asOFFSET(ImGuiTableSortSpecs, SpecsDirty));

	// Nods
	/*
	!CompatMeta
	for     UI
	with    void NodTree(CMwNod@ nod, NodTreeMemberCallback@ memberCallback = null)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static NodExplorerModule* FindNodExplorer()
	{
		if (not TwinkUiState::UiMgr) return nullptr;
		for (IModule* Module : TwinkUiState::UiMgr->Modules)
		{
			if (Module and std::string_view(Module->ID) == "NodExplorerModule") return static_cast<NodExplorerModule*>(Module);
		}
		return nullptr;
	}

	static void RenderNodTree(CMwNod* Nod, std::function<void(CMwNod*, CMwMemberInfo*)> MemberCallback)
	{
		NodExplorerModule* Explorer = Nod ? FindNodExplorer() : nullptr;
		if (not Explorer) return;
		Explorer->MemberCallback = std::move(MemberCallback);
		Explorer->RenderNod(Nod, "Nod");
		Explorer->MemberCallback = nullptr;
	}

	static void NodTreeAs(CMwNod* Nod, asIScriptFunction* Callback)
	{
		if (CanRender() and Nod)
		{
			std::function<void(CMwNod*, CMwMemberInfo*)> Forward;
			if (Callback)
			{
				Forward = [Callback](CMwNod* Owner, CMwMemberInfo* Member)
				{
					CallScriptFunction(Callback, [Owner, Member](asIScriptContext* Ctx)
					{
						Ctx->SetArgObject(0, Owner);
						Ctx->SetArgObject(1, Member);
					});
				};
			}
			RenderNodTree(Nod, std::move(Forward));
		}
		if (Callback) Callback->Release();
	}
	WIDGET_EXPORT("void NodTree(CMwNod@ nod, NodTreeMemberCallback@ memberCallback = null)", NodTreeAs);

	static bool ClipperCanRender()
	{
		if (Gecko::TheScriptManager->IsExecutingRenderCallback()) return true;
		UiError("UI functions can only be called from render callbacks");
		return false;
	}

	static void ClipperEnd(ImGuiListClipper* Self)
	{
		if (!Self->TempData) return;
		if (!Gecko::TheScriptManager->IsExecutingRenderCallback()) Self->DisplayStart = -1;
		Self->End();
	}

	static void ClipperBegin(int ItemsCount, float ItemsHeight, ImGuiListClipper* Self)
	{
		ClipperEnd(Self);
		Self->ItemsCount = ItemsCount;
		Self->ItemsHeight = ItemsHeight;
		Self->DisplayStart = -1;
		Self->DisplayEnd = 0;
		if (ClipperCanRender()) Self->Begin(ItemsCount, ItemsHeight);
	}

	/*
	!CompatMeta
	for     UI
	with    ~ListClipper()
	with    ListClipper(int items_count = -1, float items_height = -1.0f)
	being   behavior
	of      ListClipper
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void Clipper_Construct(int ItemsCount, float ItemsHeight, ImGuiListClipper* Self)
	{
		new (Self) ImGuiListClipper();
		ClipperBegin(ItemsCount, ItemsHeight, Self);
	}
	WIDGET_BEHAVIOUR("ListClipper", asBEHAVE_CONSTRUCT, "void f(int items_count = -1, float items_height = -1.0f)", Clipper_Construct);

	static void Clipper_Destruct(ImGuiListClipper* Self)
	{
		ClipperEnd(Self);
		Self->~ImGuiListClipper();
	}
	WIDGET_BEHAVIOUR("ListClipper", asBEHAVE_DESTRUCT, "void f()", Clipper_Destruct);

	/*
	!CompatMeta
	for     UI
	with    void Begin(int items_count, float items_height = -1.0f)
	with    bool Step()
	with    void End()
	being   method
	of      ListClipper
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	WIDGET_METHOD("ListClipper", "void Begin(int items_count, float items_height = -1.0f)", ClipperBegin);

	static bool Clipper_Step(ImGuiListClipper* Self)
	{
		if (!ClipperCanRender() or !Self->TempData) return false;
		return Self->Step();
	}
	WIDGET_METHOD("ListClipper", "bool Step()", Clipper_Step);

	static void Clipper_End(ImGuiListClipper* Self)
	{
		if (ClipperCanRender()) ClipperEnd(Self);
	}
	WIDGET_METHOD("ListClipper", "void End()", Clipper_End);

	/*
	!CompatMeta
	for     UI
	with    int DisplayStart
	with    int DisplayEnd
	with    int ItemsCount
	with    float ItemsHeight
	as      const int DisplayStart
	as      const int DisplayEnd
	as      const int ItemsCount
	as      const float ItemsHeight
	being   prop
	of      ListClipper
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	WIDGET_PROP("ListClipper", "const int DisplayStart", asOFFSET(ImGuiListClipper, DisplayStart));
	WIDGET_PROP("ListClipper", "const int DisplayEnd", asOFFSET(ImGuiListClipper, DisplayEnd));
	WIDGET_PROP("ListClipper", "const int ItemsCount", asOFFSET(ImGuiListClipper, ItemsCount));
	WIDGET_PROP("ListClipper", "const float ItemsHeight", asOFFSET(ImGuiListClipper, ItemsHeight));

	void RegisterWidgets(asIScriptEngine* Engine)
	{
		Engine->SetDefaultNamespace("UI");
		Engine->RegisterObjectType("ListClipper", sizeof(ImGuiListClipper), asOBJ_VALUE | asOBJ_APP_CLASS_CD);
		Engine->RegisterObjectType("InputTextCallbackData", 0, asOBJ_REF | asOBJ_NOCOUNT);
		Engine->RegisterObjectType("TableSortSpecs", 0, asOBJ_REF | asOBJ_NOCOUNT);
		Engine->RegisterObjectType("TableColumnSortSpecs", sizeof(ImGuiTableColumnSortSpecs), asOBJ_VALUE | asGetTypeTraits<ImGuiTableColumnSortSpecs>());
		Engine->RegisterFuncdef("void InputTextCallback(InputTextCallbackData@ data)");
		Engine->RegisterFuncdef("void NodTreeMemberCallback(CMwNod@ nod, Reflection::MwMemberInfo@ info)");
		Engine->SetDefaultNamespace("");

		RegisterAll(Engine, s_WidgetExports);
	}
}

namespace TwinkieX::UI
{
	namespace GI = Gecko::Exports::ImGui;

	static bool InFrame()
	{
		ImGuiContext* Context = ::ImGui::GetCurrentContext();
		return Context and Context->WithinFrameScope and Context->CurrentWindow;
	}

	float GetScale() { return GI::GetScaleAs(); }

	std::string CurrentActionMap()
	{
		try
		{
			return GI::CurrentActionMapAs();
		}
		catch (...)
		{
			return {};
		}
	}

	void ShowNotification(const std::string& Text, int32_t TimeMs) { ::ShowNotification(Text, TimeMs); }
	void ShowNotification(const std::string& Header, const std::string& Text, int32_t TimeMs) { ::ShowNotification(Header, Text, TimeMs); }
	void ShowNotification(const std::string& Header, const std::string& Text, const ImVec4& Background, int32_t TimeMs) { ::ShowNotification(Header, Text, Background, TimeMs); }

	void Markdown(const std::string& Text)
	{
		if (InFrame()) GI::RenderMarkdown(Text);
	}

	static std::string RunInputText(const std::string& Label, const std::string& Text, bool& Changed, ImGuiInputTextFlags Flags, const InputTextCallback& Callback, const ImVec2* MultilineSize)
	{
		Changed = false;
		if (not InFrame()) return Text;
		return GI::InputTextCore(Label.c_str(), Text, Changed, Flags, Callback, MultilineSize);
	}

	std::string InputText(const std::string& Label, const std::string& Text, ImGuiInputTextFlags Flags, InputTextCallback Callback)
	{
		bool Changed = false;
		return RunInputText(Label, Text, Changed, Flags, Callback, nullptr);
	}

	std::string InputText(const std::string& Label, const std::string& Text, bool& Changed, ImGuiInputTextFlags Flags, InputTextCallback Callback)
	{
		return RunInputText(Label, Text, Changed, Flags, Callback, nullptr);
	}

	std::string InputTextMultiline(const std::string& Label, const std::string& Text, const ImVec2& Size, ImGuiInputTextFlags Flags, InputTextCallback Callback)
	{
		bool Changed = false;
		return RunInputText(Label, Text, Changed, Flags, Callback, &Size);
	}

	std::string InputTextMultiline(const std::string& Label, const std::string& Text, bool& Changed, const ImVec2& Size, ImGuiInputTextFlags Flags, InputTextCallback Callback)
	{
		return RunInputText(Label, Text, Changed, Flags, Callback, &Size);
	}

	bool ButtonColored(const std::string& Label, float H, float S, float V, const ImVec2& Size)
	{
		return InFrame() and GI::ButtonColoredImpl(Label.c_str(), H, S, V, Size);
	}

	void TreeAdvanceToLabelPos()
	{
		if (InFrame()) GI::AdvanceToLabelPos();
	}

	void SeparatorTextOpenplanet(const std::string& Label)
	{
		if (InFrame()) GI::SeparatorTextOpenplanetImpl(Label.c_str());
	}

	void TextAligned(float AlignX, float SizeX, const std::string& Text)
	{
		if (InFrame()) GI::TextAlignedImpl(AlignX, SizeX, Text.data(), Text.data() + Text.size());
	}

	void TextWrappedWindow(const std::string& Text, float NewLinePadding, float ExtraWrapSize)
	{
		if (InFrame()) GI::TextWrappedWindowImpl(Text.data(), Text.data() + Text.size(), NewLinePadding, ExtraWrapSize);
	}

	void BeginFormattingGroup()
	{
		if (InFrame()) ::ImGui::BeginFormattingGroup();
	}

	void EndFormattingGroup()
	{
		if (InFrame()) ::ImGui::EndFormattingGroup();
	}

	float GetWindowContentRegionWidth() { return InFrame() ? GI::WindowContentRegionWidth() : 0.0f; }
	ImVec2 GetWindowContentRegionMin() { return InFrame() ? GI::WindowContentRegionMin() : ImVec2(0.0f, 0.0f); }
	ImVec2 GetWindowContentRegionMax() { return InFrame() ? GI::WindowContentRegionMax() : ImVec2(0.0f, 0.0f); }
	ImVec2 GetContentRegionMax() { return InFrame() ? GI::ContentRegionMax() : ImVec2(0.0f, 0.0f); }

	ImVec4 HSV(float H, float S, float V)
	{
		auto Color = GI::HSVAs(H, S, V);
		return ImVec4(Color.x, Color.y, Color.z, Color.w);
	}

	std::array<float, 3> ToHSV(float R, float G, float B)
	{
		auto Color = GI::ToHSVAs(R, G, B);
		return {{ Color.x, Color.y, Color.z }};
	}

	void NodTree(CMwNod* Nod, NodTreeMemberCallback MemberCallback)
	{
		if (InFrame()) GI::RenderNodTree(Nod, std::move(MemberCallback));
	}
}
