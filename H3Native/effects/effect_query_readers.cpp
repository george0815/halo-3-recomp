// Small questions about effects, particles, teams, animations and curves, and comparisons for sorting
// (docs/ROADMAP.md 6.3).
//
// Almost everything here only reads. "Effects" are the things you see and hear when something happens: sparks,
// smoke, trails, decals. The tables they live in are game state slots (TLS); the comments give the number.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_82098C90);  // pow
PPC_EXTERN_FUNC(sub_8209B148);  // acos: arc cosine
PPC_EXTERN_FUNC(sub_820E84A8);  // object_animation_find
PPC_EXTERN_FUNC(sub_820F5268);  // game_engine_is_running
PPC_EXTERN_FUNC(sub_821031D8);  // unit_child_iterator_next: a unit iterator's next
PPC_EXTERN_FUNC(sub_82153458);
PPC_EXTERN_FUNC(sub_821E15F0);  // session_seconds_get
PPC_EXTERN_FUNC(sub_8234ACB0);  // weapon_has_ammo

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // Reads an 8-bit number that can be below 0
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    // Bits are kept 32 to a word: index >> 5 is the word, index & 31 the bit in it
    bool BitAt(uint32_t bits, uint32_t index) { return (Load32(bits + (index >> 5) * 4) >> (index & 31) & 1) != 0; }
    // The element that a handle names in one of the game's arrays, or 0 when it isn't there
    uint32_t Datum(const PPCContext& ctx, uint32_t slot, uint32_t handle)
    {
        return h3::native::cseries::DatumTryAndGet(objects::TlsSlot(ctx, slot), handle);
    }
    // Keeps a number between 0 and 1. "Not a number" (NaN) becomes 0
    double Part(double value) { return !(value > 0.0) ? 0.0 : value < 1.0 ? value : 1.0; }
    // pow as a single. Its original stores in its caller's frame.
    double Power(PPCContext& ctx, uint8_t* base, double value, double exponent)
    {
        // The game's own power function takes its numbers in f1 and f2, answers in f1, and writes on its caller's
        // stack
        GuestFrame buffer(ctx, base, 32);
        ctx.f1.f64 = value;
        ctx.f2.f64 = exponent;
        Call(ctx, base, sub_82098C90, ctx.r3.u32);
        return Single(ctx.f1.f64);
    }
    // A particle system has two pairs of buffers, and uses them by turns; a flag says which one now. Each pair
    // has one for the particles' corners and one for their states
    uint32_t ParticleBuffers(const PPCContext& ctx, bool states)
    {
        // Find the particle system (80 bytes each) by the low 16 bits of its handle
        uint32_t system = Load32(objects::TlsSlot(ctx, 436) + 68) + (Load32(ctx.r3.u32 + 8) & 0xFFFF) * 80;
        // Its flag 1 picks one of two sets of buffers; the states' buffer is 24 bytes after the vertices'
        return (Load32(system + 12) & 1 ? 0x827830C0 : 0x827830F0) + (states ? 24 : 0);
    }
    // A row's (handle at + row of the record) place in one of them, in its units.
    uint32_t ParticleOffset(const PPCContext& ctx, bool states, uint32_t row)
    {
        // The low 16 bits of the row's handle are its place in the buffer's own table of rows (24 bytes each)
        uint32_t buffers = Load32(ParticleBuffers(ctx, states) + 16), index = Load32(ctx.r3.u32 + row) & 0xFFFF;
        // The row's start is counted in blocks. Each buffer knows how large its blocks are, as a power of two
        uint32_t place = Load32(Load32(Load32(buffers + 112) + 68) + index * 24 + 8), shift = Load32(buffers + 60) & 63;
        return shift < 32 ? place << shift : 0;
    }
    bool ItemIsHeld(const PPCContext& ctx, uint32_t object)  // 82274E20
    {
        if (object == kNone)
            return false;
        uint32_t data = Data(ctx, object);
        // 0xC has bits 2 and 3 on: is its type one of those two, a weapon or equipment? And is it in a hand (1) or put away (2)?
        return (objects::ShiftBit(uint32_t(Byte(data + 154))) & 0xC) != 0 && Load8(data + 353) != 0;
    }
}

// Tells which of two voices is more important, when not all sounds can play at once.
//   In:  r3 and r4 the two voices; r5 mixer {+3378 26 bytes per voice}
//   Out: r3 = 1 when the first is
// (name unconfirmed)
H3_REPLACE_INT(82222E18, voice_ranks_higher, {
    // Where each voice's importance is
    uint32_t a = ctx.r5.u32 + ctx.r3.u32 * 26 + 3378, b = ctx.r5.u32 + ctx.r4.u32 * 26 + 3378;
    // The first byte decides; when it is the same for both, the second does
    return Byte(a) != Byte(b) ? (Byte(a) > Byte(b) ? 1u : 0u) : (Load8(a + 1) > Load8(b + 1) ? 1u : 0u);
})

// Gives the team a player is on.
// In the campaign that is the team of the unit the player controls, in multiplayer the player's own.
//   In:  r3 player handle
//   Out: r3 = the team, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82223240, player_get_team, {
    // +16 of the game globals is the kind of game: 1 campaign, 2 multiplayer
    uint32_t player = Datum(ctx, 96, ctx.r3.u32), mode = Load32(objects::TlsSlot(ctx, 128) + 16);
    if (player == 0)
        return kNone;
    // In the campaign, ask the unit. A dead player has none
    if (mode == 1)
        return Load32(player + 40) != kNone ? Load32(Data(ctx, Load32(player + 40)) + 376) : kNone;
    return mode == 2 ? Load32(player + 312) : kNone;
})

// Tells whether two teams have become allies during this campaign game, for example through a script.
//   In:  r3 and r4 the teams (0 to 15)
//   Out: r3 = 1 or 0; always 0 outside the campaign
// (name unconfirmed)
H3_REPLACE_INT(822232F0, teams_are_allied_now, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // Only for two different, real teams in the campaign
    if (a == kNone || b == kNone || a == b || Load32(objects::TlsSlot(ctx, 128) + 16) != 1 || a > 15 || b > 15)
        return 0;
    // Two tables of 16 x 16 bits, one bit for each pair of teams. The second one switches the first off
    uint32_t teams = objects::TlsSlot(ctx, 276);
    return BitAt(teams + 324, a * 16 + b) && !BitAt(teams + 356, a * 16 + b) ? 1u : 0u;
})

// Tells whether a player's training (the tips for new players) has a step in both of its two sets.
//   In:  r3 which player at this console, or NONE; r4 which step
//   Out: r3 = 1 or 0
// (name unconfirmed: "training" comes from the name of slot 212)
H3_REPLACE_INT(82224338, user_both_bits_set, {
    if (ctx.r3.u32 == kNone)
        return 0;
    // Each player has 532 bytes; its two sets of bits are 8 bytes apart
    uint32_t sets = objects::TlsSlot(ctx, 212) + ctx.r3.u32 * 532 + 444 + uint32_t((ctx.r4.s32 >> 5) * 4);
    // Take the same bit out of both sets; & is only 1 when both are
    return Load32(sets) >> (ctx.r4.u32 & 31) & Load32(sets + 8) >> (ctx.r4.u32 & 31) & 1u;
})

// Gives the buffer that has a particle system's shapes. There are two, and a flag of the system says which.
//   In:  r3 particle row {+8 its system's handle}
//   Out: r3 = the buffer's address
// (name unconfirmed)
H3_REPLACE_INT(8222D3A0, particle_vertex_buffer_get, { return ParticleBuffers(ctx, false); })

// Gives the buffer that has a particle system's states. See particle_vertex_buffer_get.
// (name unconfirmed)
H3_REPLACE_INT(8222D3F0, particle_state_buffer_get, { return ParticleBuffers(ctx, true); })

// Gives where a row of particles starts in its vertex buffer, counted in pieces of 32 bytes.
//   In:  r3 particle row {+8 system, +16 its place's handle}
//   Out: r3 = the offset
// (name unconfirmed)
H3_REPLACE_INT(82230558, particle_vertex_offset_get, { return ParticleOffset(ctx, false, 16) >> 5; })

// Gives where a row of particles starts in its state buffer, counted in pieces of 2 bytes.
//   In:  r3 particle row {+8 system, +20 its place's handle}
//   Out: r3 = the offset
// (name unconfirmed)
H3_REPLACE_INT(822305E0, particle_state_offset_get, { return ParticleOffset(ctx, true, 20) >> 1; })

// Tells how far a fade is, from 0 to 1.
//   In:  r3 fade {+32 when it started, +36 the time now, +40 how long it takes}
//   Out: f1 how far
// (name unconfirmed)
H3_REPLACE_FLOAT(8222D440, fade_part_get, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t fade = ctx.r3.u32;
    // The time since it started, as a part of the whole time
    return float(Part(Single(Single(1.0 / Real(fade + 40)) * Single(Real(fade + 36) - Real(fade + 32)))));
})

// Tells which of two emitters (things that give off particles) comes first in a sorted list.
//   In:  r3 and r4 the two; r5 the list, 36 bytes each
//   Out: r3 = 1 when the first does: by the higher +0, then +4, then +8
// (name unconfirmed)
H3_REPLACE_INT(822319C8, emitters_compare, {
    // Where both are in the list
    uint32_t a = ctx.r5.u32 + uint32_t(int32_t(int16_t(uint16_t(ctx.r3.u32))) * 36);
    uint32_t b = ctx.r5.u32 + uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32))) * 36);
    // The first number decides, unless it is the same for both
    if (Load32(a) != Load32(b))
        return Load32(a) > Load32(b) ? 1u : 0u;
    // Then the second, and then the third
    if (Real(a + 4) > Real(b + 4))
        return 1;
    return !(Real(a + 4) < Real(b + 4)) && Real(a + 8) > Real(b + 8) ? 1u : 0u;
})

// Finds a contrail (a trail behind something moving) by its handle, if it still exists.
//   In:  r3 handle
//   Out: r3 = its address, or 0
// (name unconfirmed)
H3_REPLACE_INT(82232C40, contrail_try_and_get, { return Datum(ctx, 520, ctx.r3.u32); })

// Tells whether an effect still exists.
//   In:  r3 handle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8223B178, effect_exists, { return Datum(ctx, 136, ctx.r3.u32) != 0 ? 1u : 0u; })

// Tells whether an effect stays instead of ending by itself (flag 1 or 0x200).
//   In:  r3 the effect's data
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82232D30, effect_is_persistent, { return (Load32(ctx.r3.u32 + 4) & 0x201) != 0 ? 1u : 0u; })

// Finds the next place of an effect that is for the kind of view wanted.
// An effect on a player's weapon can have different places for the player's own view (first person) and for
// everybody else's (third person).
//   In:  r4 where to start; r5 1 first person, 3 any, else third person
//   Out: r3 = the place's handle, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8223AEB0, effect_location_next, {
    uint32_t location = ctx.r4.u32;
    int32_t which = int16_t(uint16_t(ctx.r5.u32));
    for (uint32_t steps = 0; location != kNone; steps++)
    {
        // Find the place (<< 6 is times 64, the size of each) and the marker it is on
        uint32_t element = Load32(objects::TlsSlot(ctx, 236) + 68) + ((location << 6) & 0x003FFFC0), node = Load16(element + 2);
        // The top bit of the marker says it belongs to the first-person model. 0xFFFF is no marker at all
        bool first = node != 0xFFFF && (node & 0x8000) != 0;
        // A list this long must go around in a circle: let the original function handle it
        if (steps > 0x1000)
            return std::nullopt;
        // Any will do, or it is the kind we want
        if (which == 3 || first == (which == 1))
            break;
        location = Load32(element + 8);
    }
    return location;
})

// Tells how much of an effect is left at a distance: all of it up to one distance, less and less after that.
//   In:  f1 the distance; f2 up to where it is full; f3 how the drop is bent; f4 where nothing is left
//   Out: f1 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(8223D168, falloff_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    double from = ctx.f1.f64, least = ctx.f2.f64, exponent = ctx.f3.f64, to = ctx.f4.f64;
    // No distance over which it drops: always full
    if (!(to > least))
        return 1.0f;
    // How far from the end we are, as a part of the way, then bent by the power
    return float(Power(ctx, base, Part(Single(Single(to - from) / Single(to - least))), exponent));
})

// Finds an object of a cutscene by its name.
//   In:  r3 the name, a text
//   Out: r3 = the object, or NONE
// (name from the script function cinematic_object_get, which calls it)
H3_REPLACE_INT(82240B88, cinematic_object_find, {
    uint32_t table = objects::TlsSlot(ctx, 156);
    for (int32_t i = 0; i < int32_t(Load32(table + 16)); i++)
    {
        // Each entry is 40 bytes and starts with its name
        uint32_t entry = table + 20 + uint32_t(i) * 40, at = 0;
        // Compare the two names character by character
        while (Load8(ctx.r3.u32 + at) == Load8(entry + at) && Load8(entry + at) != 0 && at < 256)
            at++;
        // They ended at the same time without a difference: this is the one
        if (Load8(ctx.r3.u32 + at) == Load8(entry + at) && Load32(entry + 32) != kNone)
            return Load32(entry + 32);
    }
    return kNone;
})

// Tells whether something is playing a recorded animation now (movement stored in the map, for cutscenes).
//   In:  r3 its handle
//   Out: r3 = 1 or 0; 0 also while the entry has flag 1
// (name unconfirmed)
H3_REPLACE_INT(82241E68, recorded_animation_is_playing, {
    // Go through everything in the table
    uint32_t array = objects::TlsSlot(ctx, 580), handle = kNone;
    while ((handle = h3::native::cseries::DataNextHandle(array, handle)) != kNone)
    {
        uint32_t element = Load32(array + 68) + (handle & 0xFFFF) * Load32(array + 36);
        // The right handle, and not marked with flag 1
        if (Load32(element + 4) == ctx.r3.u32 && (Load16(element + 10) & 1) == 0)
            return 1;
    }
    return 0;
})

// Tells whether a player controls a unit, or sits in it.
//   In:  r3 object handle
//   Out: r3 = 1 or 0; 0 for objects that aren't units
// (name unconfirmed)
H3_REPLACE_INT(82242650, unit_has_player, {
    uint32_t unit = ctx.r3.u32;
    // 4099 has the bits of all unit types: characters, vehicles and giants
    if ((objects::ShiftBit(Load8(Header(ctx, unit) + 3)) & 4099) == 0)
        return 0;
    // +380 is the player that controls it
    if (Load32(Data(ctx, unit) + 380) != kNone)
        return 1;
    // Nobody. Then go through everyone who sits in it. The original keeps this iterator on its stack
    GuestFrame buffer(ctx, base, 32);
    uint32_t iterator = buffer.Address(0);
    h3::GuestRef<uint32_t>(iterator) = unit;
    h3::GuestRef<uint32_t>(iterator + 4) = kNone;
    h3::GuestRef<uint16_t>(iterator + 8) = 0xFFFF;
    h3::GuestRef<uint32_t>(iterator + 12) = Load32(Data(ctx, unit) + 12);
    for (uint32_t steps = 0; uint32_t rider = Call(ctx, base, sub_821031D8, iterator); steps++)
    {
        // More riders than any vehicle has: let the original function handle it
        if (steps > 256)
            return std::nullopt;
        if (Load32(rider + 380) != kNone)
            return 1;
    }
    return 0;
})

// Finds an object's entry in the table of Havok proxies.
// A proxy stands in for a character in Havok, the physics library.
//   In:  r3 object handle
//   Out: r3 = the entry's handle, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82242710, object_get_havok_proxy, {
    // A flag says whether the object has any, which saves the search
    if ((Load32(Data(ctx, ctx.r3.u32) + 172) & 0x4000) == 0)
        return kNone;
    // Go through the table until an entry names this object (+60)
    uint32_t array = objects::TlsSlot(ctx, 416), handle = kNone;
    while ((handle = h3::native::cseries::DataNextHandle(array, handle)) != kNone)
        if (Load32(Load32(array + 68) + (handle & 0xFFFF) * Load32(array + 36) + 60) == ctx.r3.u32)
            break;
    return handle;
})

// Gives the angle that has a certain cosine, also when rounding has pushed the cosine just past 1 or -1.
//   In:  f1 the cosine
//   Out: f1 the angle in radians, 0 to pi
// (name unconfirmed)
H3_REPLACE_FLOAT(82242978, arc_cosine_safe, {
    double value = ctx.f1.f64;
    // At or past the ends: the angle is 0 or pi
    if (!(ppc::Abs(value) < 1.0))
        return value > 0.0 ? 0.0f : objects::LoadFloat(0x82024F00);
    Call(ctx, base, sub_8209B148, ctx.r3.u32);
    return float(ctx.f1.f64);
})

// For sorting impacts (things that hit something) by the number at +8, the highest first.
//   In:  r3 and r4 the handles
//   Out: r3 = 1 when the first is higher
// (name unconfirmed)
H3_REPLACE_INT(82249090, impact_compare, {
    // 180 bytes each, by the low 16 bits of the handle
    uint32_t lights = Load32(objects::TlsSlot(ctx, 260) + 68);
    return Real(lights + (ctx.r3.u32 & 0xFFFF) * 180 + 8) > Real(lights + (ctx.r4.u32 & 0xFFFF) * 180 + 8) ? 1u : 0u;
})

// For sorting numbers in a list, the highest first.
//   In:  r3 and r4 which two; r5 the list
//   Out: r3 = 1 when the first is higher
// (name unconfirmed)
H3_REPLACE_INT(8228E050, reals_compare_at,
    { return Real(ctx.r5.u32 + ctx.r3.u32 * 4) > Real(ctx.r5.u32 + ctx.r4.u32 * 4) ? 1u : 0u; })

// For sorting floats, the lowest first.
//   In:  r3 and r4 their addresses
//   Out: r3 = -1, 0 or 1
// (name unconfirmed)
H3_REPLACE_INT(8228AEA8, reals_compare, {
    double a = Real(ctx.r3.u32), b = Real(ctx.r4.u32);
    return a > b ? 1u : a < b ? kNone : 0u;
})

// Turns the whole number in the upper half of a word into a float. See real_to_high_short.
//   In:  r3 the word
//   Out: r3 = the float's raw bits
// (name unconfirmed)
H3_REPLACE_STORES(8224DEB0, high_short_to_real, {
    // >> 16 of a signed number gives the upper half with its sign
    uint32_t bits = objects::SingleBits(double(ctx.r3.s32 >> 16));
    // What the original leaves on the stack; the check compares that too
    stores.Store32(ctx.r1.u32 + 20, ctx.r3.u32);
    stores.Store32(ctx.r1.u32 - 16, bits);
    stores.Store32(ctx.r1.u32 - 12, uint32_t(ctx.r3.s32 >> 16));
    return bits;
})

// Turns a float into a whole number in the upper half of a word.
//   In:  r3 the float's raw bits
//   Out: r3 = the word
// (name unconfirmed)
H3_REPLACE_STORES(8224DF28, real_to_high_short, {
    float value;
    uint32_t bits = ctx.r3.u32;
    std::memcpy(&value, &bits, sizeof(value));
    // Drop what comes after the point, and move the number to the upper half
    uint32_t result = uint32_t(objects::TruncateToInt32(double(value))) << 16;
    // What the original leaves on the stack; the check compares that too
    stores.Store32(ctx.r1.u32 + 20, bits);
    stores.Store32(ctx.r1.u32 - 16, result);
    return result;
})

// Gives how many keys (points in time) of a track count, leaving out the ones at its end with flag 0x10.
//   In:  r3 track {+60 how many, +64 the keys, 12 bytes each}
//   Out: r3 = the count
// (name unconfirmed)
H3_REPLACE_INT(8225EF50, track_last_marked_key, {
    uint32_t track = ctx.r3.u32;
    int32_t count = int32_t(Load32(track + 60));
    // Start at the end and step back over the keys that don't count
    while (count > 0 && (Load8(Load32(track + 64) + uint32_t(count - 1) * 12 + 10) & 0x10) != 0)
        count--;
    return uint32_t(count);
})

// Tells whether a character is in state 4 or 5 of its movement (+1218).
//   In:  r3 object handle
//   Out: r3 = 1 or 0; 0 for other kinds of objects
// (name unconfirmed: "crouched" is a guess)
H3_REPLACE_INT(82261FA0, biped_is_crouched, {
    // Type 0 is a biped, a character that walks
    if (Load8(Header(ctx, ctx.r3.u32) + 3) != 0)
        return 0;
    uint32_t mode = Load8(Data(ctx, ctx.r3.u32) + 1218);
    return mode == 4 || mode == 5 ? 1u : 0u;
})

// Whether somebody has this weapon or piece of equipment, in a hand or put away.
//   In:  r3 item, or NONE {+353 0 on its own, 1 in a hand, 2 put away}
//   Out: r3 = 1 or 0
// (name after what it does)
H3_REPLACE_INT(82274E20, item_is_held, { return ItemIsHeld(ctx, ctx.r3.u32) ? 1u : 0u; })

// Whether a weapon is empty and nobody has it: then it is garbage, and can be taken away.
//   In:  r3 object handle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82275580, weapon_is_empty_and_free, {
    uint32_t object = ctx.r3.u32;
    // Type 2 is a weapon. (sub_8234ACB0: has it anything left to shoot with?)
    if (Load8(Header(ctx, object) + 3) != 2 || (Call(ctx, base, sub_8234ACB0, object) & 0xFF) != 0)
        return 0;
    return ItemIsHeld(ctx, object) ? 0u : 1u;
})

// Tells whether this is a multiplayer game with teams.
//   In:  r3 passed along
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82277EE8, engine_has_teams, {
    // Bit 3 (worth 8) of the engine's first word says that there are teams
    return (Call(ctx, base, sub_820F5268, ctx.r3.u32) & 0xFF) != 0 && (Load32(objects::TlsSlot(ctx, 100)) & 8) != 0 ? 1u : 0u;
})

// Gives the number at +28 of an animation channel, while it plays something.
//   In:  r3 animation channel
//   Out: f1 the number, or 0
// (name unconfirmed)
H3_REPLACE_FLOAT(8228EF18, animation_state_part_get, {
    uint32_t state = ctx.r3.u32;
    // On, with a real animation graph and a real animation
    bool plays = Load8(state + 17) != 0 && Load32(state) != kNone && Load16(state + 10) < 0x8000;
    return plays ? objects::LoadFloat(state + 28) : 0.0f;
})

// Tells whether an object has a certain animation.
//   In:  r3 object handle; r4 the mode (what it is doing); r7 the animation's name (string ids)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8228EFF0, object_has_animation, {
    // The search writes its answer on the original's stack, so make room for it there
    GuestFrame buffer(ctx, base, 80);
    uint32_t handle = buffer.Address(16);
    h3::GuestRef<uint32_t>(handle) = kNone;
    // Arguments that don't fit in registers go on the stack: where to put the answer
    h3::GuestRef<uint32_t>(buffer.Address(4)) = handle;  // the stack argument
    // 226 means "any" for the two kinds in between
    Call(ctx, base, sub_820E84A8, ctx.r3.u32, ctx.r4.u32, names::kCurrent, names::kCurrent, ctx.r7.u32, 0u, buffer.Address(48), buffer.Address(32));
    // A negative index means it wasn't found
    return Short(handle + 2) >= 0 ? 1u : 0u;
})

// Gives the angle the camera sees, which a cutscene can change slowly to zoom in or out.
//   In:  nothing
//   Out: f1 the angle: the usual one, or the scripted camera's
// (name unconfirmed)
H3_REPLACE_FLOAT(82292E38, scripted_field_of_view_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t cinematic = objects::TlsSlot(ctx, 184), camera = objects::TlsSlot(ctx, 140);
    // The usual angle. The byte at +5 of the cinematic globals says whether a script has the camera
    float usual = objects::LoadFloat(0x82761454);
    if (cinematic == 0 || Load8(cinematic + 5) == 0)
        return usual;
    // From the first angle to the second, in so much time
    double to = Real(camera + 16), time = Real(camera + 4), length = Real(camera + 8), from = Real(camera + 12);
    // The script didn't choose an angle
    if (to == 0.0)
        return usual;
    // The change is over: the second angle
    if (!(time < length))
        return float(to);
    // Part of the way
    return float(Single(Single(to - from) * Part(Single(time / length)) + from));
})

// Gives from where a scripted camera looks.
//   In:  r3 passed along
//   Out: r3 = 2 (from a place of its own), or 0 when it is bound to a living character or a vehicle that still exists: through its
//        eyes
// (name unconfirmed)
H3_REPLACE_INT(822930A8, scripted_camera_get_perspective, { return Call(ctx, base, sub_82153458, ctx.r3.u32) == kNone ? 2u : 0u; })

// Tells whether the director (what decides the camera) has nothing to do (+336).
//   In:  r3 director
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822940F0, director_is_idle, {
    uint32_t director = ctx.r3.u32;
    return (Call(ctx, base, sub_821E15F0, 0u) & 0xFF) == 0 && Load32(director + 336) == 0 ? 1u : 0u;
})

// Gives the height of a curve: a cubic (a*y^3 + b*y^2 + c*y + d) of a value that is first moved, scaled and bent.
//   In:  r3 curve {+0 a, +4 b, +8 c, +12 d, +16 what to take off, +20 what to divide by, +24 the power}; f1 the value
//   Out: f1 the height
// (name unconfirmed: it may be how brightness is changed for the screen)
H3_REPLACE_FLOAT(822A6A28, tone_curve_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t curve = ctx.r3.u32;
    // Move and scale the value first
    double x = Single(Single(ctx.f1.f64 - Real(curve + 16)) / Real(curve + 20)), exponent = Real(curve + 24);
    // Bend it. A power doesn't work on a negative number, so bend it as a positive one and put the sign back
    double y = x < 0.0 ? -Power(ctx, base, -x, exponent) : Power(ctx, base, x, exponent);
    // Then the cubic
    double square = Single(y * y), sum = Single(Real(curve + 4) * square + Single(Real(curve + 8) * y));
    return float(Single(Single(Real(curve) * Single(square * y) + sum) + Real(curve + 12)));
})

// Goes from one number to another along a curve that is bent by a power.
//   In:  r3 range {+0 from, +4 to, +8 the power}; f1 how far, 0 to 1
//   Out: f1 the number
// (name unconfirmed)
H3_REPLACE_FLOAT(822A6AB8, power_range_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t range = ctx.r3.u32;
    double value = ctx.f1.f64, exponent = Real(range + 8), small = Real(0x8202490C);
    // A power of 0 is always 1, and 0 to a negative power would be infinite
    if (ppc::Abs(exponent) < small || (exponent < 0.0 && ppc::Abs(value) < small))
        return 1.0f;
    // Bend how far we are, and go that part of the way
    double part = Power(ctx, base, value, exponent);
    return float(Single(Single(Real(range + 4) - Real(range)) * part + Real(range)));
})

// Finds where a list of functions ends, by stepping over them one by one: they have different sizes.
//   In:  r3 {+0 how many, +4 the functions}
//   Out: r3 = the address after the last one
// (name unconfirmed)
H3_REPLACE_INT(822A6C18, function_list_end_get, {
    uint32_t at = ctx.r3.u32 + 4;
    int32_t count = int32_t(Load32(ctx.r3.u32));
    // More than this can't be right: let the original function handle it
    if (count > 255)
        return std::nullopt;
    for (int32_t i = 0; i < count; i++)
        // The first byte says what kind of function it is, and that decides how long it is
        at += Load8(at) == 4 ? 16 : Load8(at) == 7 ? 24 : 36;
    return at;
})
