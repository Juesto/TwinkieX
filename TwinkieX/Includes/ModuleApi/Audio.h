#pragma once
#include <Utils/Offsets.h>
#include <cstdint>
#include <string>
#include <vector>

namespace TwinkieX::Audio
{
	struct SampleAccess;
	struct VoiceAccess;

	class Sample
	{
	public:
		TWINKIEX_API Sample();
		TWINKIEX_API Sample(const Sample& Other);
		TWINKIEX_API Sample(Sample&& Other) noexcept;
		TWINKIEX_API Sample& operator=(const Sample& Other);
		TWINKIEX_API Sample& operator=(Sample&& Other) noexcept;
		TWINKIEX_API ~Sample();

		TWINKIEX_API bool IsValid() const;
		TWINKIEX_API explicit operator bool() const;

	private:
		friend struct SampleAccess;
		void* Impl;
	};

	class Voice
	{
	public:
		TWINKIEX_API Voice();
		TWINKIEX_API Voice(const Voice& Other);
		TWINKIEX_API Voice(Voice&& Other) noexcept;
		TWINKIEX_API Voice& operator=(const Voice& Other);
		TWINKIEX_API Voice& operator=(Voice&& Other) noexcept;
		TWINKIEX_API ~Voice();

		TWINKIEX_API bool IsValid() const;
		TWINKIEX_API explicit operator bool() const;

		TWINKIEX_API void Play();
		TWINKIEX_API void Pause();
		TWINKIEX_API bool IsPaused() const;
		TWINKIEX_API double GetPosition() const;
		TWINKIEX_API void SetPosition(double Position);
		TWINKIEX_API double GetLength() const;
		TWINKIEX_API float GetGain() const;
		TWINKIEX_API void SetGain(float Gain);

	private:
		friend struct VoiceAccess;
		void* Impl;
	};

	TWINKIEX_API Sample LoadSample(const std::string& Path);
	TWINKIEX_API Sample LoadSample(const std::vector<uint8_t>& Data);
	TWINKIEX_API Voice Play(const Sample& Source, float Gain = 1.0f);
	TWINKIEX_API Voice Start(const Sample& Source);
}
