#include "pch.h"
#include "FidExplorerModule.h"
#include <Modules/ModuleAutoExport.h>
#include <Modules/NodExplorerModule/NodExplorerModule.h>
#include <Twinkie/TwinkUi/TwinkUi.h>
#include <Gecko/Exports/Fids/Fids.h>
#include <Gecko/Exports/Trackmania/Trackmania.h>
#include <GlyphTable/IconsForkAwesome.h>

using namespace ImGui;
namespace Fids = Gecko::Exports::Fids;
using Gecko::Exports::Trackmania::ToUtf8;

static const ImVec4 LoadedColor = ImVec4(0.45f, 0.9f, 0.35f, 1.0f);

template<typename ModuleT>
static ModuleT* FindModule(std::string_view Id)
{
	if (not TwinkUiState::UiMgr) return nullptr;
	for (IModule* Module : TwinkUiState::UiMgr->Modules)
	{
		if (Module and std::string_view(Module->ID) == Id) return static_cast<ModuleT*>(Module);
	}
	return nullptr;
}

static std::wstring Lower(std::wstring Text)
{
	std::transform(Text.begin(), Text.end(), Text.begin(), [](wchar_t Char) { return (wchar_t)towlower(Char); });
	return Text;
}

bool IsPackFileName(const std::wstring& Name)
{
	std::wstring Low = Lower(Name);
	for (const wchar_t* Extension : { L".pak", L".zip", L".pack.gbx" })
	{
		size_t Length = wcslen(Extension);
		if (Low.size() >= Length and Low.compare(Low.size() - Length, Length, Extension) == 0) return true;
	}
	return false;
}

static void ExploreNod(CMwNod* Nod, const std::wstring& Name)
{
	if (auto Explorer = FindModule<NodExplorerModule>("NodExplorerModule")) Explorer->Explore(ToUtf8(Name), Nod, nullptr);
}

static size_t ForEachFile(CMwNod* Folder, const std::function<void(CMwNod*)>& Action, int Depth = 0)
{
	if (!Folder or Depth > 32) return 0;
	size_t Count = 0;
	for (CMwNod* Fid : Fids::FolderFiles(Folder))
	{
		if (!Fid) continue;
		Action(Fid);
		Count++;
	}
	for (CMwNod* Sub : Fids::SubFolders(Folder)) Count += ForEachFile(Sub, Action, Depth + 1);
	return Count;
}

std::vector<CMwNod*> FindPackFiles()
{
	std::vector<CMwNod*> Packs;
	for (CMwNod* Root : Fids::RootFolders())
	{
		ForEachFile(Root, [&Packs](CMwNod* Fid)
		{
			if (IsPackFileName(Fids::FileName(Fid)) and std::find(Packs.begin(), Packs.end(), Fid) == Packs.end()) Packs.push_back(Fid);
		});
	}
	return Packs;
}

static void ExtractFolder(ILoggert* Loggert, CMwNod* Folder, const std::wstring& Name)
{
	size_t Extracted = 0;
	size_t Total = ForEachFile(Folder, [&Extracted](CMwNod* Fid) { if (Fids::ExtractFile(Fid)) Extracted++; });
	Loggert->print(LogFormat("Extracted {} of {} files from {}", Extracted, Total, ToUtf8(Name)));
}

static void LoadFolder(ILoggert* Loggert, CMwNod* Folder, const std::wstring& Name)
{
	size_t Loaded = 0;
	size_t Total = ForEachFile(Folder, [&Loaded](CMwNod* Fid) { if (Fids::LoadedNod(Fid) or Fids::LoadNod(Fid)) Loaded++; });
	Loggert->print(LogFormat("Loaded {} of {} files from {}", Loaded, Total, ToUtf8(Name)));
}

static void RenderFileButtons(ILoggert* Loggert, CMwNod* Fid, const std::wstring& Name, bool& Loaded)
{
	if (SmallButton("Extract"))
	{
		bool Done = Fids::ExtractFile(Fid);
		Loggert->print(LogFormat("{} {}", Done ? "Extracted" : "Couldn't extract", ToUtf8(Fids::FullPath(Fid))));
	}
	SameLine();

	CMwNod* Nod = Fids::LoadedNod(Fid);
	Loaded = Nod != nullptr;
	if (Nod)
	{
		if (SmallButton("Nod")) ExploreNod(Nod, Name);
	}
	else if (SmallButton("Preload Nod"))
	{
		if (!Fids::LoadNod(Fid)) Loggert->print(LogFormat("Couldn't load {}", ToUtf8(Fids::FullPath(Fid))));
	}
	SameLine();
}

void FidExplorerModule::RenderFile(CMwNod* Fid)
{
	std::wstring FileLabel = Fids::FileName(Fid);
	if (Filter[0] and Lower(FileLabel).find(Lower(Gecko::Exports::Trackmania::FromUtf8(Filter))) == std::wstring::npos) return;
	if (OnlyLoaded and !Fids::LoadedNod(Fid)) return;

	PushID(Fid);
	bool Loaded = false;
	RenderFileButtons(Loggert, Fid, FileLabel, Loaded);
	if (IsPackFileName(FileLabel))
	{
		if (SmallButton("Explore Pack"))
		{
			if (auto Packs = FindModule<PackExplorerModule>("PackExplorerModule")) Packs->Open(Fid);
		}
		SameLine();
	}
	if (Loaded) TextColored(LoadedColor, "%s", ToUtf8(FileLabel).c_str());
	else TextUnformatted(ToUtf8(FileLabel).c_str());
	if (IsItemHovered()) SetTooltip("%s", ToUtf8(Fids::FullPath(Fid)).c_str());
	PopID();
}

void FidExplorerModule::RenderFolder(CMwNod* Folder, const std::wstring& Label)
{
	PushID(Folder);
	if (SmallButton("Extract")) ExtractFolder(Loggert, Folder, Label);
	SameLine();
	bool Open = TreeNodeEx("##Folder", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", ToUtf8(Label).c_str());
	if (Open)
	{
		for (CMwNod* Sub : Fids::SubFolders(Folder))
		{
			if (Sub) RenderFolder(Sub, Fids::FolderName(Sub));
		}
		if (ShowFiles)
		{
			for (CMwNod* Fid : Fids::FolderFiles(Folder))
			{
				if (Fid) RenderFile(Fid);
			}
		}
		TreePop();
	}
	PopID();
}

void FidExplorerModule::RenderMenu()
{
	if (MenuItem(ICON_FK_FOLDER " Fid Explorer", nullptr, Visible)) Visible = !Visible;
}

void FidExplorerModule::RenderInterface()
{
	if (!Visible) return;

	if (!Begin("Fid Explorer", &Visible, TwinkUiState::DefaultWindowFlags() | ImGuiWindowFlags_MenuBar))
	{
		End();
		return;
	}

	std::vector<CMwNod*> Roots = Fids::RootFolders();

	if (BeginMenuBar())
	{
		if (BeginMenu("Settings"))
		{
			MenuItem("Show files", nullptr, &ShowFiles);
			MenuItem("Only loaded files", nullptr, &OnlyLoaded);
			SetNextItemWidth(200.0f);
			InputTextWithHint("##Filter", "Filter files", Filter, sizeof(Filter));
			ImGui::EndMenu();
		}
		if (BeginMenu("Fids"))
		{
			for (CMwNod* Root : Roots)
			{
				bool Shown = std::find(HiddenRoots.begin(), HiddenRoots.end(), Root) == HiddenRoots.end();
				if (MenuItem(ToUtf8(Fids::GetFolderPath(Root).wstring()).c_str(), nullptr, Shown))
				{
					if (Shown) HiddenRoots.push_back(Root);
					else std::erase(HiddenRoots, Root);
				}
			}
			ImGui::EndMenu();
		}
		EndMenuBar();
	}

	if (Roots.empty()) TextUnformatted("The game's file folders weren't found yet");

	for (CMwNod* Root : Roots)
	{
		if (std::find(HiddenRoots.begin(), HiddenRoots.end(), Root) != HiddenRoots.end()) continue;
		RenderFolder(Root, Fids::GetFolderPath(Root).wstring());
	}

	End();
}

static void CollectFolders(CMwNod* Nod, std::vector<CMwNod*>& Folders)
{
	if (!TwinkTrackmania::IsNodKindOf(Nod, "CMwNod")) return;
	auto Add = [&Folders](CMwNod* Candidate)
	{
		if (std::find(Folders.begin(), Folders.end(), Candidate) == Folders.end() and Fids::LooksLikeFidsFolder(Candidate)) Folders.push_back(Candidate);
	};

	Add(Nod);
	for (uintptr_t Offset = sizeof(void*); Offset < 0x200; Offset += sizeof(void*))
	{
		if (!TwinkTrackmania::IsReadable((uintptr_t)Nod + Offset, sizeof(void*))) break;
		Add(ReadAddr(CMwNod*, (uintptr_t)Nod + Offset));
	}
}

void PackExplorerModule::Open(CMwNod* PackFid)
{
	Visible = true;
	for (size_t Idx = 0; Idx < Packs.size(); Idx++)
	{
		if (Packs[Idx].Fid == PackFid)
		{
			Selected = Idx;
			return;
		}
	}

	OpenedPack Pack;
	Pack.Fid = PackFid;
	Pack.Nod = Fids::LoadedNod(PackFid);
	if (!Pack.Nod) Pack.Nod = Fids::LoadNod(PackFid);
	CollectFolders(Pack.Nod, Pack.Folders);
	Packs.push_back(std::move(Pack));
	Selected = Packs.size() - 1;
}

void PackExplorerModule::RenderFile(CMwNod* Fid)
{
	std::wstring FileLabel = Fids::FileName(Fid);
	PushID(Fid);
	bool Loaded = false;
	RenderFileButtons(Loggert, Fid, FileLabel, Loaded);
	if (Loaded) TextColored(LoadedColor, "%s", ToUtf8(FileLabel).c_str());
	else TextUnformatted(ToUtf8(FileLabel).c_str());
	if (IsItemHovered()) SetTooltip("%s", ToUtf8(Fids::FullPath(Fid)).c_str());
	PopID();
}

void PackExplorerModule::RenderFolder(CMwNod* Folder, const std::wstring& Label)
{
	PushID(Folder);
	if (SmallButton("Load Fids")) LoadFolder(Loggert, Folder, Label);
	SameLine();
	if (SmallButton("Extract")) ExtractFolder(Loggert, Folder, Label);
	SameLine();
	if (TreeNodeEx("##Folder", ImGuiTreeNodeFlags_SpanAvailWidth, "%s", ToUtf8(Label).c_str()))
	{
		for (CMwNod* Sub : Fids::SubFolders(Folder))
		{
			if (Sub) RenderFolder(Sub, Fids::FolderName(Sub));
		}
		if (ShowFiles)
		{
			for (CMwNod* Fid : Fids::FolderFiles(Folder))
			{
				if (Fid) RenderFile(Fid);
			}
		}
		TreePop();
	}
	PopID();
}

void PackExplorerModule::RenderMenu()
{
	if (MenuItem(ICON_FK_ARCHIVE " Pack Explorer", nullptr, Visible)) Visible = !Visible;
}

void PackExplorerModule::RenderInterface()
{
	if (!Visible) return;

	if (!Begin("Pack Explorer", &Visible, TwinkUiState::DefaultWindowFlags() | ImGuiWindowFlags_MenuBar))
	{
		End();
		return;
	}

	if (BeginMenuBar())
	{
		if (BeginMenu("Settings"))
		{
			MenuItem("Show files", nullptr, &ShowFiles);
			if (MenuItem("Close all packs")) Packs.clear();
			ImGui::EndMenu();
		}
		if (BeginMenu("Container"))
		{
			for (size_t Idx = 0; Idx < Packs.size(); Idx++)
			{
				if (MenuItem(ToUtf8(Fids::FileName(Packs[Idx].Fid)).c_str(), nullptr, Idx == Selected)) Selected = Idx;
			}
			if (!Packs.empty()) Separator();
			if (BeginMenu("Open a pack"))
			{
				bool Any = false;
				for (CMwNod* Root : Fids::RootFolders())
				{
					ForEachFile(Root, [this, &Any](CMwNod* Fid)
					{
						std::wstring PackName = Fids::FileName(Fid);
						if (!IsPackFileName(PackName)) return;
						Any = true;
						PushID(Fid);
						if (MenuItem(ToUtf8(PackName).c_str())) Open(Fid);
						PopID();
					});
				}
				if (!Any) TextUnformatted("No packs were found in the game's folders");
				ImGui::EndMenu();
			}
			ImGui::EndMenu();
		}
		EndMenuBar();
	}

	if (Packs.empty())
	{
		TextUnformatted("Open a pack from Container, or with Explore Pack in the Fid Explorer");
	}
	else
	{
		if (Selected >= Packs.size()) Selected = 0;
		OpenedPack& Pack = Packs[Selected];
		std::wstring PackName = Fids::FileName(Pack.Fid);
		if (!Pack.Nod)
		{
			Text("%s couldn't be loaded", ToUtf8(PackName).c_str());
			if (Button("Try again"))
			{
				Pack.Nod = Fids::LoadNod(Pack.Fid);
				CollectFolders(Pack.Nod, Pack.Folders);
			}
		}
		else
		{
			CMwClassInfo* Class = Pack.Nod->MwGetClassInfo();
			Text("%s (%s, %zu folders)", ToUtf8(PackName).c_str(), Class ? Class->GetName().c_str() : "?", Pack.Folders.size());
			SameLine();
			if (SmallButton("Nod")) ExploreNod(Pack.Nod, PackName);
			if (Pack.Folders.empty()) TextUnformatted("This pack has no file folders of its own: its files are in the Fid Explorer's folders");
			for (CMwNod* Folder : Pack.Folders)
			{
				std::wstring Label = Fids::FolderName(Folder);
				RenderFolder(Folder, Label.empty() ? PackName : Label);
			}
		}
	}

	End();
}

MODULE_EXPORT(FidExplorerModule);
MODULE_EXPORT(PackExplorerModule);
