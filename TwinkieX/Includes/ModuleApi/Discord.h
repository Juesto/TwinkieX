#pragma once
#include <Utils/Offsets.h>
#include <cstdint>
#include <optional>
#include <string>

namespace TwinkieX::Discord
{
	enum class Response : int32_t { No, Yes, Ignore };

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
		std::string ID;
		std::string Name;
		std::string Discriminator;
		std::string Avatar;
	};

	TWINKIEX_API bool Initialize(const std::string& ApplicationId);
	TWINKIEX_API void Shutdown();
	TWINKIEX_API bool IsReady();
	TWINKIEX_API std::optional<User> GetUser();
	TWINKIEX_API void SetStatus(const Status& Value);
	TWINKIEX_API bool Respond(const std::string& UserId, Response Reply);
	TWINKIEX_API std::string GetQueuedJoin();
	TWINKIEX_API std::string GetQueuedSpectate();
	TWINKIEX_API int32_t GetNumJoinRequests();
	TWINKIEX_API std::optional<User> GetQueuedJoinRequest();
}
