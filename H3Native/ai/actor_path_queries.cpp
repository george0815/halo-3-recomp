// Actor path request setup (the parts of a path query struct on the
// caller's stack that come from the actor and its unit), decompiled as
// H3_REPLACE_STORES (docs/ROADMAP.md 6.3 milestone A; replace.h for the
// mechanism). Game state and tags are read in guest memory. Names are
// guesses ("name unconfirmed").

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

    // lis -32254 = 0x82020000 + 8544 - 4 / + 0: cosine thresholds (0.95,
    // cos 30 degrees).
    constexpr uint32_t kCosineFirst = 0x8202215C;
    constexpr uint32_t kCosineSecond = 0x82022160;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
}

// actor_path_request_set_actor(r3 actor, r4 goal or null, r5 facing or
// null, r6 s16 mode, r7 byte, r8 request) -> 168 (the TLS slot it last
// loaded). For an actor whose unit (object data, s8 +154 type 0: a biped)
// is unparented: request +24 = the unit's data; in mode 2 with r7 set and
// a goal, +76 / +80 = the lower / higher of the request's +8 and the
// goal's +8 heights, +80 raised by the unit definition's +912 real. With
// a facing (3 reals): +52 = it, and when the actor's +1720 bit 1 is set
// bytes +36 / +37 = its dot with request +40 above the two thresholds
// (else both 1). Then byte +64 = actor +904 isn't NONE, and from the
// request's +16 entry by its +20 flags: bit 0 u16 +14 -> +28, bit 2 +16
// -> +30, bit 1 +18 / +20 -> +32 / +34 (name unconfirmed).
H3_REPLACE_STORES(820C7D90, actor_path_request_set_actor, {
    uint32_t goal = ctx.r4.u32, facing = ctx.r5.u32, request = ctx.r8.u32;
    uint32_t actor = objects::TlsSlot(ctx, 92) + objects::kDataArrayElements;
    actor = objects::Load32(actor) + (ctx.r3.u32 & 0xFFFF) * 2700;
    if (run == Run::Check && request >= 0x10000)
        stores.Watch(request + 24, 60);
    // The facing copy reads it while storing: an overlap other than a copy
    // onto itself would change what it reads.
    if (facing != 0 && facing != request + 52 && facing + 12 > request && facing < request + 84)
        return std::nullopt;
    // So would a goal height or a +16 entry inside the stored bytes (both
    // are read after stores).
    auto inside = [&](uint32_t address, uint32_t size) { return address + size > request + 24 && address < request + 84; };
    if ((goal != 0 && inside(goal + 8, 4)) || inside(objects::Load32(request + 16) + 14, 8))
        return std::nullopt;
    uint32_t data = objects::ObjectData(ctx, objects::Load32(actor + 20));
    if (objects::Load8(data + 154) == 0)
    {
        stores.Store32(request + 24, data);
        if (objects::Load32(data + 16) == objects::kNone && int16_t(uint16_t(ctx.r6.u32)) == 2 &&
            (ctx.r7.u32 & 0xFF) != 0 && goal != 0)
        {
            uint32_t tag = objects::RawTagAddress(objects::Load32(data));
            uint32_t ownBits = objects::FloatRegisterBits(objects::Load32(request + 8));
            uint32_t goalBits = objects::FloatRegisterBits(objects::Load32(goal + 8));
            double own = Real(request + 8), target = Real(goal + 8);
            stores.Store32(request + 76, own > target ? goalBits : ownBits);
            double higher = own > target ? own : target;
            stores.Store32(request + 80, own > target ? ownBits : goalBits);
            stores.Store32(request + 80, objects::SingleBits(Single(Real(tag + 912) + higher)));
        }
    }
    if (facing != 0)
    {
        double x = Real(facing), y = Real(facing + 4), z = Real(facing + 8);
        double dot = Single(Real(request + 44) * y);
        dot = Single(Real(request + 48) * z + dot);
        dot = Single(Real(request + 40) * x + dot);
        stores.Store32(request + 52, objects::Load32(facing));
        stores.Store32(request + 56, objects::Load32(facing + 4));
        stores.Store32(request + 60, objects::Load32(facing + 8));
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
    stores.Store8(request + 64, objects::Load32(actor + 904) != objects::kNone ? 1 : 0);
    uint32_t entry = objects::Load32(request + 16);
    if (entry == 0)
        return 168u;
    uint32_t flags = objects::Load32(request + 20);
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
