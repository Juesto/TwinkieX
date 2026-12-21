#pragma once
#include <Utils/Offsets.h>
#include <string>

class CMwNod;

namespace TwinkieX::Fids
{
	TWINKIEX_API CMwNod* GetGame(const std::string& Path);
	TWINKIEX_API CMwNod* GetUser(const std::string& Path);
	TWINKIEX_API CMwNod* GetProgramData(const std::string& Path);
	TWINKIEX_API CMwNod* GetResource(const std::string& Path);
	TWINKIEX_API CMwNod* GetFake(const std::string& Path);

	TWINKIEX_API CMwNod* GetGameFolder(const std::string& Path);
	TWINKIEX_API CMwNod* GetUserFolder(const std::string& Path);
	TWINKIEX_API CMwNod* GetProgramDataFolder(const std::string& Path);
	TWINKIEX_API CMwNod* GetResourceFolder(const std::string& Path);
	TWINKIEX_API CMwNod* GetFakeFolder(const std::string& Path);

	TWINKIEX_API CMwNod* GetFidsFile(CMwNod* Fids, const std::string& Path);
	TWINKIEX_API CMwNod* GetFidsFolder(CMwNod* Fids, const std::string& Path);
	TWINKIEX_API std::string GetFullPath(CMwNod* Fid);

	TWINKIEX_API CMwNod* Preload(CMwNod* Fid);
	TWINKIEX_API bool Extract(CMwNod* Fid, bool HookMethod = false);
	TWINKIEX_API bool UpdateTree(CMwNod* Fids, bool WithFiles = true);
}
