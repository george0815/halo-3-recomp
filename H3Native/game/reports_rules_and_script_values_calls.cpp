// Functions for scripts (interpolators, texts of values), for the reports about matches that are sent to the server, for the usual rules
// of each kind of match, and for physics objects that are given back.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/string_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

// A flag as the first byte of a word: that is how scripts keep yes or no.
static uint32_t FlagAsWord(uint32_t flag) { return flag << 24; }
// The 32 bits of a number.
static uint32_t RealAsWord(double number) { return std::bit_cast<uint32_t>(float(number)); }

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820952D8, menu_session_find);
H3_GAME_FUNCTION(820AAF90, script_thread_evaluate);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820CC528, named_lock_remove_from_list);
H3_GAME_FUNCTION(820EA4F8, function_evaluate);
H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820EAA18, function_interpolate_linear);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(82120380, object_list_new);
H3_GAME_FUNCTION(82120400, object_list_link_new);
H3_GAME_FUNCTION(82120570, object_list_get_next);
H3_GAME_FUNCTION(82130598, unit_get_first_other_weapon);
H3_GAME_FUNCTION(8217A670, game_time_get_seconds);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC210, data_make_without_entries);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(82241950, hs_connect_scripts_of_level);
H3_GAME_FUNCTION(82242A50, curve_cosine);
H3_GAME_FUNCTION(82242BA8, interpolator_find);
H3_GAME_FUNCTION(82242CD8, interpolator_get_shaped_value);
H3_GAME_FUNCTION(82242D10, interpolator_shape_fraction);
H3_GAME_FUNCTION(82247160, match_find_consoles_of_players);
H3_GAME_FUNCTION(8224AB60, report_multiplayer_make);
H3_GAME_FUNCTION(8224AE80, report_tasks_end);
H3_GAME_FUNCTION(8224B0B8, report_campaign_make);
H3_GAME_FUNCTION(8224B308, report_matchmaking_make);
H3_GAME_FUNCTION(8224B3E8, match_report_fill_head);
H3_GAME_FUNCTION(8224B560, report_note_screen);
H3_GAME_FUNCTION(8224B5D8, report_note_users);
H3_GAME_FUNCTION(8224CC40, hs_runtime_initialize);
H3_GAME_FUNCTION(8224D840, script_thread_stack_allocate);
H3_GAME_FUNCTION(82259E00, physics_object_destroy_82259e00);
H3_GAME_FUNCTION(82259F50, list_48_destroy);
H3_GAME_FUNCTION(8225A3E8, directions_to_physics);
H3_GAME_FUNCTION(8225D210, shape_find_room_around);
H3_GAME_FUNCTION(8225F860, havok_shape_with_owner_destroy);
H3_GAME_FUNCTION(82264D40, game_settings_set_usual);
H3_GAME_FUNCTION(82265748, rules_read_general_part);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(82266B48, player_traits_from_set);
H3_GAME_FUNCTION(822BC148, game_engine_settings_find);
H3_GAME_FUNCTION(822E0E18, power_up_get_player_traits);
H3_GAME_FUNCTION(82318B88, object_set_scale);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(823A7850, report_pack_and_send);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8260A1B0, havok_memory_give_back);
H3_GAME_FUNCTION(8260A380, havok_memory_free);
H3_GAME_FUNCTION(826111E8, havok_quaternion_from_matrix);
H3_GAME_FUNCTION(82623088, havok_sphere_new);
PPC_EXTERN_FUNC(sub_82625D00);
PPC_EXTERN_FUNC(sub_8264F608);
PPC_EXTERN_FUNC(__imp__KeTlsGetValue);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kEmptyText = 0x820009C0;  // a text without letters
    constexpr uint32_t kTextListObject = 0x82000DFC;  // the text "list object"
    constexpr uint32_t kMaintenancePartFunctions = 0x82001164;  // the functions of the second part of the object that looks after the physics' world
    constexpr uint32_t kFunctionsOfNothing = 0x82014854;  // the functions of an object that is nothing any more
    constexpr uint32_t kSimplestCollectorFunctions = 0x82014E3C;  // the functions of a collector of touching points that does nothing
    constexpr uint32_t kMaintenanceBaseFunctions = 0x820150C8;  // the functions of the simplest kind of that second part
    constexpr uint32_t kTwentieth = 0x82022838;  // 0.05
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kTenThousandth = 0x8202490C;  // 0.0001
    constexpr uint32_t kFifth = 0x8203385C;  // 0.2
    constexpr uint32_t kEnumTypes = 0x82034384;  // for each type of script values that has names (from type 50 on): where the names are, 8 bytes each
    constexpr uint32_t kThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kIdentityMatrix = 0x8203AAC8;  // 13 numbers: size 1, not turned, not moved
    constexpr uint32_t kProgramVersion = 0x8203ADC8;  // the text "11855.07.08.20.2317.halo3_ship"
    constexpr uint32_t kWholeNumberFormat = 0x8203D10C;  // the text "%d"
    constexpr uint32_t kTextScriptNode = 0x8203EF34;  // the text "script node"
    constexpr uint32_t kTextHalo3Multiplayer = 0x8204005C;  // the text "halo3 multiplayer"
    constexpr uint32_t kTextApplicationXHalo3Multi = 0x82040070;  // the text "application/x-halo3-multi"
    constexpr uint32_t kTextHalo3Campaign = 0x8204008C;  // the text "halo3 campaign"
    constexpr uint32_t kTextApplicationXHalo3Campaign = 0x8204009C;  // the text "application/x-halo3-campaign"
    constexpr uint32_t kTextHalo3MatchQual = 0x820400BC;  // the text "halo3 match qual"
    constexpr uint32_t kTextApplicationXHalo3Qos = 0x820400D0;  // the text "application/x-halo3-qos"
    constexpr uint32_t kTextTrue = 0x820400FC;  // the text "true"
    constexpr uint32_t kTextFalse = 0x82040104;  // the text "false"
    constexpr uint32_t kFractionFormat = 0x8204010C;  // the text "%f"
    constexpr uint32_t kListObjectFunctions = 0x82040478;  // the functions of an object with a list
    constexpr uint32_t kNamedLockFunctions = 0x82040620;  // the functions of a lock with a name
    constexpr uint32_t kNamedLockPartFunctions = 0x8204067C;  // the functions of its second part
    constexpr uint32_t kTextObjectListHeader = 0x820406C8;  // the text "object list header"
    constexpr uint32_t kTextSReference = 0x82043708;  // the text "%s reference"
    constexpr uint32_t kObjectListStore = 0x82783350;  // where the memory for the lists of objects comes from
    constexpr uint32_t kObjectLinkStore = 0x8278335C;  // where the memory for their links comes from
    constexpr uint32_t kLeftoverAddress = 0x827D0000;  // a leftover of the address before, only handed on
    // What is kept about the consoles of the session for the report {(bytes) 1: a match between known players, 1: one with found players,
    // then 66 bytes for each console}
    constexpr uint32_t kSessionConsoles = 0x827EA8E8;
    constexpr uint32_t kStatisticsEventPlayers = 0x82A3A2D1;  // the statistics of the match: in the first event, which players it is about

    // The rules of all kinds of matches: bits with options, one of them for teams
    constexpr uint32_t kOptions = 256, kInTeams = 1;
    // Traits are what a rule changes about a player. Here none is changed: everything is 0, only the two weapons are -2, "as they are".
    // (player_traits_set_unchanged does the same; the compiler has put it into each function)
    constexpr uint32_t kTraitsBytes = 28;
    void SetTraitsUnchanged(uint32_t traits)
    {
        for (uint32_t i = 0; i < kTraitsBytes; i += 4)
            Store32(traits + i, 0);
        Store16(traits + 10, 0xFEFE);
    }
}

// For cutscenes: makes a copy of a player's weapon and puts it into the hands of an actor. If there are several weapons, one that suits
// is taken.
//   In:  r3 actor: the object that gets the weapon
//        r4 marker: the name of the place in the hands
//        r5 weaponMarker: the name of the place on the weapon
//   Out: r3 = the new weapon, or a leftover
// (name unconfirmed)
H3_REPLACE_INT(8223FAA8, cinematic_clone_players_weapon, {
    const uint32_t actor = ctx.r3.u32, marker = ctx.r4.u32, weaponMarker = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 512);
    if (actor == kNone)
        return actor;

    // The kinds of weapons that can be chosen, one tag after the other
    const uint32_t list = frame.Address(4);
    uint32_t count = 0;
    auto add = [&](uint32_t weaponTag) { Store32(list + count++ * 4, weaponTag); };
    auto addUnlessNone = [&](uint32_t weaponTag) { if (weaponTag != kNone) add(weaponTag); };

    // How well a kind of weapon suits a cutscene: the lower, the better. The numbers are the game's names for how a weapon is held
    auto rankOf = [](uint32_t holding) -> uint32_t {
        switch (holding)
        {
        case names::kRifle: return 0;
        case names::kPistol: return 1;
        case names::kMelee: case names::kSword: return 2;
        case names::kMissile: case names::kSupport: return 3;
        default: return 4;
        }
    };

    // Makes a copy of the weapon that suits best, and puts it into the actor's hands
    auto cloneBest = [&](uint32_t answerIfNone) {
        uint32_t best = kNone;
        uint32_t bestRank = 0x7FFFFFFF;
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t weaponTag = Load32(list + i * 4);
            const uint32_t rank = rankOf(Load32(TagData(weaponTag) + 1020));
            // There is nothing better than a rifle
            if (rank == 0)
            {
                best = weaponTag != kNone ? weaponTag : best;
                break;
            }
            if (best == kNone || rank < bestRank)
            {
                best = weaponTag;
                bestRank = rank;
            }
        }
        if (best == kNone)
            return answerIfNone;
        // Describe the new object, which belongs to the actor, and make it
        const uint32_t description = frame.Address(48);
        Store16(frame.Address(388), 0);
        Store8(frame.Address(395), 0);
        Call(ctx, base, object_description_begin, description, best, actor, 0u);
        const uint32_t copy = Call(ctx, base, object_new, description);
        if (copy == kNone)
            return copy;
        // Into the hands, in its usual size, and at once
        Call(ctx, base, object_attach_to_marker, actor, marker, copy, weaponMarker);
        ctx.f1.f64 = Real(kOne);
        ctx.f2.f64 = Real(kZero);
        return Call(ctx, base, object_set_scale, copy, 0u, 0u, 1u);
    };

    // Look for a player whose body is alive
    const uint32_t iterator = frame.Address(32);
    Store32(iterator + 12, kNone);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, TlsSlot(ctx, kPlayers));
    uint32_t answer = Call(ctx, base, iterator_next_skipping_unowned, iterator);
    while (True(answer))
    {
        const uint32_t unit = Load32(Load32(iterator) + 40);
        if (unit == kNone || ((Load32(Data(ctx, unit) + 276) >> 2) & 1) != 0)
        {
            answer = Call(ctx, base, iterator_next_skipping_unowned, iterator);
            continue;
        }

        // The two weapons in the player's hands, and the first of the others. They are kept where the iterator was
        const uint32_t unitData = Data(ctx, unit);
        const uint32_t weapons = frame.Address(32);
        for (uint32_t hand = 0; hand < 2; ++hand)
        {
            const uint32_t place = Signed8(Load8(unitData + 602 + hand));
            Store32(weapons + hand * 4, place != kNone ? Load32(unitData + (place + 152) * 4) : kNone);
        }
        const uint32_t otherWeapon = Call(ctx, base, unit_get_first_other_weapon, unit);
        Store32(weapons + 8, otherWeapon);
        for (uint32_t i = 0; i < 3; ++i)
            if (const uint32_t weapon = Load32(weapons + i * 4); weapon != kNone)
                add(Load32(Data(ctx, weapon)));
        if (count != 0)
            return cloneBest(otherWeapon);
        answer = otherWeapon;
        break;
    }

    // There is no player, or none with a weapon: take one of the two that the scenario gives at the start
    const uint32_t scenario = Load32(kScenario);
    if (int32_t(Load32(scenario + 584)) > 0)
    {
        const uint32_t startEquipment = Load32(scenario + 588);
        addUnlessNone(Load32(startEquipment + 52));
        addUnlessNone(Load32(startEquipment + 72));
    }
    // It gives none: take one of those that belong to the actor's kind
    if (count == 0 && Load8(ObjectEntry(ctx, actor) + 3) == 0)
    {
        const uint32_t definition = TagData(Load32(Data(ctx, actor)));
        const uint32_t number = Load32(definition + 660);
        for (uint32_t i = 0; int32_t(i) < int32_t(number); ++i)
            addUnlessNone(Load32(Load32(definition + 664) + i * 16 + 12));
    }
    return cloneBest(answer);
})

// Prepares the scripts when the program starts: the tables for the parts of scripts, for lists of objects and for the links to the objects in them.
//   In:  nothing
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82241870, script_system_initialize, {
    GuestFrame frame(ctx, base, 304);
    // 61,440 parts of scripts of 24 bytes each. Their contents come with each level
    const uint32_t nodes = Call(ctx, base, data_make_without_entries, kTextScriptNode, 0xF000u, 24u, 0u, kMainMemory);
    Store32(kScriptNodes, nodes);
    // 48 lists of objects, and 128 places in them for all lists together, 12 bytes each
    const uint32_t lists = Call(ctx, base, data_make, kTextObjectListHeader, 48u, 12u, 0u, kObjectListStore);
    Store32(Load32(ctx.r13.u32) + tls::kObjectLists, lists);
    Call(ctx, base, text_print_limited, frame.Address(32), 256u, kTextSReference, kTextListObject);
    const uint32_t links = Call(ctx, base, data_make, frame.Address(32), 128u, 12u, 0u, kObjectLinkStore);
    Store32(Load32(ctx.r13.u32) + tls::kObjectListEntries, links);
    Call(ctx, base, hs_runtime_initialize);
    return Call(ctx, base, hs_connect_scripts_of_level);
})

// Looks for a recorded animation that is being played, by its name.
//   In:  r3 animation: its name (a number)
//        r4 handle: gets the handle, if this isn't 0
//   Out: r3 = the entry, or 0
H3_REPLACE_INT(82241F08, recorded_animation_find, {
    const uint32_t animation = ctx.r3.u32, handle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, tls::kRecordedAnimations));
    // Go through all entries of the table that are in use
    const uint32_t first = Call(ctx, base, data_iterator_next, frame.Address(4));
    Store32(frame.Address(0), first);
    uint32_t answer = 0;
    uint32_t foundHandle = kNone;
    if (first != 0)
    {
        uint32_t entry = first;
        do
        {
            // +4 of an entry is the name of the animation
            if (Load32(entry + 4) == animation)
            {
                foundHandle = Load32(frame.Address(8));
                answer = entry;
                break;
            }
            const uint32_t next = Call(ctx, base, data_iterator_next, frame.Address(4));
            Store32(frame.Address(0), next);
            entry = next;
        } while (entry != 0);
    }
    // kNone if there is no such animation
    if (handle != 0)
        Store32(handle, foundHandle);
    return answer;
})

// Interpolators move a number for scripts, for example the strength of a light. Puts how far one has moved through the curve that the level gives.
// If the interpolator follows another one, that one counts as well.
//   In:  r3 which: the number of the interpolator
//        f1 fraction: how far, before the curve
//   Out: f1 = how far, after the curve
// (name unconfirmed)
H3_REPLACE_DOUBLE(82242D10, interpolator_shape_fraction, {
    const double fraction = ctx.f1.f64;
    const uint32_t which = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const double zero = Real(kZero);
    const uint32_t offset = which << 5;
    // 32 bytes for each interpolator, after the four bytes at the beginning
    const uint32_t interpolator = offset + TlsSlot(ctx, tls::kInterpolators);
    const double start = Real(interpolator + 28);
    const uint32_t scenario = Load32(kScenario);
    // The level's list, 36 bytes for each {its name, .., +12 the curve, .., +34 (2 bytes) which other one it follows, or -1}
    const uint32_t definitions = Load32(scenario + 1668);
    const uint32_t definitionOffset = which * 36;
    const uint32_t definition = definitionOffset + definitions;
    const uint32_t other = SignedShort(definition + 34);
    if (int32_t(other) >= 0 && int32_t(other) < int32_t(Load32(scenario + 1664)))
    {
        // Only one step: the other one must not follow a third
        if (Load16(other * 36 + definitions + 34) != 0xFFFF)
            return zero;
        // By its own curve, times the value of the other one
        const double position = Single(start + fraction);
        ctx.f1.f64 = position;
        ctx.f2.f64 = zero;
        const uint32_t curve = definition + 12;
        Call(ctx, base, tag_function_evaluate, curve);
        const double byCurve = ctx.f1.f64;
        Call(ctx, base, interpolator_get_shaped_value, SignedShort(definition + 34));
        const double byOther = ctx.f1.f64;
        ctx.f1.f64 = Single(byOther * byCurve);
        Call(ctx, base, function_interpolate_linear, curve);
        return ctx.f1.f64;
    }
    // It follows nobody: only its own curve
    const double positionNow = Single(start + fraction);
    ctx.f1.f64 = positionNow;
    ctx.f2.f64 = zero;
    Call(ctx, base, function_evaluate, definition + 12);
    return ctx.f1.f64;
})

// Lets an interpolator move from where it is now to a new value.
//   In:  r3 name: its name
//        f1 goal: the new value
//        f2 seconds: how long it takes
//   Out: r3 = the number of the interpolator, or kNone
H3_REPLACE_INT(82242E10, interpolator_begin_change, {
    const double seconds = ctx.f2.f64;
    const double goal = ctx.f1.f64;
    const uint32_t name = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), kNone);
    const uint32_t interpolator = Call(ctx, base, interpolator_find, name, frame.Address(0));
    // (There may be none with this name)
    if (interpolator != 0)
    {
        Call(ctx, base, game_time_get_seconds);
        const double now = ctx.f1.f64;
        const uint32_t bits = Load8(interpolator + 28);
        // +0 the value now, +4 the old value, +8 the new value, +12 and +16 the time now, +20 the time of the end
        StoreFloat(interpolator + 4, Real(interpolator));
        StoreFloat(interpolator + 8, goal);
        StoreFloat(interpolator + 12, now);
        StoreFloat(interpolator + 16, now);
        Store8(interpolator + 28, (bits & 0xFC) | 1);
        StoreFloat(interpolator + 24, Real(kZero));
        StoreFloat(interpolator + 20, Single(now + seconds));
    }
    return Load32(frame.Address(0));
})

// Gives the value that an interpolator has after a part of its time.
//   In:  r3 name: its name
//        r5 usesCurve: 1 if the curve of the level counts, too
//        f1 fraction: which part, 0 to 1
//   Out: f1 = the value
H3_REPLACE_DOUBLE(82242F20, interpolator_evaluate_at_time_fraction, {
    constexpr uint32_t kIsSoft = 2;
    const double fraction = ctx.f1.f64;
    const uint32_t name = ctx.r3.u32, usesCurve = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t which = frame.Address(0);
    Store32(which, kNone);
    // The interpolator {name, +4 from which value, +8 to which value, .., +28 (byte) flags}
    const uint32_t interpolator = Call(ctx, base, interpolator_find, name, which);
    if (interpolator == 0)
        return Real(kZero);
    // How far is it on its way? Slow at both ends and fast in the middle, or evenly
    double done = 0;
    if ((Load8(interpolator + 28) & kIsSoft) != 0)
    {
        ctx.f1.f64 = fraction;
        Call(ctx, base, curve_cosine);
        done = ctx.f1.f64;
    }
    else
        done = ClampToUnit(fraction);
    const double from = Real(interpolator + 4), to = Real(interpolator + 8);
    const double value = Single(Single(Real(kOne) - done) * from + Single(to * done));
    if (!True(usesCurve))
        return value;
    ctx.f1.f64 = value;
    // Through the curve
    Call(ctx, base, interpolator_shape_fraction, Load32(which));
    return ctx.f1.f64;
})

// Gives the value that an interpolator has at a time.
//   In:  r3 name: its name
//        r5 usesCurve: 1 if the curve of the level counts, too
//        f1 time: the time in seconds
//   Out: f1 = the value
H3_REPLACE_DOUBLE(82242FF0, interpolator_evaluate_at_time, {
    const uint32_t name = ctx.r3.u32, usesCurve = ctx.r5.u32;
    const double time = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t curveAt = frame.Address(0);
    Store32(curveAt, kNone);
    // {.., +4 the old value, +8 the new one, .., +16 when it began, +20 when it ends, .., +28 (byte) bits: 2 soft}
    const uint32_t interpolator = Call(ctx, base, interpolator_find, name, curveAt);
    const double zero = Real(kZero), one = Real(kOne);
    if (interpolator == 0)
        return zero;
    const double begin = Real(interpolator + 16), end = Real(interpolator + 20);
    if (!(end > begin))
        return zero;
    // How much of its time is over? Not before the beginning
    double fraction = Single(Single(time - begin) / Single(end - begin));
    if (fraction < zero)
        fraction = zero;
    // How far has it moved? Some begin and end slowly
    double share = fraction > zero ? (fraction < one ? fraction : one) : zero;
    if ((Load8(interpolator + 28) & 2) != 0)
    {
        ctx.f1.f64 = fraction;
        Call(ctx, base, curve_cosine);
        share = ctx.f1.f64;
    }
    // The value between the old and the new one
    const double ofNew = Single(Real(interpolator + 8) * share);
    const double value = Single(Single(one - share) * Real(interpolator + 4) + ofNew);
    if (!True(usesCurve))
        return value;
    // Through the curve
    ctx.f1.f64 = value;
    Call(ctx, base, interpolator_shape_fraction, Load32(curveAt));
    return ctx.f1.f64;
})

// The players of a match have changed: brings the statistics into the new order of the players. Each player is known by the 8 bytes that
// never change.
//   In:  r3 leftover: given back when there is nothing to do
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82244720, match_statistics_match_players, {
    constexpr uint32_t kPlayerCount = 16, kEventCount = 1000;
    // Sizes of a player's record, of the details about the player, of an event
    constexpr uint32_t kRecordSize = 304, kDetailsSize = 1048, kEventSize = 36;
    if (Load8(kKeepsStatistics) == 0 || (Load8(kMatchStatistics) != 0 && Load8(kStatisticsAreDone) != 0))
        return 0;
    GuestFrame frame(ctx, base, 22864);
    // The player with this number, or 0 if there is none {(2 bytes) 0 if it isn't used, .., +8 who it is (8 bytes), .., +80 the description}
    const auto Player = [&](uint32_t index) -> uint32_t {
        const uint32_t players = TlsSlot(ctx, kPlayers);
        if (int32_t(index) >= int32_t(Load32(players + 56)))
            return 0;
        const uint32_t player = Load32(players + 68) + index * Load32(players + 36);
        return Load16(player) != 0 ? player : 0;
    };
    // The record of a player {(byte) 1 if it is used, (byte) at which console, +2 who it is, .., +16 the description, .., +288 (byte)}
    const auto Record = [](uint32_t index) { return kStatisticsPlayers + index * kRecordSize; };

    // Which old record belongs to which player, and the other way round?
    uint32_t oldOf[kPlayerCount], newOf[kPlayerCount];
    std::fill(std::begin(oldOf), std::end(oldOf), kNone);
    std::fill(std::begin(newOf), std::end(newOf), kNone);
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        const uint32_t player = Player(i);
        for (uint32_t old = 0; player != 0 && old < kPlayerCount; ++old)
        {
            if (Load8(Record(old)) == 0 || CompareBytes(player + 8, Record(old) + 2, 8) != 0)
                continue;
            if (newOf[old] == kNone)
            {
                newOf[old] = i;
                oldOf[i] = old;
            }
            break;
        }
    }

    // Copies of the old statistics
    const uint32_t oldTable = frame.Address(128), oldRecords = frame.Address(1152), oldDetails = frame.Address(6016);
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        // (Empty records first, although the copy overwrites them all)
        const uint32_t empty = oldRecords + i * kRecordSize;
        Call(ctx, base, memory_fill, empty + 16, 0u, 200u);
        Call(ctx, base, memory_fill, empty + 216, 0u, 72u);
        Store32(empty + 248, kNone);
        Store32(empty + 252, kNone);
    }
    Call(ctx, base, memory_copy, oldRecords, kStatisticsPlayers, kPlayerCount * kRecordSize);
    // Bring the records into the new order. A new player gets a new record
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        const uint32_t player = Player(i), record = Record(i);
        if (player == 0)
            continue;
        if (oldOf[i] != kNone)
        {
            Call(ctx, base, memory_copy, record, oldRecords + oldOf[i] * kRecordSize, kRecordSize);
            continue;
        }
        Store8(record, 1);
        for (uint32_t k = 0; k < 8; ++k)
            Store8(record + 2 + k, Load8(player + 8 + k));
        Call(ctx, base, memory_copy, record + 16, player + 80, 272u);
        Store8(record + 288, kNone);
        Store8(record + 1, kNone);
    }

    // The same for the details of each player
    Call(ctx, base, memory_copy, oldDetails, kStatisticsCounts, kPlayerCount * kDetailsSize);
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        const uint32_t details = kStatisticsCounts + i * kDetailsSize;
        if (oldOf[i] == kNone)
            Call(ctx, base, memory_fill, details, 0u, kDetailsSize);
        else
            Call(ctx, base, memory_copy, details, oldDetails + oldOf[i] * kDetailsSize, kDetailsSize);
    }

    // And for the table of who has killed whom how often: a row for each player, with two numbers (2 bytes each) for each other one
    Call(ctx, base, memory_copy, oldTable, kStatisticsKillTable, kPlayerCount * kPlayerCount * 4);
    for (uint32_t i = 0; i < kPlayerCount * kPlayerCount; ++i)
    {
        const uint32_t entry = kStatisticsKillTable + i * 4, row = oldOf[i / kPlayerCount], column = oldOf[i % kPlayerCount];
        const uint32_t old = oldTable + (row * kPlayerCount + column) * 4;
        const bool isKnown = row != kNone && column != kNone;
        Store16(entry, isKnown ? Load16(old) : 0);
        Store16(entry + 2, isKnown ? Load16(old + 2) : 0);
    }
    // The events of the match name two players each: they get the new numbers
    for (uint32_t i = 0; i < kEventCount; ++i)
        for (uint32_t k = 0; k < 2; ++k)
        {
            const uint32_t at = kStatisticsEventPlayers + i * kEventSize + k, player = Load8(at);
            Store8(at, player < kPlayerCount ? newOf[player] : kNone);
        }
    return Call(ctx, base, match_find_consoles_of_players, kMatchStatistics);
})

// Copies what the session knows of its consoles for the report about the match: their addresses, their place in the net, and how good
// their connection is.
//   Out: r3 = nothing of use
H3_REPLACE_INT(8224A710, match_statistics_take_session_players, {
    constexpr uint32_t kRecordSize = 66, kConsoles = 16, kConsoleSize = 280, kFirstOpenState = 4, kFirstClosedState = 10;
    enum { kUsual = 1, kWithFoundPlayers = 2 };  // kinds of sessions
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t records = kSessionConsoles + 2, sessionAt = frame.Address(0);
    Store8(kSessionConsoles, 0);
    Store32(sessionAt, 0);
    Store8(kSessionConsoles + 1, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, records, 0u, kConsoles * kRecordSize);
    const uint32_t isThere = Call(ctx, base, menu_session_find, sessionAt);
    if (!True(isThere))
        return isThere;
    const uint32_t session = Load32(sessionAt), state = Load32(session + 424440), members = session + 32;
    if (state < kFirstOpenState || state >= kFirstClosedState)
        return isThere;
    Store8(kSessionConsoles, Load32(session + 20) == kUsual ? 1 : 0);
    Store8(kSessionConsoles + 1, Load32(session + 20) == kWithFoundPlayers ? 1 : 0);
    for (uint32_t i = Call(ctx, base, bit_vector16_first_set, members); i != kNone; i = Call(ctx, base, bit_vector16_next_set, members, i))
    {
        // {(byte) 1: there is one, ..}. The console's entry begins with its address
        const uint32_t to = records + i * kRecordSize, from = members + 40 + i * kConsoleSize;
        Store8(to, 1);
        Store8(to + 1, Load8(from + 176));
        Store64(to + 2, Load64(from + 240));
        Call(ctx, base, memory_copy, to + 10, from, 36u);
        Store32(to + 46, Load32(from + 40));
        Store32(to + 50, Load32(from + 180));
        Store32(to + 54, Load32(from + 184));
        Store32(to + 58, Load32(from + 192));
        Store16(to + 62, Load16(from + 208));
        Store16(to + 64, Load16(from + 210));
    }
    return ctx.r3.u32;
})

// Writes the report about a multiplayer match, and gives it to the server.
//   In:  r3 statistics: the statistics of the match
//   Out: r3 = what the sending gave: 1 if it is on its way
H3_REPLACE_INT(8224A860, report_multiplayer_send, {
    const uint32_t statistics = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 72800);
    // First the head that all reports have {.., the kind of report, whom it comes from (empty), the program's version and
    // number}
    Call(ctx, base, report_multiplayer_make, frame.Address(16));
    Call(ctx, base, csstrncpy, frame.Address(30), kTextHalo3Multiplayer, 32u);
    Store8(frame.Address(61), 0);
    Call(ctx, base, csstrncpy, frame.Address(76), kEmptyText, 16u);
    Store8(frame.Address(91), 0);
    Store64(frame.Address(92), uint64_t(1) << 32 | 0x2E4F);
    Call(ctx, base, csstrncpy, frame.Address(100), kProgramVersion, 28u);
    Store8(frame.Address(127), 0);
    Call(ctx, base, csstrncpy, frame.Address(128), kEmptyText, 16u);
    Store8(frame.Address(143), 0);
    Call(ctx, base, match_report_fill_head, frame.Address(16), statistics);
    Store16(frame.Address(540), Load16(statistics + 4));
    // The name of the map, at most 32 letters
    for (uint32_t i = 0; i < 33; ++i)
    {
        const uint32_t letter = Load16(statistics + 6 + i * 2);
        Store16(frame.Address(542) + i * 2, letter);
        if (letter == 0)
            break;
    }
    // In the report the numbers stand one behind the other without gaps, therefore all of them are copied one by one
    const double firstNumber = Real(statistics + 80);
    const uint32_t kindOfMatch = Load8(statistics + 70);
    const double secondNumber = Real(statistics + 84);
    Store8(frame.Address(606), kindOfMatch);
    Store8(frame.Address(607), Load8(statistics + 71));
    Store8(frame.Address(608), Load8(statistics + 72));
    Store32(frame.Address(609), Load32(statistics + 76));
    Store32(frame.Address(613), std::bit_cast<uint32_t>(float(firstNumber)));
    Store32(frame.Address(621), Load32(statistics + 88));
    Store32(frame.Address(617), std::bit_cast<uint32_t>(float(secondNumber)));
    Store32(frame.Address(625), Load32(statistics + 92));
    // The rules of the match
    Call(ctx, base, memory_copy, frame.Address(644), statistics + 112, 612u);
    // The 16 players
    for (uint32_t i = 0; i < 16; ++i)
    {
        const uint32_t playerTo = frame.Address(1273) + i * 286;
        const uint32_t playerFrom = statistics + 1073 + i * 304;
        const uint32_t secondByte = Load8(playerFrom);
        Store8(playerTo - 1, Load8(playerFrom - 1));
        Store8(playerTo, secondByte);
        CopyBytes(playerTo + 1, playerFrom + 1, 8);
        Call(ctx, base, memory_copy, playerTo + 9, playerFrom + 15, 272u);
        const uint32_t flags = Load16(playerFrom + 299);
        Store8(playerTo + 281, Load8(playerFrom + 287));
        Store16(playerTo + 283, flags);
    }
    // The 16 teams
    for (uint32_t k = 0; k < 16; ++k)
    {
        const uint32_t teamTo = frame.Address(5866) + k * 4;
        const uint32_t teamFrom = statistics + 5938 + k * 4;
        const uint32_t score = Load16(teamFrom);
        const uint32_t teamByte = Load8(teamFrom - 1);
        Store8(teamTo - 2, Load8(teamFrom - 2));
        Store16(teamTo, score);
        Store8(teamTo - 1, teamByte);
    }
    // How the players of this match came together, and what the session knew of the consoles
    Store8(frame.Address(5940), Load8(kSessionConsoles));
    Store8(frame.Address(5941), Load8(kSessionConsoles + 1));
    // For each player: 22 bytes of the statistics, then 66 bytes about the console
    for (uint32_t n = 0, roundsFrom = statistics + 0xEFF0; n < 16; ++n, roundsFrom += 22)
    {
        const uint32_t roundsTo = frame.Address(5966) + n * 88;
        Call(ctx, base, memory_copy, roundsTo - 22, roundsFrom, 22u);
        Call(ctx, base, memory_copy, roundsTo, kSessionConsoles + 2 + n * 66, 66u);
    }
    // The details of the players, and all other tables
    Call(ctx, base, memory_copy, frame.Address(7384), statistics + 6000, 0x4180u);
    Call(ctx, base, memory_copy, frame.Address(24168), statistics + 0x58F0, 1024u);
    Call(ctx, base, memory_copy, frame.Address(25208), statistics + 0x5CF0, 1632u);
    Call(ctx, base, memory_copy, frame.Address(26856), statistics + 0x6350, 36000u);
    // Who sits at this console, and how large the picture is
    Call(ctx, base, report_note_users, frame.Address(62856));
    Call(ctx, base, report_note_screen, frame.Address(72696));
    // The size of all that follows the head
    Store32(frame.Address(72732), 0x11C00);
    // Send it
    const uint32_t result = Call(ctx, base, report_pack_and_send, 3u, frame.Address(16), 0x11C14u, kTextApplicationXHalo3Multi);
    Call(ctx, base, report_tasks_end, frame.Address(62856));
    return result;
})

// Writes the report about a mission of the campaign, and gives it to the server.
//   In:  r3 options: what was played: the options of the game
//        r4 scores: the kills and all else that points are given for, or 0 if they weren't counted
//        r5 totals: the points at the end, or 0
//   Out: r3 = what the sending gave: 1 if it is on its way
H3_REPLACE_INT(8224AEF8, report_campaign_send, {
    constexpr uint32_t kReportSize = 0x143FC, kOptionsSize = 0xF810, kScoresSize = 9272, kTotalsSize = 104, kKind = 3;
    const uint32_t options = ctx.r3.u32, scores = ctx.r4.u32, totals = ctx.r5.u32;
    GuestFrame frame(ctx, base, 82992);
    const uint32_t report = frame.Address(0), users = report + 63648;
    // A text of the report has a fixed room, and always ends with a zero
    const auto Write = [&](uint32_t at, uint32_t text, uint32_t room) {
        Call(ctx, base, csstrncpy, report + at, text, room);
        Store8(report + at + room - 1, 0);
    };
    // A part that can be missing: a byte that says whether it is there, and the part itself, or zeros
    const auto Part = [&](uint32_t at, uint32_t part, uint32_t size) {
        Store8(report + at, part != 0 ? 1 : 0);
        if (part != 0)
            Call(ctx, base, memory_copy, report + at + 4, part, size);
        else
            Call(ctx, base, memory_fill, report + at + 4, 0u, size);
    };
    // The head: what kind of report it is, and which program wrote it
    Call(ctx, base, report_campaign_make, report);
    Write(14, kTextHalo3Campaign, 32);
    Write(60, kEmptyText, 16);
    Store32(report + 76, 1);
    Store32(report + 80, 0x2E4F);  // 11855, the number of the program's version
    Write(84, kProgramVersion, 28);
    Write(112, kEmptyText, 16);
    // The mission itself
    Call(ctx, base, memory_copy, report + 144, options, kOptionsSize);
    Call(ctx, base, report_note_users, users);
    Part(73500, scores, kScoresSize);
    Part(82788, totals, kTotalsSize);
    // How the picture is shown, and at last how much of it all counts
    Call(ctx, base, report_note_screen, report + 82896);
    Store32(report + 82932, 0x143E8);
    const uint32_t result = Call(ctx, base, report_pack_and_send, kKind, report, kReportSize, kTextApplicationXHalo3Campaign);
    Call(ctx, base, report_tasks_end, users);
    return result;
})

// Writes the report about how the players for a match were found, and gives it to the server.
//   In:  r3 facts: what is known about it, 39,024 bytes
//   Out: r3 = what the sending gave: 1 if it is on its way
H3_REPLACE_INT(8224B220, report_matchmaking_send, {
    const uint32_t facts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 39232);
    Call(ctx, base, report_matchmaking_make, frame.Address(0));
    // The head that all reports have: the kind of report, whom it comes from (empty), the program's version and number
    Call(ctx, base, csstrncpy, frame.Address(14), kTextHalo3MatchQual, 32u);
    Store8(frame.Address(45), 0);
    Call(ctx, base, csstrncpy, frame.Address(60), kEmptyText, 16u);
    Store8(frame.Address(75), 0);
    Store64(frame.Address(76), uint64_t(1) << 32 | 0x2E4F);
    Call(ctx, base, csstrncpy, frame.Address(84), kProgramVersion, 28u);
    Store8(frame.Address(111), 0);
    Call(ctx, base, csstrncpy, frame.Address(112), kEmptyText, 16u);
    Store8(frame.Address(127), 0);
    // Then all the facts, as they are
    Call(ctx, base, memory_copy, frame.Address(144), facts, 0x9870u);
    Store32(frame.Address(39180), 0x9900);
    return Call(ctx, base, report_pack_and_send, 3u, frame.Address(0), 0x9911u, kTextApplicationXHalo3Qos);
})

// Writes a value of a script (yes or no) as a text.
//   In:  r4 value: the value (its highest byte counts)
//        r5 text: gets the text
//        r6 size: how many letters fit
//   Out: r3 = the text
H3_REPLACE_INT(8224C8C0, script_value_boolean_to_text, {
    const uint32_t value = ctx.r4.u32, text = ctx.r5.u32, size = ctx.r6.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store32(home + 28, value);
    // Only the first of the four bytes counts
    if (Load8(home + 28) != 0)
    {
        Call(ctx, base, csstrncpy, text, kTextTrue, size);
        Store8(text + size - 1, 0);
        return text;
    }
    Call(ctx, base, csstrncpy, text, kTextFalse, size);
    Store8(text + size - 1, 0);
    return text;
})

// Writes a value of a script (a number with a fraction) as a text.
//   In:  r4 the value
//        r5 text: gets the text
//        r6 size: how many letters fit
//   Out: r3 = how long the text is
H3_REPLACE_INT(8224C930, script_value_real_to_text, {
    const uint32_t value = ctx.r4.u32, text = ctx.r5.u32, size = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 48);
    Store32(home + 28, value);
    const double real = Real(home + 28);
    return Call(ctx, base, text_print_limited, text, size, kFractionFormat, h3::native::Whole{std::bit_cast<uint64_t>(double(real))});
})

// Writes a value of a script (a small whole number) as a text.
//   In:  r4 the value
//        r5 text: gets the text
//        r6 size: how many letters fit
//   Out: r3 = how long the text is
H3_REPLACE_INT(8224C970, script_value_short_to_text, {
    const uint32_t value = ctx.r4.u32, text = ctx.r5.u32, size = ctx.r6.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 48);
    Store32(home + 28, value);
    return Call(ctx, base, text_print_limited, text, size, kWholeNumberFormat, SignedShort(home + 28));
})

// Writes a value of a script that is one of a list of words, such as a difficulty, as a text.
//   In:  r3 type: the type of the value; 50 is the first with a list
//        r4 value: which word
//        r5 text: gets the text
//        r6 size: how many letters fit
//   Out: r3 = the text
H3_REPLACE_INT(8224CA38, script_value_choice_to_text, {
    const uint32_t type = ctx.r3.u32, value = ctx.r4.u32, text = ctx.r5.u32, size = ctx.r6.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store32(home + 28, value);
    Call(ctx, base, csstrncpy, text, Load32((Load32(kEnumTypes + ((Signed16(type) - 50) << 3))) + (SignedShort(home + 28) << 2)), size);
    Store8(text + size - 1, 0);
    return text;
})

// The script function "inspect": works out a value and writes it as a text. In the finished game nobody sees that text.
//   In:  r4 thread: the thread of the script
//        r5 isFirst: 1 on the first call: then the value has to be worked out first
//   Out: r3 = nothing of use
H3_REPLACE_INT(8224CAB8, script_inspect, {
    const uint32_t thread = ctx.r4.u32, isFirst = ctx.r5.u32;
    GuestFrame frame(ctx, base, 1072);
    const uint32_t memory = Call(ctx, base, script_thread_stack_allocate, thread, 4u, 2u, frame.Address(4));
    uint32_t answer = memory;
    // +36 of the thread is its stack; +16 where the present piece begins, whose first word is the call. Each part of a script
    // has 24 bytes {.., +4 its type, +8 the next part, .., +16 its value}
    if (memory == 0)
        return answer;
    const uint32_t threadData = TlsElement(ctx, tls::kScriptThreads, thread, 1316);
    const uint32_t stackAt = SignedShort(threadData + 16);
    const uint32_t nodes = Load32(kScriptNodes);
    const uint32_t call = Load32(stackAt + threadData + 36);
    const uint32_t nodeData = Load32(nodes + 68);
    // Work out the value
    if (True(isFirst))
    {
        Store32(frame.Address(0), 0);
        Store16(frame.Address(0), 1);
        Store16(frame.Address(2), Load16(frame.Address(4)));
        return Call(ctx, base, script_thread_evaluate, thread,
            Load32(uint32_t(uint16_t(Load32(uint32_t(uint16_t(call)) * 24 + nodeData + 16))) * 24 + nodeData + 8),
            Load32(frame.Address(0)), 0u);
    }
    const uint32_t parameter = Load32(uint32_t(uint16_t(Load32(uint32_t(uint16_t(call)) * 24 + nodeData + 16))) * 24 + nodeData + 8);
    const uint32_t offset = uint32_t(uint16_t(parameter)) * 24;
    const uint32_t node = offset + nodeData;
    // Write it as a text, by the function for its type
    if ((uint32_t(Load8(threadData + 29)) & 4) != 0 && (Load32(kScriptValueTexts + (SignedShort(node + 4) << 2))) != 0)
    {
        CallIndirect(ctx, base, Load32(kScriptValueTexts + (SignedShort(node + 4) << 2)), uint32_t(Load16(node + 4)), Load32(memory),
            frame.Address(16), 1024u);
    }
    return Call(ctx, base, hs_thread_return, thread, 0u);
})

// Deletes the variables of the scripts of a level. Those of the game itself (the first 1,262) stay.
//   In:  nothing
//   Out: r3 = nothing of use
H3_REPLACE_INT(8224CFE8, script_forget_level_values, {
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    // +41: these tables may not be used until the next level is there
    Store8(TlsSlot(ctx, tls::kTrackedScriptThreads) + 41, 0);
    Store8(TlsSlot(ctx, tls::kScriptThreads) + 41, 0);
    Store8(TlsSlot(ctx, tls::kOtherScriptThreads) + 41, 0);
    Store32(frame.Address(4), TlsSlot(ctx, tls::kHsGlobals));
    // Go through all entries of the table that are in use
    const uint32_t first = Call(ctx, base, data_iterator_next, frame.Address(4));
    Store32(frame.Address(0), first);
    if (first != 0)
    {
        while (true)
        {
            const uint32_t handle = Load32(frame.Address(8));
            if (int32_t(uint32_t(uint16_t(handle))) >= 1262)
                Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kHsGlobals), handle);
            const uint32_t next = Call(ctx, base, data_iterator_next, frame.Address(4));
            Store32(frame.Address(0), next);
            if (next == 0)
                break;
        }
    }
    const uint32_t wasReset = Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kSharedScriptGlobals));
    Store8(TlsSlot(ctx, tls::kScriptRuntime), 0);
    return wasReset;
})

// Changes a value of a script from a small whole number to yes or no.
//   In:  r3 value: the number
//   Out: r3 = 1 if it is 0, else 0
H3_REPLACE_INT(8224DE50, script_convert_short_to_boolean, {
    const uint32_t value = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    Store32(home + 20, value);
    const uint32_t number = SignedShort(home + 20);
    return FlagAsWord((number == 0 ? 1u : 0u));
})

// Changes a value of a script from a text to yes or no.
//   In:  r3 text: the text (strangely, "true" and "false" aren't looked for)
//   Out: r3 = 1 (in the highest byte) if the text has no letters, else 0
H3_REPLACE_INT(8224DE78, script_convert_text_to_boolean, {
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Count the letters
    uint32_t length = 0;
    while (Load8(text + length) != 0)
        ++length;
    // Only the first of the four bytes of a value says yes or no
    Store32(frame.Address(0), 0);
    Store8(frame.Address(0), length == 0 ? 1 : 0);
    return Load32(frame.Address(0));
})

// Changes a value of a script from one of a list of words to a number with a fraction. The first word gives 1.
//   In:  r3 value: which word
//   Out: r3 = the bits of the number
H3_REPLACE_INT(8224DEF8, script_convert_choice_to_real, {
    const uint32_t value = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    Store32(home + 20, value);
    const uint32_t which = SignedShort(home + 20);
    return RealAsWord(ToReal(which + 1));
})

// Changes a value of a script from the name of an object to a list with that one object.
//   In:  r3 value: the number of the name
//   Out: r3 = the list, or kNone
H3_REPLACE_INT(8224DF98, script_convert_object_name_to_list, {
    const uint32_t value = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store32(home + 20, value);
    const uint32_t name = SignedShort(home + 20);
    // 2048 is the number of names that a level can have
    if (int32_t(name) < 0)
        return kNone;
    if (int32_t(name) >= 2048)
        return kNone;
    // Is the object with this name in the level now?
    const uint32_t object = Load32((name << 2) + TlsSlot(ctx, tls::kNamedObjects));
    if (object == kNone)
        return kNone;
    // A new list, with this one object in it
    const uint32_t list = Call(ctx, base, object_list_new);
    if (list == kNone)
        return list;
    Call(ctx, base, object_list_link_new, list, object);
    return list;
})

// Physics library: ends an object that collects points where things touch, and gives its memory back if that is wanted.
//   In:  r3 collector: the object
//        r4 flags: bit 0: give the memory back
//   Out: r3 = the object
H3_REPLACE_INT(82252B80, physics_point_collector_destroy, {
    const uint32_t collector = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(collector, kSimplestCollectorFunctions);
    // Each thread has memory of its own for the physics
    if ((flags & 1) == 0)
        return collector;
    const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot), flags, 0u, 0u, 0u, 0u, 0u, flags & 1);
    // Kind 1: another manager looks after all memory (its function at +16); 8 bytes
    if (Load32(kPhysicsMemoryKind) == 1)
    {
        CallMethod(ctx, base, kPhysicsMemoryManager, 16, collector, 8u, 29u);
        return collector;
    }
    // Put it on the thread's own list of free pieces of this size
    if (int32_t(Load32(memory + 68)) >= int32_t(Load32(memory + 52)))
        Call(ctx, base, havok_memory_give_back, memory, 1u, 0u);
    const uint32_t firstFree = Load32(memory + 64);
    Store32(memory + 68, Load32(memory + 68) + 1);
    Store32(collector, firstFree);
    Store32(memory + 64, collector);
    return collector;
})

// Physics library: tells a joint, such as the knee of a walker, how it shall be turned.
//   In:  r3 body: the bodies of an object {.., +116 its parts, 12 bytes each}
//        r4 which: which part (upper 16 bits), which joint of it (lower 16 bits)
//        r5 the turn: three directions, 9 numbers
//   Out: r3 = where the turn stands now
// (name unconfirmed)
H3_REPLACE_INT(82253E18, physics_joint_set_turn, {
    const uint32_t body = ctx.r3.u32, which = ctx.r4.u32, turn = ctx.r5.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 64);
    Store32(home + 28, which);
    const uint32_t part = Load32(body + 116) + SignedShort(home + 28) * 12, shape = Load32(Load32(part + 8) + 12);
    // Three numbers for each direction become four
    Call(ctx, base, directions_to_physics, frame.Address(0), turn);
    // 80 bytes for each joint. +32 is the turn as four numbers (a quaternion)
    const uint32_t turnAt = Load32(shape + 24) + SignedShort(home + 30) * 80 + 32;
    Call(ctx, base, havok_quaternion_from_matrix, turnAt, frame.Address(0));
    return turnAt;
})

// Physics library: ends an object with a list, and gives its memory back if that is wanted.
//   In:  r3 the object
//        r4 flags: bit 0: give the memory back
//   Out: r3 = the object
H3_REPLACE_INT(82259D98, physics_object_delete_82259d98, {
    const uint32_t object = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, physics_object_destroy_82259e00, object);
    // +4 of every object of the library is its size (2 bytes)
    if ((flags & 1) != 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        Call(ctx, base, havok_memory_free, memory, object, uint32_t(Load16(object + 4)), 38u);
    }
    return object;
})

// Physics library: ends an object with a list (+32 the list, +40 its size), and gives the memory of the list back.
//   In:  r3 the object
//   Out: r3 = nothing of use
H3_REPLACE_INT(82259E00, physics_object_destroy_82259e00, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(object, kListObjectFunctions);
    const uint32_t sizeAndBits = Load32(object + 40);
    uint32_t last = object;
    // Bit 31: the list's memory belongs to somebody else
    if ((sizeAndBits & 0x80000000) == 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot), 0u, 0u, 0u, 0u, 0u, 0u, kLeftoverAddress);
        // 21 is the library's number for lists
        last = Call(ctx, base, havok_memory_free, memory, Load32(object + 32), sizeAndBits & 0x3FFFFFFF, 21u);
    }
    // From here on it is an object that can do nothing
    Store32(object, kFunctionsOfNothing);
    return last;
})

// Physics library: ends an object of 416 bytes, and gives its memory back if that is wanted.
//   In:  r3 the object
//        r4 flags: bit 0: give the memory back
//   Out: r3 = the object
H3_REPLACE_INT(82259E78, physics_list_48_delete, {
    const uint32_t object = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, list_48_destroy, object);
    if ((flags & 1) == 0)
        return object;
    const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
    // Kind 1: another manager looks after all memory (its function at +16)
    if (Load32(kPhysicsMemoryKind) == 1)
    {
        CallMethod(ctx, base, kPhysicsMemoryManager, 16, object, 416u, 29u);
        return object;
    }
    // Put it on the thread's own list of free pieces of this size
    if (int32_t(Load32(memory + 156)) >= int32_t(Load32(memory + 52)))
        Call(ctx, base, havok_memory_give_back, memory, 12u, 0u);
    const uint32_t firstFree = Load32(memory + 152);
    Store32(memory + 156, Load32(memory + 156) + 1);
    Store32(object, firstFree);
    Store32(memory + 152, object);
    return object;
})

// Looks for a place near a point where something has room. If there is none, it looks again twice as far away, and so on.
//   In:  r5 shape: what needs the room
//        r6 tries: how many times
//        r8 point: where to begin
//        r9 ignoredFirst: an object that doesn't count, or kNone
//        r10 ignoredSecond: another one, or kNone
//        f2 distance: how far away at first
//        r1 + 84 place: gets the place
//        r1 + 95 (byte) 1: the place must also be seen from the first one
//   Out: r3 = 1 if there is a place, else 0
// (name unconfirmed)
H3_REPLACE_INT(8225D0D8, physics_find_free_place, {
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack: the arguments that have no register any more
    const uint32_t shape = ctx.r5.u32, tries = ctx.r6.u32, point = ctx.r8.u32, ignoredFirst = ctx.r9.u32, ignoredSecond = ctx.r10.u32;
    const uint32_t place = Load32(home + 84);
    const double distance = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t found = frame.Address(40), ball = frame.Address(64), matrix = frame.Address(96);
    Call(ctx, base, havok_sphere_new, ball);
    // At least a thousandth of a unit (3 millimeters)
    const double least = Real(kThousandth);
    double radius = distance > least ? distance : least;
    // Not turned, size 1, at the point
    Call(ctx, base, memory_copy, matrix, kIdentityMatrix, 52u);
    Copy(matrix + 40, point, 12);
    if (int32_t(tries) <= 0)
        return 0;
    // Try it farther and farther away: each time twice as far
    const uint32_t isStrict = Load8(home + 95);
    const double nearest = Real(kZero), two = Real(kTwo);
    for (uint32_t i = 0; i < tries; ++i)
    {
        Store32(frame.Address(28), ignoredSecond);
        Store32(frame.Address(20), ignoredFirst);
        Store8(frame.Address(15), isStrict);
        ctx.f1.f64 = nearest;
        ctx.f2.f64 = radius;
        if (True(Call(ctx, base, shape_find_room_around, ball, kNone, shape, matrix, kZeroVector, found, frame.Address(32))))
        {
            Copy(place, found, 12);
            return 1;
        }
        radius = Single(radius * two);
    }
    return 0;
})

// Physics library: ends a shape that knows its owner, and gives its memory back if that is wanted.
//   In:  r3 the shape
//        r4 flags: bit 0: give the memory back
//   Out: r3 = the shape
H3_REPLACE_INT(8225F7F8, physics_shape_with_owner_delete, {
    const uint32_t shape = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // It gives up its hold on the owner. Whoever holds the owner last destroys it
    Call(ctx, base, havok_shape_with_owner_destroy, shape);
    if ((flags & 1) != 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        Call(ctx, base, havok_memory_free, memory, shape, uint32_t(Load16(shape + 4)), 37u);
    }
    return shape;
})

// Physics library: ends the object that looks after the world of the physics, and gives its memory back if that is wanted.
//   In:  r3 manager: the object
//        r4 flags: bit 0: give the memory back
//   Out: r3 = the object
H3_REPLACE_INT(8225FE38, physics_maintenance_delete, {
    const uint32_t manager = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The part at +16 first, then the object itself: each time its functions become simpler ones
    Store32(manager + 16, kMaintenancePartFunctions);
    Store32(manager + 16, kMaintenanceBaseFunctions);
    Store32(manager, kFunctionsOfNothing);
    // +4 of every object of the library is its size (2 bytes)
    if ((flags & 1) != 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot), flags, 0u, 0u, 0u, flags & 1,
            kFunctionsOfNothing, kMaintenanceBaseFunctions);
        Call(ctx, base, havok_memory_free, memory, manager, uint32_t(Load16(manager + 4)), 37u);
    }
    return manager;
})

// Physics library: ends a lock with a name. It leaves the list of locks, and its own list and memory are given back.
//   In:  r3 lock: the lock {.., +4 its second part, +8 the list, .., +16 how many entries and bit 31, .., +32 its place in the list of all locks}
//        r4 flags: bit 0: give the memory back
//   Out: r3 = the lock
// (name unconfirmed)
H3_REPLACE_INT(82260618, physics_named_lock_delete, {
    const uint32_t lock = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, named_lock_remove_from_list, lock + 32);
    const uint32_t sizeAndBits = Load32(lock + 16);
    // Bit 31: the list's memory belongs to somebody else
    if ((sizeAndBits & 0x80000000) == 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        Call(ctx, base, havok_memory_free, memory, Load32(lock + 8), sizeAndBits << 2, 21u);
    }
    const uint32_t secondPart = lock == 0 ? 0 : lock + 4;
    Store32(secondPart, kNamedLockPartFunctions);
    Store32(lock, kNamedLockFunctions);
    // (It isn't from the physics' memory but from the system's)
    if ((flags & 1) != 0)
    {
        const uint32_t library = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, library, 0u, lock);
    }
    return lock;
})

// Physics library: ends the border of the world, and gives its memory back if that is wanted.
//   In:  r3 the border
//        r4 flags: bit 0: give the memory back
//   Out: r3 = the border
H3_REPLACE_INT(82260748, physics_world_border_delete, {
    const uint32_t border = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, sub_8264F608, border);
    // +4 of every object of the library is its size (2 bytes)
    if ((flags & 1) != 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        Call(ctx, base, havok_memory_free, memory, border, uint32_t(Load16(border + 4)), 12u);
    }
    return border;
})

// Works out how much damage kills or breaks an object when it hits something at a speed, by its health and shield.
//   In:  r3 tag: the tag with the numbers for this
//        r4 the object
//        r6 isAbove: gets 1 if the speed is not below the limit
//        f1 the speed, as a part of the limit (1 the limit)
//   Out: f1 = the damage, as a number from 0 on
// (name unconfirmed)
H3_REPLACE_DOUBLE(82262298, collision_get_damage, {
    const uint32_t tag = ctx.r3.u32, object = ctx.r4.u32, isAbove = ctx.r6.u32;
    const double speed = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const double nothing = Real(kZero);
    const uint32_t data = Data(ctx, object);
    const double mostHealth = Real(data + 240), mostShield = Real(data + 244), health = Real(data + 248), shield = Real(data + 252);
    const bool isAboveLimit = !(speed < Real(kOne));
    Store8(isAbove, isAboveLimit ? 1 : 0);
    // The faster it is, the less may be left of health and shield: nothing at the limit, everything if it stands still. Below the limit it
    // always keeps a twentieth
    const double allTogether = Single(mostHealth + mostShield), least = Single(allTogether * Real(kTwentieth));
    const double mayBeLeft = -Single(allTogether * speed - allTogether), keeps = isAboveLimit || mayBeLeft > least ? mayBeLeft : least;
    // Has it less than that anyway?
    const double now = Single(health * mostHealth + Single(shield * mostShield));
    if (!(keeps < now))
        return nothing;
    // +36 of the tag: how much health one point of damage takes at the limit
    const double perPoint = Single(Real(TagData(tag) + 36) * speed);
    if (!(perPoint > Real(kTenThousandth)))
        return nothing;
    // (A little more above the limit, so that it surely breaks)
    const double damage = Single(Single(now - keeps) / perPoint);
    return isAboveLimit ? Single(damage + Real(kFifth)) : damage;
})

// Physics library: ends an object, and gives its memory back if that is wanted.
//   In:  r3 the object
//        r4 flags: bit 0: give the memory back
//   Out: r3 = the object
H3_REPLACE_INT(82262D08, physics_object_delete_82262d08, {
    const uint32_t object = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, sub_82625D00, object);
    // +4 of every object of the library is its size (2 bytes)
    if ((flags & 1) != 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        Call(ctx, base, havok_memory_free, memory, object, uint32_t(Load16(object + 4)), 37u);
    }
    return object;
})

// The script function "list_count_not_dead": counts the objects of a list that are not dead.
//   In:  r3 the list
//   Out: r3 = how many
H3_REPLACE_INT(82263D40, list_count_not_dead, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (list == kNone)
        return 0;
    // 12 bytes for each list {.., +8 its first link}
    const uint32_t linkAt = frame.Address(0);
    Store32(linkAt, Load32(TlsElement(ctx, tls::kObjectLists, list, 12) + 8));
    uint32_t count = 0, object = Call(ctx, base, object_list_get_next, list, linkAt), link = Load32(linkAt);
    while (object != kNone)
    {
        // Bit 4: it is dead
        if ((Load32(Data(ctx, object) + 276) & 4) == 0)
            count = Signed16(count + 1);
        if (link == kNone)
            break;
        // 12 bytes for each link {.., +4 the object, +8 the next link}
        const uint32_t links = TlsSlot(ctx, tls::kObjectListEntries), entry = Load32(links + 68) + (link & 0xFFFF) * Load32(links + 36);
        object = Load32(entry + 4);
        link = Load32(entry + 8);
    }
    return count;
})

// Players can carry three power-ups that change what they can do. Takes the newest one and copies its traits, if its time isn't over
// yet.
//   In:  r3 which: the player
//        r4 traits: gets the traits
//   Out: r3 = nothing of use
H3_REPLACE_INT(82267048, player_get_power_up_traits, {
    constexpr uint32_t kPowerUps = 3, kMultiplayer = 2;
    const uint32_t which = ctx.r3.u32, traits = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Which one is the newest? The times when they were taken; 0 for never
    const uint32_t player = TlsElement(ctx, kPlayers, which, 880), times = player + 748;
    uint32_t newest = 0, powerUp = kNone;
    for (uint32_t i = 0; i < kPowerUps; ++i)
        if (const uint32_t time = Load32(times + i * 4); int32_t(time) > int32_t(newest))
        {
            newest = time;
            powerUp = i;
        }
    if (powerUp == kNone)
        return 0;
    const uint32_t ticks = Load32(TlsSlot(ctx, kGameTime) + 12) - newest;
    const double secondsPerTick = Real(TlsSlot(ctx, kGameTime) + 8);
    // How long does it work? The rules of the match say that
    const auto IsMultiplayer = [&] { return Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer; };
    double seconds = Real(kZero);
    if (IsMultiplayer() && True(Call(ctx, base, game_engine_is_running)))
    {
        const uint32_t rules = IsMultiplayer() ? TlsSlot(ctx, kGame) + 568 : 0;
        seconds = Load8(rules + 424 + powerUp);
    }
    if (Single(double(int32_t(ticks)) * secondsPerTick) > seconds)
        return 0;
    const uint32_t powerUpTraits = frame.Address(16);
    Call(ctx, base, power_up_get_player_traits, powerUp, powerUpTraits);
    Call(ctx, base, player_traits_copy, traits, powerUpTraits, 0u);
    return 0;
})

// Sets the usual rules of Oddball: 200 points, the ball comes back after some seconds.
//   In:  r3 rules: gets the rules
//   Out: r3 = nothing of use
H3_REPLACE_INT(82268410, oddball_rules_set_usual, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // First what all kinds of matches have, then what only this one has
    const uint32_t result = Call(ctx, base, game_settings_set_usual, rules);
    Store32(rules + 432, 2);
    Store16(rules + 436, 200);  // so many points win
    Store16(rules + 438, 1);
    Store8(rules + 440, 0);
    Store8(rules + 441, 0);
    Store8(rules + 442, 0);
    Store8(rules + 443, 1);  // one ball
    Store16(rules + 444, 5);  // seconds until it is there
    Store16(rules + 446, 30);  // seconds until a lost one comes back
    SetTraitsUnchanged(rules + 448);  // whoever carries the ball
    return result;
})

// Sets the usual rules of Capture the Flag.
//   In:  r3 rules: gets the rules
//   Out: r3 = nothing of use
H3_REPLACE_INT(82268C78, ctf_rules_set_usual, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // First what all kinds of matches have, then what only this one has
    const uint32_t result = Call(ctx, base, game_settings_set_usual, rules);
    Store8(rules + kOptions, Load8(rules + kOptions) | kInTeams);
    Store8(rules + 432, 0);
    Store8(rules + 433, 1);
    Store8(rules + 434, 0);
    Store8(rules + 435, 0);
    Store16(rules + 436, 5);
    Store16(rules + 438, 0);
    Store16(rules + 440, 5);
    Store16(rules + 442, 30);  // seconds until a lost flag comes back
    SetTraitsUnchanged(rules + 444);  // whoever carries the flag
    return result;
})

// Sets the usual rules of Infection.
//   In:  r3 rules: gets the rules
//   Out: r3 = nothing of use
H3_REPLACE_INT(82269330, infection_rules_set_usual, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // First what all kinds of matches have, then what only this one has
    const uint32_t result = Call(ctx, base, game_settings_set_usual, rules);
    Store8(rules + kOptions, Load8(rules + kOptions) & ~kInTeams);
    for (uint32_t i = 432; i < 435; ++i)
        Store8(rules + i, 0);
    Store8(rules + 435, 2);
    Store16(rules + 436, 30);
    // Points for each thing that can happen: a kill gives one, two others take one away
    Store8(rules + 438, 1);
    Store8(rules + 439, 0);
    Store8(rules + 440, 0);
    Store8(rules + 441, kNone);
    Store8(rules + 442, kNone);
    Store8(rules + 443, 0);
    // The zombies, the first of them, the last man, and whoever stands in the haven
    for (uint32_t i = 0; i < 4; ++i)
        SetTraitsUnchanged(rules + 444 + i * kTraitsBytes);
    return result;
})

// Sets the usual rules of King of the Hill: 100 points.
//   In:  r3 rules: gets the rules
//   Out: r3 = nothing of use
H3_REPLACE_INT(82269E90, king_rules_set_usual, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // First what all kinds of matches have, then what only this one has
    const uint32_t result = Call(ctx, base, game_settings_set_usual, rules);
    Store32(rules + 432, 0);
    Store16(rules + 436, 100);  // so many points win
    Store8(rules + 438, 3);
    Store8(rules + 439, 1);
    Store8(rules + 440, 1);
    Store8(rules + 441, 0);
    Store8(rules + 442, 0);
    Store8(rules + 443, 0);
    SetTraitsUnchanged(rules + 444);  // whoever stands on the hill
    return result;
})

// Sets the usual rules of Territories.
//   In:  r3 rules: gets the rules
//   Out: r3 = nothing of use
H3_REPLACE_INT(8226A658, territories_rules_set_usual, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // First what all kinds of matches have, then what only this one has
    const uint32_t result = Call(ctx, base, game_settings_set_usual, rules);
    Store8(rules + kOptions, Load8(rules + kOptions) | kInTeams);
    Store16(rules + 432, 3);
    Store16(rules + 434, 0);
    Store16(rules + 436, 30);
    Store16(rules + 438, kNone);
    // Those who defend a territory, and those who attack one
    SetTraitsUnchanged(rules + 440);
    SetTraitsUnchanged(rules + 468);
    return result;
})

// Sets the rules of Territories by the lines that were chosen in the menu. A value that can't be is replaced by the usual one.
//   In:  r3 rules: gets the rules
//        r4 choices: the chosen lines
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8226A928, territories_rules_from_menu, {
    const uint32_t rules = ctx.r3.u32, choices = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, rules_read_general_part, rules, choices, 8u);
    Store8(rules + 256, Load8(rules + 256) | 1);
    // Bit 1: only one team attacks, bit 2: a territory stays with whom takes it first
    Store16(rules + 432, (Load16(rules + 432) & ~3u) | (Load32(choices + 56) & 3));
    // Who comes back when a territory is taken: 0 to 3
    const uint32_t respawn = SignedShort(choices + 60);
    Store16(rules + 434, respawn <= 3 ? respawn : 0);
    // The seconds that belong to a line of the menu. (The table is written onto the stack each time, over the last one)
    const auto SecondsOf = [&](uint32_t line, std::initializer_list<uint32_t> seconds) {
        uint32_t at = frame.Address(0);
        for (uint32_t value : seconds)
        {
            Store32(at, value);
            at += 4;
        }
        return Load32(frame.Address(0) + (Signed16(line) << 2));
    };
    // How long it takes to win a territory, usually 30
    const uint32_t capture = SecondsOf(Load16(choices + 62), {0, 5, 10, 15, 20, 30, 45, 60, 120});
    Store16(rules + 436, int16_t(capture) >= 0 && int16_t(capture) <= 120 ? capture : 30);
    // And how long the match goes on when the time is over
    const uint32_t suddenDeath = SecondsOf(Load16(choices + 64), {0, 15, 30, 60, 120, 300, kNone});
    Store16(rules + 438, int16_t(suddenDeath) >= -1 && int16_t(suddenDeath) <= 300 ? suddenDeath : kNone);
    // What the players who defend can do, and what those who attack can
    Call(ctx, base, player_traits_from_set, rules + 440, Call(ctx, base, game_engine_settings_find, Load32(choices + 68)));
    return Call(ctx, base, player_traits_from_set, rules + 468, Call(ctx, base, game_engine_settings_find, Load32(choices + 72)));
})

// Sets the usual rules of VIP: 15 points.
//   In:  r3 rules: gets the rules
//   Out: r3 = nothing of use
H3_REPLACE_INT(8226ACD8, vip_rules_set_usual, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // First what all kinds of matches have, then what only this one has
    const uint32_t result = Call(ctx, base, game_settings_set_usual, rules);
    Store8(rules + kOptions, Load8(rules + kOptions) | kInTeams);
    Store16(rules + 432, 15);  // so many points win
    Store16(rules + 434, 0);
    // Points for each thing that can happen; only one of them gives any
    for (uint32_t i = 436; i < 446; ++i)
        Store8(rules + i, 0);
    Store8(rules + 446, 1);
    Store16(rules + 448, 0);
    // The VIP, whoever is near, and the rest of the team
    for (uint32_t i = 0; i < 3; ++i)
        SetTraitsUnchanged(rules + 450 + i * kTraitsBytes);
    return result;
})

// Sets the usual rules of Juggernaut: 15 points.
//   In:  r3 rules: gets the rules
//   Out: r3 = nothing of use
H3_REPLACE_INT(8226BA10, juggernaut_rules_set_usual, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // First what all kinds of matches have, then what only this one has
    const uint32_t result = Call(ctx, base, game_settings_set_usual, rules);
    Store8(rules + kOptions, Load8(rules + kOptions) & ~kInTeams);
    Store16(rules + 432, 15);  // so many points win
    Store16(rules + 434, 0);
    // Points for each thing that can happen, and some choices
    static constexpr uint8_t kPoints[] = { 0, 0, 1, 0, 1, 0, 1, 1, 1, 1, 1, 0 };
    for (uint32_t i = 0; i < std::size(kPoints); ++i)
        Store8(rules + 436 + i, kPoints[i]);
    SetTraitsUnchanged(rules + 448);  // the juggernaut
    return result;
})

// Sets the usual rules of Assault: 3 bombs win.
//   In:  r3 rules: gets the rules
//   Out: r3 = nothing of use
H3_REPLACE_INT(8226C4C8, assault_rules_set_usual, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // First what all kinds of matches have, then what only this one has
    const uint32_t result = Call(ctx, base, game_settings_set_usual, rules);
    Store8(rules + kOptions, Load8(rules + kOptions) | kInTeams);
    Store16(rules + 432, 0);
    Store16(rules + 434, 0);
    Store16(rules + 436, 0);
    Store16(rules + 438, 1);
    Store16(rules + 440, 3);  // so many bombs win
    Store16(rules + 442, 0);
    // Seconds: until a lost bomb comes back, and how long three other things take
    Store16(rules + 444, 30);
    Store16(rules + 446, 5);
    Store16(rules + 448, 5);
    Store16(rules + 450, 5);
    // Whoever carries the bomb, and one more
    SetTraitsUnchanged(rules + 452);
    SetTraitsUnchanged(rules + 480);
    return result;
})
