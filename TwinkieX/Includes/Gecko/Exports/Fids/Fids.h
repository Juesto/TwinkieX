#pragma once
#include <Gecko/ScriptManager.h>

class CMwNod;

namespace Gecko::Exports::Fids
{
	enum class Root
	{
		Game,
		User,
		ProgramData,
		Resource,
		Fake
	};

	CMwNod* GetRootFolder(Root Which);
	std::filesystem::path GetFolderPath(CMwNod* Folder);
	std::vector<CMwNod*> RootFolders();
	std::vector<CMwNod*> SubFolders(CMwNod* Folder);
	std::vector<CMwNod*> FolderFiles(CMwNod* Folder);
	std::wstring FolderName(CMwNod* Folder);
	std::wstring FileName(CMwNod* Fid);
	std::wstring FullPath(CMwNod* Fid);
	CMwNod* LoadedNod(CMwNod* Fid);
	CMwNod* LoadNod(CMwNod* Fid);
	bool ExtractFile(CMwNod* Fid);
	bool LooksLikeFidsFolder(CMwNod* Candidate);
	void Registrar(asIScriptEngine* Engine);
}
