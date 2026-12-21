#pragma once
#include <Windows.h>
#include <ShlObj.h>
#include <filesystem>
#include <system_error>

namespace Folders
{
	inline std::filesystem::path Ensure(std::filesystem::path Folder)
	{
		std::error_code Error;
		std::filesystem::create_directories(Folder, Error);
		return Folder;
	}

	inline std::filesystem::path Documents()
	{
		wchar_t* Buffer = nullptr;
		std::filesystem::path Folder;
		if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_CREATE, nullptr, &Buffer)) and Buffer) Folder = Buffer;
		CoTaskMemFree(Buffer);
		return Folder;
	}
}
