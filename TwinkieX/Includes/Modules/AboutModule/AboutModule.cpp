#include "pch.h"
#include "AboutModule.h"
#include <Modules/ModuleAutoExport.h>
#include <Twinkie/TwinkUi/TwinkUi.h>

AboutModule::AboutModule(TwinkTrackmania& Twinkie, ILoggert& Loggert) : IModule{ Twinkie, Loggert, "AboutModule", "About" }
{
	Loader.Load(IDB_PNG1, L"PNG");
}

AboutModule::~AboutModule() {}

void AboutModule::RenderInterface()
{
	using namespace ImGui;

	if (not AboutWindowVisible) return;

	if (not BannerLoaded)
	{
		BannerLoaded = true;
		TwinkieXBanner.From(Loader.Data.data(), Loader.Data.size());
	}

	if (Begin("About", &AboutWindowVisible, ImGuiWindowFlags_AlwaysAutoResize | TwinkUiState::DefaultWindowFlags()))
	{
		Image(TwinkieXBanner.Get(), { 480, 180 });

		Text("TwinkieX for %s", GetGameFullName());
		Text("%s (built against %s)", TWINKIEX_VERSION, OPENPLANET_VERSION);

		Separator();

		Text("This version of TwinkieX is still \\$f00work-in-progress\\$z!");
	}

	End();
}

void AboutModule::RenderMenuMain()
{
	using namespace ImGui;

	if (MenuItem("About", nullptr, AboutWindowVisible))
		AboutWindowVisible = not AboutWindowVisible;
}

MODULE_EXPORT(AboutModule);