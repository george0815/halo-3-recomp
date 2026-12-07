// Switches every decompiled replacement honors (docs/ROADMAP.md 6.0,
// replacement registry):
//
//   H3_ORIGINAL=<name>[,<name>...]  run the recompiled originals instead
//                                   (* for all of them: what a call
//                                   recording run uses)
//   H3_CHECK_NATIVE=1               run both and report differences (the
//                                   original's result is what the game gets)

#pragma once

#include "config/env.h"

#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace h3::hooks
{
    bool ContentFixes();  // hooks/tick_rate.h
}

namespace h3::native
{
    // Replacements that also carry a game fix, kept native under
    // H3_ORIGINAL=* (naming one explicitly still runs its original).
    // weapon_barrel_can_fire holds the 60 Hz fire-rate fix
    // (weapons/weapon_barrels.cpp): with the fixes off it computes exactly
    // what the original does, with them on the original would desync films
    // recorded with the fixes (oddball_lr broke at level tick 4101 in every
    // call recording run).
    inline bool KeptNativeUnderAll(const std::string& name)
    {
        return name == "weapon_barrel_can_fire";
    }

    // Set by call replay (H3Recomp/debug/call_record.cpp) in a child that
    // reruns a hung replacement's calls with only the originals: every
    // replacement then runs its original.
    inline bool& ForceOriginal()
    {
        static bool force = false;
        return force;
    }

    // Whether H3_ORIGINAL names this replacement (* for all of them, except
    // KeptNativeUnderAll).
    inline bool UseOriginal(const char* name)
    {
        if (ForceOriginal())
            return true;
        static const std::string list = [] {
            const char* value = EnvString("H3_ORIGINAL");
            return value ? "," + std::string(value) + "," : std::string();
        }();
        if (list.empty())
            return false;
        // Decided once per name (per thread): searching a long list on
        // every call slowed hot replacements enough to desync films during
        // a bisect. Names are string literals, so the pointer is the key.
        thread_local std::unordered_map<const char*, bool> decided;
        auto found = decided.find(name);
        if (found != decided.end())
            return found->second;
        bool original = list == ",*," ? !KeptNativeUnderAll(name) : list.find("," + std::string(name) + ",") != std::string::npos;
        decided.emplace(name, original);
        return original;
    }

    // H3_CHECK_NATIVE=1: run each native replacement and the original side
    // by side and log where they differ (tools/films/check_native.sh).
    inline bool CheckNative()
    {
        static const bool check = EnvFlag("H3_CHECK_NATIVE");
        return check;
    }

    // Whether this replacement is checked against its original
    // (H3_CHECK_NATIVE): not a KeptNativeUnderAll one while the 60 Hz
    // content fixes are on, since its fix is behavior the original doesn't
    // have; the original standing would drop the fix and desync films
    // recorded with it (oddball_lr under run_library.sh --native).
    inline bool CheckNativeFor(const char* name)
    {
        return CheckNative() && !(KeptNativeUnderAll(name) && h3::hooks::ContentFixes());
    }

    // H3_CHECK_NATIVE bookkeeping for one replacement: counts checked calls
    // (reporting at powers of ten, as a sign of life) and reports the first
    // differences.
    class NativeCheck
    {
    public:
        explicit NativeCheck(const char* name) : m_name(name)
        {
            std::lock_guard lock(ListMutex());
            List().push_back(this);
        }

        // Every NativeCheck constructed so far (they're function statics, so
        // a replacement shows up once its first call ran), for totals.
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
        uint32_t Calls() const { return m_calls.load(); }
        uint32_t Differed() const { return m_reports.load(); }

        // Returns whether native and original agree; logs if they don't.
        template <typename Describe>
        bool Compare(bool same, Describe&& describe)
        {
            uint32_t n = ++m_calls;
            if (!same && m_reports++ < kMaxReports)
                fprintf(stderr, "[native] %s: %s\n", m_name, describe().c_str());
            for (uint32_t p = 1; p <= 10000000; p *= 10)
                if (n == p)
                    fprintf(stderr, "[native] %s: %u calls checked, %u differed\n", m_name, n, m_reports.load());
            return same;
        }

    private:
        static constexpr uint32_t kMaxReports = 20;
        const char* m_name;
        std::atomic<uint32_t> m_calls{ 0 }, m_reports{ 0 };
    };
}
