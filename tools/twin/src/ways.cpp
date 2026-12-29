// Notes which ways the original goes, and where it could have gone another way.
//
// A "way" is one direction of one branch; add_notes.py has given each its number. For the search a branch that was reached is a goal, as long as one
// of its ways was never gone: search.cpp then changes the numbers that decided it.
#include "twin.h"

namespace twin
{
    std::vector<Goal> g_goals;
    std::vector<uint32_t> g_path;
    uint32_t g_mostSteps;

    namespace
    {
        constexpr size_t kMostGoals = 1000;
        constexpr size_t kLongestPath = 400;
        uint32_t g_run, g_steps;
        // For each way: the last run that went it, and the last one that noted it as a goal. So nothing has to be cleared before a run
        std::vector<uint32_t> g_lastRun, g_lastGoal;
        std::vector<bool> g_isKnown;           // gone in some run of this function
        std::vector<uint32_t> g_known;         // the same as a list

        // A loop that never ends goes through one of its branches again and again
        void CountStep()
        {
            if (++g_steps > g_mostSteps)
                Stop(kTooLong);
        }

        void NoteGone(uint32_t way)
        {
            g_lastRun[way] = g_run;
            if (g_options.isVerbose && g_path.size() < kLongestPath)
                g_path.push_back(way);
        }

        void NoteMissed(uint32_t way, const TwinCompare& compare)
        {
            if (!g_searches || g_isKnown[way] || g_lastGoal[way] == g_run || g_goals.size() >= kMostGoals)
                return;
            g_lastGoal[way] = g_run;
            g_goals.push_back({ way, g_loadCount, g_calls.size(), g_written.size(), compare });
        }
    }

    void BeginWays()
    {
        if (g_lastRun.empty())
        {
            g_lastRun.assign(CountWays(), 0);
            g_lastGoal.assign(CountWays(), 0);
            g_isKnown.assign(CountWays(), false);
        }
        ++g_run;
        g_steps = 0;
        g_goals.clear();
        g_path.clear();
    }

    bool IsGone(uint32_t way)
    {
        return way == kAnyWay || g_lastRun[way] == g_run;
    }

    bool IsKnownWay(uint32_t way)
    {
        return g_isKnown[way];
    }

    void RememberWay(uint32_t way)
    {
        if (!g_isKnown[way])
            g_known.push_back(way);
        g_isKnown[way] = true;
    }

    bool FindNewWays()
    {
        bool isNew = false;
        for (const Branch& branch : g_tested->branches)
            for (uint32_t way = branch.firstWay; way < branch.firstWay + branch.ways; ++way)
                if (IsGone(way) && !g_isKnown[way])
                {
                    RememberWay(way);
                    isNew = true;
                }
        return isNew;
    }

    void ForgetWays()
    {
        for (uint32_t way : g_known)
            g_isKnown[way] = false;
        g_known.clear();
    }

    // What twinWay and twinWayC have in common. The first of the two ways is the jump
    static bool GoWay(uint32_t way, const TwinCompare& compare, bool jumps)
    {
        const Busy busy;
        CountStep();
        NoteMissed(jumps ? way + 1 : way, compare);
        NoteGone(jumps ? way : way + 1);
        return jumps;
    }
}

// Natives call some originals for real (small ones that the original has written out in place). Their ways don't count
bool twinWay(uint32_t way, int field, bool jumps)
{
    return twin::g_isNative ? jumps : twin::GoWay(way, g_compares[field], jumps);
}

bool twinWayC(uint32_t way, uint32_t counter, bool jumps)
{
    return twin::g_isNative ? jumps : twin::GoWay(way, { counter, 0, 4 }, jumps);
}

void twinSwitch(uint32_t way, uint32_t value, uint32_t count)
{
    if (twin::g_isNative)
        return;
    const twin::Busy busy;
    for (uint32_t i = 0; i < count; ++i)
        if (i != value)
            twin::NoteMissed(way + i, { value, i, 4 });
    if (value < count)
        twin::NoteGone(way + value);
}
