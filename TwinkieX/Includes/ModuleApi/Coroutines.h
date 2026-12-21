#pragma once
#include <Utils/Offsets.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

class IModule;

namespace TwinkieX
{
	enum class RunContext : int32_t
	{
		Main,
		BeforeScripts,
		MainLoop,
		GameLoop,
		AfterMainLoop,
		NetworkAfterMainLoop,
		AfterScripts,
		UpdateSceneEngine
	};

	struct ModuleCoroutine;
	using Awaitable = std::shared_ptr<ModuleCoroutine>;

	TWINKIEX_API IModule* CurrentModule();

	TWINKIEX_API Awaitable StartNew(std::function<void()> Function);
	TWINKIEX_API Awaitable StartWithRunContext(RunContext Context, std::function<void()> Function);
	TWINKIEX_API bool IsRunning(const Awaitable& Coroutine);
	TWINKIEX_API Awaitable WithRunContext(const Awaitable& Coroutine, RunContext Context);

	TWINKIEX_API void YieldFrame();
	TWINKIEX_API void YieldFrames(int32_t Frames);
	TWINKIEX_API void Sleep(uint64_t Ms);
	TWINKIEX_API void Await(const Awaitable& Coroutine);
	TWINKIEX_API void Await(const std::vector<Awaitable>& Coroutines);
	TWINKIEX_API void AwaitAny(const std::vector<Awaitable>& Coroutines);

	TWINKIEX_API void RegisterLoadCallback(uint32_t ClassId);
	TWINKIEX_API void UnregisterLoadCallback(uint32_t ClassId);
}
