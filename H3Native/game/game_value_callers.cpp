// Effects on a player's screen (a flash, a fade, wrong colors), and a check for damage that depends on the difficulty.
//
// Effects come and go along a curve: slowly at first and then faster, for example. The curves are tables with 1024 values
// of 0 to 255; the number of a curve is called "transition function" here.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <cstdint>

H3_GAME_FUNCTION(8209B150, transition_function_evaluate);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(8221A048, game_difficulty_get_real_value);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are


}

// Gives how much stronger the motion blur of a player's picture is just now (when hurt, for example): for its limits, its
// amounts, and its middle.
//   In:  r3 which player, or NONE; r4 where to put them
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(8223EA30, player_motion_blur_scales_get, {
    const uint32_t player = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    ppc::FlushModeOff flushModeOff(ctx);
    // Unless there is an effect: as they are
    const double one = Real(kOne), zero = Real(kZero);
    StoreFloat(out, one);
    StoreFloat(out + 4, one);
    StoreFloat(out + 8, one);
    if (player == kNone)
        return player;
    const uint32_t effect = TlsSlot(ctx, tls::kPlayerEffects) + player * 164 + 52;
    const int32_t ticksLeft = Short(effect + 130);
    constexpr uint32_t kStays = 2;
    if (ticksLeft <= 0 && (Load8(effect + 140) & kStays) == 0)
        return player;
    // How strong is it still? The time that is left, divided by how long it takes, along its curve. (0 seconds: it doesn't get weaker)
    uint32_t left = player;
    ctx.f1.f64 = one;
    const double duration = Real(effect + 56);
    if (duration > zero)
    {
        Store64(frame.Address(0), uint64_t(int64_t(ticksLeft)));
        ctx.f1.f64 = Single(ToReal(uint32_t(ticksLeft)) / duration);
        left = Call(ctx, base, transition_function_evaluate, uint32_t(Load16(effect + 62)));
    }
    const double strength = ctx.f1.f64;
    // From "as it is" towards the effect's own scale, but not below 0
    const auto Scale = [&](uint32_t at) {
        const double scale = Single(Real(effect + at) * strength + one);
        return scale < zero ? zero : scale;
    };
    StoreFloat(out, Scale(68));
    StoreFloat(out + 4, Scale(64));
    StoreFloat(out + 8, Scale(72));
    return left;
})

// Whether a shot into the head kills at once. For some kinds of character that depends on luck and on the
// difficulty.
//   In:  r3 who is hit; r4 damage {+0 definition, +4 flags, +12 who did it}; r5 flag: the shot hit the head
//   Out: r3 = 1 or 0; the flag is changed, too
// (name unconfirmed)
H3_REPLACE_INT(82337DF0, object_definition_flag_roll, {
    const uint32_t object = ctx.r3.u32, damage = ctx.r4.u32, flag = ctx.r5.u32;
    constexpr uint32_t kCanDoIt = 0x1000, kNotAlways = 0x400, kCreature = 0x800;  // the last one: a bit for the type of object
    GuestFrame frame(ctx, base, 48);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t definition = TagData(Load32(damage)), data = Data(ctx, object);
    if (Load8(flag) == 0)
        return 0;
    // Does this kind of damage do such a thing at all?
    const uint32_t bits = Load32(definition + 20);
    if ((bits & kCanDoIt) == 0)
        return 0;
    // It has to be a creature, of a kind that can be hurt like this, and not the one that did it
    const uint32_t type = Load8(data + 154);
    Store8(flag, 0);
    if ((ShiftBit(Signed8(type)) & kCreature) == 0 || (Load32(TagData(Load32(data)) + 248) & 2) == 0 || object == Load32(damage + 12))
        return 0;
    // How likely it is not to happen depends on the difficulty. Outside the campaign it counts as normal
    const uint32_t game = TlsSlot(ctx, tls::kGameGlobals), difficulty = Load32(game + 16) == 1 ? SignedShort(game + 332) : 1;
    constexpr uint32_t kLuckNumber = 8;
    Call(ctx, base, game_difficulty_get_real_value, kLuckNumber, difficulty);
    const double luck = ctx.f1.f64;
    // Yes, as long as nothing below says no
    Store8(flag, 1);
    if ((bits & kNotAlways) != 0 && (Load32(damage + 4) & 0x40) != 0)
        Store8(flag, 0);
    if (luck > Real(kZero))
    {
        // The game's random numbers: the upper half is the number, 0 to 65535. Make it 0 to 1; half of the luck is how likely "no" is
        const double chance = Single(luck * Real(kHalf));
        const uint32_t state = TlsSlot(ctx, tls::kRandomState), next = Load32(state) * 0x19660D + 0x3C6EF35F, random = next >> 16;
        Store32(state, next);
        Store64(frame.Address(0), random);
        if (Single(ToReal(random) * Real(kRandomToUnit)) < chance)
            Store8(flag, 0);
    }
    return Load8(flag) != 0;
})

// Notes while a page or scene of the menus is worked out that a node belongs to another owner than the last one.
//   In:  r3 state {+4 and +8 flags, +12 owner}; r5 node {+0 what, +12 parent}
//   Out: r3 = owner, NONE when there is none
// (name unconfirmed: this may be from a library the game uses)
H3_REPLACE_INT(821BE2B8, property_owner_flag_mismatch, {
    const uint32_t note = ctx.r3.u32, node = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Go up to the outermost one
    uint32_t root = node;
    while (const uint32_t parent = Load32(root + 12))
        root = parent;
    // Only one kind has an owner. How far away from it the owner begins is a number in it (+16)
    constexpr uint32_t kHasOwner = 1;
    if (Load8(root + 24) != kHasOwner)
        return note;
    const uint32_t body = root + Signed8(Load8(root + 16));
    if (body == 0)
        return 0;
    const uint32_t owner = Call(ctx, base, havok_body_get_object, body);
    // Shape 30 always counts; others only with -1 as their material
    constexpr uint32_t kAlwaysCounts = 30, kLeastAddress = 16;
    const uint32_t shape = Load32(node);
    if (Load32(shape + 12) != kAlwaysCounts)
    {
        const uint32_t source = Load32(shape + 8);
        if (source > kLeastAddress && Byte(source + 30) != -1)
            return owner;
    }
    // It is the known one
    const uint32_t known = Load32(note + 12);
    if (known != kNone && known == owner)
        return owner;
    Store8(note + 4, 1);
    Store8(note + 8, 1);
    return owner;
})

// Gives how far a player's screen is faded to a color: when dying, or between two scenes.
//   In:  r3 which player, or NONE; r4 where to put it {kind, strength, how much of the color, color}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(82179248, player_effects_fade_get, {
    const uint32_t player = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPlayerBytes = 164, kEvenly = 5;  // the last one: a curve
    const uint32_t effects = TlsSlot(ctx, tls::kPlayerEffects);
    const double zero = Real(kZero), one = Real(kOne);
    // Keeps the strength between 0 and 1
    const auto Limit = [&] {
        const double strength = Real(out + 4);
        StoreFloat(out + 4, strength > zero ? strength < one ? strength : one : zero);
    };
    // No fade, unless one is found below
    StoreFloat(out + 4, zero);
    // Is there a fade for all players? Scripts make those. -1: there is none, 0: it happens at once, else it takes so many ticks
    const int32_t ticks = Short(effects + 4);
    if (ticks != -1)
    {
        // Full strength, and the usual color
        StoreFloat(out + 8, one);
        const uint32_t red = Load32(kNoFade), green = Load32(kNoFade + 4), blue = Load32(kNoFade + 8);
        Store32(out, 2);
        Store32(out + 12, red);
        Store32(out + 16, green);
        Store32(out + 20, blue);
        uint32_t left = green;
        ctx.f1.f64 = one;
        if (ticks > 0)
        {
            // How far is it? The ticks since it began, divided by how many it takes
            const uint32_t passed = Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12) - Load32(effects);
            Store64(frame.Address(0), uint64_t(int64_t(ticks)));
            Store64(frame.Address(8), uint64_t(int64_t(int32_t(passed))));
            const double part = Single(ToReal(passed) / ToReal(uint32_t(ticks)));
            ctx.f1.f64 = part > zero ? part < one ? part : one : zero;
            left = Call(ctx, base, transition_function_evaluate, kEvenly);
        }
        // Perhaps it goes the other way: from the color back to the game
        const double strength = ctx.f1.f64;
        constexpr uint32_t kToColor = 6;
        StoreFloat(out + 4, strength);
        if (Load8(effects + kToColor) == 0)
            StoreFloat(out + 4, Single(one - strength));
        Limit();
        return left;
    }
    if (player == kNone)
        return player;
    // Else the player's own one. Nothing is left of it, and it isn't meant to stay: there is no fade
    const uint32_t entry = effects + player * kPlayerBytes + 52, fade = entry + 24;
    const int32_t ticksLeft = Short(entry + 128);
    constexpr uint32_t kStays = 1;
    if (ticksLeft <= 0 && (Load8(entry + 140) & kStays) == 0)
        return player;
    // Its kind, how much of the color, and the color
    const double duration = Real(fade + 4);
    const uint32_t kind = SignedShort(fade), share = Load32(fade + 16), red = Load32(fade + 20), green = Load32(fade + 24), blue = Load32(fade + 28);
    Store32(out, kind);
    Store32(out + 8, share);
    Store32(out + 12, red);
    Store32(out + 16, green);
    Store32(out + 20, blue);
    uint32_t left = green;
    // Its strength. When it has a duration, that changes with the time that is left, along a curve
    if (duration > zero)
    {
        Store64(frame.Address(8), uint64_t(int64_t(ticksLeft)));
        ctx.f1.f64 = Single(ToReal(uint32_t(ticksLeft)) / duration);
        left = Call(ctx, base, transition_function_evaluate, uint32_t(Load16(fade + 8)));
        StoreFloat(out + 4, Single(ctx.f1.f64 * Real(fade + 12)));
    }
    else
        StoreFloat(out + 4, Real(fade + 12));
    Limit();
    return left;
})
