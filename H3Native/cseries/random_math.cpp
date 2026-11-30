// Deterministic random numbers (docs/ROADMAP.md 6.2: films depend on
// them), decompiled as H3_REPLACE_STORES (replace.h) with the seed store
// recorded. The generator is the LCG seed = seed * 0x19660D + 0x3C6EF35F
// (lis 25 / ori 26125; addis 15471 / addi -3233), its high halfword the
// random value. Names are guesses ("name unconfirmed").

#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;

    constexpr uint32_t kTlsRandomSeed = 700;  // TLS slot holding the address of the global seed
    // lis -32253 = 0x82030000 + 25000: 1026 unit vectors, 12 bytes each.
    constexpr uint32_t kUnitVectors = 0x820361A8;

    uint32_t NextSeed(uint32_t seed) { return seed * 0x19660Du + 0x3C6EF35Fu; }

    // The seed an effect-style random call advances (r4 flag, r5 owner):
    // the global seed (TLS 700's address) when r4's low byte is set and the
    // owner's +8 definition tag has bit 9 in its first word, else the
    // owner's own seed at +132.
    uint32_t SeedAddress(const PPCContext& ctx, uint32_t flag, uint32_t owner)
    {
        if ((flag & 0xFF) != 0)
        {
            uint32_t tag = objects::RawTagAddress(objects::Load32(owner + 8));
            if ((objects::Load32(tag) >> 9) & 1)
                return objects::TlsSlot(ctx, kTlsRandomSeed);
        }
        return owner + 132;
    }
}

// random_unit_vector(r4 use global seed, r5 owner, r6 out) -> r3 (as it
// came): advances the seed (SeedAddress) and copies the table vector
// (high halfword * 1026) >> 16 to out (name unconfirmed).
H3_REPLACE_STORES(82234FB0, random_unit_vector, {
    uint32_t out = ctx.r6.u32;
    uint32_t seedAddress = SeedAddress(ctx, ctx.r4.u32, ctx.r5.u32);
    uint32_t seed = NextSeed(objects::Load32(seedAddress));
    uint32_t index = uint32_t(int32_t(int16_t(uint16_t(((seed >> 16) * 1026u) >> 16))));
    uint32_t from = kUnitVectors + index * 12;
    if (run == Run::Check)
    {
        if (seedAddress >= 0x10000)
            stores.Watch(seedAddress, 4);
        if (out >= 0x10000)
            stores.Watch(out, 12);
    }
    stores.Store32(seedAddress, seed);
    // The table is read after the seed store (it's constant data: no
    // overlap with the seed).
    for (uint32_t o = 0; o < 12; o += 4)
        stores.Store32(out + o, objects::Load32(from + o));
    return ctx.r3.u32;
})

// random_real_in_range(r4 use global seed, r5 owner, f1 low, f2 high) ->
// f1: low + (high - low) * (the advanced seed's high halfword / 65535),
// the seed stored (SeedAddress) (name unconfirmed).
H3_REPLACE_STORES_FLOAT(82234E78, random_real_in_range, {
    // lis -32256 + 2868: 1 / 65535.
    constexpr uint32_t kHalfwordScale = 0x82000B34;
    uint32_t seedAddress = SeedAddress(ctx, ctx.r4.u32, ctx.r5.u32);
    uint32_t seed = NextSeed(objects::Load32(seedAddress));
    double low = ctx.f1.f64;
    double range = objects::Single(ctx.f2.f64 - low);
    double fraction = objects::Single(double(float(double(seed >> 16))) * double(objects::LoadFloat(kHalfwordScale)));
    double result = objects::Single(fraction * range + low);
    if (std::isnan(result))
        return std::nullopt;
    if (run == Run::Check && seedAddress >= 0x10000)
        stores.Watch(seedAddress, 4);
    stores.Store32(seedAddress, seed);
    return float(result);
})
