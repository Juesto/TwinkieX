#pragma once
#include <Gecko/ScriptManager.h>

namespace Gecko::Exports::ImGui
{
	void Registrar(asIScriptEngine* Engine);

	// The UI:: enums (in ExportImguiEnums.cpp)
	void RegisterEnums(asIScriptEngine* Engine);

	void RegisterPlot(asIScriptEngine* Engine);

	void RegisterWidgets(asIScriptEngine* Engine);

	enum class UiItem { None, Window, Group, FormattingGroup, StyleColor, StyleVar, ID, Font, FontNull, MenuBar, Menu, Tree, Tooltip, Popup, Combo, Child, TabBar, TabItem, Table, ListBox, TextWrap, ItemWidth, Disabled, Plot, PlotColormap };
	using UiEnd = void(*)();
	void PushItem(UiItem Type, UiEnd End);
	bool PopItem(UiItem Type, UiItem Alternative = UiItem::None);
	bool PopItems(UiItem Type, int Count, const char* What);

	void CaptureStackBase();
	bool RecoverStack();
	void UiError(const char* Message);

	bool IsGameUiVisible();
}