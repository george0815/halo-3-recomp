// Commands of the level scripts that the tool could write only later: for lists of objects, animations, characters, sounds and movies.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

// A flag as the first byte of a word: that is how scripts keep yes or no.
static uint32_t FlagAsWord(uint32_t flag) { return flag << 24; }

H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820D5140, actor_find_command_script);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82120570, object_list_get_next);
H3_GAME_FUNCTION(821FE038, sound_impulse_stop);
H3_GAME_FUNCTION(821FE0F0, sound_looping_start);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(82210048, play_bink_movie);
H3_GAME_FUNCTION(82210208, predict_bink_movie_from_tag);
H3_GAME_FUNCTION(82233D30, effect_start_at_hit);
H3_GAME_FUNCTION(82234020, effect_start_at_marker);
H3_GAME_FUNCTION(822BBC98, damage_object_effect);
H3_GAME_FUNCTION(822BBE88, damage_object);
H3_GAME_FUNCTION(824FADB8, ai_player_state_needs_vehicle);
H3_GAME_FUNCTION(824FBE40, actor_end_command_script);
H3_GAME_FUNCTION(82503138, actor_change_squad);
H3_GAME_FUNCTION(825061D8, ai_reference_iterator_new);
H3_GAME_FUNCTION(825063C0, squad_iterator_next_filtered);
H3_GAME_FUNCTION(8250B5C8, character_get_morph_form);
H3_GAME_FUNCTION(8254AAE8, squad_place);
H3_GAME_FUNCTION(82577D68, unit_find_near_seats);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kHundredth = 0x820334A8;  // 0.01
    constexpr uint32_t kData3AB18 = 0x8203AB18;  // numbers at a fixed place
    constexpr uint32_t kMoviePath = 0x8204E048;  // the path of a movie, with %s for its name and %d for how many pictures a second
    constexpr uint32_t kGroundTest03B0C = 0x82F03B0C;  // what counts when the ground is looked for
    constexpr uint32_t kGroundTest03B10 = 0x82F03B10;  // what counts when the ground is looked for
    constexpr uint32_t kUserSettings = 0x831401F0;  // the settings of the four users (2,512 bytes each)

    // Lets a unit play an animation again and again, for script commands. "relativeTo" is the object from which the place is measured, or
    // kNone; "action" is 52 bytes on the stack
    uint32_t PlayAgainAndAgain(PPCContext& ctx, uint8_t* base, uint32_t arguments, uint32_t relativeTo, uint32_t action)
    {
        constexpr uint32_t kPlayAnimation = 1, kActionSize = 52;
        // What the script gives {unit, +4 tag with the animations, +8 name, +12 (byte) 1: goes over to it smoothly}
        const uint32_t unit = Load32(arguments), graph = Load32(arguments + 4), name = Load32(arguments + 8), smoothly = Load8(arguments + 12);
        if (unit == kNone)
            return 0;
        // What the unit gets {what to do, +4 tag, +8 name, +12 (byte) smoothly, +16 the other object, +20 (byte) 1: again and again, ..}
        for (uint32_t i = 0; i < kActionSize; i += 4)
            Store32(action + i, 0);
        Store32(action, kPlayAnimation);
        Store32(action + 4, graph);
        Store32(action + 8, name);
        Store8(action + 12, smoothly);
        Store32(action + 16, relativeTo);
        Store8(action + 20, 1);
        return Call(ctx, base, object_submit_action, unit, action);
    }

    // Answers a script whether something is true for any player who has a body: looks at one player after the other until it is
    //   stack: 32 bytes of the caller's stack {(byte) the answer, .., +16 the player, +20 the search}
    template <class Condition> uint32_t AnswerIsAnyBody(PPCContext& ctx, uint8_t* base, uint32_t thread, uint32_t stack, const Condition& isSo)
    {
        const uint32_t current = stack + 16, search = stack + 20;
        BeginTableSearch(search, TlsSlot(ctx, kPlayers));
        Store32(stack, 0);
        bool wasFound = false;
        while (!wasFound)
        {
            const uint32_t player = Call(ctx, base, data_iterator_next, search);
            Store32(current, player);
            if (player == 0)
                break;
            const uint32_t body = Load32(player + 40);
            wasFound = body != kNone && isSo(Data(ctx, body));
        }
        Store8(stack, wasFound ? 1 : 0);
        return Call(ctx, base, hs_thread_return, thread, Load32(stack));
    }
}

// Goes through a list of objects to its end, without doing anything with them. What was done here is left out in the finished game.
//   In:  r3 the list, or kNone
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822BB518, object_list_walk, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (list == kNone)
        return list;
    // A list {.., +8 its first entry}; an entry {.., +4 the object, +8 the next entry}. All entries lie in one table {.., +36 how large one is, ..,
    // +68 where they are}
    Store32(frame.Address(0), Load32(TlsElement(ctx, tls::kObjectLists, list, 12) + 8));
    const uint32_t first = Call(ctx, base, object_list_get_next, list, frame.Address(0));
    const uint32_t table = TlsSlot(ctx, tls::kObjectListEntries);
    uint32_t entry = Load32(frame.Address(0)), object = first;
    while (object != kNone && entry != kNone)
    {
        const uint32_t place = Load32(table + 68) + uint16_t(entry) * Load32(table + 36);
        object = Load32(place + 4);
        entry = Load32(place + 8);
    }
    return first;
})

// Starts an effect at a marker (a named place) of an object.
//   In:  r3 effect: the tag of the effect, or kNone
//        r4 the object, or kNone
//        r5 marker: the name of the marker
//   Out: r3 = a leftover
H3_REPLACE_INT(822BB8F8, effect_new_on_object_marker, {
    const uint32_t effect = ctx.r3.u32, object = ctx.r4.u32, marker = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    if (effect == kNone)
        return effect;
    if (object == kNone)
        return effect;
    // Where is the marker? Without it there is no effect
    const uint32_t count = Call(ctx, base, object_markers_get, object, marker, frame.Address(48), 1u, 0u);
    if (int16_t(count) == 0)
        return count;
    // The arguments that don't fit into registers go on the stack: 1 marker and three zeros. Both strengths are 1
    Store32(frame.Address(32), effect);
    const double one = Real(kOne);
    Store32(frame.Address(28), 1);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(4), 0);
    ctx.f1.f64 = one;
    ctx.f2.f64 = one;
    return Call(ctx, base, effect_start_at_marker, effect, 0u, 0u, object, kNone, marker);
})

// Starts an effect on the ground below an object.
//   In:  r3 effect: the tag of the effect, or kNone
//        r4 the object, or kNone
//   Out: r3 = a leftover
H3_REPLACE_INT(822BB998, effect_new_on_ground, {
    const uint32_t effect = ctx.r3.u32, object = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    if (effect == kNone)
        return object;
    if (object == kNone)
        return object;
    Call(ctx, base, object_get_origin, object, frame.Address(24));
    // What the look down can hit: two words with one bit for each kind of thing
    const uint32_t testFirst = Load32(kGroundTest03B0C);
    const uint32_t testSecond = Load32(kGroundTest03B10);
    Store16(frame.Address(80), kNone);
    // Look straight down
    const uint32_t wasHit = Call(ctx, base, collision_test_vector,
        h3::native::Whole{uint64_t((testFirst | 0x20000) | 0x4000) << 32 | testSecond}, 0u, frame.Address(24), kData3AB18, kNone, kNone,
        kNone, frame.Address(48));
    if (!True(wasHit))
        return wasHit;
    const double tiny = Real(kHundredth);
    // A little above the ground, so that the effect isn't inside
    StoreFloat(frame.Address(8), Single(Real(frame.Address(84)) * tiny + Real(frame.Address(56))));
    StoreFloat(frame.Address(12), Single(Real(frame.Address(88)) * tiny + Real(frame.Address(60))));
    const double upZ = Real(frame.Address(92));
    const double groundZ = Real(frame.Address(64));
    StoreFloat(frame.Address(16), Single(upZ * tiny + groundZ));
    return Call(ctx, base, effect_start_at_hit, effect, frame.Address(8), kData3AB18, frame.Address(84), 0u, 1u, 0u, 0u);
})

// Damages all objects of a list, in the way that a tag for damage says.
//   In:  r3 effect: the tag with the damage
//        r4 list: the list of the objects, or kNone
//   Out: r3 = a leftover
H3_REPLACE_INT(822BBBC0, damage_objects_effect, {
    constexpr uint32_t kListSize = 12;
    const uint32_t effect = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (list == kNone)
        return 0;
    // The first object of the list; `cursor` then is the entry after it
    const uint32_t cursor = frame.Address(0);
    Store32(cursor, Load32(TlsElement(ctx, tls::kObjectLists, list, kListSize) + 8));
    uint32_t object = Call(ctx, base, object_list_get_next, list, cursor);
    uint32_t next = object != kNone ? Load32(cursor) : kNone;
    while (object != kNone)
    {
        Call(ctx, base, damage_object_effect, effect, object);
        if (next == kNone)
            break;
        // An entry {.., +4 the object, +8 the next entry}
        const uint32_t entries = TlsSlot(ctx, tls::kObjectListEntries), entry = Load32(entries + 68) + (next & 0xFFFF) * Load32(entries + 36);
        object = Load32(entry + 4);
        next = Load32(entry + 8);
    }
    return 0;
})

// Damages all objects of a list by a number.
//   In:  r3 list: the list of the objects, or kNone
//        r4 section: the name of the part that is hit
//        f1 damage: how much
//   Out: r3 = kNone
H3_REPLACE_INT(822BBDA0, damage_objects, {
    // A list {.., +8 its first entry}. All entries of all lists are in one table {.., +36 size of an entry, .., +68 the entries}; an entry
    // {.., +4 the object, +8 the next entry}
    const uint32_t list = ctx.r3.u32, section = ctx.r4.u32;
    const double damage = ctx.f1.f64;
    GuestFrame frame(ctx, base, 64);
    if (list == kNone)
        return kNone;
    const uint32_t entryAt = frame.Address(0);
    Store32(entryAt, Load32(TlsElement(ctx, tls::kObjectLists, list, 12) + 8));
    uint32_t object = Call(ctx, base, object_list_get_next, list, entryAt);
    uint32_t entry = Load32(entryAt);
    // One object after the other. The next entry is looked up after the damage, because the damage may delete the object
    while (object != kNone)
    {
        ctx.f1.f64 = damage;
        Call(ctx, base, damage_object, object, section);
        object = kNone;
        if (entry != kNone)
        {
            const uint32_t itsEntry = Element(TlsSlot(ctx, tls::kObjectListEntries), entry, Load32(TlsSlot(ctx, tls::kObjectListEntries) + 36));
            entry = Load32(itsEntry + 8);
            object = Load32(itsEntry + 4);
        }
    }
    return kNone;
})

// Script command: a unit plays an animation again and again.
H3_REPLACE_INT(822C1528, hs_custom_animation_loop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t answer = frame.Address(0), action = frame.Address(16);
    Store32(answer, 0);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(answer, PlayAgainAndAgain(ctx, base, arguments, kNone, action));
    // Give the script the answer (true or false)
    return Call(ctx, base, hs_thread_return, thread, Load32(answer));
})

// Script command: a unit plays an animation again and again, at a place that is measured from another object.
H3_REPLACE_INT(822C16A0, hs_custom_animation_relative_loop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t answer = frame.Address(0), action = frame.Address(16);
    Store32(answer, 0);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(answer, PlayAgainAndAgain(ctx, base, arguments, Load32(arguments + 16), action));
    // Give the script the answer (true or false)
    return Call(ctx, base, hs_thread_return, thread, Load32(answer));
})

// Script command: counts the gun turrets that are fixed to an object.
H3_REPLACE_INT(822C20A8, hs_object_get_turret_count, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t answer = frame.Address(0);
    Store32(answer, 0);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Is this a vehicle, and a turret? A vehicle's tag has room for ten kinds, 12 bytes each; the one that isn't empty says which it is
    const auto IsTurret = [&](uint32_t data) {
        constexpr uint32_t kIsVehicle = 1 << 1, kKinds = 10, kTurret = 5;
        if ((ShiftBit(Signed8(Load8(data + 154))) & kIsVehicle) == 0)
            return false;
        const uint32_t kinds = TagData(Load32(data)) + 784;
        for (uint32_t kind = 0; kind < kKinds; ++kind)
            if (Load32(kinds + kind * 12) != 0)
                return kind == kTurret;
        return false;
    };
    // Goes through what is fixed to the object: +12 the first one, +8 of each the next one
    uint32_t count = 0;
    if (const uint32_t object = Load32(arguments); object != kNone)
        for (uint32_t part = Load32(Data(ctx, object) + 12); part != kNone; part = Load32(Data(ctx, part) + 8))
            if (IsTurret(Data(ctx, part)))
                ++count;
    Store16(answer, count);
    return Call(ctx, base, hs_thread_return, thread, Load32(answer));
})

// Script command: all who sit in some seats of a vehicle get out. Gives back how many.
H3_REPLACE_INT(822C2C40, hs_vehicle_unload, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 912);
    const uint32_t answer = frame.Address(0), action = frame.Address(16), seats = frame.Address(80);
    Store32(answer, 0);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    uint32_t howMany = 0;
    if (const uint32_t vehicle = Load32(arguments); vehicle != kNone)
    {
        // Which seats are meant? 12 bytes for each {the vehicle, +4 (2 bytes) the seat}
        const int32_t count = int32_t(Call(ctx, base, unit_find_near_seats, vehicle, Load32(arguments + 4), 0u, 1u, seats));
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t seat = seats + uint32_t(i) * 12, itsVehicle = Load32(seat);
            const uint32_t rider = itsVehicle == kNone ? kNone : Call(ctx, base, unit_rider_in_seat, itsVehicle, uint32_t(Load16(seat + 4)));
            if (rider == kNone)
                continue;
            // Tell whoever sits there to get out {the action, .., +5 (byte) 1, ..}
            SetToZero(action, 52);
            Store32(action, h3::native::actions::kVehicleExit);
            Store8(action + 5, 1);
            if (True(Call(ctx, base, object_submit_action, rider, action)))
                ++howMany;
        }
    }
    Store16(answer, howMany);
    return Call(ctx, base, hs_thread_return, thread, Load32(answer));
})

// Script command: does a unit hold a weapon of a kind in its hands?
H3_REPLACE_INT(822C3170, hs_unit_has_weapon_readied, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t answer = frame.Address(0);
    Store32(answer, 0);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments), wantedTag = Load32(arguments + 4);
    bool hasIt = false;
    if (unit != kNone && wantedTag != kNone)
    {
        // Two hands (+602 and +603): each says in which of the unit's places the weapon is, or NONE. The places begin at +608
        const uint32_t data = Data(ctx, unit);
        for (uint32_t hand = 0; hand < 2; ++hand)
        {
            const uint32_t place = Signed8(Load8(data + 602 + hand));
            const uint32_t weapon = place != kNone ? Load32(data + 608 + place * 4) : kNone;
            if (weapon != kNone && Load32(Data(ctx, weapon)) == wantedTag)
                hasIt = true;
        }
    }
    Store8(answer, hasIt);
    return Call(ctx, base, hs_thread_return, thread, Load32(answer));
})

// Script command: those characters of a squad whose changed form is of a kind go over to another squad. Gives back how many.
H3_REPLACE_INT(822C60A0, hs_ai_migrate_form, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t answer = frame.Address(0), iterator = frame.Address(16);
    Store32(answer, 0);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // {which characters, +4 the squad to which they go, +8 (16 bits) the form}
    const uint32_t squad = Load32(arguments + 4), squadNumber = Signed16(squad), form = Signed16(Load16(arguments + 8));
    uint32_t count = 0;
    // The upper three bits of such a number say what it stands for: 1 = a squad
    if (squad >> 29 == 1 && squadNumber != kNone)
    {
        Call(ctx, base, ai_reference_search_begin, Load32(arguments), iterator);
        for (uint32_t actor; (actor = Call(ctx, base, squad_actors_iterator_next, iterator)) != 0;)
        {
            // Not those that belong to it already. Into what can this kind of character change?
            if (Load32(actor + 48) == squadNumber || Call(ctx, base, character_get_morph_form, Load32(actor + 92)) != form)
                continue;
            Call(ctx, base, actor_change_squad, Load32(iterator), squadNumber);
            count = Signed16(count + 1);
        }
        // The squad has new members now
        if (int32_t(count) > 0)
            Call(ctx, base, squad_place, squadNumber);
    }
    Store16(answer, count);
    return Call(ctx, base, hs_thread_return, thread, Load32(answer));
})

// Script command: how many characters have some squads made up to now?
H3_REPLACE_INT(822C6AF8, hs_ai_spawn_count, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    Store32(frame.Address(0), 0);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_iterator_new, Load32(arguments), frame.Address(16));
    // Each squad counts for itself (+44)
    uint32_t count = 0;
    while (const uint32_t squad = Call(ctx, base, squad_iterator_next_filtered, frame.Address(16)))
        count = Signed16(count + Load16(squad + 44));
    Store16(frame.Address(0), count);
    return Call(ctx, base, hs_thread_return, thread, Load32(frame.Address(0)));
})

// Script command: does one of these characters carry a player along in a vehicle?
H3_REPLACE_INT(822C7578, hs_ai_carrying_player, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t answer = frame.Address(0), search = frame.Address(16);
    Store32(answer, 0);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    bool isCarrying = false;
    if (const uint32_t characters = Load32(arguments); characters != kNone)
    {
        // +903 of a character: a player sits in the vehicle that this one drives. One is enough
        Call(ctx, base, ai_reference_search_begin, characters, search);
        while (!isCarrying)
        {
            const uint32_t actor = Call(ctx, base, squad_actors_iterator_next, search);
            if (actor == 0)
                break;
            isCarrying = Load8(actor + 903) != 0;
        }
    }
    Store8(answer, isCarrying);
    return Call(ctx, base, hs_thread_return, thread, Load32(answer));
})

// Script command: does a player need a vehicle, by the opinion of the characters?
H3_REPLACE_INT(822C76B0, hs_ai_player_needs_vehicle, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t answer = frame.Address(0);
    Store32(answer, 0);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    uint32_t needsOne = 0;
    if (const uint32_t player = Load32(Data(ctx, Load32(arguments)) + 380); player != kNone)
    {
        // Which of the four entries about players belongs to this one? 44 bytes each, the player first
        const uint32_t states = TlsSlot(ctx, tls::kAiPlayerStates);
        uint32_t which = 0;
        while (which < 4 && Load32(states + which * 44) != player)
            ++which;
        needsOne = Call(ctx, base, ai_player_state_needs_vehicle, which < 4 ? which : kNone);
    }
    Store8(answer, needsOne);
    return Call(ctx, base, hs_thread_return, thread, Load32(answer));
})

// Script command: are points counted in this campaign game?
H3_REPLACE_INT(822C8720, hs_campaign_metagame_enabled, {
    const uint32_t thread = ctx.r4.u32;
    constexpr uint32_t kCountsPoints = 338, kScoreBits = 9260, kIsSwitchedOff = 0x10 | 0x20;
    GuestFrame frame(ctx, base, 16);
    const bool isCounted = Load8(TlsSlot(ctx, kGame) + kCountsPoints) != 0
        && (Load32(TlsSlot(ctx, tls::kCampaignScore) + kScoreBits) & kIsSwitchedOff) == 0;
    return Call(ctx, base, hs_thread_return, thread, FlagAsWord(isCounted ? 1 : 0));
})

// Script command, in a scene with several characters: which one plays the part with this number?
//   In:  r3, r4 thread, r5: as for every script command. The argument is the number of the part, from 1
//   Out: nothing (r3 is a leftover); the answer of the command is the character, or 0
H3_REPLACE_INT(822C9108, hs_vs_role, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;  // the argument isn't worked out yet
    const uint32_t role = SignedShort(arguments);
    uint32_t character = 0;
    if (int32_t(role) > 0)
    {
        // Go through all threads of scripts {.., +4 its character, .., +12 the thread that began it, .., +30 (2 bytes) its part}
        const uint32_t walk = frame.Address(4);  // {the table, two numbers for the place in it}
        Store32(walk, TlsSlot(ctx, tls::kCommandScripts));
        Store32(walk + 4, kNone);
        Store32(walk + 8, kNone);
        while (const uint32_t script = Call(ctx, base, data_iterator_next, walk))
            if (Load32(script + 12) == thread && SignedShort(script + 30) == role)
            {
                character = (Load32(script + 4) & 0x1FFFFFFF) | 0x60000000;  // the mark says that it is a character of the AI
                break;
            }
    }
    return Call(ctx, base, hs_thread_return, thread, character);
})

// Script command: ends a scene for all characters that play a part in it.
H3_REPLACE_INT(822C9C68, hs_vs_release_all, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t iterator = frame.Address(4);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(iterator, TlsSlot(ctx, tls::kCommandScripts));
    const auto Next = [&] {
        const uint32_t next = Call(ctx, base, data_iterator_next, iterator);
        Store32(frame.Address(0), next);
        return next;
    };
    // Looks through all command scripts of all characters: +12 is the thread of the scene, +4 the character
    for (uint32_t script = Next(); script != 0; script = Next())
    {
        if (Load32(script + 12) != thread)
            continue;
        const uint32_t handle = Load32(iterator + 4), actor = Load32(script + 4);
        // It doesn't belong to the scene any more, and then it ends
        Store8(TlsElement(ctx, tls::kCommandScripts, handle, 392) + 22, 0);
        Call(ctx, base, actor_end_command_script, actor, handle);
    }
    return Call(ctx, base, hs_thread_return, thread, 0u);
})

// Script command: does one of these characters still have to do a command script with this number?
H3_REPLACE_INT(822C9D88, hs_cs_command_script_queued, {
    constexpr uint32_t kFirstScript = 2688;  // in a character: the first of its command scripts
    constexpr uint32_t kScriptSize = 392;    // a command script {.., +8 its number, .., +16 the next one}
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    // {which characters, the number of the script (2 bytes)}
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const auto HasToDo = [&](uint32_t character, uint32_t wanted) {
        for (uint32_t next = Load32(character + kFirstScript); next != kNone;)
        {
            const uint32_t script = TlsElement(ctx, tls::kCommandScripts, next, kScriptSize);
            if (Load32(script + 8) == wanted)
                return true;
            next = Load32(script + 16);
        }
        return false;
    };
    bool isQueued = false;
    if (const uint32_t wanted = SignedShort(arguments + 4); wanted != kNone)
    {
        const uint32_t cursor = frame.Address(16);  // goes through the characters
        Call(ctx, base, ai_reference_search_begin, Load32(arguments), cursor);
        while (!isQueued)
        {
            const uint32_t character = Call(ctx, base, squad_actors_iterator_next, cursor);
            if (character == 0)
                break;
            isQueued = HasToDo(character, wanted);
        }
    }
    // The answer is a yes or no in the first byte
    return Call(ctx, base, hs_thread_return, thread, isQueued ? 1u << 24 : 0u);
})

// Script command: how many command scripts does a character still have to do?
H3_REPLACE_INT(822C9E78, hs_cs_number_queued, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t answer = frame.Address(0);
    Store32(answer, 0);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The upper three bits say what is meant. Only single characters (3 and 4) have command scripts
    const uint32_t character = Load32(arguments), kind = character >> 29;
    uint32_t count = 0;
    if (kind == 3 || kind == 4)
        if (const uint32_t actor = Call(ctx, base, ai_handle_get_actor, character); actor != kNone)
        {
            // They hang together: the first at +2688 of the character, each next one at +16
            uint32_t script = Load32(Actor(ctx, actor) + 2688);
            for (; script != kNone; script = Load32(TlsElement(ctx, tls::kCommandScripts, script, 392) + 16))
                ++count;
        }
    Store16(answer, count);
    return Call(ctx, base, hs_thread_return, thread, Load32(answer));
})

// Script command, for the character that does this command script: stops a sound.
H3_REPLACE_INT(822D2F78, hs_cs_stop_sound, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return arguments;
    // Only if the character still runs this script; the sound itself doesn't depend on it
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(TlsElement(ctx, tls::kScriptThreads, thread, 1316) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, sound_impulse_stop, Load32(arguments));
    }
    return Call(ctx, base, hs_thread_return, thread, 0u);
})

// Script command, in a scene with several characters: stops a sound of some of them.
H3_REPLACE_INT(822D3030, hs_vs_stop_sound, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return arguments;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters that still belongs to the scene; the sound itself doesn't depend on them
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, sound_impulse_stop, Load32(arguments + 4));
    }
    return Call(ctx, base, hs_thread_return, thread, 0u);
})

// Script command: has a player the flashlight on?
H3_REPLACE_INT(822D4490, hs_player_flashlight_on, {
    constexpr uint32_t kBrightness = 692;  // of the flashlight; 1 is fully on
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    return AnswerIsAnyBody(ctx, base, thread, frame.Address(0), [](uint32_t body) { return Real(body + kBrightness) == Real(kOne); });
})

// Script command: is a player invisible, or nearly so?
H3_REPLACE_INT(822D4558, hs_player_active_camouflage_on, {
    constexpr uint32_t kInvisibility = 856;  // 0 not at all
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    return AnswerIsAnyBody(ctx, base, thread, frame.Address(0), [](uint32_t body) { return Real(body + kInvisibility) > Real(kZero); });
})

// Script command: stops a sound.
H3_REPLACE_INT(822D80F0, hs_sound_impulse_stop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return arguments;
    Call(ctx, base, sound_impulse_stop, Load32(arguments));
    return Call(ctx, base, hs_thread_return, thread, 0u);
})

// Script command: starts a sound that goes on and on, at an object, as loud as a number says.
H3_REPLACE_INT(822D8300, hs_sound_looping_start, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return arguments;
    ctx.f1.f64 = Real(arguments + 8);
    Call(ctx, base, sound_looping_start, Load32(arguments), Load32(arguments + 4), 0u, 0u);
    return Call(ctx, base, hs_thread_return, thread, 0u);
})

// Does the first player look up when the stick goes down?
// In scripts: "controller_get_look_invert".
//   The script gets: yes or no
H3_REPLACE_INT(822D9C68, hs_controller_get_look_invert, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), 0);
    // {.., +4 the player of each user, .., +52 the controller of each player}
    constexpr uint32_t kUsers = 4, kSettingsBytes = 2512;
    const uint32_t mapping = TlsSlot(ctx, tls::kPlayerMappingGlobals);
    uint32_t isInverted = 0;
    for (uint32_t user = 0; user < kUsers; user++)
    {
        // The first user who plays counts
        const uint32_t player = Load32(mapping + 4 + user * 4);
        if (player == kNone)
            continue;
        const uint32_t controller = Load32(mapping + 52 + uint32_t(uint16_t(player)) * 4);
        if (controller != kNone)
            isInverted = Load32(kUserSettings + controller * kSettingsBytes) & 1;
        break;
    }
    Store8(frame.Address(0), isInverted);
    return Call(ctx, base, hs_thread_return, thread, Load32(frame.Address(0)));
})

// Script command: shows a movie.
H3_REPLACE_INT(822DA250, hs_play_bink_movie, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return arguments;
    Call(ctx, base, play_bink_movie, Load32(arguments));
    return Call(ctx, base, hs_thread_return, thread, 0u);
})

// Script command: shows a user's player from behind (or from its own eyes again).
H3_REPLACE_INT(822DC778, hs_set_camera_third_person, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return arguments;
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, director_set_camera, Load32(arguments) * 352 + TlsSlot(ctx, tls::kDirectors),
        (Load8(arguments + 4) != 0 ? 0u : 3u), 0u, 0u);
    return Call(ctx, base, hs_thread_return, thread, 0u);
})

// Script command: gets a movie ready, so that it can begin at once later.
H3_REPLACE_INT(822DC990, hs_predict_bink_movie, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 272);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return arguments;
    const uint32_t name = Load32(arguments);
    Store8(frame.Address(0), 0);
    Call(ctx, base, text_print_256, frame.Address(0), kMoviePath, name, 60u);
    Call(ctx, base, predict_bink_movie_from_tag, frame.Address(0), kNone, 0u);
    return Call(ctx, base, hs_thread_return, thread, 0u);
})

// Script command: starts a sound that goes on and on, at an object, with an effect such as an echo.
H3_REPLACE_INT(822DD0D0, hs_sound_looping_start_with_effect, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return arguments;
    ctx.f1.f64 = Real(arguments + 8);
    Call(ctx, base, sound_looping_start, Load32(arguments), Load32(arguments + 4), 0u, Load32(arguments + 12));
    return Call(ctx, base, hs_thread_return, thread, 0u);
})
