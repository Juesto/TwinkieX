// Precompiled headers.
#include "pch.h"

// Includes class definitions for the Twinkie class, used by (Twinkie gTwinkie).freopen_s((FILE**)stdout, "CONOUT$", "wb", stdout);
#include <Twinkie/Twinkie.h>
#include <DiscordGameSDK/DiscordStuff.h>
#include <Gecko/Gecko.h>
#include <ZipArchive/ZipArchive.h>
#include <fstream>

// The global Twinkie object, used to manage all other managers.
Twinkie gTwinkie;

// Behaviors

// Ctor and initializer, also registers some settings for TwinkUi
Twinkie::Twinkie()
{
	MinHookStatus = MH_Initialize();

#ifndef NDEBUG
	AllocConsole();
	freopen_s((FILE**)stdout, "CONOUT$", "w", stdout);
#endif

	wchar_t* Buffer = nullptr;
	SHGetKnownFolderPath(FOLDERID_Documents, 0, NULL, (wchar_t**)&Buffer);

	if (not Buffer) throw;

	DocumentsFolderPath = Buffer;
	CoTaskMemFree(Buffer);



	UiMgr.Logger.UpdateLogFileLoc(DocumentsFolderPath);

	Veridian::Register("Twinkie", "UiVisible", "Show UI", Veridian::VSettingType::VBool, &TwinkUiState::RenderUi,  true);

	Veridian::Register("Twinkie", "UiScale", "UI Scale", Veridian::VSettingType::VFloat, &this->UiMgr.UiScale);

	Veridian::Register("Twinkie", "FontPath", "Font path", Veridian::VSettingType::VString, &UiMgr.FontPath, false, { .AfterRender = [this](Veridian::VSetting*) 
	{
		ImGui::SameLine();
		if (ImGui::Button("Pick font file"))
		{
			if (this->UiMgr.FilePicker) delete this->UiMgr.FilePicker;
			this->UiMgr.FilePicker = new TwinkFilePicker(TwinkFilePicker::FilePickerPurpose::PickFont, DocumentsFolderPath / "TwinkieX\\Fonts");
		}
		ImGui::SameLine();
		if (ImGui::Button("X"))
		{
			this->UiMgr.DestroyCurrentFont = true;
		}
		return true;
		} 
	});

	Veridian::Register("Twinkie", "LogsVisible", "Show logs", Veridian::VSettingType::VBool, &UiMgr.Logger.Visible, true);

	Veridian::Register("Overlay", "EnableWindowCollapsing", "Enable window collapsing", Veridian::VSettingType::VBool, &UiMgr.EnableWindowCollapsing);
	Veridian::Register("Overlay", "EnableWindowDocking", "Enable window docking", Veridian::VSettingType::VBool, &UiMgr.EnableWindowDocking);
	Veridian::Register("Overlay", "EnableWindowDockingWithShift", "Enable window docking with shift", Veridian::VSettingType::VBool, &UiMgr.EnableWindowDockingWithShift);

	for (IModule*& Module : UiMgr.Modules)
	{
		Veridian::Register("Modules", Module->ID, Module->Name, Veridian::VSettingType::VBool, &Module->Enabled);
	}
}

Twinkie::~Twinkie()
{
	if (not TwinkUiState::ImGuiInit or TwinkUiState::ProcessTerminating) return;

	delete Gecko::TheScriptManager;
	
	MH_Uninitialize();
	ImPlot::DestroyContext();
#ifdef X64
	ImGui_ImplDX11_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
#else
	ImGui_ImplDX9_Shutdown();

	// PLEASE NOTE: DX9 shutdown IMMEDIATELY shuts down the current process. ANY CODE PAST THIS POINT WILL NOT BE RUN ON DX9.

	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
#endif
}

// END Behaviors

// Methods

static bool EndsWithNoCase(std::u8string_view Text, std::u8string_view Suffix)
{
	if (Text.size() < Suffix.size()) return false;
	return std::equal(Suffix.rbegin(), Suffix.rend(), Text.rbegin(), [](char8_t A, char8_t B)
	{
		return std::tolower((unsigned char)A) == std::tolower((unsigned char)B);
	});
}

static bool FileHasContents(const std::filesystem::path& Path, const std::vector<char8_t>& Data)
{
	std::error_code Error;
	if (std::filesystem::file_size(Path, Error) != Data.size() or Error) return false;

	std::ifstream In(Path, std::ios::binary);
	std::vector<char8_t> Existing(Data.size());
	return In.read((char*)Existing.data(), (std::streamsize)Existing.size()) and Existing == Data;
}

void Twinkie::LoadModuleArchive(const std::filesystem::path& ArchivePath)
{
#ifdef X64
	constexpr std::u8string_view Suffix = u8"X64.dll";
#else
	constexpr std::u8string_view Suffix = u8"X86.dll";
#endif
	std::string ArchiveName = ArchivePath.filename().string();

	ZipArchive Archive(ArchivePath);
	for (auto& File : Archive)
	{
		std::u8string_view Name = File.Filename;
		if (Name.find_first_of(u8"/\\") != std::u8string_view::npos or not EndsWithNoCase(Name, Suffix)) continue;

		std::error_code Error;
		std::filesystem::path Folder = std::filesystem::temp_directory_path(Error) / "TwinkieX" / "Modules" / ArchivePath.stem();
		std::filesystem::create_directories(Folder, Error);
		std::filesystem::path Extracted = Folder / std::filesystem::path(Name);
		LoggertTwink.verbose(LogFormat("Using {} from module {}, extracted to {}", (const char*)std::u8string(Name).c_str(), ArchiveName, Extracted.string()));

		if (not FileHasContents(Extracted, File.Data))
		{
			std::ofstream Out(Extracted, std::ios::binary | std::ios::trunc);
			if (not Out.write((const char*)File.Data.data(), (std::streamsize)File.Data.size()))
			{
				LoggertTwink.error(LogFormat("Couldn't extract module {} to {}", ArchiveName, Extracted.string()));
				return;
			}
		}

		LoggertTwink.print(LogFormat("Loading module {}", ArchiveName));
		if (HMODULE Module = LoadLibraryW(Extracted.wstring().c_str())) LoggertTwink.verbose(LogFormat("Loaded module {} at {:#x}", ArchiveName, (uintptr_t)Module));
		else LoggertTwink.error(LogFormat("Couldn't load module {}: error {}", ArchiveName, GetLastError()));
		return;
	}

	LoggertTwink.print(LogFormat("Module {} has no *{} at its root, skipping it", ArchiveName, (const char*)std::u8string(Suffix).c_str()));
}

void Twinkie::Update()
{
	auto Start = std::chrono::steady_clock::now();
	LoggertTwink.print(u8"Creating the script engine");
	Gecko::TheScriptManager = new Gecko::ScriptManager();
	Gecko::TheScriptManager->ImportsPath = DocumentsFolderPath / "TwinkieX\\Imports";
	LoggertTwink.print(LogFormat("Script engine created in {} ms", LogMsSince(Start)));

	auto ScriptsFolder = DocumentsFolderPath / "TwinkieX\\Scripts";
	std::error_code FolderError;
	size_t PluginCount = 0;
	for (const auto& File : std::filesystem::directory_iterator(ScriptsFolder, FolderError))
	{
		// .op archives, and folders of .as files
		if (not File.is_directory() and File.path().extension() != ".op")
		{
			LoggertTwink.verbose(LogFormat("Skipping {}, it isn't a plugin folder or an .op archive", File.path().filename().string()));
			continue;
		}

		LoggertTwink.verbose(LogFormat("Adding plugin {}", File.path().string()));
		Gecko::TheScriptManager->AddFromFile(File.path(), u8"");
		PluginCount++;
	}
	if (FolderError) LoggertTwink.warn(LogFormat("Couldn't read the plugin folder {}: {}", ScriptsFolder.string(), FolderError.message()));
	LoggertTwink.print(LogFormat("Found {} plugins in {}", PluginCount, ScriptsFolder.string()));

	auto ModulesFolder = DocumentsFolderPath / "TwinkieX\\Modules";
	for (const auto& File : std::filesystem::directory_iterator(ModulesFolder, FolderError))
	{
		if (File.path().extension() != ".txm")
		{
			LoggertTwink.verbose(LogFormat("Skipping {}, it isn't a .txm module", File.path().filename().string()));
			continue;
		}

		LoadModuleArchive(File.path());
	}
	if (FolderError == std::errc::no_such_file_or_directory) LoggertTwink.verbose(LogFormat("No modules folder at {}", ModulesFolder.string()));
	else if (FolderError) LoggertTwink.warn(LogFormat("Couldn't read the modules folder {}: {}", ModulesFolder.string(), FolderError.message()));

	Gecko::TheScriptManager->BuildAll();

	LoggertTwink.print(u8"Setting up the overlay");
	this->UiMgr.Update(DocumentsFolderPath);
}

// END Methods