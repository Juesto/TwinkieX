#pragma once
#include <Modules/IModule.h>
#include <string>
#include <vector>

class FidExplorerModule : public IModule
{
	bool Visible = false;
	bool ShowFiles = true;
	bool OnlyLoaded = false;
	char Filter[128] = {};
	std::vector<CMwNod*> HiddenRoots;

	void RenderFolder(CMwNod* Folder, const std::wstring& Label);
	void RenderFile(CMwNod* Fid);

public:
	FidExplorerModule(TwinkTrackmania& Twinkie, ILoggert& Loggert) : IModule{ Twinkie, Loggert, "FidExplorerModule", "Fid Explorer" } {};
	virtual ~FidExplorerModule() = default;

	virtual void RenderInterface() override;
	virtual void RenderMenu() override;
};

class PackExplorerModule : public IModule
{
	struct OpenedPack
	{
		CMwNod* Fid = nullptr;
		CMwNod* Nod = nullptr;
		std::vector<CMwNod*> Folders;
	};

	bool Visible = false;
	bool ShowFiles = true;
	std::vector<OpenedPack> Packs;
	size_t Selected = 0;

	void RenderFolder(CMwNod* Folder, const std::wstring& Label);
	void RenderFile(CMwNod* Fid);

public:
	PackExplorerModule(TwinkTrackmania& Twinkie, ILoggert& Loggert) : IModule{ Twinkie, Loggert, "PackExplorerModule", "Pack Explorer" } {};
	virtual ~PackExplorerModule() = default;

	void Open(CMwNod* PackFid);

	virtual void RenderInterface() override;
	virtual void RenderMenu() override;
};

bool IsPackFileName(const std::wstring& Name);
std::vector<CMwNod*> FindPackFiles();
