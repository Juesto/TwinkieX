#include "pch.h"
#include <Twinkie/TwinkDiscordRP/TwinkDiscordRP.h>

TwinkDiscordRP::TwinkDiscordRP(TwinkTrackmania& TrackmaniaMgr)
{
    this->TrackmaniaMgr = &TrackmaniaMgr;

	HMODULE DiscordDLL = LoadLibraryA("discord_game_sdk.dll");

	if (!DiscordDLL)
	{
		Nelly = nullptr;
		return;
	}

	DiscordCreate = reinterpret_cast<DiscordCreateFn>(GetProcAddress(DiscordDLL, "DiscordCreate"));

	if (!DiscordCreate)
	{
		Nelly = nullptr;
		return;
	}

    discord::Result NellyCreationResult = discord::Core::Create(DISCORD_APP_ID, DiscordCreateFlags_NoRequireDiscord, &Nelly);
    if (NellyCreationResult != discord::Result::Ok)
    {
        Nelly = nullptr;
    }
}

TwinkDiscordRP::~TwinkDiscordRP()
{
    delete Nelly;
}

void TwinkDiscordRP::Update()
{
	// If Discord is initalized
	if (Nelly)
	{
		auto& ActivityMgr = Nelly->ActivityManager();

		auto Map = TrackmaniaMgr->ParamGet<CMwNod*>(TrackmaniaMgr->GetApp(),
#ifdef X64
			"RootMap"
#else
			"Challenge"
#endif
		);
		auto Activity = discord::Activity();
		if (!Map)
		{
			Activity.SetState("In-game");

			ActivityMgr.UpdateActivity(Activity, []([[maybe_unused]] discord::Result) {});
			Nelly->RunCallbacks();

			return;
		}

		Activity.SetState("Playing a map");

		// Because in older games, the editor is always active, even if you're just playing a map in TA.
#ifdef X64
		auto Editor = TrackmaniaMgr->ParamGet<CMwNod*>(TrackmaniaMgr->GetApp(), "Editor");

		if (Editor)
		{
			Activity.SetState("Editing a map");
		}
#endif

		// TODO: TM1 uses a different format for strings, see TMTypes.h
		CFastStringInt* pMapNameStr = TrackmaniaMgr->ParamGet<CFastStringInt>(Map,
#ifdef X64
			"MapName"
#else
			"ChallengeName"
#endif
		);

		if (!pMapNameStr)
		{
			ActivityMgr.UpdateActivity(Activity, []([[maybe_unused]] discord::Result) {});
			Nelly->RunCallbacks();

			return;
		}

#ifdef X86
		if (IsGame(EGame::Trackmania1)) Activity.SetDetails(((TM1::CFastStringInt*)pMapNameStr)->CStr);
		else
#endif
		{
			char8_t MapNameUTF8[257] = {};
			WideCharToMultiByte(CP_UTF8, 0, pMapNameStr->GetCStr(), (int)pMapNameStr->GetLength(), (char*)MapNameUTF8, 256, NULL, NULL);
			Activity.SetDetails((char*)MapNameUTF8);
		}
		ActivityMgr.UpdateActivity(Activity, []([[maybe_unused]] discord::Result) {});

		Nelly->RunCallbacks();
	}
}