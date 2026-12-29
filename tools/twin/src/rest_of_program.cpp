// The natives use a few things of our program (H3Recomp), which isn't part of this test. Here are simple versions of them: as if nothing of the game had
// been changed.
#include "twin.h"

#include "../../../H3Native/cseries/trig.h"
#include "../../../H3Native/tags/tag_cache.h"
#include "../../../H3Recomp/hooks/random_seed.h"
#include "../../../H3Recomp/hooks/tick_rate.h"

namespace h3
{
    // The console's memory (H3Recomp/memory.h). MakeMemory sets it
    uint8_t* g_base;

    // A native asks for memory of its own
    uint32_t SystemAlloc(uint32_t)
    {
        return twin::kThings;
    }
}

namespace h3::hooks
{
    // The seed for what is only seen and heard. In our program it is one of our own (hooks/random_seed.cpp), here the game's
    uint32_t LocalRandomSeedAddress()
    {
        return 0x827E3648;
    }
    void ResetLocalRandomSeed() {}

    // The game runs as fast as on the console, and with its old mistakes (hooks/tick_rate.cpp)
    int TicksPerOriginalTick()
    {
        return 1;
    }
    bool ContentFixes()
    {
        return false;
    }
}

// These two change the address of a seed in the middle of an original function. Here it stays
void LocalRandomSeedBase(PPCRegister&) {}
void NetworkRandomSeedBase(PPCRegister&) {}

#ifdef H3_HAVE_TAG_LAYOUTS
// Our own copies of the level's definitions. No level is loaded here, so there are none. Natives that want one mostly say then that the original has
// to run instead ("fell" in the test's line)
namespace h3::native::tags
{
    const void* TagBySlot(uint32_t)
    {
        return nullptr;
    }
    uint32_t SlotGroupTag(uint32_t)
    {
        return 0;
    }
    uint32_t CheckedGroup(uint32_t, uint32_t)
    {
        return 0;
    }
    const host::scenario_tag* GlobalScenario()
    {
        return nullptr;
    }
    const host::globals_tag* GlobalGameGlobals()
    {
        return nullptr;
    }
    uint32_t GlobalGameGlobalsAddress()
    {
        return 0;
    }
    uint32_t TagSlotCount()
    {
        return 0;
    }
    uint32_t TagSlotAddress(uint32_t)
    {
        return 0;
    }
    uint32_t LoadedTagsIdentity()
    {
        return 0;
    }
}
namespace h3::native::tags::host
{
    const void* TagPart(const void*, uint32_t, uint32_t)
    {
        return nullptr;
    }
}
#endif

// Hooks call the natives of sine and cosine, so they don't stand in an H3_REPLACE like all others, and have to be put on the list by hand
namespace twin
{
    static void Sine(PPCContext& ctx, uint8_t* base)
    {
        h3::native::cseries::CallSine(ctx, base, nullptr);
    }
    static void Cosine(PPCContext& ctx, uint8_t* base)
    {
        h3::native::cseries::CallCosine(ctx, base, nullptr);
    }
    static const Registration g_sine(0x82081358, "sin", Sine, kDouble, "H3Native/cseries/real_math_double.cpp");
    static const Registration g_cosine(0x82081428, "cos", Cosine, kDouble, "H3Native/cseries/real_math_double.cpp");
}
