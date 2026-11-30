// Actor queries that answer through caller-provided outputs (weapon
// properties by combat style, perception ranges, morph forms of the
// actor and its vehicle), decompiled as H3_REPLACE_STORES (docs/ROADMAP.md
// 6.3 milestone A; replace.h for the mechanism). Game state and tags are
// read in guest memory the way the originals read them. Names are guesses
// ("name unconfirmed").

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820AFB40);  // actor_get_current_weapon_properties (native)
PPC_EXTERN_FUNC(sub_820B4710);  // actor_get_style (native; keeps r4)
PPC_EXTERN_FUNC(sub_820AFE20);  // actor_get_perception_properties (native; keeps r4-r6 and the float registers)
PPC_EXTERN_FUNC(sub_8250B5C8);  // character_get_morph_form (native; keeps r4-r6)
PPC_EXTERN_FUNC(sub_820A0538);  // object_has_marker_type (r3 object, r4 type) (recompiled pure leaf; keeps r4-r6)

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    constexpr uint32_t kTlsActors = 92;
    constexpr uint32_t kActorBytes = 2700;
    // lis -32254 = 0x82020000 + 8700 (1.0); + 800 (0.0), + 1232 (0.7),
    // + 2504 (3.5), + 788 (0.8).
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealSevenTenths = 0x820226CC;
    constexpr uint32_t kRealThreeAndHalf = 0x82022BC4;
    constexpr uint32_t kRealEightTenths = 0x82022510;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    uint32_t ActorAddress(const PPCContext& ctx, uint32_t actor)
    {
        return objects::Load32(objects::TlsSlot(ctx, kTlsActors) + objects::kDataArrayElements) + (actor & 0xFFFF) * kActorBytes;
    }

    void WatchWord(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }
}

// actor_get_weapon_ranges(r3 actor, r4 weapon properties or null, r5 /
// r6 / r7 out reals or null) -> 0 without weapon properties (the actor's
// current ones when r4 is null), else 1: r5 / r6 = the properties' +44 /
// +48 for style mode 1 (actor_get_style's s16 +34; 0 without a style),
// +52 / +56 for mode 2, else +28 / +32; r7 = +20 (name unconfirmed).
H3_REPLACE_STORES(820C16F8, actor_get_weapon_ranges, {
    uint32_t actor = ctx.r3.u32, first = ctx.r5.u32, second = ctx.r6.u32, third = ctx.r7.u32;
    uint32_t properties = ctx.r4.u32;
    if (properties == 0)
    {
        properties = h3::native::Call(ctx, base, sub_820AFB40, actor, 0);
        if (properties == 0)
            return 0u;
    }
    uint32_t style = h3::native::Call(ctx, base, sub_820B4710, actor, 0);
    int32_t mode = style != 0 ? objects::LoadS16(style + 34) : 0;
    uint32_t a = 28, b = 32;
    if (mode == 1)
        a = 44, b = 48;
    else if (mode == 2)
        a = 52, b = 56;
    auto put = [&](uint32_t out, uint32_t offset) {
        if (out == 0)
            return;
        WatchWord(stores, run, out, 4);
        stores.Store32(out, objects::FloatRegisterBits(objects::Load32(properties + offset)));
    };
    put(first, a);
    put(second, b);
    put(third, 20);
    return 1u;
})

// actor_get_perception_ranges(r3 actor, r4, f1, f2, f3 distance, r7 /
// r8 out reals) -> the perception properties (actor_get_perception_
// properties, called with r5 = r8, r6 = r7 as the original); r8 / r7 =
// two ranges scaled by f1 f2 / +20 f2 (times 0.7, the second capped at
// 3.5) and blended toward them across the properties' +8..+12 distance
// band (and 0.8 x +8), 0 without properties or beyond +16 (name
// unconfirmed).
H3_REPLACE_STORES(8211FB90, actor_get_perception_ranges, {
    uint32_t outFirst = ctx.r8.u32, outSecond = ctx.r7.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64, f3 = ctx.f3.f64;
    uint32_t p = h3::native::Call(ctx, base, sub_820AFE20, ctx.r3.u32, ctx.r4.u32, outFirst, outSecond);
    double zero = Real(kRealZero);
    double first = zero, second = zero;
    if (p != 0 && !(f3 > Real(p + 16)))
    {
        double f11 = Single(f1 * f2);
        first = Single(Real(p + 20) * f2);
        double scale = Real(kRealSevenTenths);
        double f5 = Single(f11 * scale);
        double f7 = Single(first * scale);
        double cap = Real(kRealThreeAndHalf);
        if (f7 > cap)
            f7 = cap;
        double far = Real(p + 12);
        if (f3 > far)
            second = f7;
        else
        {
            double near = Real(p + 8);
            double one = Real(kRealOne);
            double inner = Single(near * Real(kRealEightTenths));
            if (f3 < near)
                first = f11;
            else
            {
                double band = Single(far - near);
                if (band > zero)
                {
                    double t = Single(Single(f3 - near) / band);
                    first = Single(Single(one - t) * f11 + Single(t * first));
                }
            }
            if (f3 < inner)
                second = f5;
            else
            {
                double band = Single(far - inner);
                if (band > zero)
                {
                    double t = Single(Single(f3 - inner) / band);
                    second = Single(Single(one - t) * f5 + Single(t * f7));
                }
                else
                    second = f7;
            }
        }
    }
    WatchWord(stores, run, outFirst, 4);
    WatchWord(stores, run, outSecond, 4);
    stores.Store32(outFirst, objects::SingleBits(first));
    stores.Store32(outSecond, objects::SingleBits(second));
    return p;
})

// actor_get_morph_forms(r3 actor, r4 / r5 out words, r6 out byte, each
// or null) -> 1 when the actor's +20 object has marker type 8 or 4
// (sub_820A0538): r4 = character_get_morph_form of the actor's +92 for
// actor types (s16 +4) 20-22, else NONE; r5 = the morph form of the
// object's state (data + s16 +362) +84 character (NONE when that is
// NONE), r6 = its +88 byte; else 0 with r5 NONE, r6 0 (name
// unconfirmed).
H3_REPLACE_STORES(8250B800, actor_get_morph_forms, {
    uint32_t outActor = ctx.r4.u32, outObject = ctx.r5.u32, outByte = ctx.r6.u32;
    uint32_t actor = ActorAddress(ctx, ctx.r3.u32);
    if (outActor != 0)
    {
        uint32_t form = objects::kNone;
        if (objects::ShiftBit(uint32_t(int32_t(objects::LoadS16(actor + 4)))) & 0x00700000)
            form = h3::native::Call(ctx, base, sub_8250B5C8, objects::Load32(actor + 92));
        WatchWord(stores, run, outActor, 4);
        stores.Store32(outActor, form);
    }
    if (outObject != 0)
    {
        WatchWord(stores, run, outObject, 4);
        stores.Store32(outObject, objects::kNone);
    }
    if (outByte != 0)
    {
        WatchWord(stores, run, outByte, 1);
        stores.Store8(outByte, 0);
    }
    uint32_t object = objects::Load32(actor + 20);
    if (object == objects::kNone)
        return 0u;
    if ((h3::native::Call(ctx, base, sub_820A0538, object, 8) & 0xFF) == 0 &&
        (h3::native::Call(ctx, base, sub_820A0538, object, 4) & 0xFF) == 0)
        return 0u;
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t state = data + uint32_t(int32_t(objects::LoadS16(data + 362)));
    uint32_t character = objects::Load32(state + 84);
    if (character != objects::kNone && outObject != 0)
        stores.Store32(outObject, h3::native::Call(ctx, base, sub_8250B5C8, character));
    if (outByte != 0)
        stores.Store8(outByte, objects::Load8(state + 88));
    return 1u;
})

#endif
