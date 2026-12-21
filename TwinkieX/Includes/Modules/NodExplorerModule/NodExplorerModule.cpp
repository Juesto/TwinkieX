#include "pch.h"
#include "NodExplorerModule.h"
#include <Modules/ModuleAutoExport.h>
#include <Twinkie/TwinkUi/TwinkUi.h>
#include <ModuleApi/Trackmania.h>
#include <Gecko/Exports/Fids/Fids.h>
#include <Gecko/Exports/Trackmania/Trackmania.h>
#include <format>
#include <array>
#include <functional>
#include <unordered_set>

#define HasRightClickedOnItem() IsMouseClicked(ImGuiMouseButton_Right) and IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)

using namespace Gecko::Exports::Trackmania;

constexpr bool IsMemberClassAdjacent(CMwMemberInfo* Member)
{
	std::vector<CMwMemberInfo::EType> ClassTypes = {
		CMwMemberInfo::CLASS
#ifdef X64
		,
		CMwMemberInfo::NODREF,
		CMwMemberInfo::CLASSNOTPERSISTENT
#endif
	};

	return std::find(ClassTypes.begin(), ClassTypes.end(), Member->GetType()) != ClassTypes.end();
}

using namespace ImGui;

void NodExplorerModule::SetMemberInfoPopup(CMwMemberInfo* MemberInfo, const std::string NodName, CMwNod* Nod, CMwClassInfo* ClassInfo, bool IsNodImpersistent)
{
	// Fix memory leak incase of user clicking on another member while pop-up is still active
	if (ChildInfo)
	{
		delete ChildInfo;
		ChildInfo = nullptr;
	}

	if (NodInfo)
	{
		delete NodInfo;
		NodInfo = nullptr;
		NodInfoPopup = false;
	}

	this->MemberInfoPopup = true;
	ChildInfo = new PopupMemberInfo{NodName};
	ChildInfo->MemberInfo = MemberInfo;
	ChildInfo->ParentNod = Nod;
	ChildInfo->ParentClassInfo = ClassInfo;
	ChildInfo->MemberPtr = Twinkie->ParamGet<uintptr_t /* literally anything works */>(Nod, MemberInfo, IsNodImpersistent);

	if (IsMemberClassAdjacent(MemberInfo))
	{
		ChildInfo->MemberNodItself = Twinkie->ParamGet<CMwNod*>(Nod, MemberInfo, IsNodImpersistent);
	}

	HasSetWindowPositionForPopup = false;
}

void NodExplorerModule::SetClassInfoPopup(CMwClassInfo* ClassInfo, const std::string NodName, CMwNod* Nod, [[maybe_unused]] bool IsNodImpersistent)
{
	// Fix memory leak incase of user clicking on another nod while pop-up is still active
	if (NodInfo)
	{
		delete NodInfo;
		NodInfo = nullptr;
	}

	if (ChildInfo)
	{
		delete ChildInfo;
		ChildInfo = nullptr;
		MemberInfoPopup = false;
	}

	NodInfoPopup = true;
	NodInfo = new PopupNodInfo{NodName};
	NodInfo->ClassInfo = ClassInfo;
	NodInfo->Nod = Nod;

	HasSetWindowPositionForPopup = false;
}

static std::string WideToUtf8(const wchar_t* Str, uint32_t Count)
{
	if (!Str || !Count) return "";
	int Size = WideCharToMultiByte(CP_UTF8, 0, Str, (int)Count, nullptr, 0, nullptr, nullptr);
	if (Size <= 0) return "";
	std::string Utf8((size_t)Size, '\0');
	WideCharToMultiByte(CP_UTF8, 0, Str, (int)Count, Utf8.data(), Size, nullptr, nullptr);
	return Utf8;
}

static std::string ReadGameString(const CFastString& String)
{
	const char* CStr = String.GetCStr();
	if (!CStr) return "";
#ifdef X86
	if (IsGame(EGame::Trackmania1)) return std::string(CStr, strnlen(CStr, String.GetLength() + 1));
#endif
	return std::string(CStr, String.GetLength());
}

static int ResizeStringCallback(ImGuiInputTextCallbackData* Data)
{
	if (Data->EventFlag != ImGuiInputTextFlags_CallbackResize) return 0;
	auto Value = (std::string*)Data->UserData;
	Value->resize((size_t)Data->BufTextLen);
	Data->Buf = Value->data();
	return 0;
}

static bool InputGameString(const char* Label, std::string& Value, bool ReadOnly)
{
	ImGuiInputTextFlags Flags = ImGuiInputTextFlags_CallbackResize;
	if (ReadOnly) Flags |= ImGuiInputTextFlags_ReadOnly;
	return InputText(Label, Value.data(), Value.capacity() + 1, Flags, ResizeStringCallback, &Value);
}

static void PreviewGameString(const std::string& Value)
{
	if (Value.empty())
	{
		TextDisabled("(empty)");
		return;
	}

	TextTrackmania(Value.c_str(), TrackmaniaText::TextSyntax::Game);
}

static uint32_t ValueElementSize(CMwMemberInfo::EType Type)
{
	using enum CMwMemberInfo::EType;
	switch (Type)
	{
	case BOOL:
	case INT:
	case NATURAL:
	case REAL:
	case ENUM:
	case ID:
		return 4;
	case VEC2:
		return 8;
	case VEC3:
	case COLOR:
		return 12;
	case VEC4:
	case QUAT:
		return 16;
	case ISO3:
		return 24;
	case ISO4:
		return 48;
	case STRING:
		return (uint32_t)CFastString::GetSize();
	case STRINGINT:
		return (uint32_t)CFastStringInt::GetSize();
#ifdef X64
	case INT2:
	case NAT2:
		return 8;
	case INT3:
	case NAT3:
		return 12;
	case NAT8:
	case INT8:
	case ENUM8:
		return 1;
	case NAT16:
	case INT16:
	case ENUM16:
		return 2;
	case RGBACOLOR:
		return 4;
#endif
	default:
		return 0;
	}
}

static void EditMatrixRows(const std::string& Label, float* Values, int Rows, int Columns)
{
	if (not TreeNodeEx(Label.c_str(), ImGuiTreeNodeFlags_DrawLinesFull)) return;
	for (int Row = 0; Row < Rows; Row++)
	{
		PushID(Row);
		InputScalarN("##Row", ImGuiDataType_Float, Values + Row * Columns, Columns, nullptr, nullptr, "%.3f");
		PopID();
	}
	TreePop();
}

namespace
{
	enum class ArrayKind
	{
		None,
		FastArray,
		FastBuffer,
		FastBufferCat,
		SArray,
		ArrayMaxDyn,
		StridedArray,
		ArrayInPlace,
		ArrayInPlaceDyn,
		RefBuffer,
		NodPool,
	};

	struct ArrayType
	{
		ArrayKind Kind = ArrayKind::None;
		CMwMemberInfo::EType Element = CMwMemberInfo::ACTION;
	};

	struct ArrayView
	{
		uint8_t* Ptr = nullptr;
		uint32_t Count = 0;
		uint32_t Stride = 0;
	};

	ArrayType GetArrayType(CMwMemberInfo::EType Type)
	{
		using enum CMwMemberInfo::EType;
#ifdef X64
		static constexpr CMwMemberInfo::EType Groups[] = {
			BOOL, CLASS, COLOR, ENUM, INT, ISO4, ISO3, ID, NATURAL, REAL, STRING, STRINGINT, VEC2, VEC3, VEC4, INT2, INT3, NAT2, NAT3, QUAT,
			CLASSNOTPERSISTENT, AGGREG, NAT8, NAT16, INT8, INT16, NODREF, ENUM8, ENUM16, RGBACOLOR
		};
		constexpr int GroupSize = 9;

		if (Type == FASTNODPOOL) return { ArrayKind::NodPool, CLASS };
#else
		static constexpr CMwMemberInfo::EType Groups[] = {
			BOOL, CLASS, COLOR, INT, ISO4, ISO3, ID, NATURAL, REAL, STRING, STRINGINT, VEC2, VEC3, VEC4, QUAT
		};
		constexpr int GroupSize = 4;

		if (IsGame(EGame::TrackmaniaUnited) and Type == REFBUFFER) return { ArrayKind::RefBuffer, CLASS };
#endif

		for (CMwMemberInfo::EType Group : Groups)
		{
			int Index = (int)Type - (int)Group;
			if (Index > 0 and Index < GroupSize) return { (ArrayKind)Index, Group };
		}
		return {};
	}

	const char* GetArrayKindName(ArrayKind Kind)
	{
		switch (Kind)
		{
		case ArrayKind::FastArray: return "CFastArray";
		case ArrayKind::FastBuffer: return "CFastBuffer";
		case ArrayKind::FastBufferCat: return "CFastBufferCat";
		case ArrayKind::SArray: return "CMwSArray";
		case ArrayKind::ArrayMaxDyn: return "CMwArrayMaxDyn";
		case ArrayKind::StridedArray: return "CMwStridedArray";
		case ArrayKind::ArrayInPlace: return "CMwArrayInPlace";
		case ArrayKind::ArrayInPlaceDyn: return "CMwArrayInPlaceDyn";
		case ArrayKind::RefBuffer: return "CMwRefBuffer";
		case ArrayKind::NodPool: return "CFastNodPool";
		default: return "?";
		}
	}

	bool ReadArray(ArrayKind Kind, uint8_t* Array, uint32_t ElementSize, ArrayView& View)
	{
		switch (Kind)
		{
		case ArrayKind::FastArray:
#ifdef X64
		case ArrayKind::SArray:
		case ArrayKind::ArrayInPlaceDyn:
#endif
		{
			auto FastArray = (CFastArrayGen*)Array;
			View = { (uint8_t*)FastArray->Ptr, FastArray->Size, ElementSize };
			return true;
		}
		case ArrayKind::FastBuffer:
		{
			auto FastBuffer = (CFastBufferGen*)Array;
			View = { (uint8_t*)FastBuffer->Ptr, FastBuffer->Size, ElementSize };
			return true;
		}
		case ArrayKind::FastBufferCat:
		{
#ifdef X64
			auto FastBuffer = (CFastBufferGen*)(Array + 0x10);
#else
			auto FastBuffer = (CFastBufferGen*)(Array + 0xC);
#endif
			View = { (uint8_t*)FastBuffer->Ptr, FastBuffer->Size, ElementSize };
			return true;
		}
#ifdef X64
		case ArrayKind::StridedArray:
		{
			View = { *(uint8_t**)Array, *(uint32_t*)(Array + 0xC), *(uint32_t*)(Array + 0x8) };
			return true;
		}
		case ArrayKind::NodPool:
		{
			auto Pool = (CFastNodPool*)Array;
			View = { (uint8_t*)Pool->Nods.Ptr, (std::min)(Pool->Count, Pool->Nods.Size), (uint32_t)sizeof(CMwNod*) };
			return true;
		}
#endif
#ifdef X86
		case ArrayKind::RefBuffer:
		{
			uint8_t* RefBuffer = *(uint8_t**)Array;
			if (!RefBuffer)
			{
				View = {};
				return true;
			}
			auto FastBuffer = (CFastBufferGen*)(RefBuffer + 0x14);
			View = { (uint8_t*)FastBuffer->Ptr, FastBuffer->Size, (uint32_t)sizeof(CMwNod*) };
			return true;
		}
#endif
		default:
			return false;
		}
	}

	bool IsKnownClassInfo(const CMwClassInfo* Info)
	{
		static std::unordered_set<const CMwClassInfo*> Known;
		static size_t KnownCount = 0;

		if (!Info) return false;
		if (KnownCount != ClassIDToInfo.size())
		{
			Known.clear();
			for (const auto& [Id, Class] : ClassIDToInfo) Known.insert(Class);
			KnownCount = ClassIDToInfo.size();
		}
		return Known.contains(Info);
	}

	template<typename T>
	bool EditMember(TwinkTrackmania* Twinkie, CMwNod* Nod, CMwMemberInfo* Member, bool IsNodImpersistent, const std::string& Label, ImGuiDataType DataType, int Components, const char* Format = nullptr)
	{
		T* Value = Twinkie->ParamGet<T>(Nod, Member, IsNodImpersistent);
		if (!Value) return false;

		T ValueV = *Value;
		if (InputScalarN(Label.c_str(), DataType, &ValueV, Components, nullptr, nullptr, Format))
		{
			Twinkie->ParamSet(Nod, Member, &ValueV, IsNodImpersistent);
		}
		return true;
	}

	template<int Rows, int Columns>
	bool EditMatrix(TwinkTrackmania* Twinkie, CMwNod* Nod, CMwMemberInfo* Member, bool IsNodImpersistent, const std::string& Label, const std::function<void()>& OnRightClick)
	{
		using Storage = std::array<float, Rows * Columns>;
		static constexpr const char* RowNames[] = { "x", "y", "z" };

		Storage* Value = Twinkie->ParamGet<Storage>(Nod, Member, IsNodImpersistent);
		if (!Value) return false;

		bool TreeNodeIsOpen = TreeNodeEx(Label.c_str(), ImGuiTreeNodeFlags_DrawLinesFull);
		if (HasRightClickedOnItem()) OnRightClick();

		if (TreeNodeIsOpen)
		{
			Storage ValueV = *Value;
			bool Changed = false;
			for (int Row = 0; Row < Rows; Row++)
			{
				const char* RowName = Row == Rows - 1 ? "t" : RowNames[Row];
				Changed |= InputScalarN(RowName, ImGuiDataType_Float, ValueV.data() + Row * Columns, Columns, nullptr, nullptr, "%.3f");
			}
			if (Changed) Twinkie->ParamSet(Nod, Member, &ValueV, IsNodImpersistent);
			TreePop();
		}
		return true;
	}

#ifdef X64
	template<typename T>
	bool EditEnum(TwinkTrackmania* Twinkie, CMwNod* Nod, CMwMemberInfo* Member, bool IsNodImpersistent, const std::string& Label)
	{
		T* Value = Twinkie->ParamGet<T>(Nod, Member, IsNodImpersistent);
		if (!Value) return false;

		auto MemberAsEnum = (CMwMemberInfoEnum*)Member;
		std::string FullLabel = MemberAsEnum->EnumTypeName ? std::format("{} {}", MemberAsEnum->EnumTypeName, Label) : Label;
		int CurrentItem = (int)*Value;

		bool Changed = MemberAsEnum->EnumValueNames
			? Combo(FullLabel.c_str(), &CurrentItem, MemberAsEnum->EnumValueNames, MemberAsEnum->EnumValueNamesLength)
			: InputInt(FullLabel.c_str(), &CurrentItem);

		if (Changed)
		{
			T NewValue = (T)CurrentItem;
			Twinkie->ParamSet(Nod, Member, &NewValue, IsNodImpersistent);
		}
		return true;
	}
#endif
}

bool NodExplorerModule::RenderArrayMember(CMwNod* Nod, CMwMemberInfo* MemberInfo, const std::string& FancyMemberName, const std::string& NodName, CMwClassInfo* ClassInfo, bool IsNodImpersistent, bool& IgnoreRightClicks)
{
	ArrayType Type = GetArrayType(MemberInfo->GetType());
	if (Type.Kind == ArrayKind::None) return false;

	bool ElementIsNod = Type.Element == CMwMemberInfo::CLASS;
	bool ElementIsInline = false;
	bool ElementNeedsClass = false;
#ifdef X64
	ElementIsNod |= Type.Element == CMwMemberInfo::NODREF;
	ElementIsInline = Type.Element == CMwMemberInfo::AGGREG;
	ElementNeedsClass = ElementIsInline or Type.Element == CMwMemberInfo::CLASSNOTPERSISTENT;
#endif

	CMwClassInfo* ElementClass = nullptr;
	if (ElementIsNod or ElementNeedsClass)
	{
		CMwClassInfo* Candidate = ((CMwMemberInfoClassArray*)MemberInfo)->GetArrayClassInfo();
		if (IsKnownClassInfo(Candidate)) ElementClass = Candidate;
	}

	std::string ElementTypeName;
	if (ElementIsNod or ElementNeedsClass)
	{
		ElementTypeName = std::string(ElementClass ? ElementClass->ClassName : "CMwNod") + (ElementIsInline ? "" : "*");
	}
	else
	{
		ElementTypeName = g_MemberTypeSignatures[Type.Element];
	}

	std::string ArrayLabel = std::format("{}<{}> {}", GetArrayKindName(Type.Kind), ElementTypeName, FancyMemberName);

	uint8_t* Array = Twinkie->ParamGet<uint8_t>(Nod, MemberInfo, IsNodImpersistent);
	if (!Array)
	{
		BeginDisabled();
		Text("%s", ArrayLabel.c_str());
		EndDisabled();
		return true;
	}

	bool ElementIsValue = not (ElementIsNod or ElementNeedsClass);
	uint32_t ValueSize = ElementIsValue ? ValueElementSize(Type.Element) : 0;

	uint32_t ElementSize = ValueSize ? ValueSize : (uint32_t)sizeof(CMwNod*);
#ifdef X64
	if (ElementIsInline and ElementClass) ElementSize = ElementClass->Size;
#endif

	ArrayView View;
	if (!ReadArray(Type.Kind, Array, ElementSize, View))
	{
		Text("%s [?]", ArrayLabel.c_str());
		return true;
	}

	if (not IsNodImpersistent and View.Count and Gecko::Exports::Trackmania::IsListView(Nod->MwGetClassInfo(), MemberInfo))
	{
		TwinkieX::Trackmania::ListView List;
		Gecko::Exports::Trackmania::ReadList(Nod, MemberInfo, List);
		View = { (uint8_t*)List.Ptr, List.Count, List.Stride };
	}

	std::string CountedLabel = std::format("{} [{}]", ArrayLabel, View.Count);

	if ((ElementIsValue and not ValueSize) or (ElementNeedsClass and not ElementClass))
	{
		Text("%s", CountedLabel.c_str());
		return true;
	}

	IgnoreRightClicks = true;
	PushID((void*)MemberInfo);

	bool ArrayTreeNodeOpened = TreeNodeEx(CountedLabel.c_str(), ImGuiTreeNodeFlags_DrawLinesFull);
	if (HasRightClickedOnItem())
	{
		SetMemberInfoPopup(MemberInfo, NodName, Nod, ClassInfo, IsNodImpersistent);
	}

	if (ArrayTreeNodeOpened)
	{
		std::string ElementName = MemberInfo->MemberName ? MemberInfo->MemberName : "";
		bool HasClassArrayInfo = ElementClass and Type.Kind != ArrayKind::RefBuffer and Type.Kind != ArrayKind::NodPool;
		if (HasClassArrayInfo and ((CMwMemberInfoClassArray*)MemberInfo)->GetElementNameSingular())
		{
			ElementName = ((CMwMemberInfoClassArray*)MemberInfo)->GetElementNameSingular();
		}

		if (ElementIsValue and View.Ptr) RenderValueArray(Type.Element, View.Ptr, View.Count, View.Stride, ElementName, not EditReadOnly and TwinkTrackmania::IsReadOnly(MemberInfo));

		for (uint32_t Idx = 0; not ElementIsValue and View.Ptr and Idx < View.Count; Idx++)
		{
			uint8_t* Element = View.Ptr + (size_t)Idx * View.Stride;
			std::string ElementLabel = std::format("{}[{}]", ElementName, Idx);

			PushID((int)Idx);
			if (ElementIsInline) RenderNod((CMwNod*)Element, ElementLabel, nullptr, ElementClass);
			else if (ElementNeedsClass) RenderNod(*(CMwNod**)Element, ElementLabel, nullptr, ElementClass);
			else RenderNod(*(CMwNod**)Element, ElementLabel, nullptr);
			PopID();
		}
		TreePop();
	}

	PopID();
	return true;
}

void NodExplorerModule::RenderArrayValue(CMwMemberInfo::EType Type, uint8_t* Element, const std::string& Label, bool ReadOnly)
{
	using enum CMwMemberInfo::EType;
	const char* ElementLabel = Label.c_str();

	if (ReadOnly)
	{
		std::optional<std::string> Formatted = FormatValue(Type, Element, nullptr);
		if (Formatted)
		{
			Text("%s = %s", ElementLabel, Formatted->c_str());
			if ((Type == STRING or Type == STRINGINT) and BeginPopupContextItem("##Preview"))
			{
				PreviewGameString(Type == STRING
					? ::ReadGameString(*(const CFastString*)Element)
					: WideToUtf8(((const CFastStringInt*)Element)->GetCStr(), ((const CFastStringInt*)Element)->GetLength()));
				EndPopup();
			}
			return;
		}
	}

	switch (Type)
	{
	case BOOL:
	{
		bool Value = *(uint32_t*)Element != 0;
		if (Checkbox(ElementLabel, &Value)) *(uint32_t*)Element = Value ? 1U : 0U;
		break;
	}
	case INT:
		InputScalar(ElementLabel, ImGuiDataType_S32, Element);
		break;
	case NATURAL:
	case ENUM:
		InputScalar(ElementLabel, ImGuiDataType_U32, Element);
		break;
	case REAL:
		InputScalar(ElementLabel, ImGuiDataType_Float, Element, nullptr, nullptr, "%.3f");
		break;
	case ID:
		InputScalar(ElementLabel, ImGuiDataType_U32, Element, nullptr, nullptr, "0x%08X");
		SameLine();
		TextDisabled("%s", Twinkie->GetMwIdName(*(uint32_t*)Element).c_str());
		break;
	case VEC2:
		InputScalarN(ElementLabel, ImGuiDataType_Float, Element, 2, nullptr, nullptr, "%.3f");
		break;
	case VEC3:
		InputScalarN(ElementLabel, ImGuiDataType_Float, Element, 3, nullptr, nullptr, "%.3f");
		break;
	case VEC4:
	case QUAT:
		InputScalarN(ElementLabel, ImGuiDataType_Float, Element, 4, nullptr, nullptr, "%.3f");
		break;
	case COLOR:
		ColorEdit3(ElementLabel, (float*)Element, ImGuiColorEditFlags_Float);
		break;
	case ISO3:
		EditMatrixRows("iso3 " + Label, (float*)Element, 3, 2);
		break;
	case ISO4:
		EditMatrixRows("iso4 " + Label, (float*)Element, 4, 3);
		break;
	case STRING:
	{
		auto String = (CFastString*)Element;
		std::string Value = ::ReadGameString(*String);
		if (InputGameString(ElementLabel, Value, false)) Gecko::Exports::Trackmania::AssignGameString(String, Value);
		if (BeginPopupContextItem())
		{
			PreviewGameString(Value);
			EndPopup();
		}
		break;
	}
	case STRINGINT:
	{
		auto String = (CFastStringInt*)Element;
		std::string Value = WideToUtf8(String->GetCStr(), String->GetLength());
		if (InputGameString(ElementLabel, Value, false)) Gecko::Exports::Trackmania::AssignGameWString(String, Gecko::Exports::Trackmania::FromUtf8(Value));
		if (BeginPopupContextItem())
		{
			PreviewGameString(Value);
			EndPopup();
		}
		break;
	}
#ifdef X64
	case INT2:
		InputScalarN(ElementLabel, ImGuiDataType_S32, Element, 2);
		break;
	case INT3:
		InputScalarN(ElementLabel, ImGuiDataType_S32, Element, 3);
		break;
	case NAT2:
		InputScalarN(ElementLabel, ImGuiDataType_U32, Element, 2);
		break;
	case NAT3:
		InputScalarN(ElementLabel, ImGuiDataType_U32, Element, 3);
		break;
	case NAT8:
	case ENUM8:
		InputScalar(ElementLabel, ImGuiDataType_U8, Element);
		break;
	case INT8:
		InputScalar(ElementLabel, ImGuiDataType_S8, Element);
		break;
	case NAT16:
	case ENUM16:
		InputScalar(ElementLabel, ImGuiDataType_U16, Element);
		break;
	case INT16:
		InputScalar(ElementLabel, ImGuiDataType_S16, Element);
		break;
	case RGBACOLOR:
		InputScalar(ElementLabel, ImGuiDataType_U32, Element, nullptr, nullptr, "0x%08X");
		break;
#endif
	default:
		TextDisabled("%s (%s)", ElementLabel, g_MemberTypeNames[Type]);
		break;
	}
}

void NodExplorerModule::RenderValueArray(CMwMemberInfo::EType Type, uint8_t* Ptr, uint32_t Count, uint32_t Stride, const std::string& ElementName, bool ReadOnly)
{
	auto RenderAt = [&](uint32_t Idx)
	{
		PushID((int)Idx);
		RenderArrayValue(Type, Ptr + (size_t)Idx * Stride, std::format("{}[{}]", ElementName, Idx), ReadOnly);
		PopID();
	};

	bool IsMatrix = Type == CMwMemberInfo::ISO3 or Type == CMwMemberInfo::ISO4;
	if (IsMatrix and not ReadOnly)
	{
		for (uint32_t Idx = 0; Idx < Count; Idx++) RenderAt(Idx);
		return;
	}

	ImGuiListClipper Clipper;
	Clipper.Begin((int)Count);
	while (Clipper.Step())
	{
		for (int Idx = Clipper.DisplayStart; Idx < Clipper.DisplayEnd; Idx++) RenderAt((uint32_t)Idx);
	}
}

template<typename T>
static std::string FormatComponents(const uint8_t* Value, int Count)
{
	std::string Out = "<";
	for (int Idx = 0; Idx < Count; Idx++)
	{
		if (Idx) Out += ", ";
		Out += std::format("{}", ((const T*)Value)[Idx]);
	}
	return Out + ">";
}

static std::string FormatRows(const uint8_t* Value, int Rows, int Columns)
{
	std::string Out = "[";
	for (int Row = 0; Row < Rows; Row++)
	{
		if (Row) Out += ", ";
		Out += FormatComponents<float>(Value + (size_t)Row * (size_t)Columns * sizeof(float), Columns);
	}
	return Out + "]";
}

std::optional<std::string> NodExplorerModule::FormatValue(CMwMemberInfo::EType Type, const uint8_t* Value, CMwMemberInfo* MemberInfo)
{
	using enum CMwMemberInfo::EType;
	switch (Type)
	{
	case BOOL:
		return *Value ? "true" : "false";
	case INT:
	case INTRANGE:
		return std::format("{}", *(const int32_t*)Value);
	case NATURAL:
	case NATURALRANGE:
		return std::format("{}", *(const uint32_t*)Value);
	case REAL:
	case REALRANGE:
		return std::format("{}", *(const float*)Value);
	case ENUM:
	{
		uint32_t EnumValue = *(const uint32_t*)Value;
#ifdef X64
		auto MemberAsEnum = (CMwMemberInfoEnum*)MemberInfo;
		if (MemberInfo and MemberAsEnum->EnumValueNames and EnumValue < (uint32_t)MemberAsEnum->EnumValueNamesLength and MemberAsEnum->EnumValueNames[EnumValue]) return std::format("{} ({})", MemberAsEnum->EnumValueNames[EnumValue], EnumValue);
#else
		(void)MemberInfo;
#endif
		return std::format("{}", EnumValue);
	}
	case ID:
	{
		uint32_t Id = *(const uint32_t*)Value;
		return std::format("0x{:08X} ({})", Id, Twinkie->GetMwIdName(Id));
	}
	case VEC2:
		return FormatComponents<float>(Value, 2);
	case VEC3:
	case COLOR:
		return FormatComponents<float>(Value, 3);
	case VEC4:
	case QUAT:
		return FormatComponents<float>(Value, 4);
	case ISO3:
		return FormatRows(Value, 3, 2);
	case ISO4:
		return FormatRows(Value, 4, 3);
	case STRING:
		return std::format("\"{}\"", ::ReadGameString(*(const CFastString*)Value));
	case STRINGINT:
	{
		auto String = (const CFastStringInt*)Value;
		return std::format("\"{}\"", WideToUtf8(String->GetCStr(), String->GetLength()));
	}
#ifdef X64
	case INT2:
		return FormatComponents<int32_t>(Value, 2);
	case INT3:
		return FormatComponents<int32_t>(Value, 3);
	case NAT2:
		return FormatComponents<uint32_t>(Value, 2);
	case NAT3:
		return FormatComponents<uint32_t>(Value, 3);
	case NAT8:
		return std::format("{}", *Value);
	case INT8:
		return std::format("{}", *(const int8_t*)Value);
	case NAT16:
		return std::format("{}", *(const uint16_t*)Value);
	case INT16:
		return std::format("{}", *(const int16_t*)Value);
	case ENUM8:
	case ENUM16:
	{
		uint32_t EnumValue = Type == ENUM8 ? *Value : *(const uint16_t*)Value;
		auto MemberAsEnum = (CMwMemberInfoEnum*)MemberInfo;
		if (MemberInfo and MemberAsEnum->EnumValueNames and EnumValue < (uint32_t)MemberAsEnum->EnumValueNamesLength and MemberAsEnum->EnumValueNames[EnumValue]) return std::format("{} ({})", MemberAsEnum->EnumValueNames[EnumValue], EnumValue);
		return std::format("{}", EnumValue);
	}
	case RGBACOLOR:
		return std::format("0x{:08X}", *(const uint32_t*)Value);
#endif
	default:
		return std::nullopt;
	}
}

bool NodExplorerModule::RenderReadOnlyMember(CMwNod* Nod, CMwMemberInfo* MemberInfo, const std::string& FancyMemberName, const std::string& NodName, CMwClassInfo* ClassInfo, bool IsNodImpersistent, bool& IgnoreRightClicks)
{
	CMwMemberInfo::EType Type = MemberInfo->GetType();
	uint8_t* Value = Twinkie->ParamGet<uint8_t>(Nod, MemberInfo, IsNodImpersistent);
	if (!Value) return false;

	std::optional<std::string> Formatted = FormatValue(Type, Value, MemberInfo);
	if (!Formatted) return false;

	std::string TypeName = g_MemberTypeSignatures[Type];
#ifdef X64
	if (Type == CMwMemberInfo::ENUM or Type == CMwMemberInfo::ENUM8 or Type == CMwMemberInfo::ENUM16)
	{
		auto MemberAsEnum = (CMwMemberInfoEnum*)MemberInfo;
		if (MemberAsEnum->EnumTypeName) TypeName = MemberAsEnum->EnumTypeName;
	}
#endif

	Text("%s %s = %s", TypeName.c_str(), FancyMemberName.c_str(), Formatted->c_str());

	bool IsString = Type == CMwMemberInfo::STRING or Type == CMwMemberInfo::STRINGINT;
	if (IsString and HasRightClickedOnItem())
	{
		SetMemberInfoPopup(MemberInfo, NodName, Nod, ClassInfo, IsNodImpersistent);
		ChildInfo->IsString = true;
		ChildInfo->StringValue = Type == CMwMemberInfo::STRING
			? ::ReadGameString(*(const CFastString*)Value)
			: WideToUtf8(((const CFastStringInt*)Value)->GetCStr(), ((const CFastStringInt*)Value)->GetLength());
		IgnoreRightClicks = true;
	}
	return true;
}

std::string NodExplorerModule::GetFancyMemberName(CMwMemberInfo* MemberInfo)
{
	std::string MemberNameFallback = MemberInfo->MemberName;

	if (MemberNameFallback.empty())
	{
		MemberNameFallback = std::format("__0x{:08x}", MemberInfo->MemberID);
	}

	std::string FancyMemberName = std::format("{} (+0x{:x})",
		MemberNameFallback,
		(uint32_t)MemberInfo->MemberOffset
	);

	return FancyMemberName;
}

void NodExplorerModule::RenderNod(CMwNod* Nod, const std::string NodName, CMwMemberInfo* NodMemberInfo, CMwClassInfo* StaticClassInfo)
{
	bool IsNodVirtual = false;
	if (NodMemberInfo) IsNodVirtual = NodMemberInfo->MemberOffset == 0xFFFFFFFFU;

	bool IsNodImpersistent = StaticClassInfo != nullptr;
#ifdef X64
	if (NodMemberInfo and NodMemberInfo->GetType() == CMwMemberInfo::CLASSNOTPERSISTENT) IsNodImpersistent = true;
#endif

	CMwMemberInfoClass* MemberInfoAsClass = (CMwMemberInfoClass*)NodMemberInfo;
	if (!Nod)
	{
		BeginDisabled();
		if (NodMemberInfo)
		{
			Text("%s* %s", MemberInfoAsClass->GetClassInfo()->ClassName, NodName.c_str());
		}
		else
		{
			Text(NodName.c_str());
		}
		EndDisabled();
		return;
	}

	CMwClassInfo* ClassInfo = StaticClassInfo ? StaticClassInfo : IsNodImpersistent ? MemberInfoAsClass->GetClassInfo() : Nod->MwGetClassInfo();

	std::string NodAddressStr = std::format("{:p}", (void*)Nod);
	std::string ClassTypeName = std::format("{}*{}",
		ClassInfo->ClassName,
		MemberInfoAsClass and (MemberInfoAsClass->GetClassInfo()->ClassID != ClassInfo->ClassID) ? std::string(" \\$999(") + MemberInfoAsClass->GetClassInfo()->ClassName + "*)\\$z" : std::string("")
	);
	CMwNod* Fid = IsNodImpersistent ? nullptr : TwinkieX::GetFidFromNod(Nod);
	std::string FidLabel;
	if (Fid)
	{
		std::wstring FidName = Gecko::Exports::Fids::FileName(Fid);
		FidLabel = std::format(" \\$999[{}]\\$z", WideToUtf8(FidName.c_str(), (uint32_t)FidName.size()));
	}

	std::string TreeNodeLabel = std::format("{}{} {} ({}){}",
		IsNodVirtual ? std::string("\\$66fV\\$z ") : std::string(""),
		ClassTypeName,
		NodName,
		NodAddressStr,
		FidLabel
	);

	// TODO: Is this *really* needed?
	// PushID((void*)Nod);
	// Alternative:
	PushID((void*)NodMemberInfo);

	bool TreeNodeIsOpen = TreeNodeEx(TreeNodeLabel.c_str(), ImGuiTreeNodeFlags_DrawLinesFull);

	if (HasRightClickedOnItem())
	{
		SetClassInfoPopup(ClassInfo, NodName, Nod, IsNodImpersistent);
	}

	if (TreeNodeIsOpen)
	{
		if (Fid)
		{
			PushID("##Fid");
			RenderNod(Fid, "Fid", nullptr, nullptr);
			PopID();
		}

		while (ClassInfo)
		{
			PushID(ClassInfo);

			for (auto& MemberInfo : *ClassInfo)
			{
				std::string FancyMemberName = GetFancyMemberName(MemberInfo);

				bool IgnoreRightClicks = false;

				bool ShownAsText = not EditReadOnly and TwinkTrackmania::IsReadOnly(MemberInfo)
					and RenderReadOnlyMember(Nod, MemberInfo, FancyMemberName, NodName, ClassInfo, IsNodImpersistent, IgnoreRightClicks);

				if (not ShownAsText) switch (MemberInfo->GetType())
				{
				case CMwMemberInfo::PROC:
				{
					auto ParamTypeToStr = [](const CMwMemberInfoProc::Type& Type) -> std::string {
						switch (Type.Kind)
						{
						case CMwMemberInfoProc::Type::VALUE:
							return Type.AdditionalInfo < CMwMemberInfo::MAX ? g_MemberTypeSignatures[Type.AdditionalInfo] : std::to_string(Type.AdditionalInfo);
						case CMwMemberInfoProc::Type::CLASS:
							return ClassIDToInfo.contains(Type.AdditionalInfo) ? std::string(ClassIDToInfo[Type.AdditionalInfo]->ClassName) + "@" : std::format("0x{:x}@", Type.AdditionalInfo);
						case CMwMemberInfoProc::Type::ENUM:
							return 
#ifdef X64
								EnumIDToInfo.contains(Type.AdditionalInfo) ? std::string(EnumIDToInfo[Type.AdditionalInfo]->EnumName) : 
#endif
								std::format("enum<0x{:x}", Type.AdditionalInfo);
						}
						return std::format("?<{}>", (uint32_t)Type.Kind);
						};

					auto ParamToStr = [&ParamTypeToStr](const CMwMemberInfoProc::Param& Param) {
						return std::format(
#ifdef _DEBUG
							"{} {} ({}, {:x})",
							ParamTypeToStr(Param.Type),
							Param.Name,
							(uint32_t)Param.Type.Kind,
							(uint32_t)Param.Flags
#else
							"{} {}",
							ParamTypeToStr(Param.Type),
							Param.Name
#endif
						);
						};

					const CMwMemberInfoProc::Param* ReturnParam = nullptr;

					auto MemberInfoAsProc = (CMwMemberInfoProc*)MemberInfo;

					std::vector<CMwMemberInfoProc::Param> Params = MemberInfoAsProc->GetParams();

					std::string ActualProcParameters = "";

					for (auto& Param : Params)
					{
						if ((Param.Flags & CMwMemberInfoProc::PARAM_OUT) and not ReturnParam) ReturnParam = &Param;
						else
						{
							ActualProcParameters += ParamToStr(Param) + ", ";
						}
					}

					std::string CumulativeProcSignature = ReturnParam ? ParamTypeToStr(ReturnParam->Type) + " " : "void ";
					CumulativeProcSignature += MemberInfo->MemberName;
					CumulativeProcSignature += " (";
					CumulativeProcSignature += ActualProcParameters;
					// Remove extra ", "
					CumulativeProcSignature = CumulativeProcSignature.substr(0, CumulativeProcSignature.length() - min(ActualProcParameters.length(), 2));
					CumulativeProcSignature += ")";

					PushID((void*)MemberInfo);
					bool ProcTreeNodeOpened = TreeNodeEx(("PROC " + CumulativeProcSignature).c_str(), ImGuiTreeNodeFlags_DrawLinesFull);

					if (HasRightClickedOnItem())
					{
						SetMemberInfoPopup(MemberInfo, NodName, Nod, ClassInfo, IsNodImpersistent);
					}
					IgnoreRightClicks = true;

					if (ProcTreeNodeOpened)
					{
						RenderProcCall(Nod, MemberInfoAsProc, Params);
						TreePop();
					}
					PopID();

					break;
				}
#ifdef X64
				case CMwMemberInfo::CLASSNOTPERSISTENT:
				case CMwMemberInfo::NODREF:
#endif
				case CMwMemberInfo::CLASS:
				{
					CMwNod* ChildNod = Twinkie->ParamGet<CMwNod*>(Nod, MemberInfo, IsNodImpersistent);

					RenderNod(ChildNod, std::format("{} (+0x{:x})", MemberInfo->MemberName, MemberInfo->MemberOffset), MemberInfo);

					break;
				}

				case CMwMemberInfo::ACTION:
				{
					const auto* MemberInfoAction = static_cast<const CMwMemberInfoAction*>(MemberInfo);
					if (Button(FancyMemberName.c_str()))
					{
						MemberInfoAction->Action(Nod);
					}
					break;
				}

#ifdef X64
				case CMwMemberInfo::AGGREG:
				{
					CMwClassInfo* AggregClass = ((CMwMemberInfoClass*)MemberInfo)->GetClassInfo();
					uint8_t* Aggreg = Twinkie->ParamGet<uint8_t>(Nod, MemberInfo, IsNodImpersistent);
					if (!Aggreg or !IsKnownClassInfo(AggregClass)) goto RerenderMember;

					PushID((void*)MemberInfo);
					RenderNod((CMwNod*)Aggreg, FancyMemberName, nullptr, AggregClass);
					PopID();
					break;
				}

				case CMwMemberInfo::DATAREF:
				{
					uint8_t* DataRef = Twinkie->ParamGet<uint8_t>(Nod, MemberInfo, IsNodImpersistent);
					if (!DataRef) goto RerenderMember;

					PushID((void*)MemberInfo);
					RenderNod(*(CMwNod**)DataRef, std::format("DataRef {}", FancyMemberName), nullptr);
					PopID();
					break;
				}

				case CMwMemberInfo::INT2:
				{
					if (!EditMember<std::array<int32_t, 2>>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_S32, 2)) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::INT3:
				{
					if (!EditMember<std::array<int32_t, 3>>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_S32, 3)) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::NAT2:
				{
					if (!EditMember<std::array<uint32_t, 2>>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_U32, 2)) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::NAT3:
				{
					if (!EditMember<std::array<uint32_t, 3>>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_U32, 3)) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::NAT8:
				{
					if (!EditMember<uint8_t>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_U8, 1)) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::NAT16:
				{
					if (!EditMember<uint16_t>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_U16, 1)) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::INT8:
				{
					if (!EditMember<int8_t>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_S8, 1)) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::INT16:
				{
					if (!EditMember<int16_t>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_S16, 1)) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::RGBACOLOR:
				{
					if (!EditMember<uint32_t>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_U32, 1, "0x%08X")) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::ENUM8:
				{
					if (!EditEnum<uint8_t>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName)) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::ENUM16:
				{
					if (!EditEnum<uint16_t>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName)) goto RerenderMember;
					break;
				}
#endif

#ifdef X86
				case CMwMemberInfo::INTRANGE:
				{
					if (!EditMember<int32_t>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_S32, 1)) goto RerenderMember;
					break;
				}
#endif

#ifdef X86
				case CMwMemberInfo::REFBUFFER:
				{
					if (IsGame(EGame::TrackmaniaUnited))
					{
						if (RenderArrayMember(Nod, MemberInfo, FancyMemberName, NodName, ClassInfo, IsNodImpersistent, IgnoreRightClicks)) break;
						goto RerenderMember;
					}

					CMwNod* RefBuffer = Twinkie->ParamGet<CMwNod*>(Nod, MemberInfo, IsNodImpersistent);

					PushID((void*)MemberInfo);
					RenderNod(RefBuffer, FancyMemberName, nullptr);
					PopID();
					break;
				}
#endif

				case CMwMemberInfo::NATURALRANGE:
				{
					if (!EditMember<uint32_t>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_U32, 1)) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::VEC2:
				{
					if (!EditMember<std::array<float, 2>>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_Float, 2, "%.3f")) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::VEC3:
				{
					if (!EditMember<std::array<float, 3>>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_Float, 3, "%.3f")) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::VEC4:
				case CMwMemberInfo::QUAT:
				{
					if (!EditMember<std::array<float, 4>>(Twinkie, Nod, MemberInfo, IsNodImpersistent, FancyMemberName, ImGuiDataType_Float, 4, "%.3f")) goto RerenderMember;
					break;
				}

				case CMwMemberInfo::COLOR:
				{
					auto* Color = Twinkie->ParamGet<std::array<float, 3>>(Nod, MemberInfo, IsNodImpersistent);
					if (!Color) goto RerenderMember;
					std::array<float, 3> ColorV = *Color;
					if (ColorEdit3(FancyMemberName.c_str(), ColorV.data(), ImGuiColorEditFlags_Float))
					{
						Twinkie->ParamSet(Nod, MemberInfo, &ColorV, IsNodImpersistent);
					}
					break;
				}

				case CMwMemberInfo::ISO3:
				{
					std::string Label = "iso3 " + FancyMemberName;
					if (!EditMatrix<3, 2>(Twinkie, Nod, MemberInfo, IsNodImpersistent, Label, [&] { SetMemberInfoPopup(MemberInfo, NodName, Nod, ClassInfo, IsNodImpersistent); })) goto RerenderMember;
					IgnoreRightClicks = true;
					break;
				}

				case CMwMemberInfo::ISO4:
				{
					std::string Label = "iso4 " + FancyMemberName;
					if (!EditMatrix<4, 3>(Twinkie, Nod, MemberInfo, IsNodImpersistent, Label, [&] { SetMemberInfoPopup(MemberInfo, NodName, Nod, ClassInfo, IsNodImpersistent); })) goto RerenderMember;
					IgnoreRightClicks = true;
					break;
				}

#ifdef X86
				case CMwMemberInfo::REALRANGE:
#endif
				case CMwMemberInfo::REAL:
				{
					float* Float = Twinkie->ParamGet<float>(Nod, MemberInfo, IsNodImpersistent);
					if (!Float) goto RerenderMember;
					float FloatV = *Float;
					if (InputFloat(FancyMemberName.c_str(), &FloatV))
					{
						Twinkie->ParamSet(Nod, MemberInfo, &FloatV, IsNodImpersistent);
					}
					break;
				}
#ifdef X64
				case CMwMemberInfo::REALRANGE:
				{
					CMwMemberInfoRealRange* MemberAsRealRange = (CMwMemberInfoRealRange*)MemberInfo;
					float* Float = Twinkie->ParamGet<float>(Nod, MemberInfo, IsNodImpersistent);
					if (!Float) goto RerenderMember;
					float FloatV = *Float;
					if (SliderFloat(FancyMemberName.c_str(), &FloatV, MemberAsRealRange->ValueMin, MemberAsRealRange->ValueMax))
					{
						Twinkie->ParamSet(Nod, MemberInfo, &FloatV, IsNodImpersistent);
					}
					break;
				}

				case CMwMemberInfo::INTRANGE:
				{
					CMwMemberInfoIntRange* MemberAsIntRange = (CMwMemberInfoIntRange*)MemberInfo;
					int* Int = Twinkie->ParamGet<int>(Nod, MemberInfo, IsNodImpersistent);
					if (!Int) goto RerenderMember;
					int IntV = *Int;
					if (SliderInt(FancyMemberName.c_str(), &IntV, MemberAsIntRange->ValueMin, MemberAsIntRange->ValueMax))
					{
						Twinkie->ParamSet(Nod, MemberInfo, &IntV, IsNodImpersistent);
					}
					break;
				}

				case CMwMemberInfo::ENUM:
				{
					CMwMemberInfoEnum* MemberAsEnum = (CMwMemberInfoEnum*)MemberInfo;
					int* CurrentItem = Twinkie->ParamGet<int>(Nod, MemberInfo, IsNodImpersistent);
					if (!CurrentItem) goto RerenderMember;
					int CurrentItemV = *CurrentItem;
					if (MemberAsEnum->EnumValueNames)
					{
						if (Combo((MemberAsEnum->EnumTypeName + (" " + FancyMemberName)).c_str(), &CurrentItemV, MemberAsEnum->EnumValueNames, MemberAsEnum->EnumValueNamesLength))
						{
							Twinkie->ParamSet(Nod, MemberInfo, &CurrentItemV, IsNodImpersistent);
						}
					}
					else if (MemberAsEnum->EnumTypeName)
					{
						if (InputInt((MemberAsEnum->EnumTypeName + (" " + FancyMemberName)).c_str(), &CurrentItemV))
						{
							Twinkie->ParamSet(Nod, MemberInfo, &CurrentItemV, IsNodImpersistent);
						}
					}
					else
					{
						if (InputInt(FancyMemberName.c_str(), &CurrentItemV))
						{
							Twinkie->ParamSet(Nod, MemberInfo, &CurrentItemV, IsNodImpersistent);
						}
					}
					break;
				}
#endif

				case CMwMemberInfo::NATURAL:
				case CMwMemberInfo::INT:
#ifdef X86
				case CMwMemberInfo::ENUM:
#endif
				{
					int* Int = Twinkie->ParamGet<int>(Nod, MemberInfo, IsNodImpersistent);
					if (!Int) goto RerenderMember;
					int IntV = *Int;
					if (InputInt((FancyMemberName + std::format(" {:x}", (uint64_t)(uintptr_t)(void*)Int)).c_str(), &IntV))
					{
						Twinkie->ParamSet(Nod, MemberInfo, &IntV, IsNodImpersistent);
					}
					break;
				}

				case CMwMemberInfo::STRING:
				{
					CFastString* String = Twinkie->ParamGet<CFastString>(Nod, MemberInfo, IsNodImpersistent);
					if (!String) goto RerenderMember;
					std::string Value = ::ReadGameString(*String);
					if (InputGameString(FancyMemberName.c_str(), Value, IsNodImpersistent and TwinkTrackmania::IsVirtualSet(MemberInfo)))
					{
						if (IsNodImpersistent) Gecko::Exports::Trackmania::AssignGameString(String, Value);
						else Gecko::Exports::Trackmania::SetMemberString(Nod, MemberInfo, Value);
					}
					if (HasRightClickedOnItem())
					{
						SetMemberInfoPopup(MemberInfo, NodName, Nod, ClassInfo, IsNodImpersistent);
						ChildInfo->IsString = true;
						ChildInfo->StringValue = Value;
					}
					IgnoreRightClicks = true;
					break;
				}

				case CMwMemberInfo::STRINGINT:
				{
					CFastStringInt* String = Twinkie->ParamGet<CFastStringInt>(Nod, MemberInfo, IsNodImpersistent);
					if (!String) goto RerenderMember;
					std::string Value = WideToUtf8(String->GetCStr(), String->GetLength());
					if (InputGameString(FancyMemberName.c_str(), Value, IsNodImpersistent and TwinkTrackmania::IsVirtualSet(MemberInfo)))
					{
						std::wstring Wide = Gecko::Exports::Trackmania::FromUtf8(Value);
						if (IsNodImpersistent) Gecko::Exports::Trackmania::AssignGameWString(String, Wide);
						else Gecko::Exports::Trackmania::SetMemberWString(Nod, MemberInfo, Wide);
					}
					if (HasRightClickedOnItem())
					{
						SetMemberInfoPopup(MemberInfo, NodName, Nod, ClassInfo, IsNodImpersistent);
						ChildInfo->IsString = true;
						ChildInfo->StringValue = Value;
					}
					IgnoreRightClicks = true;
					break;
				}

				case CMwMemberInfo::ID:
				{
					uint32_t* Id = Twinkie->ParamGet<uint32_t>(Nod, MemberInfo, IsNodImpersistent);
					if (!Id) goto RerenderMember;
					uint32_t IdV = *Id;
					if (InputScalar(FancyMemberName.c_str(), ImGuiDataType_U32, &IdV, nullptr, nullptr, "0x%08X"))
					{
						Twinkie->ParamSet(Nod, MemberInfo, &IdV, IsNodImpersistent);
					}
					SameLine();
					TextDisabled("%s", Twinkie->GetMwIdName(IdV).c_str());
					break;
				}

				case CMwMemberInfo::BOOL:
				{
					bool* Bool = Twinkie->ParamGet<bool>(Nod, MemberInfo, IsNodImpersistent);
					if (!Bool) goto RerenderMember;
					bool BoolV = *Bool;
					if (Checkbox(FancyMemberName.c_str(), &BoolV))
					{
						Twinkie->ParamSet(Nod, MemberInfo, &BoolV, IsNodImpersistent);
					}
					break;
				}

				default:
				{
					if (RenderArrayMember(Nod, MemberInfo, FancyMemberName, NodName, ClassInfo, IsNodImpersistent, IgnoreRightClicks)) break;
				RerenderMember:
					Text("%s (%s %d)", FancyMemberName.c_str(), g_MemberTypeNames[MemberInfo->GetType()], MemberInfo->GetType());
					break;
				}
				}
				if (HasRightClickedOnItem() and not IgnoreRightClicks)
				{
					SetMemberInfoPopup(MemberInfo, NodName, Nod, ClassInfo, IsNodImpersistent);
				}

				if (MemberCallback) MemberCallback(Nod, MemberInfo);
			}

			if (ClassInfo->ParentClassInfo)
			{
				SeparatorText(ClassInfo->ParentClassInfo->ClassName);

				if (HasRightClickedOnItem())
				{
					SetClassInfoPopup(ClassInfo->ParentClassInfo, NodName, Nod, IsNodImpersistent);
				}
			}

			// This is to fix a nullptr exception when trying to access the classinfo for popup because we break by default when classinfo is null
			// Technically, this makes the "while (ClassInfo)" clause above useless (i.e. could be infinite loop), but I'd rather not :P
			if (!ClassInfo->ParentClassInfo)
			{
				PopID();
				break;
			}
			ClassInfo = ClassInfo->ParentClassInfo;

			PopID();
		}
		TreePop();
	}

	PopID();
}

#ifdef X64
static std::wstring Utf8ToWide(const char* Str)
{
	int Size = MultiByteToWideChar(CP_UTF8, 0, Str, -1, nullptr, 0);
	if (Size <= 1) return L"";
	std::wstring Wide((size_t)Size, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, Str, -1, Wide.data(), Size);
	Wide.resize((size_t)Size - 1);
	return Wide;
}
#endif

static void RenderProcValue(TwinkTrackmania* Twinkie, CMwStack::ItemType ItemType, const char* Label, ProcCallState::ParamValue& Value, bool ReadOnly)
{
	void* Storage = Value.Storage;

	if (ReadOnly) BeginDisabled();
	switch (ItemType)
	{
	case CMwStack::ITEM_BOOL:
	{
		bool Checked = *(uint32_t*)Storage != 0;
		if (Checkbox(Label, &Checked)) *(uint32_t*)Storage = Checked ? 1U : 0U;
		break;
	}
	case CMwStack::ITEM_ENUM:
	case CMwStack::ITEM_INT:
		InputInt(Label, (int*)Storage);
		break;
	case CMwStack::ITEM_UINT:
		InputScalar(Label, ImGuiDataType_U32, Storage);
		break;
	case CMwStack::ITEM_FLOAT:
		InputFloat(Label, (float*)Storage);
		break;
	case CMwStack::ITEM_VEC2:
		InputFloat2(Label, (float*)Storage);
		break;
	case CMwStack::ITEM_VEC3:
		InputFloat3(Label, (float*)Storage);
		break;
#ifdef X64
	case CMwStack::ITEM_INT2:
		InputInt2(Label, (int*)Storage);
		break;
	case CMwStack::ITEM_INT3:
		InputInt3(Label, (int*)Storage);
		break;
	case CMwStack::ITEM_UINT3:
		InputScalarN(Label, ImGuiDataType_U32, Storage, 3);
		break;
	case CMwStack::ITEM_ID:
		InputScalar(Label, ImGuiDataType_U32, Storage, nullptr, nullptr, "0x%08X");
		SameLine();
		TextDisabled("%s", Twinkie->GetMwIdName(*(uint32_t*)Storage).c_str());
		break;
#endif
	case CMwStack::ITEM_ISO4:
		if (TreeNodeEx(Label, ImGuiTreeNodeFlags_DrawLinesFull))
		{
			InputFloat3("X axis", (float*)Storage);
			InputFloat3("Y axis", (float*)Storage + 3);
			InputFloat3("Z axis", (float*)Storage + 6);
			InputFloat3("Position", (float*)Storage + 9);
			TreePop();
		}
		break;
	case CMwStack::ITEM_STRING:
#ifdef X64
	case CMwStack::ITEM_WSTRING:
#endif
		if (ReadOnly)
		{
			std::string Shown;
#ifdef X64
			if (ItemType == CMwStack::ITEM_WSTRING) Shown = WideToUtf8(((CFastStringInt*)Storage)->CStr, ((CFastStringInt*)Storage)->Count);
			else
#endif
			if (((CFastString*)Storage)->GetCStr()) Shown.assign(((CFastString*)Storage)->GetCStr(), ((CFastString*)Storage)->GetLength());
			EndDisabled();
			InputText(Label, Shown.data(), Shown.size() + 1, ImGuiInputTextFlags_ReadOnly);
			BeginDisabled();
		}
		else
		{
			InputText(Label, Value.Text, sizeof(Value.Text));
		}
		break;
	case CMwStack::ITEM_OBJECT:
		InputTextWithHint(Label, "nod address (hex)", Value.Text, sizeof(Value.Text), ImGuiInputTextFlags_CharsHexadecimal);
		break;
	default:
		TextDisabled("%s: type not supported", Label);
		break;
	}
	if (ReadOnly) EndDisabled();
}

static const char* ProcResultToStr(uint32_t Result)
{
	switch (Result)
	{
	case 0: return "\\$6f6OK";
	case 2: return "\\$f66Invalid arguments (2)";
	case 8: return "\\$f66Script error (8)";
	case UINT_MAX: return "\\$f66Not callable";
	default: return "\\$fa6Unknown result";
	}
}

void NodExplorerModule::RenderProcCall(CMwNod* Nod, CMwMemberInfoProc* Proc, const std::vector<CMwMemberInfoProc::Param>& Params)
{
	ProcCallState& State = ProcCalls[{ Nod, Proc }];
	if (State.Values.size() != Params.size()) State.Values.assign(Params.size(), ProcCallState::ParamValue{});

	bool CanCall = true;
	for (size_t ParamIdx = 0; ParamIdx < Params.size(); ParamIdx++)
	{
		const CMwMemberInfoProc::Param& Param = Params[ParamIdx];
		ProcCallState::ParamValue& Value = State.Values[ParamIdx];
		CMwStack::ItemType ItemType = TwinkTrackmania::GetProcParamItemType(Param.Type);
		bool IsInput = Param.Flags & CMwMemberInfoProc::PARAM_IN;
		std::string Label = std::format("{}{}", Param.Name ? Param.Name : "?", IsInput ? "" : " (out)");

		PushID((int)ParamIdx);
		if (ItemType == CMwStack::ITEM_MEMBER)
		{
			TextDisabled("%s: type not supported", Label.c_str());
			CanCall = false;
		}
		else if (IsInput)
		{
			RenderProcValue(Twinkie, ItemType, Label.c_str(), Value, false);
		}
		else if (!State.HasResult)
		{
			TextDisabled("%s", Label.c_str());
		}
		else if (ItemType == CMwStack::ITEM_OBJECT)
		{
			CMwNod* OutNod = *(CMwNod**)Value.Storage;
			if (OutNod) RenderNod(OutNod, Label, nullptr);
			else TextDisabled("%s: null", Label.c_str());
		}
		else
		{
			RenderProcValue(Twinkie, ItemType, Label.c_str(), Value, true);
		}
		PopID();
	}

	if (!CanCall) BeginDisabled();
	if (Button("Call"))
	{
		std::vector<CMwStack::Item> Args;
		for (size_t ParamIdx = 0; ParamIdx < Params.size(); ParamIdx++)
		{
			const CMwMemberInfoProc::Param& Param = Params[ParamIdx];
			ProcCallState::ParamValue& Value = State.Values[ParamIdx];
			CMwStack::ItemType ItemType = TwinkTrackmania::GetProcParamItemType(Param.Type);
			bool IsInput = Param.Flags & CMwMemberInfoProc::PARAM_IN;
			bool IsOutput = Param.Flags & CMwMemberInfoProc::PARAM_OUT;

			if (IsInput and ItemType == CMwStack::ITEM_OBJECT)
			{
				uintptr_t Address = 0;
				try { if (Value.Text[0]) Address = (uintptr_t)std::stoull(Value.Text, nullptr, 16); }
				catch (...) { Address = 0; }
				*(CMwNod**)Value.Storage = (CMwNod*)Address;
			}
			else if (IsInput and not IsOutput and ItemType == CMwStack::ITEM_STRING)
			{
				Value.NarrowText = Value.Text;
				auto String = (CFastString*)Value.Storage;
				String->Set(Value.NarrowText.data(), (uint32_t)Value.NarrowText.size());
			}
#ifdef X64
			else if (IsInput and not IsOutput and ItemType == CMwStack::ITEM_WSTRING)
			{
				Value.WideText = Utf8ToWide(Value.Text);
				auto String = (CFastStringInt*)Value.Storage;
				String->CStr = Value.WideText.data();
				String->Count = (uint32_t)Value.WideText.size();
			}
#endif

			Args.push_back(CMwStack::Item{ Value.Storage, ItemType });
		}

		State.Result = Twinkie->CallProc(Nod, Proc, Args);
		State.HasResult = true;
	}
	if (!CanCall) EndDisabled();

	if (State.HasResult)
	{
		SameLine();
		Text("%s", ProcResultToStr(State.Result));
	}
}

void NodExplorerModule::RenderMenu()
{
	if (MenuItem(ICON_FK_CUBE " Nod Explorer", nullptr, Visible))
	{
		Visible = !Visible;
	}
}

void NodExplorerModule::RenderNodInfoClassInfo(CMwClassInfo* ClassInfo)
{
	{
		std::string Copyable = std::format("{:p}", (void*)NodInfo->Nod);
		if (Selectable((std::string("Copy: ") + Copyable + " (nod ptr)").c_str()))
		{
			SetClipboardText(Copyable.c_str());
			NodInfoPopup = false;
		}
	}
	{
		std::string Copyable = ClassInfo->ClassName;
		if (Selectable((std::string("Copy: ") + Copyable).c_str()))
		{
			SetClipboardText(Copyable.c_str());
			NodInfoPopup = false;
		}
	}
	{
		std::string Copyable = std::format("{:x}", ClassInfo->ClassID);
		if (Selectable((std::string("Copy: ") + Copyable).c_str()))
		{
			SetClipboardText(Copyable.c_str());
			NodInfoPopup = false;
		}
	}
	{
		void* ClassInfoAddr = reinterpret_cast<void*>(ClassInfo);
		std::string Copyable = std::format("{:p}", ClassInfoAddr);
		if (Selectable((std::string("Copy: ") + Copyable + " (class info ptr)").c_str()))
		{
			SetClipboardText(Copyable.c_str());
			NodInfoPopup = false;
		}
	}
}

void NodExplorerModule::RenderNodInfoMemberInfo()
{
	CMwMemberInfo* MemberInfo = ChildInfo->MemberInfo;
	{
		std::string Copyable = MemberInfo->MemberName;
		if (Selectable((std::string("Copy: ") + Copyable).c_str()))
		{
			SetClipboardText(Copyable.c_str());
			NodInfoPopup = false;
		}
	}
	{
		std::string Copyable = std::format("{:x}", MemberInfo->MemberID);
		if (Selectable((std::string("Copy: ") + Copyable).c_str()))
		{
			SetClipboardText(Copyable.c_str());
			NodInfoPopup = false;
		}
	}
	{
		void* MemberInfoAddr = reinterpret_cast<void*>(MemberInfo);
		std::string Copyable = std::format("{:p}", MemberInfoAddr);
		if (Selectable((std::string("Copy: ") + Copyable + " (member info ptr)").c_str()))
		{
			SetClipboardText(Copyable.c_str());
			NodInfoPopup = false;
		}
	}
	{
		std::string Copyable = g_MemberTypeNames[(size_t)MemberInfo->GetType()];
		if (Selectable((std::string("Copy: ") + Copyable + "").c_str()))
		{
			SetClipboardText(Copyable.c_str());
			NodInfoPopup = false;
		}
	}
	{
		std::string Copyable = std::format("{:p}", ChildInfo->MemberPtr);
		if (Selectable((std::string("Copy: ") + Copyable + " (ptr to member itself)").c_str()))
		{
			SetClipboardText(Copyable.c_str());
			NodInfoPopup = false;
		}
	}
	if (ChildInfo->IsString)
	{
		SeparatorText("Preview");
		PreviewGameString(ChildInfo->StringValue);
	}
	if (ChildInfo->MemberNodItself)
	{
		Separator();

		CMwClassInfo* MemberNodClassInfo =
#ifdef X64
			nullptr;
		if (ChildInfo->MemberInfo->GetType() == CMwMemberInfo::CLASSNOTPERSISTENT)
		{
			MemberNodClassInfo = ((CMwMemberInfoClass*)ChildInfo->MemberInfo)->GetClassInfo();
		}
		else
		{
			MemberNodClassInfo =
#endif
				ChildInfo->MemberNodItself->MwGetClassInfo();
#ifdef X64
		}
#endif
		RenderNodInfoClassInfo(MemberNodClassInfo);
	}
}

void NodExplorerModule::RenderInterface()
{
	static struct
	{
		uintptr_t Addr = 0;
		bool IsSafe = false;
	} OtherNod;

	if (!Visible) return;

	Begin("NodExplorer", &Visible, TwinkUiState::DefaultWindowFlags() | ImGuiWindowFlags_MenuBar);

	if (BeginMenuBar())
	{
		if (BeginMenu("Options"))
		{
			MenuItem("Edit read-only members", nullptr, &EditReadOnly);
			SetItemTooltip("Read-only members are shown as text. Turn this on to edit them anyway; the game may ignore or overwrite the change.");
			ImGui::EndMenu();
		}
		EndMenuBar();
	}

	BeginTabBar("NodExplorerTabBar");

	if (BeginTabItem("App", nullptr, ImGuiTabItemFlags_NoCloseWithMiddleMouseButton))
	{
		RenderNod(Twinkie->GetApp(), "App");
		EndTabItem();
	}

	if (BeginTabItem("Other", nullptr, ImGuiTabItemFlags_NoCloseWithMiddleMouseButton))
	{
		static uint64_t Temp = 0;
		InputScalar("Address", ImGuiDataType_U64, &Temp, nullptr, nullptr, "%x");
		SameLine();
		if (Button(">"))
		{
			bool PtrSafe = false;
			bool VftableSafe = false;

			PtrSafe = IsAddrSafeSlow(Temp);
			if (PtrSafe) VftableSafe = IsAddrSafeSlow(*(uintptr_t*)Temp);

			bool IsSafe = PtrSafe and VftableSafe;

			if (OtherNod.IsSafe and not IsSafe)
			{
				// do nothing...
			}
			else if (IsSafe)
			{
				OtherNod.Addr = Temp;
				OtherNod.IsSafe = IsSafe;
			}
		}

		if (OtherNod.IsSafe)
		{
			RenderNod((CMwNod*)OtherNod.Addr, "Other");
		}

		EndTabItem();
	}

	for (size_t Idx = 0; Idx < Explored.size();)
	{
		ExploredNod& Item = Explored[Idx];
		bool Open = true;
		std::string Label = std::format("{}##Explored{}", Item.Name, Item.Id);
		if (BeginTabItem(Label.c_str(), &Open, Item.Select ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None))
		{
			RenderNod(Item.Nod, Item.Name, nullptr, Item.ClassInfo);
			EndTabItem();
		}
		Item.Select = false;
		if (Open) Idx++;
		else Explored.erase(Explored.begin() + (std::ptrdiff_t)Idx);
	}

	EndTabBar();

	End();

	if (NodInfoPopup)
	{
		Begin("##NodExplorerNodInfoPopup", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | TwinkUiState::DefaultWindowFlags());

		if (!IsWindowFocused())
		{
			NodInfoPopup = false;
			if (NodInfo)
			{
				delete NodInfo;
				NodInfo = nullptr;

				End();
				goto ContinueAfterRender;
			}
		}
		else if (!HasSetWindowPositionForPopup)
		{
			HasSetWindowPositionForPopup = true;
			SetWindowPos(GetMousePos());
		}

		if (NodInfo)
		{
			std::string Copyable = NodInfo->Name;
			if (Selectable((std::string("Copy: ") + Copyable).c_str()))
			{
				SetClipboardText(Copyable.c_str());
				NodInfoPopup = false;
			}

			RenderNodInfoClassInfo(NodInfo->ClassInfo);
		}


		End();
	}
	else if (MemberInfoPopup)
	{
		Begin("##NodExplorerMemberInfoPopup", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | TwinkUiState::DefaultWindowFlags());

		if (!IsWindowFocused())
		{
			MemberInfoPopup = false;
			if (ChildInfo)
			{
				delete ChildInfo;
				ChildInfo = nullptr;

				End();
				goto ContinueAfterRender;
			}
		}
		else if (!HasSetWindowPositionForPopup)
		{
			HasSetWindowPositionForPopup = true;
			SetWindowPos(GetMousePos());
		}

		RenderNodInfoMemberInfo();

		End();
	}

ContinueAfterRender:
	if (HasSetWindowPositionForPopup and (!NodInfoPopup and !MemberInfoPopup))
	{
		HasSetWindowPositionForPopup = false;
	}
	return;
}

void NodExplorerModule::Explore(const std::string& TabName, CMwNod* Nod, CMwClassInfo* ClassInfo)
{
	Explored.push_back({ TabName, Nod, ClassInfo, NextExploredId++, true });
	Visible = true;
}

MODULE_EXPORT(NodExplorerModule);