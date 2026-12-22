// Getting ready to look for a way: what the search has to know about the actor.
//
// These versions keep what they want to change in "stores", and it is written at the end. "stores.Watch" is for the check
// against the original function: it compares these bytes as well.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::Run;
    using objects::Single;

    constexpr uint32_t kCosineFirst = 0x8202215C;  // 0.95
    constexpr uint32_t kCosineSecond = 0x82022160;  // 0.866, the cosine of 30 degrees

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
}

// Fills in the part of a search for a way that is about the actor.
//   In:  r3 actor; r4 goal, or 0; r5 direction in which it should go, or 0; r6 how it goes; r7 1 it may jump; r8
//        search {+0 from, +16 area, +20 what is known, +40 direction in which it looks}
//   Out: r3 = 168
// (name unconfirmed)
H3_REPLACE_STORES(820C7D90, actor_path_request_set_actor, {
    uint32_t goal = ctx.r4.u32, facing = ctx.r5.u32, request = ctx.r8.u32;
    uint32_t actor = objects::TlsSlot(ctx, 92) + objects::kDataArrayElements;
    actor = objects::Load32(actor) + (ctx.r3.u32 & 0xFFFF) * 2700;
    if (run == Run::Check && request >= 0x10000)
        stores.Watch(request + 24, 60);
    // The facing copy reads it while storing: an overlap other than a copy onto itself would change what it reads. If
    // they lie on each other, the order matters: let the original function handle it
    if (facing != 0 && facing != request + 52 && facing + 12 > request && facing < request + 84)
        return std::nullopt;
    // So would a goal height or a +16 entry inside the stored bytes (both are read after stores).
    auto inside = [&](uint32_t address, uint32_t size) { return address + size > request + 24 && address < request + 84; };
    if ((goal != 0 && inside(goal + 8, 4)) || inside(objects::Load32(request + 16) + 14, 8))
        return std::nullopt;
    // Bipeds: note the unit
    uint32_t data = objects::ObjectData(ctx, objects::Load32(actor + 20));
    if (objects::Load8(data + 154) == 0)
    {
        stores.Store32(request + 24, data);
        if (objects::Load32(data + 16) == objects::kNone && int16_t(uint16_t(ctx.r6.u32)) == 2 &&
            (ctx.r7.u32 & 0xFF) != 0 && goal != 0)
        {
            // From how low to how high may the way go? From the lower to the higher of both ends, plus how high it
            // can jump
            uint32_t tag = objects::RawTagAddress(objects::Load32(data));
            uint32_t ownBits = objects::FloatRegisterBits(objects::Load32(request + 8));
            uint32_t goalBits = objects::FloatRegisterBits(objects::Load32(goal + 8));
            double own = Real(request + 8), target = Real(goal + 8);
            // The lower of the two heights...
            stores.Store32(request + 76, own > target ? goalBits : ownBits);
            double higher = own > target ? own : target;
            // ... and the higher one, plus how high this body can jump
            stores.Store32(request + 80, own > target ? ownBits : goalBits);
            stores.Store32(request + 80, objects::SingleBits(Single(Real(tag + 912) + higher)));
        }
    }
    // It looks into a certain direction: note that, too
    if (facing != 0)
    {
        double x = Real(facing), y = Real(facing + 4), z = Real(facing + 8);
        // How much does it look in the direction it wants to go? The cosine of the angle
        double dot = Single(Real(request + 44) * y);
        dot = Single(Real(request + 48) * z + dot);
        dot = Single(Real(request + 40) * x + dot);
        stores.Store32(request + 52, objects::Load32(facing));
        stores.Store32(request + 56, objects::Load32(facing + 4));
        stores.Store32(request + 60, objects::Load32(facing + 8));
        // Not turning much: is it nearly straight ahead? (18 and 30 degrees)
        if (objects::Load32(actor + 1720) & 2)
        {
            stores.Store8(request + 36, dot > Real(kCosineFirst) ? 1 : 0);
            stores.Store8(request + 37, dot > Real(kCosineSecond) ? 1 : 0);
        }
        else
        {
            stores.Store8(request + 36, 1);
            stores.Store8(request + 37, 1);
        }
    }
    // Is it in a vehicle?
    stores.Store8(request + 64, objects::Load32(actor + 904) != objects::kNone ? 1 : 0);
    uint32_t entry = objects::Load32(request + 16);
    if (entry == 0)
        return 168u;
    // What is known about where it stands: area, edge and so on
    uint32_t flags = objects::Load32(request + 20);
    // The request says with one bit each which of them it wants to know
    if (flags & 1)
        stores.Store16(request + 28, objects::Load16(entry + 14));
    if (flags & 4)
        stores.Store16(request + 30, objects::Load16(entry + 16));
    if (flags & 2)
    {
        stores.Store16(request + 32, objects::Load16(entry + 18));
        stores.Store16(request + 34, objects::Load16(entry + 20));
    }
    return 168u;
})

#endif
