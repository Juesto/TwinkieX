#include "pch.h"
#include "Audio.h"
#include "AudioDecode.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <Gecko/ScriptFiles.h>
#include <Gecko/Exports/Global/MemoryBuffer/MemoryBuffer.h>
#include <Gecko/LiveCount.h>
#include <ModuleApi/Audio.h>
#include <fstream>

#define AL_SOURCE_RELATIVE 0x202
#define AL_BUFFER 0x1009
#define AL_GAIN 0x100A
#define AL_SOURCE_STATE 0x1010
#define AL_PLAYING 0x1012
#define AL_SAMPLE_OFFSET 0x1025
#define AL_FORMAT_MONO16 0x1101
#define AL_FORMAT_STEREO16 0x1103
#define ALC_FREQUENCY 0x1007
#define ALC_ALL_DEVICES_SPECIFIER 0x1013
#define ALC_OUTPUT_MODE_SOFT 0x19AC

namespace Gecko::Exports::Audio
{
	static std::vector<GeckoExport> s_Exports;
#define AUDIO_FN(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "Audio", Decl_, Fn_)
#define VOICE_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "Audio", "Voice", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)

	static void Throw(const std::string& Message)
	{
		if (auto Ctx = asGetActiveContext()) Ctx->SetException(Message.c_str());
	}

	static void Warn(const std::string& Message)
	{
		LoggertAngelscript.warn(std::u8string(Message.begin(), Message.end()));
	}

	class Sample : public LiveCount<Sample>
	{
		size_t RefCount = 1;

	public:
		DecodedAudio Audio;
		uint32_t AlBuffer = 0;

		uint32_t Frames() const { return Audio.Channels ? (uint32_t)(Audio.Pcm.size() / Audio.Channels) : 0; }
		double Length() const { return Audio.Rate ? (double)Frames() / Audio.Rate : 0.0; }

		~Sample();
		void AddRef() { RefCount++; }
		void Release() { if (!--RefCount) delete this; }
	};

	struct OpenAl
	{
		using GetCurrentContextFn = void*(__cdecl*)();
		using OpenDeviceFn = void*(__cdecl*)(const char*);
		using CloseDeviceFn = char(__cdecl*)(void*);
		using CreateContextFn = void*(__cdecl*)(void*, const int*);
		using DestroyContextFn = void(__cdecl*)(void*);
		using MakeContextCurrentFn = char(__cdecl*)(void*);
		using GenFn = void(__cdecl*)(int, uint32_t*);
		using DeleteFn = void(__cdecl*)(int, const uint32_t*);
		using BufferDataFn = void(__cdecl*)(uint32_t, int, const void*, int, int);
		using SourceFn = void(__cdecl*)(uint32_t);
		using SourcefFn = void(__cdecl*)(uint32_t, int, float);
		using SourceiFn = void(__cdecl*)(uint32_t, int, int);
		using GetSourceiFn = void(__cdecl*)(uint32_t, int, int*);
		using GetStringFn = const char*(__cdecl*)(void*, int);
		using GetIntegervFn = void(__cdecl*)(void*, int, int, int*);
		using GetContextsDeviceFn = void*(__cdecl*)(void*);
		using IsExtensionPresentFn = char(__cdecl*)(void*, const char*);
		using ReopenDeviceFn = char(__cdecl*)(void*, const char*, const int*);

		GetCurrentContextFn GetCurrentContext = nullptr;
		OpenDeviceFn OpenDevice = nullptr;
		CloseDeviceFn CloseDevice = nullptr;
		CreateContextFn CreateContext = nullptr;
		DestroyContextFn DestroyContext = nullptr;
		MakeContextCurrentFn MakeContextCurrent = nullptr;
		GenFn GenBuffers = nullptr;
		GenFn GenSources = nullptr;
		DeleteFn DeleteBuffers = nullptr;
		DeleteFn DeleteSources = nullptr;
		BufferDataFn BufferData = nullptr;
		SourceFn Play = nullptr;
		SourceFn Pause = nullptr;
		SourceFn Stop = nullptr;
		SourcefFn Sourcef = nullptr;
		SourceiFn Sourcei = nullptr;
		GetSourceiFn GetSourcei = nullptr;
		GetStringFn GetString = nullptr;
		GetIntegervFn GetIntegerv = nullptr;
		GetContextsDeviceFn GetContextsDevice = nullptr;
		IsExtensionPresentFn IsExtensionPresent = nullptr;
		ReopenDeviceFn ReopenDevice = nullptr;
		bool Ready = false;
		bool Tried = false;
		void* OwnDevice = nullptr;
		void* OwnContext = nullptr;
	};

	static OpenAl s_Al;
	static std::string s_WantedDevice;
	static float s_MasterGain = 1.0f;

#ifdef X64
	static constexpr const char* s_VendoredOpenAl = "OpenAL64_bundled.dll";
	static constexpr const char* s_GameOpenAl[] = { "OpenAL64_bundled.dll", "OpenAL64.dll", "OpenAL32.dll" };
#else
	static constexpr const char* s_VendoredOpenAl = "OpenAL32.dll";
	static constexpr const char* s_GameOpenAl[] = { "OpenAL32_bundled.dll", "OpenAL32.dll" };
#endif

	template<typename T>
	static bool Bind(HMODULE Module, const char* Name, T& Out)
	{
		Out = reinterpret_cast<T>(GetProcAddress(Module, Name));
		return Out != nullptr;
	}

	static void BindOptional(HMODULE Module)
	{
		Bind(Module, "alcGetString", s_Al.GetString);
		Bind(Module, "alcGetIntegerv", s_Al.GetIntegerv);
		Bind(Module, "alcGetContextsDevice", s_Al.GetContextsDevice);
		Bind(Module, "alcIsExtensionPresent", s_Al.IsExtensionPresent);
		Bind(Module, "alcReopenDeviceSOFT", s_Al.ReopenDevice);
	}

	static bool BindAll(HMODULE Module)
	{
		if (Module) BindOptional(Module);
		return Module
			and Bind(Module, "alcGetCurrentContext", s_Al.GetCurrentContext)
			and Bind(Module, "alcOpenDevice", s_Al.OpenDevice)
			and Bind(Module, "alcCloseDevice", s_Al.CloseDevice)
			and Bind(Module, "alcCreateContext", s_Al.CreateContext)
			and Bind(Module, "alcDestroyContext", s_Al.DestroyContext)
			and Bind(Module, "alcMakeContextCurrent", s_Al.MakeContextCurrent)
			and Bind(Module, "alGenBuffers", s_Al.GenBuffers)
			and Bind(Module, "alGenSources", s_Al.GenSources)
			and Bind(Module, "alDeleteBuffers", s_Al.DeleteBuffers)
			and Bind(Module, "alDeleteSources", s_Al.DeleteSources)
			and Bind(Module, "alBufferData", s_Al.BufferData)
			and Bind(Module, "alSourcePlay", s_Al.Play)
			and Bind(Module, "alSourcePause", s_Al.Pause)
			and Bind(Module, "alSourceStop", s_Al.Stop)
			and Bind(Module, "alSourcef", s_Al.Sourcef)
			and Bind(Module, "alSourcei", s_Al.Sourcei)
			and Bind(Module, "alGetSourcei", s_Al.GetSourcei);
	}

	static bool UseGameContext()
	{
		for (const char* Name : s_GameOpenAl)
		{
			if (!BindAll(GetModuleHandleA(Name)) or !s_Al.GetCurrentContext()) continue;
			LoggertAngelscript.verbose(LogFormat("Audio plays through the game's OpenAL context in {}", Name));
			return true;
		}
		return false;
	}

	static bool OpenOwnDevice(const char* Name)
	{
		if (!BindAll(LoadLibraryA(Name)))
		{
			Warn(std::format("Audio couldn't load {}", Name));
			return false;
		}
		void* Device = s_WantedDevice.empty() ? nullptr : s_Al.OpenDevice(s_WantedDevice.c_str());
		if (!Device) Device = s_Al.OpenDevice(nullptr);
		void* Context = Device ? s_Al.CreateContext(Device, nullptr) : nullptr;
		if (!Context or !s_Al.MakeContextCurrent(Context))
		{
			if (Context) s_Al.DestroyContext(Context);
			if (Device) s_Al.CloseDevice(Device);
			Warn(std::format("Audio couldn't open an audio device with {}", Name));
			return false;
		}
		s_Al.OwnDevice = Device;
		s_Al.OwnContext = Context;
		LoggertAngelscript.verbose(LogFormat("Audio plays through its own OpenAL device in {}", Name));
		return true;
	}

	static OpenAl* GetBackend()
	{
		if (s_Al.Ready or s_Al.Tried) return s_Al.Ready ? &s_Al : nullptr;
		s_Al.Tried = true;

		s_Al.Ready = UseGameContext() or OpenOwnDevice(s_VendoredOpenAl);
		if (!s_Al.Ready) Warn(std::format("Audio couldn't start: the game has no OpenAL context and {} couldn't open an audio device", s_VendoredOpenAl));
		return s_Al.Ready ? &s_Al : nullptr;
	}

	Sample::~Sample()
	{
		if (AlBuffer and s_Al.Ready) s_Al.DeleteBuffers(1, &AlBuffer);
	}

	class Playback
	{
		uint32_t Source = 0;

	public:
		~Playback()
		{
			if (Source) s_Al.DeleteSources(1, &Source);
		}

		bool Create(Sample* From)
		{
			OpenAl* Al = GetBackend();
			if (!Al) return false;

			if (!From->AlBuffer)
			{
				Al->GenBuffers(1, &From->AlBuffer);
				Al->BufferData(From->AlBuffer, From->Audio.Channels == 1 ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16, From->Audio.Pcm.data(),
					(int)(From->Audio.Pcm.size() * sizeof(int16_t)), (int)From->Audio.Rate);
			}

			Al->GenSources(1, &Source);
			if (!Source) return false;
			Al->Sourcei(Source, AL_SOURCE_RELATIVE, 1);
			Al->Sourcei(Source, AL_BUFFER, (int)From->AlBuffer);
			return true;
		}

		void Play() { s_Al.Play(Source); }
		void Pause() { s_Al.Pause(Source); }
		void SetGain(float Gain) { s_Al.Sourcef(Source, AL_GAIN, (std::max)(Gain * s_MasterGain, 0.0f)); }
		void Seek(uint32_t Frame) { s_Al.Sourcei(Source, AL_SAMPLE_OFFSET, (int)Frame); }

		bool Playing() const
		{
			int State = 0;
			s_Al.GetSourcei(Source, AL_SOURCE_STATE, &State);
			return State == AL_PLAYING;
		}

		uint32_t Frame() const
		{
			int Offset = 0;
			s_Al.GetSourcei(Source, AL_SAMPLE_OFFSET, &Offset);
			return (uint32_t)(std::max)(Offset, 0);
		}
	};


	class Voice
	{
		size_t RefCount = 1;

	public:
		Sample* Source = nullptr;
		std::unique_ptr<Playback> Handle;
		float Gain = 1.0f;
		bool Paused = true;
		bool Ended = false;

		explicit Voice(Sample* Source_) : Source(Source_) { Source->AddRef(); }
		Voice(const Voice&) = delete;
		Voice& operator=(const Voice&) = delete;
		~Voice()
		{
			Handle.reset();
			Source->Release();
		}

		void AddRef() { RefCount++; }
		void Release() { if (!--RefCount) delete this; }
		size_t Refs() const { return RefCount; }

		bool Create()
		{
			Handle = std::make_unique<Playback>();
			if (Handle->Create(Source))
			{
				Handle->SetGain(Gain);
				return true;
			}
			Handle.reset();
			return false;
		}

		void Update()
		{
			if (Handle and !Paused and !Ended and !Handle->Playing()) Ended = true;
		}

		void Start()
		{
			Paused = false;
			if (!Handle) return;
			if (Ended)
			{
				Handle->Seek(0);
				Ended = false;
			}
			Handle->Play();
		}

		void Stop()
		{
			Paused = true;
			if (Handle) Handle->Pause();
		}

		double Position()
		{
			Update();
			if (!Handle or Ended or !Source->Audio.Rate) return Source->Length();
			return (std::min)((double)Handle->Frame() / Source->Audio.Rate, Source->Length());
		}

		void Seek(double Seconds)
		{
			if (!Handle) return;
			double Frame = (std::max)(0.0, Seconds) * Source->Audio.Rate;
			uint32_t Target = (uint32_t)(std::min)(Frame, (double)Source->Frames());
			if (Target >= Source->Frames())
			{
				Handle->Pause();
				Ended = true;
				return;
			}
			Handle->Seek(Target);
			if (Ended)
			{
				Ended = false;
				if (!Paused) Handle->Play();
			}
		}
	};

	static std::vector<Voice*> s_Voices;

	static Voice* NewVoice(Sample* Source, float Gain, bool Start)
	{
		if (!Source)
		{
			Throw("Sample is null");
			return nullptr;
		}

		auto Created = new Voice(Source);
		Created->Gain = Gain;
		if (!Created->Create())
		{
			Created->Release();
			Warn("Audio couldn't create a voice");
			return nullptr;
		}
		if (Start) Created->Start();

		s_Voices.push_back(Created);
		Created->AddRef();
		return Created;
	}

	void Tick()
	{
		for (size_t Idx = 0; Idx < s_Voices.size();)
		{
			Voice* Current = s_Voices[Idx];
			Current->Update();
			if (Current->Refs() == 1 and Current->Ended)
			{
				s_Voices.erase(s_Voices.begin() + (ptrdiff_t)Idx);
				Current->Release();
				continue;
			}
			Idx++;
		}
	}

	static void StopAllVoices()
	{
		for (Voice* Current : s_Voices)
		{
			Current->Handle.reset();
			Current->Release();
		}
		s_Voices.clear();
	}

	static void CloseOwnDevice()
	{
		if (!s_Al.OwnContext) return;
		if (s_Al.GetCurrentContext() == s_Al.OwnContext) s_Al.MakeContextCurrent(nullptr);
		s_Al.DestroyContext(s_Al.OwnContext);
		s_Al.CloseDevice(s_Al.OwnDevice);
		s_Al.OwnContext = nullptr;
		s_Al.OwnDevice = nullptr;
		s_Al.Ready = false;
	}

	void Shutdown()
	{
		StopAllVoices();
		CloseOwnDevice();
		if (!s_Al.Ready) s_Al.Tried = false;
	}

	void CloseBeforeExit()
	{
		StopAllVoices();
		CloseOwnDevice();
	}

	static void* CurrentDevice()
	{
		if (!s_Al.Ready) return nullptr;
		if (s_Al.OwnDevice) return s_Al.OwnDevice;
		void* Context = s_Al.GetCurrentContext();
		return Context and s_Al.GetContextsDevice ? s_Al.GetContextsDevice(Context) : nullptr;
	}

	static int OutputChannels(int Mode)
	{
		switch (Mode)
		{
		case 0x1500: return 1;
		case 0x1501: case 0x19AE: case 0x19AF: case 0x19B2: return 2;
		case 0x1503: return 4;
		case 0x1504: return 6;
		case 0x1505: return 7;
		case 0x1506: return 8;
		default: return 0;
		}
	}

	static bool GameHasContext()
	{
		for (const char* Name : s_GameOpenAl)
		{
			OpenAl::GetCurrentContextFn GetCurrentContext = nullptr;
			HMODULE Module = GetModuleHandleA(Name);
			if (Module and Bind(Module, "alcGetCurrentContext", GetCurrentContext) and GetCurrentContext()) return true;
		}
		return false;
	}

	DeviceInfo GetDeviceInfo()
	{
		if (!s_Al.Tried and GameHasContext()) GetBackend();

		DeviceInfo Info;
		Info.Running = s_Al.Ready;
		Info.GameContext = s_Al.Ready and !s_Al.OwnDevice;
		Info.CanSwitch = !Info.GameContext and (!s_Al.Ready or s_Al.ReopenDevice);
		void* Device = CurrentDevice();
		if (!Device) return Info;

		if (s_Al.GetString)
		{
			const char* Name = s_Al.GetString(Device, ALC_ALL_DEVICES_SPECIFIER);
			if (Name) Info.Device = Name;
		}
		if (s_Al.GetIntegerv)
		{
			s_Al.GetIntegerv(Device, ALC_FREQUENCY, 1, &Info.SampleRate);
			int Mode = 0;
			if (s_Al.IsExtensionPresent and s_Al.IsExtensionPresent(Device, "ALC_SOFT_output_mode")) s_Al.GetIntegerv(Device, ALC_OUTPUT_MODE_SOFT, 1, &Mode);
			Info.Channels = OutputChannels(Mode);
		}
		return Info;
	}

	std::vector<std::string> ListDevices()
	{
		std::vector<std::string> Names;
		OpenAl::GetStringFn GetString = s_Al.GetString;
		if (!GetString)
		{
			HMODULE Module = LoadLibraryA(s_VendoredOpenAl);
			if (!Module or !Bind(Module, "alcGetString", GetString)) return Names;
		}
		const char* List = GetString(nullptr, ALC_ALL_DEVICES_SPECIFIER);
		while (List and *List)
		{
			Names.emplace_back(List);
			List += Names.back().size() + 1;
		}
		return Names;
	}

	void SetDevice(const std::string& Name)
	{
		if (Name == s_WantedDevice) return;
		s_WantedDevice = Name;
		if (!s_Al.OwnDevice or !s_Al.ReopenDevice) return;
		if (s_Al.ReopenDevice(s_Al.OwnDevice, Name.empty() ? nullptr : Name.c_str(), nullptr)) return;
		Warn(std::format("Audio couldn't switch to {}", Name));
		if (!Name.empty()) s_Al.ReopenDevice(s_Al.OwnDevice, nullptr, nullptr);
	}

	void SetMasterGain(float Gain)
	{
		Gain = (std::max)(Gain, 0.0f);
		if (Gain == s_MasterGain) return;
		s_MasterGain = Gain;
		for (Voice* Current : s_Voices)
		{
			if (Current->Handle) Current->Handle->SetGain(Current->Gain);
		}
	}

	int64_t LiveSampleCount()
	{
		return Sample::Live();
	}

	size_t VoiceCount()
	{
		return s_Voices.size();
	}

	static Sample* Decode(const std::vector<uint8_t>& Bytes)
	{
		auto Result = new Sample();
		if (DecodeAudio(Bytes, Result->Audio)) return Result;
		Result->Release();
		return nullptr;
	}

	/*
	!CompatMeta
	for     Audio
	with    Sample@ LoadSample(const string&in filename, bool streamed = false)
	with    Sample@ LoadSample(MemoryBuffer&in buffer, bool streamed = false)
	with    Sample@ LoadSampleFromAbsolutePath(const string&in filename, bool streamed = false)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Sample* LoadSampleFile(const std::string& Filename, bool)
	{
		std::vector<uint8_t> Data;
		std::filesystem::path Relative = std::filesystem::path(std::u8string((const char8_t*)Filename.data(), Filename.size())).lexically_normal();
		if (not Gecko::ReadScriptFile(Relative, Data) or Data.empty())
		{
			Warn(std::format("Sample \"{}\" was not found", Filename));
			return nullptr;
		}

		Sample* Result = Decode(Data);
		if (!Result) Warn(std::format("Sample \"{}\" couldn't be decoded", Filename));
		return Result;
	}
	AUDIO_FN("Sample@ LoadSample(const string&in filename, bool streamed = false)", LoadSampleFile);

	static Sample* DecodeBuffer(const std::vector<uint8_t>& Data)
	{
		if (Data.empty()) return nullptr;
		Sample* Result = Decode(Data);
		if (!Result) Warn("Sample couldn't be decoded from the buffer");
		return Result;
	}

	static Sample* LoadSampleBuffer(MemoryBuffer& Buffer, bool)
	{
		if (!Buffer.GetSize()) return nullptr;
		std::vector<uint8_t> Data(Buffer.GetData(), Buffer.GetData() + Buffer.GetSize());
		return DecodeBuffer(Data);
	}
	AUDIO_FN("Sample@ LoadSample(MemoryBuffer&in buffer, bool streamed = false)", LoadSampleBuffer);

	static Sample* LoadSampleAbsolute(const std::string& Filename, bool)
	{
		std::ifstream File(std::filesystem::path(std::u8string((const char8_t*)Filename.data(), Filename.size())), std::ios::binary);
		if (!File)
		{
			Warn(std::format("Sample \"{}\" was not found", Filename));
			return nullptr;
		}

		std::vector<uint8_t> Data((std::istreambuf_iterator<char>(File)), std::istreambuf_iterator<char>());
		Sample* Result = Decode(Data);
		if (!Result) Warn(std::format("Sample \"{}\" couldn't be decoded", Filename));
		return Result;
	}
	AUDIO_FN("Sample@ LoadSampleFromAbsolutePath(const string&in filename, bool streamed = false)", LoadSampleAbsolute);

	/*
	!CompatMeta
	for     Audio
	with    Voice@ Play(Sample@ sample, float gain = 1.0f)
	with    Voice@ Start(Sample@ sample)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Voice* Play(Sample* Source, float Gain)
	{
		return NewVoice(Source, Gain, true);
	}
	AUDIO_FN("Voice@ Play(Sample@ sample, float gain = 1.0f)", Play);

	static Voice* Start(Sample* Source)
	{
		return NewVoice(Source, 1.0f, false);
	}
	AUDIO_FN("Voice@ Start(Sample@ sample)", Start);

	/*
	!CompatMeta
	for     Audio
	with    void Play()
	with    void Pause()
	with    bool IsPaused()
	with    double GetPosition()
	with    void SetPosition(double pos)
	with    double GetLength()
	with    float GetGain()
	with    void SetGain(float gain)
	being   method
	of      Voice
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void VoicePlay(Voice* Self)
	{
		Self->Start();
	}
	VOICE_METHOD("void Play()", VoicePlay);

	static void VoicePause(Voice* Self)
	{
		Self->Stop();
	}
	VOICE_METHOD("void Pause()", VoicePause);

	static bool VoiceIsPaused(Voice* Self)
	{
		return Self->Paused;
	}
	VOICE_METHOD("bool IsPaused()", VoiceIsPaused);

	static double VoiceGetPosition(Voice* Self)
	{
		return Self->Position();
	}
	VOICE_METHOD("double GetPosition()", VoiceGetPosition);

	static void VoiceSetPosition(double Position, Voice* Self)
	{
		Self->Seek(Position);
	}
	VOICE_METHOD("void SetPosition(double pos)", VoiceSetPosition);

	static double VoiceGetLength(Voice* Self)
	{
		return Self->Source->Length();
	}
	VOICE_METHOD("double GetLength()", VoiceGetLength);

	static float VoiceGetGain(Voice* Self)
	{
		return Self->Gain;
	}
	VOICE_METHOD("float GetGain()", VoiceGetGain);

	static void VoiceSetGain(float Gain, Voice* Self)
	{
		Self->Gain = Gain;
		if (Self->Handle) Self->Handle->SetGain(Gain);
	}
	VOICE_METHOD("void SetGain(float gain)", VoiceSetGain);

	/*
	!CompatMeta
	for     Audio
	with    void $beh5()
	with    void $beh6()
	being   behavior
	of      Sample
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Audio", "Sample", asBEHAVE_ADDREF, "void f()", asMETHOD(Sample, AddRef), asCALL_THISCALL);
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Audio", "Sample", asBEHAVE_RELEASE, "void f()", asMETHOD(Sample, Release), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Audio
	with    void $beh5()
	with    void $beh6()
	being   behavior
	of      Voice
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Audio", "Voice", asBEHAVE_ADDREF, "void f()", asMETHOD(Voice, AddRef), asCALL_THISCALL);
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Audio", "Voice", asBEHAVE_RELEASE, "void f()", asMETHOD(Voice, Release), asCALL_THISCALL);

	void Registrar(asIScriptEngine* Engine)
	{
		Engine->SetDefaultNamespace("Audio");
		Engine->RegisterObjectType("Sample", 0, asOBJ_REF);
		Engine->RegisterObjectType("Voice", 0, asOBJ_REF);
		Engine->SetDefaultNamespace("");
		RegisterAll(Engine, s_Exports);
	}
}

namespace TwinkieX::Audio
{
	namespace GA = Gecko::Exports::Audio;

	static GA::Sample* SampleOf(void* Impl)
	{
		return (GA::Sample*)Impl;
	}

	static GA::Voice* VoiceOf(void* Impl)
	{
		return (GA::Voice*)Impl;
	}

	struct SampleAccess
	{
		static GA::Sample* Get(const Sample& Target) { return SampleOf(Target.Impl); }

		static Sample Make(GA::Sample* Owned)
		{
			Sample Result;
			Result.Impl = Owned;
			return Result;
		}
	};

	struct VoiceAccess
	{
		static Voice Make(GA::Voice* Owned)
		{
			Voice Result;
			Result.Impl = Owned;
			return Result;
		}
	};

	Sample::Sample() : Impl(nullptr) {}

	Sample::Sample(const Sample& Other) : Impl(Other.Impl)
	{
		if (Impl) SampleOf(Impl)->AddRef();
	}

	Sample::Sample(Sample&& Other) noexcept : Impl(Other.Impl)
	{
		Other.Impl = nullptr;
	}

	Sample& Sample::operator=(const Sample& Other)
	{
		if (Other.Impl) SampleOf(Other.Impl)->AddRef();
		if (Impl) SampleOf(Impl)->Release();
		Impl = Other.Impl;
		return *this;
	}

	Sample& Sample::operator=(Sample&& Other) noexcept
	{
		if (this == &Other) return *this;
		if (Impl) SampleOf(Impl)->Release();
		Impl = Other.Impl;
		Other.Impl = nullptr;
		return *this;
	}

	Sample::~Sample()
	{
		if (Impl) SampleOf(Impl)->Release();
	}

	bool Sample::IsValid() const { return Impl != nullptr; }
	Sample::operator bool() const { return IsValid(); }

	Voice::Voice() : Impl(nullptr) {}

	Voice::Voice(const Voice& Other) : Impl(Other.Impl)
	{
		if (Impl) VoiceOf(Impl)->AddRef();
	}

	Voice::Voice(Voice&& Other) noexcept : Impl(Other.Impl)
	{
		Other.Impl = nullptr;
	}

	Voice& Voice::operator=(const Voice& Other)
	{
		if (Other.Impl) VoiceOf(Other.Impl)->AddRef();
		if (Impl) VoiceOf(Impl)->Release();
		Impl = Other.Impl;
		return *this;
	}

	Voice& Voice::operator=(Voice&& Other) noexcept
	{
		if (this == &Other) return *this;
		if (Impl) VoiceOf(Impl)->Release();
		Impl = Other.Impl;
		Other.Impl = nullptr;
		return *this;
	}

	Voice::~Voice()
	{
		if (Impl) VoiceOf(Impl)->Release();
	}

	bool Voice::IsValid() const { return Impl != nullptr; }
	Voice::operator bool() const { return IsValid(); }

	void Voice::Play() { if (Impl) GA::VoicePlay(VoiceOf(Impl)); }
	void Voice::Pause() { if (Impl) GA::VoicePause(VoiceOf(Impl)); }
	bool Voice::IsPaused() const { return not Impl or GA::VoiceIsPaused(VoiceOf(Impl)); }
	double Voice::GetPosition() const { return Impl ? GA::VoiceGetPosition(VoiceOf(Impl)) : 0.0; }
	void Voice::SetPosition(double Position) { if (Impl) GA::VoiceSetPosition(Position, VoiceOf(Impl)); }
	double Voice::GetLength() const { return Impl ? GA::VoiceGetLength(VoiceOf(Impl)) : 0.0; }
	float Voice::GetGain() const { return Impl ? GA::VoiceGetGain(VoiceOf(Impl)) : 0.0f; }
	void Voice::SetGain(float Gain) { if (Impl) GA::VoiceSetGain(Gain, VoiceOf(Impl)); }

	Sample LoadSample(const std::string& Path)
	{
		try
		{
			return SampleAccess::Make(GA::LoadSampleAbsolute(Path, false));
		}
		catch (...)
		{
			return {};
		}
	}

	Sample LoadSample(const std::vector<uint8_t>& Data)
	{
		return SampleAccess::Make(GA::DecodeBuffer(Data));
	}

	Voice Play(const Sample& Source, float Gain)
	{
		GA::Sample* From = SampleAccess::Get(Source);
		return VoiceAccess::Make(From ? GA::Play(From, Gain) : nullptr);
	}

	Voice Start(const Sample& Source)
	{
		GA::Sample* From = SampleAccess::Get(Source);
		return VoiceAccess::Make(From ? GA::Start(From) : nullptr);
	}
}
