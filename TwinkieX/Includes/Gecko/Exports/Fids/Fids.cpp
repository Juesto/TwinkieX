#include "pch.h"
#include "Fids.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <Gecko/Exports/Trackmania/Trackmania.h>
#include <Twinkie/Twinkie.h>
#include <ModuleApi/Fids.h>
#include <ShlObj.h>

namespace Gecko::Exports::Fids
{
	static std::vector<GeckoExport> s_Exports;
#define FIDS_FN(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "Fids", Decl_, Fn_)
	using Gecko::Exports::Trackmania::FindNodMember;
	using Gecko::Exports::Trackmania::ReadNodText;
	using Gecko::Exports::Trackmania::ToUtf8;
	using Gecko::Exports::Trackmania::FromUtf8;

	static void Throw(const std::string& Message)
	{
		if (auto Ctx = asGetActiveContext()) Ctx->SetException(Message.c_str());
	}

	static std::vector<CMwNod*> ReadNods(CMwNod* Nod, std::string_view Name)
	{
		std::vector<CMwNod*> Nods;
		CMwMemberInfo* Member = FindNodMember(Nod, Name);
		if (!Member) return Nods;

		auto Storage = (const void*)gTwinkie.TrackmaniaMgr.ParamGet<uintptr_t>(Nod, Member);
		if (!Storage) return Nods;

		CMwNod* const* Items = nullptr;
		uint32_t Count = 0;
		if (Member->GetType() == CMwMemberInfo::CLASSBUFFER)
		{
			auto Buffer = (const CFastBufferGen*)Storage;
			Items = (CMwNod* const*)Buffer->Ptr;
			Count = Buffer->Size;
		}
		else if (Member->GetType() == CMwMemberInfo::CLASSARRAY)
		{
			auto Array = (const CFastArrayGen*)Storage;
			Items = (CMwNod* const*)Array->Ptr;
			Count = Array->Size;
		}
		if (!Items) return Nods;

		Nods.assign(Items, Items + Count);
		return Nods;
	}

	static std::wstring NormalPath(std::wstring Path)
	{
		std::replace(Path.begin(), Path.end(), L'/', L'\\');
		std::transform(Path.begin(), Path.end(), Path.begin(), [](wchar_t Char) { return (wchar_t)towlower(Char); });
		while (!Path.empty() and Path.back() == L'\\') Path.pop_back();
		return Path;
	}

	static bool IsUnder(const std::wstring& Path, const std::wstring& Parent)
	{
		if (Parent.empty() or Path.size() < Parent.size() or Path.compare(0, Parent.size(), Parent) != 0) return false;
		return Path.size() == Parent.size() or Path[Parent.size()] == L'\\';
	}

	static std::wstring KnownFolder(REFKNOWNFOLDERID Id)
	{
		PWSTR Buffer = nullptr;
		std::wstring Path;
		if (SUCCEEDED(SHGetKnownFolderPath(Id, 0, nullptr, &Buffer)) and Buffer) Path = Buffer;
		CoTaskMemFree(Buffer);
		return NormalPath(Path);
	}

	static std::wstring ExeFolder()
	{
		wchar_t Buffer[MAX_PATH] = {};
		GetModuleFileNameW(nullptr, Buffer, MAX_PATH);
		return NormalPath(std::filesystem::path(Buffer).parent_path().wstring());
	}

	static bool LooksLikeNodList(uintptr_t Storage, CMwMemberInfo::EType Type)
	{
		uintptr_t Items = 0;
		uint32_t Count = 0;
		if (Type == CMwMemberInfo::CLASSBUFFER)
		{
			if (!TwinkTrackmania::IsReadable(Storage, sizeof(CFastBufferGen))) return false;
			Items = (uintptr_t)((const CFastBufferGen*)Storage)->Ptr;
			Count = ((const CFastBufferGen*)Storage)->Size;
		}
		else if (Type == CMwMemberInfo::CLASSARRAY)
		{
			if (!TwinkTrackmania::IsReadable(Storage, sizeof(CFastArrayGen))) return false;
			Items = (uintptr_t)((const CFastArrayGen*)Storage)->Ptr;
			Count = ((const CFastArrayGen*)Storage)->Size;
		}
		else
		{
			return false;
		}
		if (Count == 0) return true;
		if (Count > 0x100000 or !TwinkTrackmania::IsReadable(Items, Count * sizeof(uintptr_t))) return false;
		uintptr_t First = ReadAddr(uintptr_t, Items);
		return First == 0 or (TwinkTrackmania::IsReadable(First, sizeof(uintptr_t)) and TwinkTrackmania::IsReadable(ReadAddr(uintptr_t, First), sizeof(uintptr_t)));
	}

	bool LooksLikeFidsFolder(CMwNod* Candidate)
	{
		static const auto Lists = []
		{
			std::vector<CMwMemberInfo*> Found;
			auto Class = Gecko::Exports::Trackmania::ClassNameToInfo.find("CSystemFids");
			if (Class == Gecko::Exports::Trackmania::ClassNameToInfo.end()) return Found;
			for (CMwMemberInfo* Member : *Class->second)
			{
				if (Member and Member->MemberName and (std::string_view(Member->MemberName) == "Trees" or std::string_view(Member->MemberName) == "Leaves")) Found.push_back(Member);
			}
			return Found;
		}();

		auto Address = (uintptr_t)Candidate;
		if (Lists.size() != 2 or !TwinkTrackmania::IsReadable(Address, sizeof(uintptr_t))) return false;
		for (CMwMemberInfo* Member : Lists)
		{
			if (TwinkTrackmania::IsVirtualGet(Member) or !LooksLikeNodList(Address + Member->MemberOffset, Member->GetType())) return false;
		}
		return TwinkTrackmania::IsNodKindOf(Candidate, "CSystemFids");
	}

	static std::vector<CMwNod*> FindRootFolders(std::string_view Kind = "CSystemFidsFolder")
	{
		std::vector<CMwNod*> Roots;
		auto Engine = (uintptr_t)gTwinkie.TrackmaniaMgr.GetSystemEngine();
		if (!Engine) return Roots;

		for (uintptr_t Offset = sizeof(void*); Offset < 0x100; Offset += sizeof(void*))
		{
			if (!TwinkTrackmania::IsReadable(Engine + Offset, sizeof(void*))) break;
			auto Candidate = ReadAddr(CMwNod*, Engine + Offset);
			if (std::find(Roots.begin(), Roots.end(), Candidate) != Roots.end()) continue;
			if (LooksLikeFidsFolder(Candidate) and TwinkTrackmania::IsNodKindOf(Candidate, Kind)) Roots.push_back(Candidate);
		}
		return Roots;
	}

	std::filesystem::path GetFolderPath(CMwNod* Folder)
	{
		return std::filesystem::path(ReadNodText(Folder, "FullDirName"));
	}

	static CMwNod* FolderIn(CMwNod* Fids, const std::string& Path);
	static CMwNod* FolderFromAncestorRoot(const std::wstring& Target);

	static std::wstring ResourceFolder()
	{
		return ExeFolder() + L"\\resource";
	}

	static CMwNod* FindFakeFolder()
	{
		for (CMwNod* Folder : FindRootFolders())
		{
			if (ReadNodText(Folder, "DirName") == L"<fake>" or NormalPath(ReadNodText(Folder, "FullDirName")) == L"<fake>") return Folder;
		}
		return nullptr;
	}

	CMwNod* GetRootFolder(Root Which)
	{
		std::wstring Parent;
		switch (Which)
		{
		case Root::Game: Parent = ExeFolder(); break;
		case Root::User: Parent = KnownFolder(FOLDERID_Documents); break;
		case Root::ProgramData: Parent = KnownFolder(FOLDERID_ProgramData); break;
		case Root::Resource: Parent = ResourceFolder(); break;
		case Root::Fake: return FindFakeFolder();
		default: return nullptr;
		}

		CMwNod* Best = nullptr;
		size_t BestLength = SIZE_MAX;
		for (CMwNod* Folder : FindRootFolders())
		{
			std::wstring Path = NormalPath(ReadNodText(Folder, "FullDirName"));
			if (Which != Root::Game and Which != Root::Resource and IsUnder(ExeFolder(), Path)) continue;
			if (Which != Root::Resource and IsUnder(Path, ResourceFolder())) continue;
			if (!IsUnder(Path, Parent) or Path.size() >= BestLength) continue;
			Best = Folder;
			BestLength = Path.size();
		}
		if (!Best and Which == Root::Game) return FolderFromAncestorRoot(Parent);
		if (!Best and Which == Root::User) return GetRootFolder(Root::Game);
		if (!Best and Which == Root::Resource) return FolderIn(GetRootFolder(Root::Game), "Resource");
		return Best;
	}

	static std::vector<std::wstring> SplitPath(const std::wstring& Path)
	{
		std::vector<std::wstring> Parts;
		std::wstring Current;
		for (wchar_t Char : Path)
		{
			if (Char == L'/' or Char == L'\\')
			{
				if (!Current.empty()) Parts.push_back(std::move(Current));
				Current.clear();
			}
			else
			{
				Current += Char;
			}
		}
		if (!Current.empty()) Parts.push_back(std::move(Current));
		return Parts;
	}

	static std::vector<std::wstring> SplitPath(const std::string& Path) { return SplitPath(FromUtf8(Path)); }

	static CMwNod* FindChild(CMwNod* Folder, std::string_view ListName, std::string_view NameMember, const std::wstring& Name)
	{
		for (CMwNod* Child : ReadNods(Folder, ListName))
		{
			if (Child and _wcsicmp(ReadNodText(Child, NameMember).c_str(), Name.c_str()) == 0) return Child;
		}
		return nullptr;
	}

	static CMwNod* ResolveFolder(CMwNod* Folder, const std::vector<std::wstring>& Parts, size_t Count)
	{
		for (size_t Idx = 0; Folder and Idx < Count; Idx++)
		{
			if (Parts[Idx] == L".") continue;
			Folder = FindChild(Folder, "Trees", "DirName", Parts[Idx]);
		}
		return Folder;
	}

	static CMwNod* FolderIn(CMwNod* Fids, const std::string& Path)
	{
		if (!Fids) return nullptr;
		std::vector<std::wstring> Parts = SplitPath(Path);
		return ResolveFolder(Fids, Parts, Parts.size());
	}

	static CMwNod* FolderFromAncestorRoot(const std::wstring& Target)
	{
		CMwNod* Ancestor = nullptr;
		std::wstring AncestorPath;
		std::vector<CMwNod*> Candidates;
		for (CMwNod* Root : FindRootFolders("CSystemFids"))
		{
			Candidates.push_back(Root);
			if (!TwinkTrackmania::IsNodKindOf(Root, "CSystemFidsDrive")) continue;
			for (CMwNod* Tree : ReadNods(Root, "Trees")) Candidates.push_back(Tree);
		}
		for (CMwNod* Folder : Candidates)
		{
			if (!TwinkTrackmania::IsNodKindOf(Folder, "CSystemFidsFolder")) continue;
			std::wstring Path = NormalPath(ReadNodText(Folder, "FullDirName"));
			if (!IsUnder(Target, Path) or (Ancestor and Path.size() <= AncestorPath.size())) continue;
			Ancestor = Folder;
			AncestorPath = Path;
		}
		if (!Ancestor) return nullptr;
		std::vector<std::wstring> Parts = SplitPath(Target.substr(AncestorPath.size()));
		return ResolveFolder(Ancestor, Parts, Parts.size());
	}

	static CMwNod* FileIn(CMwNod* Fids, const std::string& Path)
	{
		if (!Fids) return nullptr;
		std::vector<std::wstring> Parts = SplitPath(Path);
		if (Parts.empty()) return nullptr;
		CMwNod* Folder = ResolveFolder(Fids, Parts, Parts.size() - 1);
		return Folder ? FindChild(Folder, "Leaves", "FileName", Parts.back()) : nullptr;
	}

	static CMwNod* CheckedFolder(CMwNod* Fids)
	{
		if (!Fids) Throw("fids is null!");
		return Fids;
	}

	static CMwNod* CheckedFile(CMwNod* Fid)
	{
		if (!Fid) Throw("fid is null!");
		return Fid;
	}

	static CMwNod* GetGame(const std::string& Path) { return FileIn(GetRootFolder(Root::Game), Path); }
	static CMwNod* GetUser(const std::string& Path) { return FileIn(GetRootFolder(Root::User), Path); }
	static CMwNod* GetProgramData(const std::string& Path) { return FileIn(GetRootFolder(Root::ProgramData), Path); }
	static CMwNod* GetResource(const std::string& Path) { return FileIn(GetRootFolder(Root::Resource), Path); }
	static CMwNod* GetFake(const std::string& Path) { return FileIn(GetRootFolder(Root::Fake), Path); }
	static CMwNod* GetGameFolder(const std::string& Path) { return FolderIn(GetRootFolder(Root::Game), Path); }
	static CMwNod* GetUserFolder(const std::string& Path) { return FolderIn(GetRootFolder(Root::User), Path); }
	static CMwNod* GetProgramDataFolder(const std::string& Path) { return FolderIn(GetRootFolder(Root::ProgramData), Path); }
	static CMwNod* GetResourceFolder(const std::string& Path) { return FolderIn(GetRootFolder(Root::Resource), Path); }
	static CMwNod* GetFakeFolder(const std::string& Path) { return FolderIn(GetRootFolder(Root::Fake), Path); }

	static CMwNod* GetFidsFile(CMwNod* Fids, const std::string& Path)
	{
		return CheckedFolder(Fids) ? FileIn(Fids, Path) : nullptr;
	}

	static CMwNod* GetFidsFolder(CMwNod* Fids, const std::string& Path)
	{
		return CheckedFolder(Fids) ? FolderIn(Fids, Path) : nullptr;
	}

	static std::string GetFullPath(CMwNod* Fid)
	{
		return CheckedFile(Fid) ? ToUtf8(ReadNodText(Fid, "FullFileName")) : std::string();
	}

	static CMwNod* Preload(CMwNod* Fid)
	{
		return CheckedFile(Fid) ? gTwinkie.TrackmaniaMgr.LoadFidNod(Fid) : nullptr;
	}

	static std::wstring RelativeToRoot(const std::wstring& FullPath)
	{
		std::wstring Normal = NormalPath(FullPath);
		std::wstring Best;
		for (CMwNod* Folder : FindRootFolders())
		{
			std::wstring Root = NormalPath(ReadNodText(Folder, "FullDirName"));
			if (IsUnder(Normal, Root) and Root.size() > Best.size()) Best = Root;
		}
		if (Best.empty() or Normal.size() <= Best.size()) return {};
		return FullPath.substr(Best.size() + 1);
	}

	static bool Extract(CMwNod* Fid, bool)
	{
		if (!CheckedFile(Fid)) return false;

		std::wstring FullPath = ReadNodText(Fid, "FullFileName");
		std::error_code Error;
		if (std::filesystem::is_regular_file(std::filesystem::path(FullPath), Error)) return true;

		std::wstring Relative = RelativeToRoot(FullPath);
		if (Relative.empty()) return false;
		gTwinkie.TrackmaniaMgr.CallProc(Fid, "CopyToFileRelative", ToUtf8(Relative), false);

		for (Root Which : { Root::User, Root::Game })
		{
			std::filesystem::path Folder = GetFolderPath(GetRootFolder(Which));
			if (!Folder.empty() and std::filesystem::is_regular_file(Folder / Relative, Error)) return true;
		}
		return std::filesystem::is_regular_file(std::filesystem::path(FullPath), Error);
	}

	static void UpdateTree(CMwNod* Fids, bool WithFiles)
	{
		if (!CheckedFolder(Fids)) return;
		if (!TwinkTrackmania::IsNodKindOf(Fids, "CSystemFids"))
		{
			Throw("The folder isn't a CSystemFids");
			return;
		}
#ifdef X64
		using UpdateTreeFn = void(*)(CMwNod*, int);
#else
		using UpdateTreeFn = void(__thiscall*)(CMwNod*, int);
#endif
		((UpdateTreeFn)Virtual(O_V_CSYSTEMFIDS_UPDATETREE, Fids))(Fids, WithFiles ? 1 : 0);
	}

	/*
	!CompatMeta
	for     Fids
	with    CSystemFidFile@ GetGame(const string&in path)
	with    CSystemFidFile@ GetProgramData(const string&in path)
	with    CSystemFidsFolder@ GetGameFolder(const string&in path)
	with    CSystemFidsFolder@ GetProgramDataFolder(const string&in path)
	with    CSystemFidFile@ GetFidsFile(CSystemFidsFolder@ fids, const string&in path)
	with    CSystemFidsFolder@ GetFidsFolder(CSystemFidsFolder@ fids, const string&in path)
	with    string GetFullPath(CSystemFidFile@ fid)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	FIDS_FN("CSystemFidFile@ GetGame(const string&in path)", GetGame);
	FIDS_FN("CSystemFidFile@ GetProgramData(const string&in path)", GetProgramData);
	FIDS_FN("CSystemFidsFolder@ GetGameFolder(const string&in path)", GetGameFolder);
	FIDS_FN("CSystemFidsFolder@ GetProgramDataFolder(const string&in path)", GetProgramDataFolder);

	/*
	!CompatMeta
	for     Fids
	with    CSystemFidFile@ GetUser(const string&in path)
	with    CSystemFidsFolder@ GetUserFolder(const string&in path)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	FIDS_FN("CSystemFidFile@ GetUser(const string&in path)", GetUser);
	FIDS_FN("CSystemFidsFolder@ GetUserFolder(const string&in path)", GetUserFolder);
	FIDS_FN("CSystemFidFile@ GetFidsFile(CSystemFidsFolder@ fids, const string&in path)", GetFidsFile);
	FIDS_FN("CSystemFidsFolder@ GetFidsFolder(CSystemFidsFolder@ fids, const string&in path)", GetFidsFolder);
	FIDS_FN("string GetFullPath(CSystemFidFile@ fid)", GetFullPath);

	/*
	!CompatMeta
	for     Fids
	with    CSystemFidFile@ GetResource(const string&in path)
	with    CSystemFidsFolder@ GetResourceFolder(const string&in path)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	FIDS_FN("CSystemFidFile@ GetResource(const string&in path)", GetResource);
	FIDS_FN("CSystemFidsFolder@ GetResourceFolder(const string&in path)", GetResourceFolder);

	/*
	!CompatMeta
	for     Fids
	with    CSystemFidFile@ GetFake(const string&in path)
	with    CSystemFidsFolder@ GetFakeFolder(const string&in path)
	being   function
	declare deleted
	reason  TM1, TMO, TMSX and TMSLU have no fake drive, so these only find something in the games whose fake drive is called <fake>
	since   v1.0.0
	!CompatMeta
	*/
	FIDS_FN("CSystemFidFile@ GetFake(const string&in path)", GetFake);
	FIDS_FN("CSystemFidsFolder@ GetFakeFolder(const string&in path)", GetFakeFolder);

	/*
	!CompatMeta
	for     Fids
	with    CMwNod@ Preload(CSystemFidFile@ fid)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	FIDS_FN("CMwNod@ Preload(CSystemFidFile@ fid)", Preload);

	/*
	!CompatMeta
	for     Fids
	with    bool Extract(CSystemFidFile@ fid, bool hookMethod = false)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	FIDS_FN("bool Extract(CSystemFidFile@ fid, bool hookMethod = false)", Extract);

	/*
	!CompatMeta
	for     Fids
	with    void UpdateTree(CSystemFidsFolder@ fids, bool withFiles = true)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	FIDS_FN("void UpdateTree(CSystemFidsFolder@ fids, bool withFiles = true)", UpdateTree);

	std::vector<CMwNod*> RootFolders() { return FindRootFolders(); }
	std::vector<CMwNod*> SubFolders(CMwNod* Folder) { return ReadNods(Folder, "Trees"); }
	std::vector<CMwNod*> FolderFiles(CMwNod* Folder) { return ReadNods(Folder, "Leaves"); }
	std::wstring FolderName(CMwNod* Folder) { return ReadNodText(Folder, "DirName"); }
	std::wstring FileName(CMwNod* Fid) { return ReadNodText(Fid, "FileName"); }
	std::wstring FullPath(CMwNod* Fid) { return ReadNodText(Fid, "FullFileName"); }
	CMwNod* LoadNod(CMwNod* Fid) { return gTwinkie.TrackmaniaMgr.LoadFidNod(Fid); }
	bool ExtractFile(CMwNod* Fid) { return Extract(Fid, false); }

	CMwNod* LoadedNod(CMwNod* Fid)
	{
		CMwMemberInfo* Member = FindNodMember(Fid, "Nod");
		if (!Member or Member->GetType() != CMwMemberInfo::CLASS) return nullptr;
		CMwNod* Nod = gTwinkie.TrackmaniaMgr.ParamGet<CMwNod*>(Fid, Member);
		return TwinkTrackmania::IsNodKindOf(Nod, "CMwNod") ? Nod : nullptr;
	}

	void Registrar(asIScriptEngine* Engine)
	{
		RegisterAll(Engine, s_Exports);
	}
}

namespace TwinkieX::Fids
{
	namespace GF = Gecko::Exports::Fids;

	CMwNod* GetGame(const std::string& Path) { return GF::GetGame(Path); }
	CMwNod* GetUser(const std::string& Path) { return GF::GetUser(Path); }
	CMwNod* GetProgramData(const std::string& Path) { return GF::GetProgramData(Path); }
	CMwNod* GetResource(const std::string& Path) { return GF::GetResource(Path); }
	CMwNod* GetFake(const std::string& Path) { return GF::GetFake(Path); }
	CMwNod* GetGameFolder(const std::string& Path) { return GF::GetGameFolder(Path); }
	CMwNod* GetUserFolder(const std::string& Path) { return GF::GetUserFolder(Path); }
	CMwNod* GetProgramDataFolder(const std::string& Path) { return GF::GetProgramDataFolder(Path); }
	CMwNod* GetResourceFolder(const std::string& Path) { return GF::GetResourceFolder(Path); }
	CMwNod* GetFakeFolder(const std::string& Path) { return GF::GetFakeFolder(Path); }

	CMwNod* GetFidsFile(CMwNod* Fids, const std::string& Path) { return Fids ? GF::GetFidsFile(Fids, Path) : nullptr; }
	CMwNod* GetFidsFolder(CMwNod* Fids, const std::string& Path) { return Fids ? GF::GetFidsFolder(Fids, Path) : nullptr; }
	std::string GetFullPath(CMwNod* Fid) { return Fid ? GF::GetFullPath(Fid) : std::string(); }
	CMwNod* Preload(CMwNod* Fid) { return Fid ? GF::Preload(Fid) : nullptr; }
	bool Extract(CMwNod* Fid, bool HookMethod) { return Fid and GF::Extract(Fid, HookMethod); }

	bool UpdateTree(CMwNod* Fids, bool WithFiles)
	{
		if (not Fids or not TwinkTrackmania::IsNodKindOf(Fids, "CSystemFids")) return false;
		GF::UpdateTree(Fids, WithFiles);
		return true;
	}
}
