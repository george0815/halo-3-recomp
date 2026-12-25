// What an actor's character says about it: how far it shoots and sees, and what it can turn into.
//
// These versions keep what they want to change in "stores", and it is written at the end. "stores.Watch" is for the check
// against the original function: it compares these bytes as well.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820AFB40);  // actor_get_current_weapon_properties
PPC_EXTERN_FUNC(sub_820B4710);  // actor_get_style
PPC_EXTERN_FUNC(sub_820AFE20);  // actor_get_perception_properties
PPC_EXTERN_FUNC(sub_8250B5C8);  // character_get_morph_form
PPC_EXTERN_FUNC(sub_820A0538);  // unit_state_animation_is: object_has_marker_type (r3 object, r4 type)

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using objects::Single;

    constexpr uint32_t kTlsActors = 92;
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealSevenTenths = 0x820226CC;  // 0.7
    constexpr uint32_t kRealThreeAndHalf = 0x82022BC4;  // 3.5
    constexpr uint32_t kRealEightTenths = 0x82022510;  // 0.8

    // Reads a float from the game's memory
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

// Gives how near an actor goes to its enemies with a weapon.
//   In:  r3 actor; r4 how it uses the weapon, or 0 for the one it has now; r5, r6 and r7 where to put the least and
//        the greatest distance to stand at, and how far it shoots, or 0
//   Out: r3 = 1, or 0 when it doesn't use the weapon
// (name unconfirmed)
H3_REPLACE_STORES(820C16F8, actor_get_weapon_ranges, {
    uint32_t actor = ctx.r3.u32, first = ctx.r5.u32, second = ctx.r6.u32, third = ctx.r7.u32;
    uint32_t properties = ctx.r4.u32;
    if (properties == 0)
    {
        properties = h3::native::Call(ctx, base, sub_820AFB40, actor, 0);
        if (properties == 0)
            return 0u;
    }
    // A style can say: nearer or farther away than usual
    uint32_t style = h3::native::Call(ctx, base, sub_820B4710, actor, 0);
    int32_t mode = style != 0 ? objects::LoadS16(style + 34) : 0;
    // The properties hold three pairs of distances, one after another: usual, and one pair for each such style
    uint32_t a = 28, b = 32;
    if (mode == 1)
        a = 44, b = 48;
    else if (mode == 2)
        a = 52, b = 56;
    // A place of 0 means that the caller doesn't want this number
    auto put = [&](uint32_t out, uint32_t offset) {
        if (out == 0)
            return;
        WatchWord(stores, run, out, 4);
        stores.Store32(out, objects::FloatRegisterBits(objects::Load32(properties + offset)));
    };
    // The two of the pair, and the third number, which is the same for all
    put(first, a);
    put(second, b);
    put(third, 20);
    return 1u;
})

// Gives how far off the direction it looks in an actor still sees something: at the edge of the eye, and clearly.
//   In:  r3 actor; r4 how alert; f1 and f2 factors; f3 how far away; r7 and r8 where to put both
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8211FB90, actor_get_perception_ranges, {
    uint32_t outFirst = ctx.r8.u32, outSecond = ctx.r7.u32;
    double f1 = ctx.f1.f64, f2 = ctx.f2.f64, f3 = ctx.f3.f64;
    uint32_t p = h3::native::Call(ctx, base, sub_820AFE20, ctx.r3.u32, ctx.r4.u32, outFirst, outSecond);
    double zero = Real(kRealZero);
    double first = zero, second = zero;
    // Farther than it sees at all: 0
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
        // Behind this distance it is one number...
        double far = Real(p + 12);
        if (f3 > far)
            second = f7;
        else
        {
            // ... before this one another...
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
                    // ... and in between it goes evenly from one to the other
                    double t = Single(Single(f3 - near) / band);
                    first = Single(Single(one - t) * f11 + Single(t * first));
                }
            }
            if (f3 < inner)
                second = f5;
            else
            {
                // The same for the second one, which begins a bit nearer. Between the two distances the value goes
                // evenly from the one to the other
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
    // Give back both numbers
    WatchWord(stores, run, outFirst, 4);
    WatchWord(stores, run, outSecond, 4);
    stores.Store32(outFirst, objects::SingleBits(first));
    stores.Store32(outSecond, objects::SingleBits(second));
    return p;
})

// Gives what an actor is turning into (the "pure forms" of the Flood change between three kinds).
//   In:  r3 actor; r4 where to put what it is; r5 what it will be; r6 a byte about it; each can be 0
//   Out: r3 = 1 when it is changing now, else 0
// (name unconfirmed)
H3_REPLACE_STORES(8250B800, actor_get_morph_forms, {
    uint32_t outActor = ctx.r4.u32, outObject = ctx.r5.u32, outByte = ctx.r6.u32;
    uint32_t actor = ActorAddress(ctx, ctx.r3.u32);
    if (outActor != 0)
    {
        uint32_t form = objects::kNone;
        // Kinds 20 to 22 of actors can do that
        if (objects::ShiftBit(uint32_t(int32_t(objects::LoadS16(actor + 4)))) & 0x00700000)
            form = h3::native::Call(ctx, base, sub_8250B5C8, objects::Load32(actor + 92));
        WatchWord(stores, run, outActor, 4);
        stores.Store32(outActor, form);
    }
    if (outObject != 0)
    {
        WatchWord(stores, run, outObject, 4);
        // Unless it is changing
        stores.Store32(outObject, objects::kNone);
    }
    if (outByte != 0)
    {
        WatchWord(stores, run, outByte, 1);
        stores.Store8(outByte, 0);
    }
    // Does its unit play the animation for that?
    uint32_t object = objects::Load32(actor + 20);
    if (object == objects::kNone)
        return 0u;
    if ((h3::native::Call(ctx, base, sub_820A0538, object, 8) & 0xFF) == 0 &&
        (h3::native::Call(ctx, base, sub_820A0538, object, 4) & 0xFF) == 0)
        return 0u;
    uint32_t data = objects::ObjectData(ctx, object);
    // The unit's own part knows what it will be
    uint32_t state = data + uint32_t(int32_t(objects::LoadS16(data + 362)));
    uint32_t character = objects::Load32(state + 84);
    if (character != objects::kNone && outObject != 0)
        stores.Store32(outObject, h3::native::Call(ctx, base, sub_8250B5C8, character));
    if (outByte != 0)
        stores.Store8(outByte, objects::Load8(state + 88));
    return 1u;
})

#endif
