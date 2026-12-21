#pragma once
#include <Gecko/ScriptManager.h>

namespace Gecko::Exports::Audio
{
	void Registrar(asIScriptEngine* Engine);
	void Tick();
	void Shutdown();
	void CloseBeforeExit();

	struct DeviceInfo
	{
		bool Running = false;
		bool GameContext = false;
		bool CanSwitch = false;
		std::string Device;
		int SampleRate = 0;
		int Channels = 0;
	};

	DeviceInfo GetDeviceInfo();
	std::vector<std::string> ListDevices();
	void SetDevice(const std::string& Name);
	void SetMasterGain(float Gain);
	int64_t LiveSampleCount();
	size_t VoiceCount();
}
