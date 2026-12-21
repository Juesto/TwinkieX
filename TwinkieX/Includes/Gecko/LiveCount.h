#pragma once
#include <intrin.h>
#include <cstdint>

namespace Gecko
{
	template<typename T>
	class LiveCount
	{
	public:
		LiveCount() { _InterlockedIncrement(&InstancesAlive); }
		LiveCount(const LiveCount&) { _InterlockedIncrement(&InstancesAlive); }
		LiveCount(LiveCount&&) noexcept { _InterlockedIncrement(&InstancesAlive); }
		LiveCount& operator=(const LiveCount&) = default;
		LiveCount& operator=(LiveCount&&) noexcept = default;
		~LiveCount() { _InterlockedDecrement(&InstancesAlive); }

		static int64_t Live() { return _InterlockedCompareExchange(&InstancesAlive, 0, 0); }

	private:
		static inline volatile long InstancesAlive = 0;
	};
}
