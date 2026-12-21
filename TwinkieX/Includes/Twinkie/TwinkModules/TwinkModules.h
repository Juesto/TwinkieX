#pragma once
#include <Modules/IModule.h>
#include <Gecko/Awaitable.h>

namespace TwinkModules
{
	void Tick(float DeltaMs);
	void RenderEarly();
	void SimulationStep();
	void RunContextTick(Gecko::RunContext Context);
	bool KeyPress(bool Down, int Key);
	bool MouseButton(bool Down, int Button, int X, int Y);
	void MouseMove(int X, int Y);
	bool MouseWheel(int X, int Y);
	void ProtocolUrl(const std::string& Path);
	void NodLoaded(CMwNod* Nod, uint32_t ClassId);
	void SaveSettings();
	void Destroy();
	IModule* SetCurrent(IModule* Module);
}
