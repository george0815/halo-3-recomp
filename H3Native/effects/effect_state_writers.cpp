// Inputs of effects. In an effect's definition nearly everything can depend on something: the size of smoke on its age, its
// color on how fast it moves, and so on. These functions collect the inputs.
//
// So that nothing is worked out for nothing there are two sets of bits: which inputs the definition needs, and which are
// up to date. Each input comes from one of a few sources: the single particle, the emitter, the system, or the clock. When
// a source changes, the inputs that come from it are not up to date any more.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"

#include <climits>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82142B98, effect_parameters_set_real_source);
H3_GAME_FUNCTION(82142C68, material_get_needs);
H3_GAME_FUNCTION(82142CD8, effect_parameters_refresh);
H3_GAME_FUNCTION(82143438, effect_parameters_set_byte_source);
H3_GAME_FUNCTION(822B3738, effect_parameters_set_short_source);
H3_GAME_FUNCTION(822B42B0, effect_inputs_refresh);
H3_GAME_FUNCTION(822B5130, effect_chain_update_active);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kByteScale = 0x82039294;  // 1 / 255

    // Which inputs depend on what: when one of its sources changes, an effect has to work these out again. A bit for
    // each input
    constexpr uint32_t kFromParticle = 0x01EE84F1;
    constexpr uint32_t kFromSystem = 0x06006302;
    constexpr uint32_t kFromPlace = 0x00010800;

    // When a source has changed: what came from it isn't up to date any more (+112), and what is needed of that (+108) is worked out again
    void RefreshGroup(PPCContext& ctx, uint8_t* base, uint32_t inputs, uint32_t group)
    {
        const uint32_t upToDate = Load32(inputs + 112) & ~group, missing = Load32(inputs + 108) & ~upToDate & group;
        Store32(inputs + 112, upToDate);
        if (missing == 0)
            return;
        Call(ctx, base, effect_parameters_refresh, inputs, missing);
        Store32(inputs + 112, Load32(inputs + 112) | missing);
    }


}

// Brings some inputs of a contrail, a beam or the like up to date.
//   In:  r3 inputs {+108 which are needed, +112 which are up to date, +116 to +128 the sources}; r4 which ones, one
//        bit each
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82142CD8, effect_parameters_refresh, {
    const uint32_t inputs = ctx.r3.u32, wanted = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const auto CopyReal = [&](uint32_t to, uint32_t from) { StoreFloat(inputs + to, Real(from)); };
    // The original leaves the number on the stack too
    const auto Number = [&](uint32_t number) {
        Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(number))));
        return ToReal(number);
    };
    // From the particle itself: age, size, and eight random numbers. They are kept as 0 to 65535, and have to be 0 to 1
    if ((wanted & kFromParticle) != 0)
    {
        const uint32_t particle = Load32(inputs + 128);
        CopyReal(0, particle + 16);
        CopyReal(40, particle + 24);
        const double scale = Real(kRandomToUnit);
        constexpr uint32_t kTo[] = {16, 20, 24, 28, 84, 88, 92, 96};
        for (uint32_t i = 0; i < 8; ++i)
            StoreFloat(inputs + kTo[i], Single(Number(Load16(particle + 28 + i * 2)) * scale));
    }
    // From the whole system
    if ((wanted & kFromSystem) != 0)
    {
        const uint32_t system = Load32(inputs + 116);
        CopyReal(4, system + 4);
        CopyReal(32, system + 48);
        CopyReal(36, system + 52);
        CopyReal(100, system + 56);
        CopyReal(104, system + 60);
    }
    // From the place where they appear. 0 to 255 becomes 0 to 1
    if ((wanted & kFromPlace) != 0)
    {
        const uint32_t place = Load32(inputs + 124);
        CopyReal(44, place + 76);
        StoreFloat(inputs + 64, Single(Number(Load8(place + 2)) * Real(kByteScale)));
    }
    // From the clock: the part of the present second that is over
    if ((wanted & 0x1000) != 0)
    {
        const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals), ticksPerSecond = SignedShort(time + 4);
        const double secondsPerTick = Real(time + 8);
        StoreFloat(inputs + 48, Single(Number(Remainder(Load32(time + 12), ticksPerSecond)) * secondsPerTick));
    }
    if ((wanted & 0x2000) != 0)
        CopyReal(52, Load32(inputs + 116) + 36);
    if ((wanted & 0x4000) != 0)
        CopyReal(56, Load32(inputs + 116) + 40);
    // These aren't used by this kind of effect
    if ((wanted & 0x8000) != 0)
        CopyReal(60, kZero);
    if ((wanted & (0x40000 | 0x80000)) != 0)
        CopyReal(72, kZero);
    return inputs;
})

// Notes which emitters at a place still have particles, and whether any has.
//   In:  r3 place {+12 first emitter, +16 flags}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822B5130, effect_chain_update_active, {
    const uint32_t place = ctx.r3.u32;
    bool isAlive = false;
    for (uint32_t handle = Load32(place + 12); handle != kNone;)
    {
        // Has it any particles now?
        const uint32_t emitter = TlsElement(ctx, tls::kContrailsSecond, handle, 76),
                       row = Element(TlsSlot(ctx, tls::kContrailGpu), Load32(emitter + 8), 16);
        const uint32_t bits = Load32(emitter + 24);
        Store32(emitter + 24, Load16(row + 12) != 0 ? bits | 1 : bits & ~1u);
        isAlive = isAlive || (Load32(emitter + 24) & 1) != 0;
        handle = Load32(emitter + 4);
    }
    // And the place: has any of them?
    const uint32_t bits = Load32(place + 16);
    Store32(place + 16, isAlive ? bits | 1 : bits & ~1u);
    return place;
})

// Changes the place an effect's inputs come from.
//   In:  r3 inputs; r4 place
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82143438, effect_parameters_set_byte_source, {
    const uint32_t inputs = ctx.r3.u32, place = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (place == Load32(inputs + 124))
        return inputs;
    Store32(inputs + 124, place);
    RefreshGroup(ctx, base, inputs, kFromPlace);
    return inputs;
})

// Changes the single particle an effect's inputs come from.
//   In:  r3 inputs; r4 particle
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822B3738, effect_parameters_set_short_source, {
    const uint32_t inputs = ctx.r3.u32, particle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(inputs + 128, particle);
    RefreshGroup(ctx, base, inputs, kFromParticle);
    return inputs;
})

// Changes the system an effect's inputs come from. The definition changes too, and so does which ones are needed.
//   In:  r3 inputs; r4 system
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(82142B98, effect_parameters_set_real_source, {
    const uint32_t inputs = ctx.r3.u32, system = ctx.r4.u32;
    constexpr uint32_t kFromSystemOrClock = 0x06107302, kStays = 0xF9FF9CFD;  // these aren't quite the opposite of each other
    GuestFrame frame(ctx, base, 16);
    if (system == Load32(inputs + 116))
        return inputs;
    // What the old definition needed isn't needed any more
    const uint32_t oldNeeds = Call(ctx, base, material_get_needs, inputs);
    const uint32_t upToDate = Load32(inputs + 112) & kStays;
    Store32(inputs + 116, system);
    Store32(inputs + 108, Load32(inputs + 108) & ~oldNeeds);
    // Find the new one: a list in the system's tag, then a list in that
    const uint32_t lists = Load32(TagData(Load32(system + 12)) + 48) + Load8(system + 16) * 68;
    Store32(inputs + 112, upToDate);
    Store32(inputs + 120, Load32(lists + 60) + Load16(system + 10) * 92);
    // What the new one needs. Of these, work out what isn't up to date
    const uint32_t needs = Call(ctx, base, material_get_needs, inputs), wanted = needs | Load32(inputs + 108);
    const uint32_t missing = wanted & ~upToDate & kFromSystemOrClock;
    Store32(inputs + 108, wanted);
    if (missing == 0)
        return needs;
    Call(ctx, base, effect_parameters_refresh, inputs, missing);
    Store32(inputs + 112, Load32(inputs + 112) | missing);
    return inputs;
})

// Notes for a particle system whether it still has particles; without any it can be deleted.
//   In:  r3 system {+24 first place, +28 flags}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(822B4C38, effect_chains_update_flags, {
    const uint32_t system = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    bool isAlive = false;
    uint32_t left = system;
    // Go through all its places; they form a list
    for (uint32_t handle = Load32(system + 24); handle != kNone;)
    {
        const uint32_t place = TlsElement(ctx, tls::kContrails, handle, 96);
        left = Call(ctx, base, effect_chain_update_active, place);
        isAlive = isAlive || (Load32(place + 16) & 1) != 0;
        handle = Load32(place + 4);
    }
    // 4 and 8: it has some; 16: this was looked at
    constexpr uint32_t kHasSome = 4 | 8, kWasLookedAt = 16;
    const uint32_t bits = Load16(system + 28);
    Store16(system + 28, (isAlive ? bits | kHasSome : bits & ~kHasSome) | kWasLookedAt);
    return left;
})

// Brings those inputs of a particle that are asked for up to date.
//   In:  r3 inputs {+0 to +12 the sources, +80 which are up to date, +84 which are needed}; r4 which ones, one bit
//        each
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822B42B0, effect_inputs_refresh, {
    const uint32_t inputs = ctx.r3.u32, asked = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const auto CopyReal = [&](uint32_t to, uint32_t from) { StoreFloat(inputs + to, Real(from)); };
    // The original leaves the number on the stack too
    const auto Number = [&](uint32_t number) {
        Store64(ctx.r1.u32 - 16, uint64_t(int64_t(int32_t(number))));
        return ToReal(number);
    };
    // What is needed (+84), asked for, and not up to date yet (+80)
    const uint32_t upToDate = Load32(inputs + 80), missing = Load32(inputs + 84) & ~upToDate & asked;
    // From the piece itself: age and four random numbers
    if ((missing & 0x3D) != 0)
    {
        const uint32_t piece = Load32(inputs + 12);
        CopyReal(16, piece + 12);
        for (uint32_t i = 0; i < 4; ++i)
            StoreFloat(inputs + 24 + i * 4, Number(Load16(piece + 20 + i * 2)));
    }
    // From its place
    if ((missing & 0x600) != 0)
    {
        const uint32_t place = Load32(inputs + 8);
        CopyReal(52, place + 32);
        CopyReal(56, place + 36);
    }
    // How fast it moves: the length of its speed along x, y and z
    if ((missing & 0x800) != 0)
    {
        const uint32_t mover = Load32(inputs + 4);
        const double x = Real(mover + 72), y = Real(mover + 76), z = Real(mover + 80);
        StoreFloat(inputs + 60, Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y))))));
    }
    // From the whole system
    if ((missing & 0x7080) != 0)
    {
        const uint32_t system = Load32(inputs);
        CopyReal(44, system + 32);
        StoreFloat(inputs + 64, Number(Load32(system + 44)));
        CopyReal(68, system + 36);
        CopyReal(72, system + 40);
    }
    if ((missing & 0x40) == 0)
    {
        Store32(inputs + 80, upToDate | missing);
        return inputs;
    }
    // From the clock: the part of the present second that is over
    const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals), ticksPerSecond = SignedShort(time + 4), ticks = Load32(time + 12);
    const double secondsPerTick = Real(time + 8);
    Store32(inputs + 80, upToDate | missing);
    StoreFloat(inputs + 40, Single(Number(Remainder(ticks, ticksPerSecond)) * secondsPerTick));
    return inputs;
})

// Changes the system a particle's inputs come from. The definition changes too, and so does which ones are needed.
//   In:  r3 inputs; r4 system, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822B4450, effect_inputs_source_set, {
    const uint32_t inputs = ctx.r3.u32, system = ctx.r4.u32;
    constexpr uint32_t kFromSystem = 0x7080, kFromSystemOrMore = 0xF0C0;
    const uint32_t old = Load32(inputs);
    if (system == old)
        return inputs;
    // What the parts of a system's definition need: 620 bytes for each part, +580 says it in bits
    const auto Needs = [&](uint32_t from) {
        uint32_t needs = 0;
        if (from == 0)
            return needs;
        const uint32_t definition = TagData(Load32(from + 16));
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition)); ++i)
            needs |= Load32(Load32(definition + 4) + i * 620 + 580);
        return needs;
    };
    // What the old one needed isn't needed any more, and what came from it isn't up to date
    const uint32_t kept = Load32(inputs + 84) & ~Needs(old), upToDate = Load32(inputs + 80) & ~kFromSystem;
    Store32(inputs, system);
    Store32(inputs + 84, kept);
    Store32(inputs + 80, upToDate);
    Store32(inputs + 84, kept | Needs(system));
    return Call(ctx, base, effect_inputs_refresh, inputs, kFromSystemOrMore);
})

// Works out two inputs of a particle, for where they are needed on their own.
//   In:  r3 particle; r5 and r6 which ones; r7 and r8 where to put them
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(822B3A00, effect_parameters_evaluate_two, {
    const uint32_t particle = ctx.r3.u32, one = ctx.r5.u32, other = ctx.r6.u32, oneOut = ctx.r7.u32, otherOut = ctx.r8.u32;
    constexpr uint32_t kCanBeAsked = 0x000EF803;  // those that a particle has
    GuestFrame frame(ctx, base, 208);
    const uint32_t inputs = frame.Address(0);
    // (From 32 on the processor's shift gives 0)
    const auto Bit = [](uint32_t which) { return (which & 63) < 32 ? 1u << (which & 63) : 0u; };
    const uint32_t first = one & 0xFF, second = other & 0xFF;
    if (((Bit(first) | Bit(second)) & kCanBeAsked) == 0)
        return particle;
    // From the particle to its emitter, its place and its system
    const uint32_t emitter = TlsElement(ctx, tls::kParticleEmitters, Load32(particle + 8), 144);
    const uint32_t place = TlsElement(ctx, tls::kParticleLocations, Load32(emitter + 20), 96);
    const uint32_t system = TlsElement(ctx, tls::kParticleSystems, Load32(place + 20), 88);
    // A new record on the stack, without anything in it
    StoreFloat(inputs + 80, Real(kZero));
    Store32(inputs + 108, Load32(kEffectSources));
    Store32(inputs + 112, 0x00100000);
    FillWords(inputs + 116, 0, 4);
    // Fill in the inputs that each of them can tell
    Call(ctx, base, effect_parameters_set_real_source, inputs, system);
    Call(ctx, base, effect_parameters_set_byte_source, inputs, place);
    const uint32_t left = Call(ctx, base, effect_parameters_set_short_source, inputs, particle);
    // Hand the wanted ones out
    if ((Bit(first) & kCanBeAsked) != 0)
        StoreFloat(oneOut, Real(inputs + first * 4));
    if ((Bit(second) & kCanBeAsked) != 0)
        StoreFloat(otherOut, Real(inputs + second * 4));
    return left;
})
