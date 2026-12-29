// Functions for scripts that make and delete placed objects or do damage, for recorded characters, and for lists in the game's settings.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace matches = h3::native::matches;  // the game's own names of texts for multiplayer matches

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820AC230, marker_volume_contains_point);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820F1820, object_involves_player);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82112918, objects_collect_garbage_now);
H3_GAME_FUNCTION(821C00D8, shape_wrap_single);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(82233D30, effect_start_at_hit);
H3_GAME_FUNCTION(82266A50, player_traits_copy);
H3_GAME_FUNCTION(822BAA90, placed_objects_make_folder);
H3_GAME_FUNCTION(822BAE68, folder_objects_may_go);
H3_GAME_FUNCTION(822BB498, object_teleport_to_flag);
H3_GAME_FUNCTION(822BC0E8, multiplayer_globals_get_game_engine_settings);
H3_GAME_FUNCTION(822E08B8, multiplayer_globals_get_universal);
H3_GAME_FUNCTION(823010C0, recorded_move_unpack);
H3_GAME_FUNCTION(8231C860, named_object_make);
H3_GAME_FUNCTION(8231FDA0, placed_object_make);
H3_GAME_FUNCTION(82336BC0, damage_area);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
PPC_EXTERN_FUNC(sub_8260CC38);  // hkSymmetricAgent_hkBvAgent__vf23_helper
H3_GAME_FUNCTION(8261FE00, shape_list_measure);  // hkListShape__vf6_helper
H3_GAME_FUNCTION(826203C8, shape_list_begin);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace actions = h3::native::actions;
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
    constexpr uint32_t kFunctions0119C = 0x8200119C;  // the functions of a kind of object
    constexpr uint32_t kFunctions01284 = 0x82001284;  // the functions of a kind of object
    constexpr uint32_t kFunctions015A8 = 0x820015A8;  // the functions of a kind of object
    constexpr uint32_t kFunctions0165C = 0x8200165C;  // the functions of a kind of object
    constexpr uint32_t kNoOwner = 0x82029720;  // the owner of damage that nobody did (three numbers)
    constexpr uint32_t kUp = 0x8203AAE4;  // a direction that points straight up
    constexpr uint32_t kFunctions3C36C = 0x8203C36C;  // the functions of a kind of object
    // the text "Statistics are disabled, please enable them in hkbase/config/hkConfigM"
    constexpr uint32_t kTextStatisticsAreDisabledPlease = 0x82041A10;
    constexpr uint32_t kEventActions = 0x8273FE50;  // what to do for each kind of recorded event

    // Which kind of tag is it? Four letters. The list of tags has 8 bytes for each, first the number of its group; a group has 16 bytes
    constexpr uint32_t kIsEffect = 0x65666665, kIsDamage = 0x6A707421;  // "effe" and "jpt!"
    uint32_t KindOfTag(uint32_t tag)
    {
        const uint32_t group = SignedShort(Load32(kTagAddresses) + Signed16(tag) * 8);
        return Load32(Load32(Load32(kTagTable) + 4) + group * 16);
    }

    // Damage that nobody does, at one place and into one direction. It is described at `damage` {its tag, .., +8 who does it, .., +32 the room
    // of the level, +36 the place, +48 where it comes from, +60 the direction, .., +84 how strong, .., +108 the direction, .., +128 the material}
    uint32_t DoDamageAt(PPCContext& ctx, uint8_t* base, uint32_t damage, uint32_t tag, uint32_t place, uint32_t direction)
    {
        Store16(damage + 128, kNone);
        Call(ctx, base, object_placement_data_initialize, damage, tag);
        StoreFloat(damage + 84, Real(kOne));
        Copy(damage + 8, kNoOwner, 12);
        Call(ctx, base, cluster_reference_from_point, damage + 32, place);
        for (const uint32_t at : {36u, 48u})
            Copy(damage + at, place, 12);
        for (const uint32_t at : {60u, 108u})
            Copy(damage + at, direction, 12);
        return Call(ctx, base, damage_area, damage, kNone, kNone);
    }

    // Looks for a name in one of the lists of the settings for multiplayer games {how many, +4 where they are}. Each entry begins with its name.
    // Gives the number of the entry, or NONE; and at entryAt where it is
    uint32_t FindByName(PPCContext& ctx, uint8_t* base, uint32_t name, uint32_t list, uint32_t entrySize, uint32_t* entryAt = nullptr)
    {
        const uint32_t universal = name != kNone && name != 0 ? Call(ctx, base, multiplayer_globals_get_universal) : 0;
        if (universal == 0)
            return kNone;
        const int32_t count = int32_t(Load32(universal + list));
        for (int32_t i = 0; i < count; ++i)
            if (const uint32_t entry = Load32(universal + list + 4) + uint32_t(i) * entrySize; Load32(entry) == name)
            {
                if (entryAt != nullptr)
                    *entryAt = entry;
                return Signed16(uint32_t(i));
            }
        return kNone;
    }

    // Does this kind of damage to an object, at the place where it is. A description of damage {.., +32 the room, +36 the place, +48 where it
    // comes from, .., +128 the material}
    uint32_t DamageWhereItIs(PPCContext& ctx, uint8_t* base, uint32_t damage, uint32_t kind, uint32_t object)
    {
        Store16(damage + 128, kNone);
        Call(ctx, base, object_placement_data_initialize, damage, kind);
        Call(ctx, base, object_get_origin, object, damage + 36);
        Copy(damage + 48, damage + 36, 12);
        Call(ctx, base, cluster_reference_from_point, damage + 32, damage + 36);
        return Call(ctx, base, object_cause_damage, damage, object, kNone, kNone, kNone, 0u);
    }
    // The lists of the level with things that lie in folders: where in the level the list is, and how many bytes each thing has. The list of the
    // tags that can be used for them lies 12 bytes behind each list
    struct PlacedKind
    {
        uint32_t list, bytes;
    };
    constexpr PlacedKind kPlacedKinds[] = {
        {1512, 176},  // crates
        {188, 180},   // scenery
        {212, 116},   // living things
        {236, 168},   // vehicles
        {260, 140},   // equipment
        {284, 168},   // weapons
        {320, 112},   // machines
        {344, 96},    // terminals
        {368, 100},   // controls
        {392, 112},   // sounds
        {416, 132},   // giants
        {440, 84},    // effects
        {464, 140},   // volumes of light
    };
}

// Plays a recorded event: the character's body turns into another direction.
//   In:  r3 state: the character's state: +40
//        r4 the event: +4 the new direction
//        r5 readAt: where the reading stands; moves on by 16 bytes
//   Out: r3 as it was
H3_REPLACE_INT(822B9F40, recorded_event_set_facing, {
    const uint32_t state = ctx.r3.u32, event = ctx.r4.u32, readAt = ctx.r5.u32;
    // The three numbers of the direction
    Store32(state + 40, Load32(event + 4));
    Store32(state + 44, Load32(event + 8));
    Store32(state + 48, Load32(event + 12));
    // This kind of event has 16 bytes: its number and time, then the direction
    Store32(readAt, Load32(readAt) + 16);
    return ctx.r3.u32;
})

// Plays a recorded event: the character aims into another direction.
//   In:  r3 state: the character's state: +52
//        r4 the event: +4 the new direction
//        r5 readAt: where the reading stands; moves on by 16 bytes
//   Out: r3 as it was
H3_REPLACE_INT(822B9F70, recorded_event_set_aiming, {
    const uint32_t state = ctx.r3.u32, event = ctx.r4.u32, readAt = ctx.r5.u32;
    // The three numbers of the direction
    Store32(state + 52, Load32(event + 4));
    Store32(state + 56, Load32(event + 8));
    Store32(state + 60, Load32(event + 12));
    // This kind of event has 16 bytes: its number and time, then the direction
    Store32(readAt, Load32(readAt) + 16);
    return ctx.r3.u32;
})

// Plays a recorded event: the character looks into another direction.
//   In:  r3 state: the character's state: +64
//        r4 the event: +4 the new direction
//        r5 readAt: where the reading stands; moves on by 16 bytes
//   Out: r3 as it was
H3_REPLACE_INT(822B9FA0, recorded_event_set_looking, {
    const uint32_t state = ctx.r3.u32, event = ctx.r4.u32, readAt = ctx.r5.u32;
    // The three numbers of the direction
    Store32(state + 64, Load32(event + 4));
    Store32(state + 68, Load32(event + 8));
    Store32(state + 72, Load32(event + 12));
    // This kind of event has 16 bytes: its number and time, then the direction
    Store32(readAt, Load32(readAt) + 16);
    return ctx.r3.u32;
})

// Plays a recorded event in which two or three of the character's directions become the same. The new one is written as two angles.
//   In:  r3 state: the character's state: +40 body, +52 weapon, +64 head
//        r4 the event: its number says which direction stays (21 body, 20 weapon, 19 head), +4 the angles
//        r5 readAt: where the reading stands; moves on by 12 bytes
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B9FD0, recorded_event_set_directions_by_angles, {
    const uint32_t state = ctx.r3.u32, event = ctx.r4.u32, readAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Two angles become a direction
    const uint32_t leftover = Call(ctx, base, vector3d_from_angles, frame.Address(0), event + 4);
    const uint32_t y = Load32(frame.Address(4));
    const uint32_t x = Load32(frame.Address(0));
    const uint32_t z = Load32(frame.Address(8));
    // The body, unless only weapon and head change
    if (Load16(event) != 21)
    {
        Store32(state + 40, x);
        Store32(state + 44, y);
        Store32(state + 48, z);
    }
    // The weapon
    if (Load16(event) != 20)
    {
        Store32(state + 52, x);
        Store32(state + 56, y);
        Store32(state + 60, z);
    }
    // The head
    if (Load16(event) != 19)
    {
        Store32(state + 64, x);
        Store32(state + 68, y);
        Store32(state + 72, z);
    }
    // Only 12 bytes, because two angles are shorter than a direction
    Store32(readAt, Load32(readAt) + 12);
    return leftover;
})

// Plays a recorded event in which two or three of the character's directions become the same.
//   In:  r3 state: the character's state: +40 body, +52 weapon, +64 head
//        r4 the event: its number says which direction stays (14 body, 13 weapon, 12 head), +4 the new direction
//        r5 readAt: where the reading stands; moves on by 16 bytes
//   Out: r3 as it was
H3_REPLACE_INT(822BA068, recorded_event_set_directions, {
    const uint32_t state = ctx.r3.u32, event = ctx.r4.u32, readAt = ctx.r5.u32;
    // The body, unless only weapon and head change
    if (Load16(event) != 14)
    {
        Store32(state + 40, Load32(event + 4));
        Store32(state + 44, Load32(event + 8));
        Store32(state + 48, Load32(event + 12));
    }
    // The weapon
    if (Load16(event) != 13)
    {
        Store32(state + 52, Load32(event + 4));
        Store32(state + 56, Load32(event + 8));
        Store32(state + 60, Load32(event + 12));
    }
    // The head
    if (Load16(event) != 12)
    {
        Store32(state + 64, Load32(event + 4));
        Store32(state + 68, Load32(event + 8));
        Store32(state + 72, Load32(event + 12));
    }
    Store32(readAt, Load32(readAt) + 16);
    return ctx.r3.u32;
})

// Begins to play recorded moves of the kind in which every event takes a multiple of 4 bytes: reads the character's first state.
//   In:  r4 state: the character's state
//        r5 readAt: where the reading stands
//        r6 level: how much was recorded: 1 or more groups of numbers
//   Out: r3 = what the called function gives
// (name unconfirmed)
H3_REPLACE_INT(822BA100, recorded_moves_begin_large, {
    const uint32_t state = ctx.r4.u32, readAt = ctx.r5.u32, level = ctx.r6.u32;
    return Call(ctx, base, recorded_move_unpack, state, readAt, level);
})

// Plays the recorded events whose time has come, for the kind of recording in which every event begins with its number and its time (16
// bits each).
//   In:  r4 state: the character's state
//        r5 waitsAt: how many steps have passed since the last event
//        r6 readAt: where the reading stands
//   Out: r3 = 0 if the end of the recording is reached, otherwise 1
H3_REPLACE_INT(822BA110, recorded_moves_play_step_large, {
    constexpr uint32_t kEnd = 1;
    const uint32_t state = ctx.r4.u32, waitsAt = ctx.r5.u32, readAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // An event {(2 bytes) its number, (2 bytes) how many steps after the one before it, what else it needs}
    uint32_t event = Load32(readAt);
    while (int32_t(Load32(waitsAt)) >= int32_t(Load16(event + 2)) && Load16(event) != kEnd)
    {
        // Each kind of event has a function of its own, which goes on in the recording; those without one only take up 4 bytes
        if (const uint32_t play = Load32(kEventActions + uint32_t(Short(event)) * 4); play != 0)
            CallIndirect(ctx, base, play, state, event, readAt);
        else
            Store32(readAt, event + 4);
        // Is it time for the next one, too?
        Store32(waitsAt, Load32(waitsAt) - Load16(event + 2));
        event = Load32(readAt);
    }
    return Load16(event) != kEnd || Load32(waitsAt) != Load16(event + 2) ? 1 : 0;
})

// Puts every player who is not inside a certain space of the level at one of the level's flags. Scripts use it to bring a group
// together.
//   In:  r3 volume: the number of the space (a "trigger volume")
//        r4 flag: the number of the flag
//   Out: r3 = always kNone or a leftover
H3_REPLACE_INT(822BA1D8, volume_teleport_players_not_inside, {
    const uint32_t volume = ctx.r3.u32, flag = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const auto Next = [&](uint32_t handle) {
        const uint32_t index = Call(ctx, base, data_next_index, TlsSlot(ctx, kPlayers), (handle + 1) & 0xFFFF);
        if (index == kNone)
            return kNone;
        // The handle of a player: the salt from the table, then the number
        const uint32_t players = TlsSlot(ctx, kPlayers);
        return uint32_t(Load16(Load32(players + 36) * index + Load32(players + 68))) << 16 | index;
    };
    for (uint32_t handle = Call(ctx, base, data_next_handle, TlsSlot(ctx, kPlayers), kNone); handle != kNone; handle = Next(handle))
    {
        // Players without a body are dead or waiting
        const uint32_t player = TlsElement(ctx, kPlayers, handle, 880), body = Load32(player + 40);
        if (body != kNone && !True(Call(ctx, base, marker_volume_contains_point, Signed16(volume), Data(ctx, body) + 32)))
            Call(ctx, base, object_teleport_to_flag, Load32(player + 40), flag);
    }
    return ctx.r3.u32;
})

// Makes one of the objects that the level names.
//   In:  r3 name: the number of the object's name, or -1
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822BA9B8, object_create, {
    const uint32_t name = ctx.r3.u32;
    if (int16_t(name) == -1)
        return name;
    return Call(ctx, base, named_object_make, name, 0u, 0u);
})

// Does nothing.
//   Out: r3 as it was
H3_REPLACE_INT(822BA9D0, unused_function_822ba9d0, {
    return ctx.r3.u32;
})

// Makes one more of an object that the level names, even if it is there already.
//   In:  r3 name: the number of the object's name, or -1
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822BA9D8, object_create_clone, {
    const uint32_t name = ctx.r3.u32;
    if (int16_t(name) == -1)
        return name;
    return Call(ctx, base, named_object_make, name, 1u, 0u);
})

// Does nothing.
//   Out: r3 as it was
H3_REPLACE_INT(822BA9F0, unused_function_822ba9f0, {
    return ctx.r3.u32;
})

// Makes the objects of one kind that lie in one folder of the level's editor, except for those that are there already.
//   In:  r3 folder: the number of the folder
//        r4 placements: the list of placed objects of this kind: how many, and where they are
//        r5 palette: the list of what can be placed
//        r6 size: the size of an entry in bytes
//   Out: r3 = a leftover
H3_REPLACE_INT(822BAA90, placed_objects_make_folder, {
    constexpr uint32_t kKind = 62, kFolder = 66;                 // of a placed object
    constexpr uint32_t kFirstOfKind = 147, kObjectsMade = 161;   // in the table of what was made: words
    const uint32_t folder = ctx.r3.u32, placements = ctx.r4.u32, palette = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t answer = folder;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(placements)); i = Signed16(i + 1))
    {
        const uint32_t entry = Load32(placements + 4) + i * size;
        if (SignedShort(entry + kFolder) != folder)
            continue;
        // The table says where each kind begins, and then which object was made from which placement
        const uint32_t kind = Signed8(Load8(entry + kKind)), table = TlsSlot(ctx, tls::kObjectGlobals);
        const uint32_t firstOfKind = Load32(table + (kFirstOfKind + kind) * 4);
        if (firstOfKind != kNone && Load32(table + (kObjectsMade + firstOfKind + i) * 4) != kNone)
            continue;  // it is there already
        Call(ctx, base, objects_collect_garbage_now);
        answer = Call(ctx, base, placed_object_make, Signed8(Load8(entry + kKind)), i, entry, palette, kNone, 1u, 0u, 0u);
    }
    return answer;
})

// Makes all objects that lie in one folder of the level's editor.
//   In:  r3 folder: the number of the folder
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822BAB68, object_create_folder, {
    const uint32_t folder = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (folder == kNone)
        return folder;
    const uint32_t scenario = Load32(kScenario);
    uint32_t last = 0;
    for (const PlacedKind& kind : kPlacedKinds)
        // Each sort of object (bipeds, vehicles, weapons, ..) has a list of its own in the level
        last = Call(ctx, base, placed_objects_make_folder, folder, scenario + kind.list, scenario + kind.list + 12, kind.bytes);
    return last;
})

// Deletes all objects of certain kinds, but no players and nothing that belongs to them.
//   In:  r3 kinds: one bit for each kind of object; 0 = all
//   Out: r3 = always 0
H3_REPLACE_INT(822BAD20, objects_delete_all_of_kinds, {
    constexpr uint32_t kVehicles = 2, kIteratorIsValid = 0x86868686;
    const uint32_t kinds = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const auto Holder = [&](uint32_t object) { return Load32(Data(ctx, object) + 16); };
    // Vehicles too: first the players have to leave them
    if ((kinds & kVehicles) != 0)
    {
        const uint32_t current = frame.Address(0), players = frame.Address(4);  // goes through all players {the table, +4 and +8 where it is}
        Store32(players + 8, kNone);
        Store32(players + 4, kNone);
        Store32(players, TlsSlot(ctx, kPlayers));
        while (true)
        {
            const uint32_t player = Call(ctx, base, data_iterator_next, players);
            Store32(current, player);
            if (player == 0)
                break;
            const uint32_t body = Load32(player + 40);
            if (body != kNone && Holder(body) != kNone)
                Call(ctx, base, unit_begin_plain_task, body, actions::kVehicleExitImmediate);
        }
    }
    // Go through all objects {the object's data, +4 which kinds, .., +20 the object's handle, +24 a mark that this is in use}
    const uint32_t objects = frame.Address(0);
    Store32(objects, 0);
    Store32(objects + 24, kIteratorIsValid);
    Store32(objects + 4, kinds != 0 ? kinds : kNone);
    Store32(objects + 8, 0);
    Store32(objects + 12, 0);
    Store32(objects + 16, 0);
    Store32(objects + 20, kNone);
    while (True(Call(ctx, base, object_iterator_next, objects)))
    {
        // One that is attached to another one goes with that
        if (Load32(Load32(objects) + 16) != kNone)
            continue;
        const uint32_t object = Load32(objects + 20);
        if (!True(Call(ctx, base, object_involves_player, object)))
            Call(ctx, base, object_delete, object);
    }
    return ctx.r3.u32;
})

// Deletes all objects that lie in one folder of the level's editor.
//   In:  r3 folder: the number of the folder
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822BB050, object_destroy_folder, {
    const uint32_t folder = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (folder == kNone)
        return folder;
    const uint32_t scenario = Load32(kScenario);
    uint32_t last = 0;
    for (const PlacedKind& kind : kPlacedKinds)
        // Each sort of object (bipeds, vehicles, weapons, ..) has a list of its own in the level
        last = Call(ctx, base, folder_objects_may_go, folder, scenario + kind.list, 0u, kind.bytes);
    return last;
})

// Starts an effect, or does damage, at one of the level's flags (marked places).
//   In:  r3 effect: the effect ("effe") or the kind of damage ("jpt!")
//        r4 flag: the number of the flag
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822BB5C8, effect_new, {
    const uint32_t effect = ctx.r3.u32, flag = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    if (effect == kNone || int16_t(flag) == -1)
        return effect;
    // The level's marked places: 28 bytes each {.., +8 the place, +20 two angles}
    const uint32_t itsFlag = Load32(Load32(kScenario) + 1076) + Signed16(flag) * 28, place = itsFlag + 8;
    const uint32_t kind = KindOfTag(effect), direction = frame.Address(8);
    const uint32_t answer = Call(ctx, base, vector3d_from_angles, direction, itsFlag + 20);
    if (kind == kIsEffect)
        return Call(ctx, base, effect_start_at_hit, effect, place, direction, kUp, 1u, 1u, 0u, 0u);
    return kind == kIsDamage ? DoDamageAt(ctx, base, frame.Address(32), effect, place, direction) : answer;
})

// Starts an effect, or does damage, at one of the points that the level's characters use.
//   In:  r3 effect: the effect ("effe") or the kind of damage ("jpt!")
//        r4 the point: its set in the upper half, its number in the lower half
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822BB750, effect_new_at_ai_point, {
    const uint32_t effect = ctx.r3.u32, point = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t isValid = Call(ctx, base, cs_point_reference_valid, point);
    if (!True(isValid))
        return isValid;
    // The sets of points of the level, 52 bytes each {.., +36 the points}, and the points, 60 bytes each {.., +32 the place, which may be
    // given against something that moves, .., +52 two angles}
    const uint32_t sets = Load32(Load32(Load32(kScenario) + 1064) + 4);
    const uint32_t itsPoint = Load32(sets + (point >> 16) * 52 + 36) + (point & 0xFFFF) * 60;
    const uint32_t kind = KindOfTag(effect), place = frame.Address(0), direction = frame.Address(16);
    Call(ctx, base, vector3d_from_angles, direction, itsPoint + 52);
    const uint32_t answer = Call(ctx, base, ai_point_get_world_position, itsPoint + 32, place);
    if (kind == kIsEffect)
    {
        Store32(frame.Address(12), effect);
        return Call(ctx, base, effect_start_at_hit, effect, place, direction, kUp, 1u, 1u, 0u, 0u);
    }
    return kind == kIsDamage ? DoDamageAt(ctx, base, frame.Address(32), effect, place, direction) : answer;
})

// Does damage at one of the level's flags (marked places). It does nothing on a console that only follows the one that leads the game,
// because that one tells it about the damage.
//   In:  r3 damage: the kind of damage ("jpt!")
//        r4 flag: the number of the flag
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822BBAB0, damage_new, {
    const uint32_t damage = ctx.r3.u32, flag = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient || damage == kNone || KindOfTag(damage) != kIsDamage)
        return damage;
    // The level's flags, 28 bytes each {.., +8 the place, ..}
    constexpr uint32_t kFlagBytes = 28;
    const uint32_t place = Load32(Load32(kScenario) + 1076) + Signed16(flag) * kFlagBytes + 8;
    // The description of the damage, as in DamageWhereItIs
    const uint32_t description = frame.Address(0);
    Store16(description + 128, kNone);
    Call(ctx, base, object_placement_data_initialize, description, damage);
    Copy(description + 48, place, 12);
    Copy(description + 36, place, 12);
    Call(ctx, base, cluster_reference_from_point, description + 32, place);
    return Call(ctx, base, damage_area, description, kNone, kNone);
})

// Does damage to an object. It does nothing on a console that only follows the one that leads the game.
//   In:  r3 damage: the kind of damage ("jpt!")
//        r4 the object
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822BBC98, damage_object_effect, {
    const uint32_t damage = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient || object == kNone || damage == kNone || KindOfTag(damage) != kIsDamage)
        return damage;
    return DamageWhereItIs(ctx, base, frame.Address(0), damage, object);
})

// Takes a certain amount of health from one part of an object. It does nothing while a saved film is played.
//   In:  r3 the object
//        r4 regionName: the name of the part
//        f1 amount: how much
//   Out: r3 = a leftover
H3_REPLACE_INT(822BBE88, damage_object, {
    const uint32_t object = ctx.r3.u32, regionName = ctx.r4.u32;
    const double amount = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return object;
    // The game's usual kind of damage for scripts (+84)
    const uint32_t damages = Load32(Load32(kGameGlobalsTag) + 372);
    if (Load32(damages + 84) == kNone || object == kNone)
        return object;
    const uint32_t modelTag = Load32(TagData(Load32(Data(ctx, object))) + 64);
    if (modelTag == kNone)
        return object;
    // Look for the part by its name: +124 how many the model has, +128 where they are, 20 bytes each
    const uint32_t model = TagData(modelTag);
    const int32_t regions = int32_t(Load32(model + 124));
    for (int32_t region = 0; region < regions; ++region)
    {
        if (Load32(Load32(model + 128) + uint32_t(region) * 20) != regionName)
            continue;
        // The damage {.., +32 the room, +36 the place, +48 where it comes from, .., +92 how much, .., +128 the material}: where the object is
        const uint32_t damage = frame.Address(0), place = damage + 36;
        Store16(damage + 128, kNone);
        Call(ctx, base, object_placement_data_initialize, damage, Load32(damages + 84));
        Call(ctx, base, object_get_origin, object, place);
        StoreFloat(damage + 92, amount);
        Copy(damage + 48, place, 12);
        Call(ctx, base, cluster_reference_from_point, damage + 32, place);
        return Call(ctx, base, object_cause_damage, damage, object, kNone, kNone, Signed16(uint32_t(region)), 0u);
    }
    return object;
})

// Does damage to all players who are alive. It does nothing on a console that only follows the one that leads the game.
//   In:  r3 damage: the kind of damage ("jpt!")
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(822BBFF8, damage_players, {
    const uint32_t damage = ctx.r3.u32;
    GuestFrame frame(ctx, base, 208);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return damage;
    // A search through the players: {the player, +4 the table, +8 its handle, +12 its number}
    const uint32_t search = frame.Address(0);
    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    Store32(search + 4, TlsSlot(ctx, kPlayers));
    while (True(Call(ctx, base, iterator_next_skipping_unowned, search)))
    {
        // +40 is the player's body, or kNone while they wait to come back
        const uint32_t body = Load32(Load32(search) + 40);
        if (body != kNone)
            DamageWhereItIs(ctx, base, frame.Address(16), damage, body);
    }
    return ctx.r3.u32;
})

// Looks for a set of rules (a "game engine setting") by its name.
//   In:  r3 the name
//   Out: r3 = its entry (64 bytes), or 0
H3_REPLACE_INT(822BC148, game_engine_settings_find, {
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t settings = Call(ctx, base, multiplayer_globals_get_game_engine_settings);
    if (settings == 0)
        return 0;
    // {.., +4 how many sets of rules, +8 where they are}; each begins with its name
    constexpr uint32_t kSetBytes = 64;
    const uint32_t count = Load32(settings + 4), sets = Load32(settings + 8);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); i++)
        if (Load32(sets + i * kSetBytes) == name)
            return sets + i * kSetBytes;
    return 0;
})

// Makes the shapes in loaded data usable for the physics library: sets their tables of functions, and puts them together in one list.
//   In:  r3 data: the loaded data: +84 not 0 if it has shapes, +88 the shapes
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822DE828, crate_shapes_connect, {
    // The list {(a shape of its own), .., +16 more functions, .., +24 its entries, .., +80 how many shapes, .., +112 the shapes, +752 the entries}
    constexpr uint32_t kCount = 80, kShapes = 112, kEntries = 752, kShapeSize = 160, kEntrySize = 16;
    const uint32_t data = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load32(data + 84) == 0)
        return data;
    const uint32_t list = Load32(data + 88), shapes = list + kShapes, entries = list + kEntries;
    const auto Count = [&] { return int32_t(Load32(list + kCount)); };
    // Each shape is a ball that several points share {its functions, +4 and +6 (16 bits each) who holds it, +8, +12 its kind}
    for (int32_t i = 0; i < Count(); ++i)
    {
        const uint32_t shape = shapes + uint32_t(i) * kShapeSize;
        Store32(shape + 12, 16);
        Store32(shape, kFunctions3C36C);
        Store16(shape + 6, 128);
        Store32(shape + 8, 0);
        Store16(shape + 4, 0);
    }
    if (Count() <= 0)
        return data;
    // One entry for each shape, and each shape notes its number
    for (int32_t i = 0; i < Count(); ++i)
    {
        const uint32_t shape = shapes + uint32_t(i) * kShapeSize, entry = entries + uint32_t(i) * kEntrySize;
        Store32(entry, shape);
        Store32(entry + 4, 0);
        Store32(shape + 8, uint32_t(i + 1));
    }
    // The list itself is a shape, too
    Call(ctx, base, shape_list_begin, list);
    Store16(list + 6, 128);
    Store32(list + 8, 0);
    Store16(list + 4, 0);
    Store32(list + 24, entries);
    Store32(list, kFunctions01284);
    Store32(list + 16, kFunctions0119C);
    return Call(ctx, base, shape_list_measure, list);
})

// Makes three kinds of shapes in loaded data usable for the physics library: sets their tables of functions and their numbers.
//   In:  r3 data: the loaded data: +32, +44 and +56 the three lists
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822DF710, shapes_connect_all, {
    const uint32_t data = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // One list {how many, +4 where they are}. In each entry the shape begins at +32 {its functions, .., +12 its kind}. Some have a second
    // shape at +64, which only lies around the first one
    const auto Connect = [&](uint32_t list, uint32_t entrySize, uint32_t functions, uint32_t kind, bool isWrapped) {
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list)); ++i)
        {
            const uint32_t shape = Load32(list + 4) + i * entrySize + 32, around = shape + 32;
            if (shape != 0)
            {
                Store32(shape + 12, kind);
                Store32(shape, functions);
                Store16(shape + 6, 128);
                Store32(shape + 8, 0);
                Store16(shape + 4, 0);
            }
            if (isWrapped && around != 0)
                Call(ctx, base, shape_wrap_single, around, 0u, 0u, shape);
        }
    };
    Connect(data + 32, 112, kFunctions0165C, 3, true);
    Connect(data + 44, 96, kFunctions015A8, 7, false);
    Connect(data + 56, 112, kFunctions0165C, 3, true);
    return ctx.r3.u32;
})

// Takes several pieces of memory of the same size. If one can't be had, all others are given back.
//   In:  r3 store: the store of memory
//        r4 to: where the addresses go
//        r5 count: how many pieces
//        r6 size: how large each one is
//   Out: r3 = the last piece if all went well, else a leftover
H3_REPLACE_INT(822DFCE8, library_memory_take_several, {
    constexpr uint32_t kTake = 12, kGiveBack = 16;  // two functions in the store's list
    const uint32_t store = ctx.r3.u32, to = ctx.r4.u32, count = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    for (int32_t i = 0; i < int32_t(count); ++i)
    {
        const uint32_t piece = CallMethod(ctx, base, store, kTake, size, 0u);
        Store32(to + uint32_t(i) * 4, piece);
        if (piece != 0)
            continue;
        // No more memory: give the others back, the last one first
        while (--i >= 0)
        {
            CallMethod(ctx, base, store, kGiveBack, Load32(to + uint32_t(i) * 4), size, 0u);
            Store32(to + uint32_t(i) * 4, 0);
        }
        break;
    }
    return ctx.r3.u32;
})

// Writes the text "Statistics are disabled", in place of a table about the memory.
//   In:  r4 output: where the text goes
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822E0548, library_memory_statistics_refuse, {
    const uint32_t output = ctx.r4.u32;
    return Call(ctx, base, sub_8260CC38, output, kTextStatisticsAreDisabledPlease);
})

// Looks for a weapon by its name in the list of weapons that can be chosen for a multiplayer game.
//   In:  r3 the name
//   Out: r3 = the weapon's data, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822E0908, multiplayer_random_weapon_find, {
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t entry = 0;  // {the name, .., +20 the weapon}
    FindByName(ctx, base, name, 104, 24, &entry);
    return entry != 0 ? Load32(entry + 20) : kNone;
})

// Chooses one of the weapons for a multiplayer game by chance. Each weapon has a number that says how often it should be chosen.
//   Out: r3 = the weapon's data, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822E0990, multiplayer_random_weapon_choose, {
    constexpr uint32_t kChoiceSize = 24, kChance = 4, kWeapon = 20;  // a weapon to choose from
    ppc::FlushModeOff flushModeOff(ctx);
    // From the settings of the whole game to those for multiplayer {.., +104 how many weapons, +108 the weapons}
    const uint32_t globals = Load32(kGameGlobalsTag);
    const uint32_t definition = globals != 0 ? TagData(Load32(globals + 416)) : 0;
    const uint32_t settings = definition != 0 && int32_t(Load32(definition)) > 0 ? Load32(definition + 4) : 0;
    if (settings == 0)
        return kNone;
    const uint32_t count = Load32(settings + 104);
    const auto Choice = [&](uint32_t i) { return Load32(settings + 108) + i * kChoiceSize; };
    const double zero = Real(kZero);

    // Add all the chances. One below 0 doesn't count
    double sum = zero;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        if (const double chance = Real(Choice(i) + kChance); chance > zero)
            sum = Single(chance + sum);
    if (!(sum > zero))
        return kNone;
    // A place somewhere in this sum: which weapon is there?
    const double wanted = Single(NextRandomUnit(TlsSlot(ctx, kRandomSeed)) * sum);
    double before = zero;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        if (const double chance = Real(Choice(i) + kChance); chance > zero)
        {
            const double after = Single(chance + before);
            if (!(before > wanted) && !(wanted > after))
                return Load32(Choice(i) + kWeapon);
            before = after;
        }
    return kNone;
})

// Looks for a vehicle by its name in the list of vehicles that can be chosen for a multiplayer game.
//   In:  r3 the name
//   Out: r3 = the vehicle's data, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822E0B68, multiplayer_random_vehicle_find, {
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t entry = 0;  // {the name, .., +16 the vehicle}
    FindByName(ctx, base, name, 116, 20, &entry);
    return entry != 0 ? Load32(entry + 16) : kNone;
})

// Looks for a set of weapons by its name.
//   In:  r3 the name; 40003 (hexadecimal) stands for "as the map says"
//   Out: r3 = its number, or kNone; FFFFFFFE for "as the map says"
// (name unconfirmed)
H3_REPLACE_INT(822E0BF0, multiplayer_weapon_set_find, {
    constexpr uint32_t kAsTheMapSays = 0xFFFFFFFE;
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    return name == matches::kRandom ? kAsTheMapSays : FindByName(ctx, base, name, 140, 16);
})

// Looks for a set of vehicles by its name.
//   In:  r3 the name
//   Out: r3 = its number, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822E0D18, multiplayer_vehicle_set_find, {
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    return FindByName(ctx, base, name, 152, 16);
})

// Gives the special abilities that a player gets from one of the three things to pick up in a multiplayer game. They are empty in all
// other games.
//   In:  r3 powerUp: 0 the red one, 1 the blue one, 2 the yellow one
//        r4 traits: where the abilities go (28 bytes)
//   Out: r3 = a leftover
H3_REPLACE_INT(822E0E18, power_up_get_player_traits, {
    constexpr uint32_t kTraitsSize = 28, kPowerUps = 3, kAsTheyAre = 0xFE;
    constexpr uint32_t kMultiplayer = 2, kRules = 568, kOfPowerUps = 340;  // a kind of game; in the game's globals; in the rules
    const uint32_t powerUp = ctx.r3.u32, traits = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Abilities that change nothing are 0; for the two weapons that a player has at first it is -2
    SetToZero(traits, kTraitsSize);
    Store8(traits + 10, kAsTheyAre);
    Store8(traits + 11, kAsTheyAre);
    // Only the rules of a match say what each power-up does
    const uint32_t game = TlsSlot(ctx, kGame);
    if (Load32(game + 16) != kMultiplayer || !True(Call(ctx, base, game_engine_is_running)) || powerUp >= kPowerUps)
        return ctx.r3.u32;
    const uint32_t rules = Load32(game + 16) == kMultiplayer ? game + kRules : 0;
    return Call(ctx, base, player_traits_copy, traits, rules + kOfPowerUps + powerUp * kTraitsSize, 0u);
})
