#include "pch.h"
#include "Discord.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <ModuleApi/Discord.h>
#include <charconv>
#include <deque>

namespace Gecko::Exports::Discord
{
	static std::vector<GeckoExport> s_Exports;
#define DISCORD_FN(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "Discord", Decl_, Fn_)
#define STATUS_PROP(Decl_, Member_) GECKO_EXPORT_PROP(s_Exports, "Discord", "Status", Decl_, offsetof(Status, Member_))
#define USER_PROP(Decl_, Member_) GECKO_EXPORT_PROP(s_Exports, "Discord", "User", Decl_, offsetof(User, Member_))

	static void Throw(const std::string& Message)
	{
		if (auto Ctx = asGetActiveContext()) Ctx->SetException(Message.c_str());
	}

	static void Warn(const std::string& Message)
	{
		LoggertAngelscript.warn(std::u8string(Message.begin(), Message.end()));
	}

	enum class Response : int32_t
	{
		No,
		Yes,
		Ignore
	};

	struct Status
	{
		std::string State;
		std::string Details;
		int64_t StartTimestamp = 0;
		int64_t EndTimestamp = 0;
		std::string LargeImageKey;
		std::string LargeImageText;
		std::string SmallImageKey;
		std::string SmallImageText;
		std::string PartyId;
		int32_t PartySize = 0;
		int32_t PartyMax = 0;
		std::string MatchSecret;
		std::string JoinSecret;
		std::string SpectateSecret;
	};

	struct User
	{
		size_t RefCount = 1;
		std::string ID;
		std::string Name;
		std::string Discriminator;
		std::string Avatar;

		void AddRef() { RefCount++; }
		void Release() { if (!--RefCount) delete this; }
	};

	static discord::Core* s_Core = nullptr;
	static bool s_Ready = false;
	static std::deque<std::string> s_Joins;
	static std::deque<std::string> s_Spectates;
	static std::deque<User*> s_JoinRequests;

	static User* MakeUser(const discord::User& From)
	{
		auto Made = new User();
		Made->ID = std::to_string(From.GetId());
		Made->Name = From.GetUsername();
		Made->Discriminator = From.GetDiscriminator();
		Made->Avatar = From.GetAvatar();
		return Made;
	}

	static bool ParseId(const std::string& Text, int64_t& Id)
	{
		auto [End, Error] = std::from_chars(Text.data(), Text.data() + Text.size(), Id);
		return !Text.empty() and Error == std::errc() and End == Text.data() + Text.size();
	}

	static void DestroyCore()
	{
		delete s_Core;
		s_Core = nullptr;
		s_Ready = false;
		s_Joins.clear();
		s_Spectates.clear();
		for (User* Request : s_JoinRequests) Request->Release();
		s_JoinRequests.clear();
	}

	void Tick()
	{
		if (s_Core) s_Core->RunCallbacks();
	}

	void Cleanup()
	{
		DestroyCore();
	}

	static bool LoadSdk()
	{
		if (DiscordCreate) return true;
		HMODULE Sdk = LoadLibraryW(L"discord_game_sdk.dll");
		if (Sdk) DiscordCreate = reinterpret_cast<DiscordCreateFn>(GetProcAddress(Sdk, "DiscordCreate"));
		return DiscordCreate != nullptr;
	}

	/*
	!CompatMeta
	for     Discord
	with    Response
	being   enum
	declare full
	since   v1.0.0
	!CompatMeta
	*/

	/*
	!CompatMeta
	for     Discord
	with    void Initialize(const string&in applicationId)
	with    void Shutdown()
	with    bool IsReady()
	with    User@ GetUser()
	with    void SetStatus(const Status&in status)
	with    void Respond(const string&in userId, Response reply)
	with    string GetQueuedJoin()
	with    string GetQueuedSpectate()
	with    int GetNumJoinRequests()
	with    User@ GetQueuedJoinRequest()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void Shutdown()
	{
		DestroyCore();
	}
	DISCORD_FN("void Shutdown()", Shutdown);

	static void Initialize(const std::string& ApplicationId)
	{
		int64_t Id = 0;
		if (!ParseId(ApplicationId, Id))
		{
			Throw(std::format("\"{}\" isn't a Discord application id", ApplicationId));
			return;
		}

		DestroyCore();

		if (!LoadSdk() or discord::Core::Create(Id, DiscordCreateFlags_NoRequireDiscord, &s_Core) != discord::Result::Ok or !s_Core)
		{
			s_Core = nullptr;
			Warn("Discord couldn't start: discord_game_sdk.dll is missing or Discord isn't running");
			return;
		}

		s_Core->UserManager().OnCurrentUserUpdate.Connect([] { s_Ready = true; });
		s_Core->ActivityManager().OnActivityJoin.Connect([](const char* Secret) { s_Joins.push_back(Secret ? Secret : ""); });
		s_Core->ActivityManager().OnActivitySpectate.Connect([](const char* Secret) { s_Spectates.push_back(Secret ? Secret : ""); });
		s_Core->ActivityManager().OnActivityJoinRequest.Connect([](const discord::User& From) { s_JoinRequests.push_back(MakeUser(From)); });
	}
	DISCORD_FN("void Initialize(const string&in applicationId)", Initialize);

	static bool IsReady()
	{
		return s_Core and s_Ready;
	}
	DISCORD_FN("bool IsReady()", IsReady);

	static User* GetUser()
	{
		if (!IsReady()) return nullptr;
		discord::User Current;
		if (s_Core->UserManager().GetCurrentUser(&Current) != discord::Result::Ok) return nullptr;
		return MakeUser(Current);
	}
	DISCORD_FN("User@ GetUser()", GetUser);

	static void SetStatus(const Status& From)
	{
		if (!s_Core) return;

		discord::Activity Activity;
		Activity.SetState(From.State.c_str());
		Activity.SetDetails(From.Details.c_str());
		Activity.GetTimestamps().SetStart(From.StartTimestamp);
		Activity.GetTimestamps().SetEnd(From.EndTimestamp);
		Activity.GetAssets().SetLargeImage(From.LargeImageKey.c_str());
		Activity.GetAssets().SetLargeText(From.LargeImageText.c_str());
		Activity.GetAssets().SetSmallImage(From.SmallImageKey.c_str());
		Activity.GetAssets().SetSmallText(From.SmallImageText.c_str());
		Activity.GetParty().SetId(From.PartyId.c_str());
		Activity.GetParty().GetSize().SetCurrentSize(From.PartySize);
		Activity.GetParty().GetSize().SetMaxSize(From.PartyMax);
		Activity.GetSecrets().SetMatch(From.MatchSecret.c_str());
		Activity.GetSecrets().SetJoin(From.JoinSecret.c_str());
		Activity.GetSecrets().SetSpectate(From.SpectateSecret.c_str());
		s_Core->ActivityManager().UpdateActivity(Activity, [](discord::Result) {});
	}
	DISCORD_FN("void SetStatus(const Status&in status)", SetStatus);

	static void Respond(const std::string& UserId, Response Reply)
	{
		int64_t Id = 0;
		if (!ParseId(UserId, Id))
		{
			Throw(std::format("\"{}\" isn't a Discord user id", UserId));
			return;
		}
		if (!s_Core) return;
		s_Core->ActivityManager().SendRequestReply(Id, (discord::ActivityJoinRequestReply)Reply, [](discord::Result) {});
	}
	DISCORD_FN("void Respond(const string&in userId, Response reply)", Respond);

	static std::string PopSecret(std::deque<std::string>& Queue)
	{
		if (Queue.empty()) return {};
		std::string Secret = std::move(Queue.front());
		Queue.pop_front();
		return Secret;
	}

	static std::string GetQueuedJoin()
	{
		return PopSecret(s_Joins);
	}
	DISCORD_FN("string GetQueuedJoin()", GetQueuedJoin);

	static std::string GetQueuedSpectate()
	{
		return PopSecret(s_Spectates);
	}
	DISCORD_FN("string GetQueuedSpectate()", GetQueuedSpectate);

	static int GetNumJoinRequests()
	{
		return (int)s_JoinRequests.size();
	}
	DISCORD_FN("int GetNumJoinRequests()", GetNumJoinRequests);

	static User* GetQueuedJoinRequest()
	{
		if (s_JoinRequests.empty()) return nullptr;
		User* Request = s_JoinRequests.front();
		s_JoinRequests.pop_front();
		return Request;
	}
	DISCORD_FN("User@ GetQueuedJoinRequest()", GetQueuedJoinRequest);

	/*
	!CompatMeta
	for     Discord
	with    ~Status()
	with    Status()
	with    Status(const Discord::Status&in)
	being   behavior
	of      Status
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void StatusConstruct(Status* Self) { new (Self) Status(); }
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Discord", "Status", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(StatusConstruct), asCALL_CDECL_OBJLAST);

	static void StatusCopy(const Status& Other, Status* Self) { new (Self) Status(Other); }
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Discord", "Status", asBEHAVE_CONSTRUCT, "void f(const Status&in)", asFUNCTION(StatusCopy), asCALL_CDECL_OBJLAST);

	static void StatusDestruct(Status* Self) { Self->~Status(); }
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Discord", "Status", asBEHAVE_DESTRUCT, "void f()", asFUNCTION(StatusDestruct), asCALL_CDECL_OBJLAST);

	static Status& StatusAssign(const Status& Other, Status* Self) { return *Self = Other; }
	GECKO_EXPORT_METHOD(s_Exports, "Discord", "Status", "Status& opAssign(const Status&in)", asFUNCTION(StatusAssign), asCALL_CDECL_OBJLAST);

	/*
	!CompatMeta
	for     Discord
	with    string State
	with    string Details
	with    int64 StartTimestamp
	with    int64 EndTimestamp
	with    string LargeImageKey
	with    string LargeImageText
	with    string SmallImageKey
	with    string SmallImageText
	with    string PartyId
	with    int PartySize
	with    int PartyMax
	with    string MatchSecret
	with    string JoinSecret
	with    string SpectateSecret
	being   prop
	of      Status
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	STATUS_PROP("string State", State);
	STATUS_PROP("string Details", Details);
	STATUS_PROP("int64 StartTimestamp", StartTimestamp);
	STATUS_PROP("int64 EndTimestamp", EndTimestamp);
	STATUS_PROP("string LargeImageKey", LargeImageKey);
	STATUS_PROP("string LargeImageText", LargeImageText);
	STATUS_PROP("string SmallImageKey", SmallImageKey);
	STATUS_PROP("string SmallImageText", SmallImageText);
	STATUS_PROP("string PartyId", PartyId);
	STATUS_PROP("int PartySize", PartySize);
	STATUS_PROP("int PartyMax", PartyMax);
	STATUS_PROP("string MatchSecret", MatchSecret);
	STATUS_PROP("string JoinSecret", JoinSecret);
	STATUS_PROP("string SpectateSecret", SpectateSecret);

	/*
	!CompatMeta
	for     Discord
	with    string ID
	with    string Name
	with    string Discriminator
	with    string Avatar
	being   prop
	of      User
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	USER_PROP("string ID", ID);
	USER_PROP("string Name", Name);
	USER_PROP("string Discriminator", Discriminator);
	USER_PROP("string Avatar", Avatar);

	/*
	!CompatMeta
	for     Discord
	with    void $beh5()
	with    void $beh6()
	being   behavior
	of      User
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Discord", "User", asBEHAVE_ADDREF, "void f()", asMETHOD(User, AddRef), asCALL_THISCALL);
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Discord", "User", asBEHAVE_RELEASE, "void f()", asMETHOD(User, Release), asCALL_THISCALL);

	void Registrar(asIScriptEngine* Engine)
	{
		Engine->SetDefaultNamespace("Discord");
		Engine->RegisterEnum("Response");
		Engine->RegisterEnumValue("Response", "No", (int)Response::No);
		Engine->RegisterEnumValue("Response", "Yes", (int)Response::Yes);
		Engine->RegisterEnumValue("Response", "Ignore", (int)Response::Ignore);
		Engine->RegisterObjectType("Status", sizeof(Status), asOBJ_VALUE | asGetTypeTraits<Status>());
		Engine->RegisterObjectType("User", 0, asOBJ_REF);
		Engine->SetDefaultNamespace("");
		RegisterAll(Engine, s_Exports);
	}
}

namespace TwinkieX::Discord
{
	namespace GD = Gecko::Exports::Discord;

	static_assert((int32_t)Response::Ignore == (int32_t)GD::Response::Ignore);

	static std::optional<User> TakeUser(GD::User* From)
	{
		if (not From) return std::nullopt;
		User Result{ From->ID, From->Name, From->Discriminator, From->Avatar };
		From->Release();
		return Result;
	}

	bool Initialize(const std::string& ApplicationId)
	{
		int64_t Id = 0;
		if (not GD::ParseId(ApplicationId, Id)) return false;
		GD::Initialize(ApplicationId);
		return GD::s_Core != nullptr;
	}

	void Shutdown() { GD::Shutdown(); }
	bool IsReady() { return GD::IsReady(); }
	std::optional<User> GetUser() { return TakeUser(GD::GetUser()); }

	void SetStatus(const Status& Value)
	{
		GD::Status From;
		From.State = Value.State;
		From.Details = Value.Details;
		From.StartTimestamp = Value.StartTimestamp;
		From.EndTimestamp = Value.EndTimestamp;
		From.LargeImageKey = Value.LargeImageKey;
		From.LargeImageText = Value.LargeImageText;
		From.SmallImageKey = Value.SmallImageKey;
		From.SmallImageText = Value.SmallImageText;
		From.PartyId = Value.PartyId;
		From.PartySize = Value.PartySize;
		From.PartyMax = Value.PartyMax;
		From.MatchSecret = Value.MatchSecret;
		From.JoinSecret = Value.JoinSecret;
		From.SpectateSecret = Value.SpectateSecret;
		GD::SetStatus(From);
	}

	bool Respond(const std::string& UserId, Response Reply)
	{
		int64_t Id = 0;
		if (not GD::ParseId(UserId, Id) or not GD::s_Core) return false;
		GD::Respond(UserId, (GD::Response)Reply);
		return true;
	}

	std::string GetQueuedJoin() { return GD::GetQueuedJoin(); }
	std::string GetQueuedSpectate() { return GD::GetQueuedSpectate(); }
	int32_t GetNumJoinRequests() { return GD::GetNumJoinRequests(); }
	std::optional<User> GetQueuedJoinRequest() { return TakeUser(GD::GetQueuedJoinRequest()); }
}
