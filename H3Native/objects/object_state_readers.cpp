// Small questions: about bipeds (two-legged bodies), about entries being sorted, and about records of the AI.
//
// Structures used:
//   - object header (16 bytes, TLS 16): +12 address of the object's data
//   - biped: its own part of the data begins where the object's s16 at +358 says
//   - game time (TLS 188): +8 length of a tick in seconds, +12 the present tick
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/motor_names.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Biped(const PPCContext& ctx)
    {
        uint32_t data = Data(ctx, ctx.r3.u32);
        return data + uint32_t(Short(data + 358));
    }
}

// Gives the number at +24 of a biped's own data (a guess: which kind of jump it is in).
//   In:  r3 biped
//   Out: r3 = the number, with its sign
// (name unconfirmed)
H3_REPLACE_INT(82389F48, biped_jump_kind_get, { return uint32_t(Byte(Biped(ctx) + 24)); })

// Whether a character that climbs may turn in place now (the animation has got to the moment for that).
//   In:  r3 biped; r5 has to be 1
//   Out: r3 = 1 or 0
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(8238C100, motor_task_biped_climb_default_key, { return ctx.r5.u32 == 1 && Load8(Biped(ctx) + 28) != 0 ? 1u : 0u; })

// Gives how far something has come during a short time, going down to a half in the middle and up again.
//   In:  r3 record {+14 ticks since the start}
//   Out: f1 = 1 at the start and the end, 1/2 in the middle
// (name unconfirmed)
H3_REPLACE_FLOAT(82394B78, ease_in_out_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The original leaves this on the stack too
    const uint32_t ticks = Load8(ctx.r3.u32 + 14);
    Store64(ctx.r1.u32 - 16, ticks);
    // Ticks times the length of a tick is the time in seconds. After the short time it is over
    const double seconds = Single(double(ticks) * Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8));
    if (!(seconds < Real(0x820271B8)))  // 0.45
        return 1.0f;
    // How far through it are we, 0 to 1?
    const double part = Single(seconds * Real(0x820586F8));  // 2.222222
    // From 1 down to 0 in the first half, and back up in the second
    const double eased = part < 0.5 ? Single(-(part * 2.0 - 1.0)) : Single(Single(part - 0.5) * 2.0);
    // Then squeeze 0 to 1 into 1/2 to 1
    return float(Single(Single(eased + 1.0) * 0.5));
})

// Gives the tag that a list's entry leads to, for either special or normal entries.
//   In:  r3 list (20 bytes each, from +16); r4 index; r5 1 for definitions with flag 2 or 4, 0 for those without
//   Out: r3 = the tag (+88 of the definition), NONE for the other kind, 0 without a definition
// (name unconfirmed)
H3_REPLACE_INT(824A3998, definition_list_tag_get, {
    // Is there a definition?
    const uint32_t tag = Load32(ctx.r3.u32 + ctx.r4.u32 * 20 + 16);
    if (tag == kNone)
        return 0;
    const uint32_t definition = RawTagAddress(tag);
    // Is it the kind that was asked for?
    return ((Load16(definition) & 6) != 0) == ((ctx.r5.u32 & 0xFF) != 0) ? Load32(definition + 88) : kNone;
})

// Gives what a unit controls: the vehicle it is in, or itself.
//   In:  r3 object; r4 1 to prefer what it drives (+668) over where it sits (+664)
//   Out: r3 = the object, or NONE when it isn't a unit
// (name unconfirmed)
H3_REPLACE_INT(824F8F38, unit_get_controlled, {
    const uint32_t object = ctx.r3.u32, second = ctx.r4.u32 & 0xFF;
    // 4099 has the bits of all unit types
    const uint32_t data = object != kNone ? Call(ctx, base, object_try_and_get_and_verify_type, object, 4099u) : 0;
    if (data == 0)
        return kNone;
    if (second != 0 && Load32(data + 668) != kNone)
        return Load32(data + 668);
    return Load32(data + 664) != kNone ? Load32(data + 664) : object;
})

// Finds the record with an id among four, one for each player at this console.
//   In:  r3 id
//   Out: r3 = the record (44 bytes each), or 0
// (name unconfirmed)
H3_REPLACE_INT(824FAD58, user_record_find, {
    // Go through all four
    uint32_t record = TlsSlot(ctx, tls::kAiPlayerStates);
    for (uint32_t i = 0; i < 4; i++, record += 44)
        if (Load32(record) == ctx.r3.u32)
            return record;
    return 0;
})

// Compares two entries for sorting: the one that is further away first.
//   In:  r3 and r4 entries {+8 distance, +12 object}
//   Out: r3 = -1 when the first comes first, 1 when the second does
// (name unconfirmed)
H3_REPLACE_INT(82555960, entries_compare_by_distance, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // The distance decides
    const double first = Real(a + 8), second = Real(b + 8);
    if (first > second)
        return kNone;
    if (first < second)
        return 1;
    // The same distance: one with an object comes before one without
    return Load32(a + 12) != kNone && Load32(b + 12) == kNone ? kNone : 1u;
})

// Whether a record is older than a limit from the game's data (30 seconds).
//   In:  r3 record {+4 the tick it was made}
//   Out: r3 = 0 once it is, else -1
// (name unconfirmed)
H3_REPLACE_INT(82557B58, record_is_older_than_limit, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals);
    // How many ticks ago was that?
    const int32_t ticks = int32_t(Load32(time + 12) - Load32(ctx.r3.u32 + 4));
    // The original leaves this on the stack too
    Store64(ctx.r1.u32 - 16, uint64_t(int64_t(ticks)));
    // Ticks times the length of a tick is the time in seconds
    return Single(Single(double(ticks)) * Real(time + 8)) > Real(0x8202AF7C) ? 0u : kNone;
})

// Chooses by whether a number is 0. What the choice is for isn't known.
//   In:  r3 record {+2 flags}; r5 {+12 the number}
//   Out: r3 = flag 1 of the record when it is 0, else -1
// (name unconfirmed)
H3_REPLACE_INT(82557BA8, choice_by_first_real,
    { return Real(ctx.r5.u32 + 12) == 0.0 ? uint32_t(Load16(ctx.r3.u32 + 2) & 1) : kNone; })

// Chooses by which of two numbers is 0. What the choice is for isn't known.
//   In:  r3 record {+2 flags}; r5 {+12 and +24 the numbers}
//   Out: r3 = flag 1 of the record when the first is 0, 2 when only the second is, else -1
// (name unconfirmed)
H3_REPLACE_INT(82557BF8, choice_by_both_reals, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The first one goes before the second
    if (Real(ctx.r5.u32 + 12) == 0.0)
        return uint32_t(Load16(ctx.r3.u32 + 2) & 1);
    return Real(ctx.r5.u32 + 24) == 0.0 ? 2u : kNone;
})

// Whether one place to shoot from is better than another.
//   In:  r3 and r4 numbers of the places (136 bytes each, at *0x828C495C)
//   Out: r3 = 1 when the first is better, else 0
// (name unconfirmed)
H3_REPLACE_INT(82561748, firing_points_compare, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t entries = Load32(0x828C495C), a = entries + ctx.r3.u32 * 136, b = entries + ctx.r4.u32 * 136;
    // One without the byte at +76 is better than one with it
    if (Load8(a + 76) != Load8(b + 76))
        return Load8(a + 76) == 0 ? 1u : 0u;
    // Then one with the byte at +77 is better
    if (Load8(a + 77) != Load8(b + 77))
        return Load8(a + 77) != 0 ? 1u : 0u;
    // Then the one with the lower cost, which has two parts
    return Single(Real(a + 92) + Real(a + 88)) < Single(Real(b + 92) + Real(b + 88)) ? 1u : 0u;
})

// Whether a unit plays an animation that a script has asked for (a "custom animation").
//   In:  r4 object
//   Out: r3 = 2 when it does, else 0
// (name unconfirmed)
H3_REPLACE_INT(82565088, object_plays_animation_1,
    { return (Call(ctx, base, unit_does_action, ctx.r4.u32, h3::native::actions::kCustomAnimation) & 0xFF) != 0 ? 2u : 0u; })

// Whether an object has left a round area.
//   In:  r4 object; r6 area {+8 the middle, +24 radius}
//   Out: r3 = 2 when it is outside, else 0
// (name unconfirmed)
H3_REPLACE_INT(825678A8, object_left_area, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t area = ctx.r6.u32;
    // Where is the object?
    GuestFrame buffer(ctx, base, 16);
    Call(ctx, base, object_get_origin, ctx.r4.u32, buffer.Address(0));
    // How far is that from the middle? The answer (f1) is the distance squared, so take the square root
    Call(ctx, base, ai_point_distance_squared_to_position, area + 8, buffer.Address(0));
    return Single(std::sqrt(ctx.f1.f64)) > Real(area + 24) ? 2u : 0u;
})

// Whether a list in the scenario permits a kind of object for something.
//   In:  r3 object; r4 for what (a bit's number); r5 which entries of the list: how many (upper 16 bits) and the
//        first (lower 16), or NONE for no limit
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82577E80, object_permitted_in, {
    // Nothing is limited
    if (ctx.r5.u32 == kNone)
        return 1;
    // The object's kind is its definition's tag
    const uint32_t tag = Load32(Data(ctx, ctx.r3.u32)), count = ctx.r5.u32 >> 16, bit = ctx.r4.u32;
    // The entries: 12 bytes each, with a tag and 64 bits
    uint32_t entry = Load32(Load32(kScenario) + 1156) + (ctx.r5.u32 & 0xFFFF) * 12;
    for (uint32_t i = 0; i < count; i++, entry += 12)
        if (Load32(entry) == tag)
            // >> 5 picks the word (32 bits in each), & 31 the bit in it
            return Load32(entry + uint32_t((int32_t(bit) >> 5) + 1) * 4) >> (bit & 31) & 1u;
    return 0;
})
