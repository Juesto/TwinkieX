#pragma once
#include <cstdint>
#include <vector>

namespace Gecko::Exports::Audio
{
	struct DecodedAudio
	{
		std::vector<int16_t> Pcm;
		uint32_t Channels = 0;
		uint32_t Rate = 0;
	};

	bool DecodeAudio(const std::vector<uint8_t>& Bytes, DecodedAudio& Out);
}
