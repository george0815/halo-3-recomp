// Switches for all our versions of the game's functions. They are read from the environment:
//
//   H3_ORIGINAL=<name>[,<name>...]  use the original of these functions (* for all)
//   H3_CHECK_NATIVE=1               run both, and say when they do something different. The game gets the original's result

#pragma once

#include "config/env.h"

#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

namespace h3::hooks
{
    bool ContentFixes();  // hooks/tick_rate.h
}

namespace h3::native
{
    // Replacements that also repair something in the game. They stay on even when all others are turned off with
    // H3_ORIGINAL=* (but not when one is named there). weapon_barrel_can_fire has the repair that keeps weapons from
    // firing too fast or too slowly at 60 ticks per second (weapons/weapon_barrels.cpp). Films that were recorded
    // with it would go wrong without it
    inline bool KeptNativeUnderAll(const std::string& name)
    {
        return name == "weapon_barrel_can_fire";
    }

    // Set while recorded calls are played back, after one of our versions got stuck: then everything runs as in
    // the original
    inline bool& ForceOriginal()
    {
        static bool force = false;
        return force;
    }

    // What H3_ORIGINAL says, with a comma at both ends, or nothing. Read once, before the program really begins
    inline const std::string g_originalNames = [] {
        const char* value = EnvString("H3_ORIGINAL");
        return value ? "," + std::string(value) + "," : std::string();
    }();

    // Whether H3_ORIGINAL names this function (* means all, except KeptNativeUnderAll)
    inline bool UseOriginal(const char* name)
    {
        if (ForceOriginal())
            return true;
        const std::string& list = g_originalNames;
        if (list.empty())
            return false;
        // Look through the names only once for each function, and remember the answer: this is called very often. The
        // names never move, so their address is enough to know them again. Each has one place in the table; when two
        // share one, the later takes it over, and the other is looked up again next time
        //
        // All threads share the table. An entry is a single number, so no thread ever sees half of one: the name's
        // address, with the answer in the highest bit, which addresses don't use
        constexpr size_t kPlaces = 8192;
        constexpr uint64_t kIsOriginal = 1ull << 63;
        static std::atomic<uint64_t> decided[kPlaces];
        const uint64_t address = reinterpret_cast<uintptr_t>(name);
        std::atomic<uint64_t>& known = decided[(address * 0x9E3779B97F4A7C15ull >> 40) % kPlaces];
        if (const uint64_t answer = known.load(std::memory_order_relaxed); (answer & ~kIsOriginal) == address)
            return (answer & kIsOriginal) != 0;
        bool original = list == ",*," ? !KeptNativeUnderAll(name) : list.find("," + std::string(name) + ",") != std::string::npos;
        known.store(address | (original ? kIsOriginal : 0), std::memory_order_relaxed);
        return original;
    }

    // H3_CHECK_NATIVE=1: run each of our versions and its original side by side, and say where they differ
    // (tools/films/check_native.sh)
    inline bool CheckNative()
    {
        static const bool check = EnvFlag("H3_CHECK_NATIVE");
        return check;
    }

    // Whether this replacement is compared with its original. Not those of KeptNativeUnderAll while their repair is
    // on: there the original does something else on purpose
    inline bool CheckNativeFor(const char* name)
    {
        return CheckNative() && !(KeptNativeUnderAll(name) && h3::hooks::ContentFixes());
    }

    // Counts how often a function was compared, and says when something was different. Now and then it also says how
    // many there were so far, so that one sees that it still works
    class NativeCheck
    {
    public:
        // stackRoom: how much room on the stack the original function takes (original_stack_room.h)
        explicit NativeCheck(const char* name, uint32_t stackRoom = 0) : m_name(name), m_stackRoom(stackRoom)
        {
            std::lock_guard lock(ListMutex());
            List().push_back(this);
        }

        // All that were made so far. Each is made when its function is called for the first time
        static std::vector<NativeCheck*>& List()
        {
            static std::vector<NativeCheck*> list;
            return list;
        }
        static std::mutex& ListMutex()
        {
            static std::mutex mutex;
            return mutex;
        }
        const char* Name() const { return m_name; }
        uint32_t StackRoom() const { return m_stackRoom; }
        uint32_t Calls() const { return m_calls.load(); }
        uint32_t Differed() const { return m_reports.load(); }

        // Whether ours and the original's are the same; if not, it says so
        template <typename Describe>
        bool Compare(bool same, Describe&& describe)
        {
            // Count the call, and print what was different, but not more than the first 20 times
            uint32_t n = ++m_calls;
            if (!same && m_reports++ < kMaxReports)
                fprintf(stderr, "[native] %s: %s\n", m_name, describe().c_str());
            // A line at 1, 10, 100... calls shows that the function is being checked
            for (uint32_t p = 1; p <= 10000000; p *= 10)
                if (n == p)
                    fprintf(stderr, "[native] %s: %u calls checked, %u differed\n", m_name, n, m_reports.load());
            return same;
        }

    private:
        static constexpr uint32_t kMaxReports = 20;
        const char* m_name;
        const uint32_t m_stackRoom;
        std::atomic<uint32_t> m_calls{ 0 }, m_reports{ 0 };
    };
}
