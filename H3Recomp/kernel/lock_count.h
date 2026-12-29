// How many of the console's locks are held just now. Only counted for the comparison in debug/live_check.cpp: it stops all
// other threads for a moment, and mustn't do that while one of them holds a lock that our code may need.

#pragma once

#include "config/env.h"

#include <atomic>

namespace h3::kernel
{
    inline const bool g_countLocks = EnvFlag("H3_LIVE_CHECK");
    inline std::atomic<int> g_locksHeld{ 0 };    // by all threads together
    inline thread_local int t_locksHeld = 0;     // by this one

    // Call it before a lock is tried (+1), and after it was given back or couldn't be taken (-1)
    inline void CountLock(int by)
    {
        if (!g_countLocks)
            return;
        g_locksHeld += by;
        t_locksHeld += by;
    }

    inline bool OthersHoldLocks() { return g_locksHeld.load() != t_locksHeld; }
}
