#pragma once

#include "basic_types.h"
#include "math/real.h"

#if defined(_WIN32)

#include <windows.h>

static u64 g_performance_frequency = 0;

static inline u64 time_now(void)
{
	LARGE_INTEGER counter;
	if (QueryPerformanceCounter(&counter))
	{
		return (u64)counter.QuadPart;
	}
	return 0;
}

static inline u64 performance_frequency(void)
{
	if (g_performance_frequency == 0)
	{
		LARGE_INTEGER freq;
		if (QueryPerformanceFrequency(&freq))
		{
			g_performance_frequency = (u64)freq.QuadPart;
		}
		else
		{
			return 0;
		}
	}
	return g_performance_frequency;
}

static inline f64 time_seconds(u64 ticks)
{
	const u64 frequency = performance_frequency();
	return frequency ? (f64)ticks / (f64)frequency : 0.0;
}

static inline real time_simulation_seconds(u64 in_time)
{
#if USE_FIXED_PRECISION
	const u64 frequency = performance_frequency();
	if (!frequency) { return REAL_ZERO; }
	unsigned __int128 num = ((unsigned __int128)in_time) << FIXED_FRAC_BITS;
	return (real){ .raw = (i64)(num / frequency) };
#else
	return real_from_f64(time_seconds(in_time));
#endif
}

#elif defined(__APPLE__)

#include "mach/mach_time.h"

static inline u64 time_now(void)
{
	return mach_absolute_time();
}

static inline u64 mac_time_nanoseconds(u64 in_time)
{
	mach_timebase_info_data_t info;
	mach_timebase_info(&info);
	return (u64)(((unsigned __int128)in_time * info.numer) / info.denom);
}

static inline f64 time_seconds(u64 ticks)
{
	mach_timebase_info_data_t info;
	mach_timebase_info(&info);
	return (f64)ticks * info.numer / ((f64)info.denom * 1e9);
}

static inline real time_simulation_seconds(u64 in_time)
{
#if USE_FIXED_PRECISION
	mach_timebase_info_data_t info;
	mach_timebase_info(&info);
	unsigned __int128 num = ((unsigned __int128)in_time * info.numer) << FIXED_FRAC_BITS;
	unsigned __int128 den = (unsigned __int128)info.denom * 1000000000ULL;
	return (real){ .raw = (i64)(num / den) };
#else
	return real_from_f64(time_seconds(in_time));
#endif
}

#endif
