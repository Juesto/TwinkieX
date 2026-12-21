#include "pch.h"
#include "AudioDecode.h"

#pragma warning(push, 0)
#pragma warning(disable : 4061 4062 4100 4127 4189 4242 4244 4245 4255 4267 4296 4365 4388 4456 4457 4459 4701 4703 4706 4710 4711 4820 5045 5219 5262 5264 6011 6246 6262 6385 6386)
#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#include <dr_libs/dr_wav.h>
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include <dr_libs/dr_mp3.h>
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#include <dr_libs/dr_flac.h>
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include <stb/stb_vorbis.c>
#pragma warning(pop)

namespace Gecko::Exports::Audio
{
	static bool StartsWith(const std::vector<uint8_t>& Bytes, const char* Magic)
	{
		size_t Size = strlen(Magic);
		return Bytes.size() >= Size and memcmp(Bytes.data(), Magic, Size) == 0;
	}

	static void Keep(int16_t* Frames, uint64_t Count, uint32_t Channels, uint32_t Rate, DecodedAudio& Out)
	{
		Out.Channels = Channels;
		Out.Rate = Rate;
		Out.Pcm.assign(Frames, Frames + Count * Channels);
	}

	static void ToStereo(DecodedAudio& Audio)
	{
		if (Audio.Channels <= 2) return;
		size_t Frames = Audio.Pcm.size() / Audio.Channels;
		std::vector<int16_t> Stereo(Frames * 2);
		for (size_t Frame = 0; Frame < Frames; Frame++)
		{
			Stereo[Frame * 2] = Audio.Pcm[Frame * Audio.Channels];
			Stereo[Frame * 2 + 1] = Audio.Pcm[Frame * Audio.Channels + 1];
		}
		Audio.Pcm = std::move(Stereo);
		Audio.Channels = 2;
	}

	bool DecodeAudio(const std::vector<uint8_t>& Bytes, DecodedAudio& Out)
	{
		Out = {};
		if (Bytes.empty()) return false;

		if (StartsWith(Bytes, "OggS"))
		{
			int Channels = 0;
			int Rate = 0;
			short* Frames = nullptr;
			int Count = stb_vorbis_decode_memory(Bytes.data(), (int)Bytes.size(), &Channels, &Rate, &Frames);
			if (Count > 0 and Frames) Keep(Frames, (uint64_t)Count, (uint32_t)Channels, (uint32_t)Rate, Out);
			free(Frames);
		}
		else if (StartsWith(Bytes, "fLaC"))
		{
			unsigned int Channels = 0;
			unsigned int Rate = 0;
			drflac_uint64 Count = 0;
			drflac_int16* Frames = drflac_open_memory_and_read_pcm_frames_s16(Bytes.data(), Bytes.size(), &Channels, &Rate, &Count, nullptr);
			if (Frames) Keep(Frames, Count, Channels, Rate, Out);
			drflac_free(Frames, nullptr);
		}
		else if (StartsWith(Bytes, "RIFF") or StartsWith(Bytes, "RIFX") or StartsWith(Bytes, "RF64") or StartsWith(Bytes, "riff"))
		{
			unsigned int Channels = 0;
			unsigned int Rate = 0;
			drwav_uint64 Count = 0;
			drwav_int16* Frames = drwav_open_memory_and_read_pcm_frames_s16(Bytes.data(), Bytes.size(), &Channels, &Rate, &Count, nullptr);
			if (Frames) Keep(Frames, Count, Channels, Rate, Out);
			drwav_free(Frames, nullptr);
		}
		else
		{
			drmp3_config Config = {};
			drmp3_uint64 Count = 0;
			drmp3_int16* Frames = drmp3_open_memory_and_read_pcm_frames_s16(Bytes.data(), Bytes.size(), &Config, &Count, nullptr);
			if (Frames) Keep(Frames, Count, Config.channels, Config.sampleRate, Out);
			drmp3_free(Frames, nullptr);
		}

		ToStereo(Out);
		return !Out.Pcm.empty() and Out.Channels and Out.Rate;
	}
}
