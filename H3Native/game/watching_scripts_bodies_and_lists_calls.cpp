// The camera's buttons for watching somebody; answers of level scripts; pushing a body away from a place; how a flying creature moves with
// its body; and some small steps of lists, of the picture and of the sound.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__InterlockedPopEntrySList);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82089438, latched_value_get_byte);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820A4288, film_is_watched);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820CC528, named_lock_remove_from_list);
H3_GAME_FUNCTION(820E0E18, zone_contains_object);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820F64D0, material_hit_find_effects);
H3_GAME_FUNCTION(82113F00, body_get_speed_at_point);
H3_GAME_FUNCTION(82120288, players_list_new);
H3_GAME_FUNCTION(82120570, object_list_get_next);
H3_GAME_FUNCTION(82122888, effects_start_three_at_place);
H3_GAME_FUNCTION(82122958, sound_play_three_at_point);
H3_GAME_FUNCTION(8212AA90, observer_set_player);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(821BE1E0, physics_shape_touches_anything);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(82202308, director_find_next_player);
H3_GAME_FUNCTION(82211CF8, latched_value_get_real);
H3_GAME_FUNCTION(8224DAC0, script_arguments_evaluate);
H3_GAME_FUNCTION(8224DD40, script_thread_find_by_name);
H3_GAME_FUNCTION(822941D0, unit_weapon_feature_available);
H3_GAME_FUNCTION(82295040, camera_can_go_to);
H3_GAME_FUNCTION(822AA9D8, simulation_request_is_done);
H3_GAME_FUNCTION(822ACAB0, visibility_element_passes);
H3_GAME_FUNCTION(822B5D08, particle_emitter_update_profiles);
H3_GAME_FUNCTION(822B7608, beam_update_profiles);
H3_GAME_FUNCTION(82327738, unit_looks_at_point);
H3_GAME_FUNCTION(82337520, object_count_missing_markers);
H3_GAME_FUNCTION(8235B778, object_get_carried_vehicle);
H3_GAME_FUNCTION(8235E4A8, giant_get_buckle_value);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(824FADB8, ai_player_state_needs_vehicle);
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
PPC_EXTERN_FUNC(sub_8260C370);
H3_GAME_FUNCTION(82623088, havok_sphere_new);
PPC_EXTERN_FUNC(sub_826C07E0);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kFilmStep = kClipFile + 0x1057C;  // what the film that is played or stored is doing
    enum : uint32_t { kPeople = 0x1003, kCreatures = 0x1000 };  // kinds of objects, one bit each

    // The camera of a user: {functions, +4 what leads it (the way of looking) with functions of its own, .., +116 how far it is, .., +320
    // which user, +324 which player, .., +332 the wanted way, .., +340 which of the ways without a player is next}
    // The functions of what leads the camera
    enum : uint32_t { kGetWay = 0, kGetTarget = 12, kSetTarget = 16, kSetPoint = 20, kSetDirection = 24 };
    enum : uint32_t { kFollows = 0, kCircles = 1, kIsScene = 2, kIsDead = 3, kIsOwn = 6, kIsFirstPerson = 7 };  // ways of looking
    uint32_t AskWay(PPCContext& ctx, uint8_t* base, uint32_t camera, uint32_t function, auto... arguments)
    {
        const uint32_t way = camera + 4;
        return CallMethod(ctx, base, way, function, arguments...);
    }
    // Changes to another way of looking, in the time given
    uint32_t ChangeWay(PPCContext& ctx, uint8_t* base, uint32_t camera, uint32_t to, double time)
    {
        ctx.f1.f64 = time;
        return Call(ctx, base, director_set_camera, camera, to, 0u, 0u);
    }

    // Level scripts. A function that a script can use: {.., +12 how many arguments, +14 their kinds}. The answer is one word: a byte or two
    // bytes of it are at its beginning
    constexpr uint32_t kScriptFunctions = 0x8273E758;
    // Works out the arguments; 0 while they aren't ready
    uint32_t AskArguments(PPCContext& ctx, uint8_t* base, uint32_t function, uint32_t thread, uint32_t begins)
    {
        const uint32_t definition = Load32(kScriptFunctions + uint32_t(int32_t(int16_t(function))) * 4);
        return Call(ctx, base, script_arguments_evaluate, thread, uint32_t(Load16(definition + 12)), definition + 14, begins);
    }
    uint32_t Answer(PPCContext& ctx, uint8_t* base, uint32_t thread, uint32_t value) { return Call(ctx, base, hs_thread_return, thread,
        value); }
    uint32_t AsByte(uint32_t value) { return value << 24; }

    // The bodies of an object: 144 bytes for each group {.., +8 the object, +12 the node that it stands on, .., +32 the bodies' entries, 72
    // bytes each, +36 how many}
    uint32_t Group(uint32_t handle) { return Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * 144; }
    // The number at +12 if there is such an entry, else -1
    int32_t GroupNode(uint32_t group)
    {
        const int32_t node = Byte(group + 12);
        return node >= 0 && node < int32_t(Load32(group + 36)) ? node : -1;
    }
    float Flushed(float value) { return std::fpclassify(value) == FP_SUBNORMAL ? std::copysign(0.0f, value) : value; }
}

// Changes how a camera without a player of its own watches somebody, when the buttons for that are pressed: the next way of looking, from
// around or from behind, or like at a dead one.
//   In:  r3 the camera
//        r4 input: what the user does with their controller: {.., +96, +108 and +156 buttons, .., +168 and +180 parts of a stick, ..,
//          +228 to +240 what they move}
// (name unconfirmed)
H3_REPLACE_INT(82294460, camera_change_by_buttons, {
    constexpr uint32_t kViewBytes = 968, kNextWays = 0x82744610, kFar = 0x82022BA4;
    enum : uint32_t { kLeave = 96, kChange = 108, kNextWay = 156, kLookUp = 168, kLookAside = 180 };
    const uint32_t camera = ctx.r3.u32, input = ctx.r4.u32, lead = camera + 4;
    GuestFrame frame(ctx, base, 272);
    const double zero = Real(kZero), half = Real(kHalf);
    const auto Way = [&](uint32_t function, auto... arguments) { return AskWay(ctx, base, camera, function, arguments...); };
    const auto IsPressed = [&](uint32_t button) { return (Call(ctx, base, latched_value_get_byte, input + button) & 0xFF) == 1; };
    const uint32_t way = Way(kGetWay), target = Way(kGetTarget);
    bool isBusy = false;
    if (way == kIsFirstPerson && True(Call(ctx, base, film_is_watched)))
    {
        const int32_t step = int32_t(Load32(kFilmStep));
        isBusy = step > 0 && step <= 6;
    }

    uint32_t changed = 0;
    if (!isBusy && way != kIsOwn && IsPressed(kNextWay))
    {
        // The next of two ways: to follow somebody, or to look from the place where it is now
        const uint32_t view = TlsSlot(ctx, tls::kObservers) + Load32(camera + 320) * kViewBytes, before = Load8(camera + 340);
        const auto Next = [&] { return Load32(kNextWays + uint32_t(Load8(camera + 340)) * 4); };
        const uint32_t place = frame.Address(8);
        Store8(camera + 340, (before - 1) & 1);
        const uint32_t next = Next();
        Copy(place, view + 272, 12);
        // It looks like this already: then the other of the two
        if (next == way)
            Store8(camera + 340, (Load8(camera + 340) - 1) & 1);
        bool isImpossible = false;
        if (Next() == kIsScene && !True(Call(ctx, base, camera_can_go_to, place)))
        {
            // This place is outside of the level
            Call(ctx, base, menu_play_sound, 0u, kNone);
            isImpossible = true;
            Store8(camera + 340, before);
        }
        if (!isImpossible)
        {
            changed = ChangeWay(ctx, base, camera, Next(), zero);
            if (Next() == kFollows)
            {
                // Whom does it look at? A line from the camera, as far as it goes
                const uint32_t direction = frame.Address(24), hit = frame.Address(48), found = frame.Address(0);
                const uint32_t from = TlsSlot(ctx, tls::kObservers) + Load32(camera + 320) * kViewBytes + 272;
                Store16(hit + 32, kNone);
                const uint64_t flags = uint64_t(Load32(kLineTestCamera)) << 32 | (Load32(kLineTestCamera + 4) | 2);
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(direction + i, Real(from + 40 + i) * Real(kFar));
                bool hasTarget = false;
                if (True(Call(ctx, base, collision_test_vector, Whole{flags}, 0u, from, direction, kNone, kNone, kNone, hit)) &&
                    Load32(hit + 60) != kNone)
                {
                    const uint32_t entry = ObjectEntry(ctx, Load32(hit + 60));
                    if (Load8(entry + 3) == 0)
                    {
                        if (const uint32_t player = Load32(Load32(entry + 12) + 380); player != kNone)
                        {
                            Call(ctx, base, observer_set_player, camera, player);
                            Way(kSetTarget, Load32(hit + 60));
                            hasTarget = true;
                        }
                    }
                }
                if (!hasTarget)
                {
                    // Nobody there: take the next player
                    Store32(found, kNone);
                    const uint32_t player = Call(ctx, base, director_find_next_player, kNone, Load32(camera + 324), kNone, 0u, 1u, 1u, 1u,
                        found);
                    if (player != kNone)
                    {
                        Call(ctx, base, observer_set_player, camera, player);
                        Way(kSetTarget, Load32(found));
                        hasTarget = true;
                    }
                }
                if (!hasTarget)
                    Way(kSetTarget, kNone);
                Store32(camera + 332, kFollows);
            }
            else
            {
                Way(kSetTarget, kNone);
                Way(kSetPoint, place);
                Way(kSetDirection, TlsSlot(ctx, tls::kObservers) + Load32(camera + 320) * kViewBytes + 312);
                Store32(lead + 12, 5);
                Store32(lead + 8, Load32(lead + 8) | 1);
            }
        }
    }
    // Nothing more to change
    if (way == kIsFirstPerson || way == kIsOwn || True(changed))
        return ctx.r3.u32;

    // The other buttons change how the same one is watched
    const auto Watch = [&](uint32_t how, double time) {
        ChangeWay(ctx, base, camera, how, time);
        Way(kSetTarget, target);
    };
    if (IsPressed(kLeave))
    {
        if (Way(kGetWay) == kCircles)
        {
            // Back to following: only somebody who is alive
            if (target == kNone)
                return ctx.r3.u32;
            const uint32_t entry = ObjectEntry(ctx, target);
            if ((ShiftBit(uint32_t(Load8(entry + 3))) & kPeople) == 0 || ((Load32(Load32(entry + 12) + 276) >> 2) & 1) != 0)
                return ctx.r3.u32;
            Watch(kFollows, half);
            Store32(camera + 332, kFollows);
        }
        else if (Way(kGetWay) == kFollows)
        {
            Watch(kCircles, half);
            Store32(camera + 332, kCircles);
        }
        return ctx.r3.u32;
    }
    // From behind, as if the character were dead, and back
    if (IsPressed(kChange))
    {
        if (Way(kGetWay) == kIsDead)
        {
            Watch(kFollows, zero);
            Store32(camera + 332, kFollows);
        }
        else if ((Way(kGetWay) == kFollows || Way(kGetWay) == kCircles) && True(Call(ctx, base, unit_weapon_feature_available, target)))
        {
            Watch(kIsDead, zero);
            Store32(camera + 332, kIsDead);
        }
        return ctx.r3.u32;
    }
    if (Way(kGetWay) == kFollows)
    {
        // Whoever moves a stick wants to look around
        const auto IsTurned = [&](uint32_t stick) {
            Call(ctx, base, latched_value_get_real, input + stick);
            return ctx.f1.f64 != zero;
        };
        if (Real(input + 240) != zero || Real(input + 236) != zero || Real(input + 228) != zero || Real(input + 232) != zero ||
            IsTurned(kLookUp) || IsTurned(kLookAside))
        {
            Watch(kCircles, half);
            StoreFloat(lead + 24, Real(camera + 116));
            Store8(lead + 34, 1);
            Store32(camera + 332, kCircles);
        }
    }
    return ctx.r3.u32;
})

// Takes the next entry from a list that several threads share, and gives its place back.
//   In:  r3 list: {.., +48 the entries that wait, +56 the free ones}
//        r4 waits: 1 to wait until the entry's work is done
//   Out: r3 = what the entry was for, or 0 if there is none or it isn't done
// (name unconfirmed)
H3_REPLACE_INT(822AA950, waiting_entry_take, {
    const uint32_t list = ctx.r3.u32, waits = ctx.r4.u32, waiting = list + 48;
    GuestFrame frame(ctx, base, 48);
    // Take one off the list, in one step that no other thread can disturb
    const uint32_t entry = Call(ctx, base, __imp__InterlockedPopEntrySList, waiting);
    h3::native::cseries::atomics::Barrier();
    if (entry == 0)
        return 0;
    if (!True(Call(ctx, base, simulation_request_is_done, Load32(entry + 4), waits)))
    {
        // Not done: back to those that wait
        h3::native::cseries::atomics::Barrier();
        Call(ctx, base, InterlockedPushEntrySList, waiting, entry);
        return 0;
    }
    // Done: its place is free for something else
    const uint32_t work = Load32(entry + 4);
    h3::native::cseries::atomics::Barrier();
    Call(ctx, base, InterlockedPushEntrySList, list + 56, entry);
    return work;
})

// Makes a new entry in a table and lets the table's owner fill it.
//   In:  r3 owner: {.., +24 the table, .., +44 what fills an entry, with functions of its own}
//        r4 number: a number for the entry
//        r5 purpose: what it is for
//   Out: r3 = 1 if that worked
// (name unconfirmed)
H3_REPLACE_INT(822AB8E0, table_entry_make, {
    constexpr uint32_t kEntryBytes = 40, kFill = 12;
    const uint32_t owner = ctx.r3.u32, number = ctx.r4.u32, purpose = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t handle = Call(ctx, base, datum_new, Load32(owner + 24));
    // The table is full
    if (handle == kNone)
        return 0;
    const uint32_t entry = Load32(Load32(owner + 24) + 68) + (handle & 0xFFFF) * kEntryBytes;
    Store32(entry + 4, number);
    const uint32_t filler = Load32(owner + 44);
    const uint32_t result = CallMethod(ctx, base, filler, kFill, purpose, entry + 8, entry + 12);
    // If not, the entry is given back
    if (!True(result))
        Call(ctx, base, datum_delete, Load32(owner + 24), handle);
    return result;
})

// The same as the function that it calls; it is only another way to it.
//   In:  r3 and r4, which go on as they are
// (name unconfirmed)
H3_REPLACE_INT(822ACB90, table_entry_show, {
    return Call(ctx, base, visibility_element_passes);
})

// Marks where something has hit, and draws a number of lines there: the longer the push, the stronger.
//   In:  r3 the hit {.., +44 its direction, +56 the push}; r4 {.., +12 what is drawn}; r5 the place {.., +12 where, +24 the direction, ..,
//        +36 a number} or 0; r6 for whom
// (name unconfirmed)
H3_REPLACE_INT(822B3C50, hit_show_marks, {
    constexpr uint32_t kMarkKind = 0x827832DC, kMostMarks = 10;
    const uint32_t hit = ctx.r3.u32, what = ctx.r4.u32, place = ctx.r5.u32, viewer = ctx.r6.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t direction = frame.Address(16), marks = frame.Address(32);
    Call(ctx, base, cluster_reference_from_point, direction, hit + 44);
    if (place == 0)
        return ctx.r3.u32;
    // How long the push is, less a half, but from 0 to 1
    const double x = Real(hit + 56), y = Real(hit + 60), z = Real(hit + 64);
    const double push = Single(Single(std::sqrt(Single(std::fma(z, z, Single(std::fma(x, x, Single(y * y))))))) - Real(kHalf));
    double strength = Real(kZero);
    if (push > Real(kZero))
        strength = push < Real(kOne) ? push : Real(kOne);
    // The ninth argument goes onto the stack
    Store32(frame.Address(4), marks);
    Call(ctx, base, material_hit_find_effects, 0u, place, Load32(what + 12), uint32_t(Load16(kMarkKind)), uint32_t(Load16(place + 36)), 1u,
        kMostMarks, viewer);
    Call(ctx, base, effects_start_three_at_place, marks, place, place + 12, place + 24, direction, 0u);
    ctx.f1.f64 = strength;
    return Call(ctx, base, sound_play_three_at_point, marks, place, place + 12, place + 24, direction, kNone);
})

// The same as the function that it calls; it is only another way to it.
// (name unconfirmed)
H3_REPLACE_INT(822B5D00, sound_place_show_first, {
    return Call(ctx, base, particle_emitter_update_profiles);
})

// The same for the second kind.
// (name unconfirmed)
H3_REPLACE_INT(822B7600, sound_place_show_second, {
    return Call(ctx, base, beam_update_profiles);
})

// Copies one corner of a particle's shape to where the graphics chip reads it, sorted by kinds of numbers.
//   In:  r3 the corners, 32 bytes each {place, 3 numbers, +12 where on the picture, 2 numbers, +20 the direction, packed into 32 bits}; r4
//        which of them; r5 where in the list: its how manieth; r6 the list {places, 5 of them, +36 .., +60 directions, +96 numbers of the
//        corners}
//   Out: r3 = where the place was put
// (name unconfirmed)
H3_REPLACE_INT(822B7BA8, corner_copy_to_list, {
    constexpr uint32_t kUnpack = 0x82000F50;  // 1/511, 1/1023 and 1/1023
    const uint32_t from = ctx.r3.u32 + ctx.r4.u32 * 32, which = ctx.r5.u32, list = ctx.r6.u32;
    const uint32_t place = list + which * 12, picture = list + which * 8 + 36, direction = list + 60 + which * 12;
    Store32(list + (which + 24) * 4, ctx.r4.u32);
    Copy(place, from, 12);
    // Three numbers with a sign: 10, 11 and 11 bits
    const uint32_t packed = Load32(from + 20);
    const int32_t parts[3] = {int32_t(packed << 22) >> 22, int32_t(packed << 11) >> 21, int32_t(packed) >> 21};
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(direction + i * 4, float(parts[i]) * float(Real(kUnpack + i * 4)));
    Copy(picture, from + 12, 8);
    // Others may read it only when all of it is there
    h3::native::cseries::atomics::Barrier();
    return place;
})

// Does somebody of a list of objects see a place or an object? (For level scripts)
//   In:  r3 the list or -1; r4 the object to be seen or -1; f1 how wide they see, in degrees
//   Out: r3 = 1 if yes
// (name unconfirmed)
H3_REPLACE_INT(822BA420, list_can_see_object, {
    constexpr uint32_t kDegree = 0x82024FD4;  // 0.017453292
    const uint32_t list = ctx.r3.u32, seen = ctx.r4.u32;
    const double angle = ctx.f1.f64;
    if (list == kNone)
        return 0;
    GuestFrame frame(ctx, base, 80);
    const uint32_t nextAt = frame.Address(0), place = frame.Address(8);
    // The list {.., +8 its first entry}; an entry {.., +4 an object, +8 the next entry}
    Store32(nextAt, Load32(TlsElement(ctx, tls::kObjectLists, list, 12) + 8));
    uint32_t object = Call(ctx, base, object_list_get_next, list, nextAt);
    uint32_t next = Load32(nextAt);
    while (object != kNone)
    {
        if (Call(ctx, base, object_try_and_get_and_verify_type, object, uint32_t(kPeople)) != 0 && seen != kNone)
        {
            // Somebody is seen by their head, a thing by its middle
            if (Call(ctx, base, object_try_and_get_and_verify_type, seen, uint32_t(kPeople)) == 0)
                Copy(place, Data(ctx, seen) + 32, 12);
            else
                Call(ctx, base, object_get_head_position, seen, place);
            ctx.f1.f64 = Single(angle * Real(kDegree));
            if (True(Call(ctx, base, unit_looks_at_point, object, place)))
                return 1;
        }
        if (next == kNone)
            break;
        const uint32_t entries = TlsSlot(ctx, tls::kObjectListEntries);
        const uint32_t entry = Load32(entries + 68) + (next & 0xFFFF) * Load32(entries + 36);
        next = Load32(entry + 8);
        object = Load32(entry + 4);
    }
    return 0;
})

// For level scripts: is the script with this name still to do its work?
//   In:  r3 which function; r4 the thread; r5 1 when it begins
// (name unconfirmed)
H3_REPLACE_INT(822BC580, script_answer_script_waits, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = AskArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return ctx.r3.u32;
    constexpr uint32_t kThreadBytes = 1316;
    const uint32_t found = Call(ctx, base, script_thread_find_by_name, Load32(arguments));
    // +8 of a thread is when it goes on; -1 for never
    const bool waits = found != kNone && Load32(TlsElement(ctx, tls::kScriptThreads, found, kThreadBytes) + 8) == kNone;
    return Answer(ctx, base, thread, AsByte(waits ? 1 : 0));
})

// For level scripts: gives the list of all players.
//   In:  r4 the thread
// (name unconfirmed)
H3_REPLACE_INT(822BC630, script_answer_players, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t players = Call(ctx, base, players_list_new);
    return Answer(ctx, base, thread, players);
})

// For level scripts: is this object inside this trigger volume?
//   In:  r3 which function; r4 the thread; r5 1 when it begins
// (name unconfirmed)
H3_REPLACE_INT(822BC888, script_answer_object_is_inside, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = AskArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return ctx.r3.u32;
    const uint32_t isInside = Call(ctx, base, zone_contains_object, uint32_t(int32_t(Short(arguments))), Load32(arguments + 4));
    return Answer(ctx, base, thread, AsByte(isInside));
})

// For level scripts: a number of an object that is a device, such as how far a door is open; 0 for everything else.
//   In:  r3 which function; r4 the thread; r5 1 when it begins
// (name unconfirmed)
H3_REPLACE_INT(822BDD60, script_answer_device_number, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = AskArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return ctx.r3.u32;
    const uint32_t object = Load32(arguments), number = frame.Address(0);
    ctx.f1.f64 = Real(kZero);
    if (object != kNone && (ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))) & kCreatures) != 0)
        Call(ctx, base, giant_get_buckle_value, object);
    // The answer is the number's 32 bits
    StoreFloat(number, ctx.f1.f64);
    return Answer(ctx, base, thread, Load32(number));
})

// For level scripts: does a count for two objects give more than 0?
//   In:  r3 which function; r4 the thread; r5 1 when it begins
// (name unconfirmed)
H3_REPLACE_INT(822BEC88, script_answer_count_is_positive, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = AskArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return ctx.r3.u32;
    const int32_t count = int16_t(Call(ctx, base, object_count_missing_markers, Load32(arguments), Load32(arguments + 4)));
    return Answer(ctx, base, thread, AsByte(count > 0 ? 1 : 0));
})

// For level scripts: which object is in one of the places of another, such as a seat.
//   In:  r3 which function; r4 the thread; r5 1 when it begins
// (name unconfirmed)
H3_REPLACE_INT(822C21D8, script_answer_object_in_place, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = AskArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return ctx.r3.u32;
    const uint32_t object = Call(ctx, base, object_get_carried_vehicle, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, object);
})

// For level scripts: is one of the four players with a body doing what the function that it asks looks for?
//   In:  r4 thread: the script's thread
// (name unconfirmed)
H3_REPLACE_INT(822C7788, script_answer_any_player_does, {
    constexpr uint32_t kStateBytes = 44, kUsers = 4;
    const uint32_t thread = ctx.r4.u32, states = TlsSlot(ctx, tls::kAiPlayerStates);
    GuestFrame frame(ctx, base, 32);
    uint32_t does = 0;
    for (uint32_t user = 0; user < kUsers && !True(does); ++user)
    {
        const uint32_t player = Load32(states + user * kStateBytes);
        // Each user at this console who has a player with a body
        if (player != kNone && Load32(TlsElement(ctx, kPlayers, player, 880) + 40) != kNone)
            does = Call(ctx, base, ai_player_state_needs_vehicle, user);
    }
    return Answer(ctx, base, thread, AsByte(does));
})

// For level scripts: gives a number that the game keeps in one place.
//   In:  r4 the thread
// (name unconfirmed)
H3_REPLACE_INT(822D52D0, script_answer_kept_number, {
    return Answer(ctx, base, ctx.r4.u32, Load32(kZoneSet));
})

// The step of a body that stands or slides: how fast it goes on, together with the thing that it stands on, how it slows down, and
// whether it is stuck in something.
//   In:  r3 what is kept from tick to tick {.., +12 1 if it slides, .., +14 for how many ticks it has moved, +15 stood, +16 been stuck, ..,
//        +18 how thin it was made, .., +20 where the thing below was}; r4 what comes out {bits, .., +12 the speed}; r5 the body {.., +8 its
//        shapes, +12 bits, .., +20 the thing below or -1, +24 its group of bodies, .., +36 what it collides with, .., +192 may it be made
//        thinner, +193 is it as it should be, .., +248 its place, +260 where it looks, .., +308 the speed, .., +340 the wanted direction,
//        .., +352 how fast it may change, +356 the same when it is new}
// (name unconfirmed)
H3_REPLACE_INT(822DEA38, body_step_on_ground, {
    constexpr uint32_t kFalling = 0x820334A8, kSlowing = 0x820242D8, kSomeSpeed = 0x82000A6C, kWalking = 0x82000A10;
    constexpr uint32_t kThin = 0x8275DD10, kLittle = 0x8203AA78, kLeast = 0x8205871C, kMost = 0x82022838;
    constexpr int32_t kMostTicks = 254;
    const uint32_t kept = ctx.r3.u32, result = ctx.r4.u32, body = ctx.r5.u32;
    GuestFrame frame(ctx, base, 400);
    const uint32_t place = frame.Address(0), search = frame.Address(0);
    const uint32_t group = Group(Load32(body + 24)), speed = result + 12;
    const double zero = Real(kZero), one = Real(kOne);
    const auto Count = [](uint32_t at) {
        const int32_t count = int32_t(Load8(at)) + 1;
        Store8(at, uint32_t(count < kMostTicks ? count : kMostTicks));
    };
    const auto SumOfSquares = [](uint32_t at) {
        const double x = Real(at), y = Real(at + 4), z = Real(at + 8);
        return Single(std::fma(z, z, Single(std::fma(x, x, Single(y * y)))));
    };
    Copy(speed, body + 308, 12);

    // How far has the thing below moved since the last tick?
    bool isCarried = false;
    double carried[3] = {0, 0, 0};
    if (const uint32_t below = Load32(body + 20); below == kNone)
        Copy(kept + 20, kZeroVector, 12);
    else if (const uint32_t itsGroup = Load32(Data(ctx, below) + 160); itsGroup != kNone)
    {
        const uint32_t other = Group(itsGroup);
        if (const int32_t node = GroupNode(other); node != -1)
        {
            Call(ctx, base, body_get_speed_at_point, other, uint32_t(node), place, body + 248);
            // Not in the first tick, when the old place isn't known
            isCarried = SumOfSquares(kept + 20) > zero;
            for (uint32_t i = 0; i < 3; ++i)
                carried[i] = Single(Real(place + i * 4) - Real(kept + 20 + i * 4));
            Copy(kept + 20, place, 12);
        }
    }

    const double tick = Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8);
    if (Load8(kept + 12) != 0 && (Real(speed + 8) < Real(kFalling) || Real(body + 316) < Real(kFalling)))
    {
        // Sliding: it loses the same speed in each tick until it stands
        const double x = Real(speed), y = Real(speed + 4), loss = Single(tick * Real(kSlowing));
        const double now = Single(std::sqrt(Single(std::fma(x, x, Single(y * y)))));
        const double left = now > loss ? Single(one - Single(loss / now)) : zero;
        StoreFloat(speed, now > loss ? Single(x * left) : zero);
        StoreFloat(speed + 4, now > loss ? Single(y * left) : zero);
    }
    if (SumOfSquares(body + 340) > Real(kSomeSpeed))
    {
        // It wants to go somewhere: the direction is the one in which it looks, and the speed changes only so much in a tick
        Store32(result, Load32(result));
        const double ahead = Real(body + 340), aside = Real(body + 344), lookX = Real(body + 260), lookY = Real(body + 264);
        const uint32_t isNew = Load32(body + 12) & 4;
        double x = Single(Single(std::fma(lookX, ahead, -Single(lookY * aside))) - Real(body + 308));
        double y = Single(Single(std::fma(aside, lookX, Single(lookY * ahead))) - Real(body + 312));
        const double change = Single(std::sqrt(Single(std::fma(y, y, Single(x * x)))));
        if (const double most = Single(tick * Real(body + (isNew != 0 ? 356 : 352))); change > most)
        {
            const double part = Single(most / change);
            x = Single(part * x);
            y = Single(part * y);
        }
        if (isNew == 0)
        {
            const double newX = Single(x + Real(speed)), newY = Single(Real(speed + 4) + y);
            StoreFloat(speed, newX);
            StoreFloat(speed + 4, newY);
        }
    }

    // Count for how long it has moved or stood
    if ((Load32(body + 12) & 2) == 0 && !(SumOfSquares(speed) < Real(kWalking)))
    {
        Store8(kept + 14, 0);
        Count(kept + 15);
    }
    else
    {
        Count(kept + 14);
        Store8(kept + 15, 0);
    }

    // Where it doesn't fit, the thinner shapes are tried: the thinnest one with room is taken
    if (Load8(body + 193) == 0)
    {
        if (Load8(body + 192) != 0 && Load8(kept + 18) < 2)
        {
            constexpr uint32_t kShapes = 3, kShapeBytes = 112;
            const uint32_t ball = frame.Address(160), where = frame.Address(32);
            const double thin = Real(kThin), less = Single(thin + Real(kLittle));
            uint32_t fits = kNone;
            for (uint32_t i = Load8(kept + 18) + 1u; i < kShapes; ++i)
            {
                const uint32_t shape = Load32(Load32(body + 8) + 36) + i * kShapeBytes;
                const double smaller = Single(Real(shape + 48) - less);
                ctx.f1.f64 = smaller > thin ? smaller : thin;
                Call(ctx, base, havok_sphere_new, ball);
                // {how large, 3 directions, a place}: not turned, at the middle of this shape
                for (uint32_t k = 0; k < 10; ++k)
                    StoreFloat(where + k * 4, k == 0 || k == 1 || k == 5 || k == 9 ? one : zero);
                for (uint32_t k = 0; k < 3; ++k)
                {
                    const float sum = Flushed(float(Real(body + 248 + k * 4))) + Flushed(float(Real(shape + 96 + k * 4)));
                    StoreFloat(where + 40 + k * 4, Flushed(sum));
                }
                if (!True(Call(ctx, base, physics_shape_touches_anything, ball, Load32(body + 24), where, Load32(body + 36))))
                    fits = i;
            }
            if (fits != kNone)
            {
                Store8(kept + 18, fits);
                Call(ctx, base, object_restart_body, Load32(group + 8), 0u);
            }
        }
    }
    else
        Store8(kept + 18, 0);

    // Does it touch anything other than what it stands on?
    const auto BeginSearch = [&](uint32_t object) {
        Store16(search + 8, 0);
        Store16(search + 10, kNone);
        Store8(search, 0);
        Store32(search + 4, object);
        Call(ctx, base, object_contact_iterator_next, search);
        return True(Call(ctx, base, object_contact_iterator_is_valid, search));
    };
    const uint32_t object = Load32(group + 8);
    bool isAlone = false;
    if (BeginSearch(object))
    {
        const int32_t node = GroupNode(group);
        bool touchesOther = false;
        for (bool goesOn = BeginSearch(object); goesOn; goesOn = True(Call(ctx, base, object_contact_iterator_is_valid, search)))
        {
            // What the search is at: which body of the group, and which of the things that it touches, 68 bytes each
            const uint32_t entries = Load32(Group(Load32(Data(ctx, Load32(search + 4)) + 160)) + 32);
            const uint32_t touched = Load32(entries + uint32_t(Short(search + 8)) * 72) + uint32_t(Short(search + 10)) * 68;
            if (Load32(touched + 16) != kNone && Load32(touched + 20) != Load32(body + 20))
            {
                touchesOther = true;
                break;
            }
            Call(ctx, base, object_contact_iterator_next, search);
        }
        isAlone = !touchesOther && node != -1;
    }
    if (isAlone)
    {
        // It hangs in the air if it doesn't move, not even as fast as it would fall
        const double least = Real(kLeast), most = Real(kMost);
        const auto IsOutside = [&](double value, double low) { return value < low || value > most; };
        if (!IsOutside(Real(speed), least) && !IsOutside(Real(speed + 4), least))
        {
            const double falling = Single(-Real(TlsSlot(ctx, tls::kPhysicsConstants)) - most);
            if (!IsOutside(Real(speed + 8), falling))
                Count(kept + 16);
        }
    }
    else
        Store8(kept + 16, 0);
    if (isCarried)
    {
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(speed + i * 4, Real(speed + i * 4) + carried[i]);
    }
    return ctx.r3.u32;
})

// Ends an object of the physics library that has a table inside.
//   In:  r3 object: {functions, .., +2624 the table}
//        r4 bits: bit 0: free its memory too
//   Out: r3 = object
// (name unconfirmed)
H3_REPLACE_INT(822E00F0, physics_filter_end, {
    constexpr uint32_t kFunctions = 0x82002110, kFreeFunction = 0x827244E4;
    const uint32_t object = ctx.r3.u32, bits = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // While it ends it is only what it was built on
    Store32(object, kFunctions);
    Call(ctx, base, named_lock_remove_from_list, object + 2624);
    Call(ctx, base, sub_8260C370, object);
    if ((bits & 1) != 0)
        CallIndirect(ctx, base, Load32(kFreeFunction), object);
    return object;
})

// Lets the sound's decoder turn one piece with six channels into the numbers that are played.
//   In:  r3 the decoder {.., +12 its settings, +16 what works, or 0}; r4 the piece
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(822F7F38, sound_decode_six_channels, {
    constexpr uint32_t kChannels = 6, kSamples = 256, kChannelBytes = 20;
    const uint32_t decoder = ctx.r3.u32, piece = ctx.r4.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t buffer = frame.Address(152), none = frame.Address(16), channels = frame.Address(32);
    Call(ctx, base, sub_826C07E0, piece, buffer);
    const uint32_t worker = Load32(decoder + 16);
    if (worker == 0)
        return 0;
    // For each channel {where its numbers are, 1, 0, 0, 0}: 256 of them, one channel after the other
    const uint32_t numbers = Load32(buffer + 8);
    for (uint32_t i = 0; i < kChannels; ++i)
    {
        const uint32_t channel = channels + i * kChannelBytes;
        Store32(channel, numbers + i * kSamples * 4);
        Store32(channel + 4, 1);
        for (uint32_t k = 8; k < kChannelBytes; k += 4)
            Store32(channel + k, 0);
    }
    Store32(none, 0);
    Store32(frame.Address(4), 0);  // the ninth argument
    const uint32_t settings = Load32(decoder + 12);
    CallIndirect(ctx, base, Load32(kSoundEffectsDecode), worker, settings, kSamples, channels, settings, kSamples, none, channels);
    return 0;
})
