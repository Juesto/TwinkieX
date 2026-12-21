#pragma once

/*
!CompatMeta
for     Permissions
with    bool DisplayClubAds()
with    bool DisplayStandardAds()
with    bool CanRemoveAds()
with    bool CreateItemAndMod()
with    bool CreateLocalMap()
with    bool CreateLocalReplay()
with    bool CreateLocalSkin()
with    bool PlayRecords()
with    bool ViewRecords()
with    bool ViewPBGhostMultiplayer()
with    bool InGameChat()
with    bool OpenAdvancedMapEditor()
with    bool OpenReplayEditor()
with    bool OpenSimpleMapEditor()
with    bool OpenSkinEditor()
with    bool PlayAgainstReplay()
with    bool PlayArcadeChannel()
with    bool PlayCurrentOfficialMonthlyCampaign()
with    bool PlayCurrentOfficialQuarterlyCampaign()
with    bool PlayHotSeat()
with    bool PlayLocalMap()
with    bool PlayMatchmaking()
with    bool PlayOnlineCompetition()
with    bool PlayPastOfficialMonthlyCampaign()
with    bool PlayPastOfficialQuarterlyCampaign()
with    bool PlayPublicClubCampaign()
with    bool PlayPublicClubRoom()
with    bool PlaySplitscreen()
with    bool PlayTOTDChannel()
with    bool CreateClub()
with    bool CreateActivity()
with    bool CreateClubCompetition()
with    bool ViewClub()
with    bool JoinClub()
with    bool PlayPrivateActivity()
with    bool UseCustomCollection()
with    bool AccessServerReview()
with    bool CreateAndUploadMap()
with    bool CreateGameMode()
with    bool CreateLocalServer()
with    bool FindLocalServer()
with    bool CreateAndUploadSkin()
with    bool UseCustomSkin()
with    bool CanSubscribeToClub()
with    bool CanSubscribeToStandard()
with    bool GainXP()
with    bool UseExternalProgram()
being   function
declare deleted
since   v1.0.0
!CompatMeta
*/

/*
!CompatMeta
for     Internal::NadeoServices
with    string GetAccountID()
with    string GetCoreToken()
being   function
declare deleted
since   v1.0.0
!CompatMeta
*/

/*
!CompatMeta
for     Global
with    void OnProtocolUrl(const string &in path)
being   callback
declare deleted
since   v1.0.0
!CompatMeta
*/

/*
!CompatMeta
for     Dev
with    HookInfo@ Hook(uint64 ptr, int padding, const string&in func, int pushRegisters = 0, FreeRegister freeRegister = FreeRegister::Rax)
with    void Unhook(HookInfo@ hook)
being   function
declare deleted
reason  Hooks hand x64 registers to the script, which the 32-bit games don't have, and the addresses plugins hook are Trackmania 2020's. Dev::InterceptProc covers hooking the game's PROCs
since   v1.0.0
!CompatMeta
*/

/*
!CompatMeta
for     Dev
with    FreeRegister
with    PushRegisters
being   enum
declare deleted
reason  Only used by Dev::Hook, which is deleted
since   v1.0.0
!CompatMeta
*/

/*
!CompatMeta
for     Auth
with    PluginAuthTask@ GetToken()
being   function
declare deleted
reason  Tokens come from the Openplanet and Nadeo backends, which don't serve these games
since   v1.0.0
!CompatMeta
*/

/*
!CompatMeta
for     Auth
with    bool Finished()
with    bool IsSuccess()
with    string Error()
with    string Token()
being   method
of      PluginAuthTask
declare deleted
reason  Only returned by Auth::GetToken, which is deleted
since   v1.0.0
!CompatMeta
*/

/*
!CompatMeta
for     Auth
with    void $beh5()
with    void $beh6()
being   behavior
of      PluginAuthTask
declare deleted
reason  Only returned by Auth::GetToken, which is deleted
since   v1.0.0
!CompatMeta
*/
