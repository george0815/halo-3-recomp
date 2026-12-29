// Functions for the time of the game, for players (joining, leaving, what they can do with things around them, beginning a level), for
// saved films, and for memory that one thread writes and another reads.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace actions = h3::native::actions;  // the things that a character can do
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(8208BFE0, game_is_begun);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A2C8, object_find_seat_value);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CD60, game_state_heap_mapped_unlocked);
H3_GAME_FUNCTION(8209F098, ray_intersects_sphere);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(820A1698, player_can_swap_weapon_with);
H3_GAME_FUNCTION(820A1AD0, object_is_upended);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820D6290, objects_note_player_gone);
H3_GAME_FUNCTION(820D8058, unit_set_aiming_and_looking);
H3_GAME_FUNCTION(820D9470, unit_choose_next_weapon);
H3_GAME_FUNCTION(820D9CC8, player_can_reach_seat);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820EFCB8, weapon_is_support_or_must_be_readied);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82117FF8, zone_set_state_needs_switch);
H3_GAME_FUNCTION(82119EA0, player_get_representation);
H3_GAME_FUNCTION(82130598, unit_get_first_other_weapon);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821A18D0, kept_memory_get_level_checksum);
H3_GAME_FUNCTION(821A1948, level_checksum_is_same);
H3_GAME_FUNCTION(821AD930, file_exists);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821AEE60, folder_make_all);
H3_GAME_FUNCTION(821B8C30, game_is_playback_not_3);
H3_GAME_FUNCTION(821D5488, buffer_end_use);
H3_GAME_FUNCTION(821D5B30, buffer_queue_end_reading);
H3_GAME_FUNCTION(821D62A0, work_finish);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821D7400, game_time_write_begin);
H3_GAME_FUNCTION(821D7CC0, controllers_give_to_players);
H3_GAME_FUNCTION(821D7FD8, player_set_look);
H3_GAME_FUNCTION(821D8198, player_color_object);
H3_GAME_FUNCTION(821D82B8, player_begin);
H3_GAME_FUNCTION(821D91D0, player_set_unit);
H3_GAME_FUNCTION(821D9BD8, player_get_model_tags);
H3_GAME_FUNCTION(821DA0B8, player_move_to_player);
H3_GAME_FUNCTION(821DA4A0, player_move_next_to);
H3_GAME_FUNCTION(821DA9A0, player_arrive);
H3_GAME_FUNCTION(821DC448, scenario_find_zone_switch);
H3_GAME_FUNCTION(821DC610, zone_switches_lead_to_same_set);
H3_GAME_FUNCTION(821DD280, player_get_value_of_thing_to_use);
H3_GAME_FUNCTION(821DD388, player_offer_action);
H3_GAME_FUNCTION(821DDD78, reference_object_is_type);
H3_GAME_FUNCTION(821DE180, player_put_weapon_down);
H3_GAME_FUNCTION(821DF410, weapon_make_from_last_level);
H3_GAME_FUNCTION(821DF760, forge_player_let_go);
H3_GAME_FUNCTION(821E0978, players_globals_write_begin);
H3_GAME_FUNCTION(821E2E00, film_state_clear);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EC680, data_new_at_index);
H3_GAME_FUNCTION(821ECAC8, matrix_get_angles);
H3_GAME_FUNCTION(821EDEF8, stream_buffers_make);
H3_GAME_FUNCTION(821EDFF0, stream_buffers_dispose);
H3_GAME_FUNCTION(821EE078, stream_open);
H3_GAME_FUNCTION(821EE278, stream_close);
H3_GAME_FUNCTION(821EEAD0, stream_finish_reading);
H3_GAME_FUNCTION(821F71D8, player_mapping_clear);
H3_GAME_FUNCTION(821F7290, player_set_local_place);
H3_GAME_FUNCTION(821F7370, player_mapping_set_controller);
H3_GAME_FUNCTION(821F7568, controller_set_player);
H3_GAME_FUNCTION(821F7648, player_mapping_forget_player);
H3_GAME_FUNCTION(821F7890, player_mapping_take_state);
H3_GAME_FUNCTION(822197A0, argument_list_initialize);
H3_GAME_FUNCTION(8226D5E0, forge_let_go_of_index);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(8226DE28, forge_player_change_mode);
H3_GAME_FUNCTION(822731D8, player_find_hidden_body);
H3_GAME_FUNCTION(82276CC0, engine_player_was_added);
H3_GAME_FUNCTION(82276FE8, engine_player_leaves);
H3_GAME_FUNCTION(82277148, engine_player_was_added_later);
H3_GAME_FUNCTION(82277308, engine_player_was_removed);
H3_GAME_FUNCTION(822773E0, engine_players_swap_points);
H3_GAME_FUNCTION(822774C0, engine_players_swap);
H3_GAME_FUNCTION(822775C8, engine_player_changes_team);
H3_GAME_FUNCTION(822776F0, engine_player_changed_team);
H3_GAME_FUNCTION(8227AEA0, spawn_place_has_room);
H3_GAME_FUNCTION(8227B018, player_choose_spawn_point);
H3_GAME_FUNCTION(8227B970, spawn_point_get_place);
H3_GAME_FUNCTION(8227EB80, film_streams_clear);
H3_GAME_FUNCTION(8227ED00, film_file_finish);
H3_GAME_FUNCTION(8227F4D0, film_buffers_allocate);
H3_GAME_FUNCTION(8227F8C0, downloaded_file_get);
H3_GAME_FUNCTION(8227FF48, film_states_clear);
H3_GAME_FUNCTION(82281610, film_clip_forget);
H3_GAME_FUNCTION(82281B00, film_clip_fill_block);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(82328378, unit_can_take_equipment);
H3_GAME_FUNCTION(823287F0, unit_empty_hands);
H3_GAME_FUNCTION(82328908, unit_give_weapon);
H3_GAME_FUNCTION(82329008, unit_draw_weapon);
H3_GAME_FUNCTION(82329390, unit_get_ways_to_take_weapon);
H3_GAME_FUNCTION(82336950, object_break_completely);
H3_GAME_FUNCTION(823477E8, melee_choose_target);
H3_GAME_FUNCTION(82351C40, object_get_spawn_place);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82359118, device_can_be_used);
H3_GAME_FUNCTION(8235A378, player_begin_aim_effect);
H3_GAME_FUNCTION(8239FAA0, simulation_player_added);
H3_GAME_FUNCTION(8239FB18, simulation_player_removed);
H3_GAME_FUNCTION(823A94C8, object_player_is_here_on_client);
H3_GAME_FUNCTION(823AB8D0, player_tell_picked_up_equipment);
H3_GAME_FUNCTION(823AC110, player_tell_weapon_pickup);
H3_GAME_FUNCTION(823AC1A0, network_ask_weapon_pick_up);
H3_GAME_FUNCTION(823AC280, network_ask_weapon_drop);
H3_GAME_FUNCTION(823AC9D8, object_ask_for_refresh);
H3_GAME_FUNCTION(8247A720, chud_show_pickup_text);
H3_GAME_FUNCTION(824FAC30, ai_player_states_initialize);
H3_GAME_FUNCTION(824FACC0, ai_player_state_add);
H3_GAME_FUNCTION(82581930, XFlushUtilityDrive);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F5B0, game_wcsncmp);  // wcsncmp
H3_GAME_FUNCTION(8259F738, XEnableScreenSaver);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::cseries::vectors::ReadVector;
    using h3::native::cseries::vectors::Vector;
    using h3::native::cseries::vectors::WriteVector;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

        // The list of players: 16 entries {.., +4 bits, .., +16 since when they are gone, .., +26 (2 bytes) which console they sit at, .., +40 their
        // character, or kNone while they are dead, +44 the one of the life before, .., +80 how they look, .., +312 their team, .., +352 the look that
        // they want}
        constexpr uint32_t kPlayerSize = 880, kPlayerBits = 4, kPlayerConsole = 26, kPlayerUnit = 40, kPlayerOldUnit = 44;
        constexpr uint32_t kPlayerLook = 80, kPlayerWishedLook = 352, kPlayerTeam = 312;
        constexpr uint32_t kHasLeft = 1 << 1, kWasThereAtBegin = 1 << 3, kMustWait = 1 << 13;  // bits of a player

        // How a player looks: 272 bytes {.., +1 three colors, +4 which kind of body, .., +6 their symbol .., +14 their armor, .., +200 the name, ..,
        // +232 the team, ..}
        constexpr uint32_t kLookSize = 272, kLookName = 200, kLookTeam = 232;

        constexpr uint32_t kCharacterType = 0, kVehicleType = 1;  // types of objects
        constexpr uint32_t kCampaign = 1, kMainMenu = 3;          // kinds of a game (kGame, +16)

        // Does this console only take part in a match, while another one decides?
        bool IsClient(const PPCContext& ctx)
        {
            return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient;
        }

        // What an object hangs on (+16) can hang on something, too. Gives the last one: the tank under the gun turret under the gunner, for example
        uint32_t Outermost(const PPCContext& ctx, uint32_t object)
        {
            uint32_t last = kNone;
            for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
                last = next;
            return last;
        }

        // A walk through all players: {their entry, +4 the search {.., +4 the player's handle}}. Gives the next entry, or 0 at the end
        uint32_t NextPlayer(PPCContext& ctx, uint8_t* base, uint32_t walk)
        {
            const uint32_t entry = Call(ctx, base, data_iterator_next, walk + 4);
            Store32(walk, entry);
            return entry;
        }

        // Empties the description of a look
        void ClearLook(PPCContext& ctx, uint8_t* base, uint32_t look)
        {
            Call(ctx, base, memory_fill, look, 0u, kLookName);
            Call(ctx, base, memory_fill, look + kLookName, 0u, kLookSize - kLookName);
            Store32(look + 236, kNone);
            Store32(look + kLookTeam, kNone);
        }

        // The weapon that a character holds in one hand, or kNone.
        //   data: the character's data {.., +602 (s8) the slot of the weapon in the right hand, +603 the same for the left one, -1 for an empty hand,
        // ..,
        //   +608 the weapons in all slots}; hand: 0 for the right one, 1 for the left one
        uint32_t WeaponInHand(uint32_t data, uint32_t hand)
        {
            const int32_t slot = Byte(data + 602 + hand);
            return slot != -1 ? Load32(data + 608 + uint32_t(slot) * 4) : kNone;
        }
}

// Does nothing. It stands where a function is needed but there is nothing to do.
// (name unconfirmed)
H3_REPLACE_INT(821D54E0, do_nothing_821d54e0, {
    return ctx.r3.u32;
})

// Adds a part to a piece of memory that one thread writes and another reads. Each part of the game that has something for the other
// thread calls this once, when the program starts.
//   In:  r3 buffer: the description of the memory: +104 how much is used, +116 how many parts, +124 the parts, 24 bytes each
//        r4 name: a text, handed on
//        r5 text: a second text, handed on
//        r6 size: how many bytes
//        r7 alignment: the part begins at a multiple of this power of two
//        r8 onSet: a function that is called when the thread gets its memory
//        r9 onMerge: a second function
//        r10 onClear: a third function
//   Out: r3 = the number of the part
// (name unconfirmed)
H3_REPLACE_INT(821D5BE0, shared_buffer_add_part, {
    const uint32_t buffer = ctx.r3.u32, name = ctx.r4.u32, text = ctx.r5.u32, size = ctx.r6.u32, alignment = ctx.r7.u32, onSet = ctx.r8.u32;
    const uint32_t onMerge = ctx.r9.u32, onClear = ctx.r10.u32;
    GuestFrame frame(ctx, base, 80);
    // Somebody who looks at everything (for tests) can be entered at +3192
    const uint32_t watcher = Load32(buffer + 3192);
    uint32_t sizeNow = size;
    // Somebody may want to know and make it larger
    if (watcher != 0)
        sizeNow = CallMethod(ctx, base, watcher, 0, size, size);
    const uint32_t part = Load32(buffer + 116);
    const uint32_t used = Load32(buffer + 104);
    // Round the end of what is used up to the wanted alignment: there the new part begins
    const uint32_t power = alignment;
    const uint32_t step = ShiftBit(power);
    const uint32_t stepLess = step - 1;
    const uint32_t usedUp = stepLess + used;
    const uint32_t begin = usedUp & ~stepLess;
    Store32(buffer + 104, used - used + begin + sizeNow);
    const uint32_t offset = part * 24;
    const uint32_t entry = offset + buffer;
    // {what was used before, +4 where it begins, +8 how large, +12, +16 and +20 the functions}, 24 bytes from +120 on
    Store32(entry + 124, begin);
    Store32(entry + 128, size);
    Store32(entry + 132, onSet);
    Store32(entry + 136, onClear);
    Store32(entry + 140, onMerge);
    Store32((part + 5) * 24 + buffer, used);
    const uint32_t watcherToo = Load32(buffer + 3192);
    Store32(buffer + 116, Load32(buffer + 116) + 1);
    // Tell them about the new part
    if (watcherToo != 0)
    {
        const uint32_t told = Load32(Load32(watcherToo) + 8);
        CallIndirect(ctx, base, told, watcherToo, buffer, name, text, part, Load32(Load32(buffer + 88) + 12) + begin, size, told);
    }
    return part;
})

// Lets go of all copies of the memory that this thread still has.
//   In:  r3 buffer: the description of the memory
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821D5DA8, shared_buffer_give_back_all, {
    const uint32_t buffer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t answer = buffer;
    // Bit 0: this piece of memory is in use at all
    if ((Load32(buffer + 92) & 1) != 0)
    {
        uint32_t copyNow = 0;
        // Several copies take turns; which one is it now?
        if (Load32(buffer) == 0)
            copyNow = kNone;
        else
        {
            const uint32_t copies = Load32(buffer + 108);
            const uint32_t turn = Load32(buffer + 76);
            copyNow = Remainder(turn, copies);
        }
        const uint32_t copyCount = Load32(buffer + 108);
        if (int32_t(copyCount) > 0)
        {
            for (uint32_t copy = 0; int32_t(copy) < int32_t(copyCount); ++copy)
            {
                const uint32_t lockAt = buffer + 20 + copy * 16;
                const uint32_t lock = Load32(lockAt);
                // A copy has a lock: {bit 0 it is taken, .., +20 by which thread}. Only those of this thread
                if (lock == 0 || (Load32(lock) & 1) == 0 || (Load32(lock) & 1) == 0 || Load32(lock + 20) != TlsSlot(ctx, tls::kThreadIndex))
                    continue;
                if (copy == copyNow)
                    Call(ctx, base, buffer_queue_end_reading, buffer, 0u);
                else
                    Call(ctx, base, buffer_end_use, lock);
            }
        }
        // Last the piece that this thread writes itself
        const uint32_t ownLock = Load32(buffer + 88);
        const uint32_t isMine = (Load32(ownLock) & 1) == 0 || Load32(ownLock + 20) != TlsSlot(ctx, tls::kThreadIndex) ? 0u : 1u;
        answer = ownLock;
        if (True(isMine))
            return Call(ctx, base, buffer_end_use, ownLock);
    }
    return answer;
})

// Deletes the two saved states on the hard disk when the program ends, or lets the memory for them go.
//   In:  r3 first: given back
//   Out: r3 = the same as in r3
// (name unconfirmed)
H3_REPLACE_INT(821D5ED8, saved_state_device_dispose, {
    constexpr uint32_t kNumberIsSet = 0x82084F90, kCloseFile = 0x821EFB90;
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 336);
    Store32(kStateStoreUser, 0);
    Store32(kSavedStoreUser, 0);
    // Two saved states are written in turn, so there are two files to close
    if (Load32(kSavedGameKind) != 1)
    {
        Store32(frame.Address(0), 0);
        uint32_t which = 0;
        while (true)
        {
            const uint32_t file = Load32(kSavedFiles + (Signed16(which) << 2));
            // Begin with everything 0
            Call(ctx, base, memory_fill, frame.Address(16), 0u, 288u);
            Store32(frame.Address(16), file);
            // Another thread does it; wait for that
            Call(ctx, base, file_work_add, 9u, frame.Address(16), 8u, kCloseFile, frame.Address(0), 1u);
            Call(ctx, base, wait_until_done, frame.Address(0), kNumberIsSet, 0u);
            const uint32_t next = Signed16(which) + 1;
            which = Signed16(next);
            if (uint32_t(uint16_t(next)) >= 2)
                break;
        }
        if (Load8(kHasStorage) != 0)
            Call(ctx, base, XFlushUtilityDrive);
        Store8(kSavedFilesAreGood, 0);
        return ctx.r3.u32;
    }
    if (Load32(kSavedGameCopy) == 0)
        return first;
    Store32(kSavedGameCopy, 0);
    return first;
})

// Tells how much memory the saved game wants, depending on where the program is.
//   In:  r4 stage: where the program is
//        r5 out: gets {how it is taken, how many bytes}
// (name unconfirmed)
H3_REPLACE_INT(821D5FD0, memory_size_wanted_for_menu, {
    const uint32_t stage = ctx.r4.u32, out = ctx.r5.u32;
    // In these three stages it needs room for one saved game; the 2 says how it is taken. Which stage is which isn't known
    if (stage == 4 || stage == 5 || stage == 6)
    {
        Store32(out, 2);
        Store32(out + 4, Load32(kSavedGameSize));
        return ctx.r3.u32;
    }
    Store32(out, 0);
    Store32(out + 4, 0);
    return ctx.r3.u32;
})

// Only calls another function, and gives it the second argument as its first.
//   In:  r4 how: passed on
// (name unconfirmed)
H3_REPLACE_INT(821D6030, forward_821d62a0, {
    const uint32_t how = ctx.r4.u32;
    return Call(ctx, base, work_finish, how);
})

// Tells how much memory the second copy of the saved game wants, depending on where the program is.
//   In:  r4 stage: where the program is
//        r5 out: gets {how it is taken, how many bytes}
// (name unconfirmed)
H3_REPLACE_INT(821D6038, memory_size_wanted_for_level, {
    const uint32_t stage = ctx.r4.u32, out = ctx.r5.u32;
    // In the stages 3 to 6 it needs room for one saved game; the 2 says how it is taken
    if (!(stage == 4 || stage == 5 || stage == 6) && !(stage == 3 || stage == 5))
    {
        Store32(out, 0);
        Store32(out + 4, 0);
        return ctx.r3.u32;
    }
    Store32(out, 2);
    Store32(out + 4, Load32(kSavedGameSize));
    return ctx.r3.u32;
})

// Clears the description of one part of a shared piece of memory.
//   In:  r3 which: which piece of memory
//        r4 part: the number of the part
//   Out: r3 = what telling others leaves
// (name unconfirmed)
H3_REPLACE_INT(821D6BB0, shared_buffer_clear_part, {
    const uint32_t which = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Each of these pieces of memory has a description of 3208 bytes
    const uint32_t offset = which * 3208;
    const uint32_t watcher = Load32(kHeldStateWatchers + offset);
    uint32_t answer = watcher;
    // Somebody who looks at everything (for tests) is told that this part goes away
    if (watcher != 0)
    {
        const uint32_t function = Load32(Load32(watcher) + 12);
        const uint32_t buffer = offset + kHeldStates;
        const uint32_t partOffset = part * 24;
        const uint32_t entry = partOffset + buffer;
        answer = CallIndirect(ctx, base, function, watcher, buffer, part, Load32(Load32(kHeldStateData + offset) + 12) + Load32(entry +
            124), Load32(entry + 128), function);
    }
    const uint32_t partOffsetToo = part * 24;
    const uint32_t bufferToo = offset + kHeldStates;
    const uint32_t entryToo = partOffsetToo + bufferToo;
    // Its 24 bytes: where it begins, how large it is, and its functions
    Store32(entryToo + 124, 0);
    Store32((part + 5) * 24 + bufferToo, 0);
    Store32(entryToo + 128, 0);
    Store32(entryToo + 132, 0);
    return answer;
})

// Makes the memory for the time of the game when the program starts.
//   Out: r3 = its address
H3_REPLACE_INT(821D6ED8, game_time_initialize, {
    constexpr uint32_t kGlobalsName = 0x8203CC50, kGlobalsUser = 0x8275DD80;
    GuestFrame frame(ctx, base, 16);
    const uint32_t time = Call(ctx, base, game_time_write_begin, kGlobalsUser, kGlobalsName, 0u, 44u);
    Store32(tls::kGameTimeGlobals + Load32(ctx.r13.u32), time);
    Call(ctx, base, memory_fill, time, 0u, 44u);
    return time;
})

// Marks the time of the game as unused when a level ends.
H3_REPLACE_INT(821D6FB8, game_time_dispose_from_old_map, {
    if (TlsSlot(ctx, kGameTime) == 0)
        return ctx.r3.u32;
    if (Load8(TlsSlot(ctx, kGameTime)) == 0)
        return ctx.r3.u32;
    Store8(TlsSlot(ctx, kGameTime), 0);
    return ctx.r3.u32;
})

// Gets a new piece of memory in which the main thread writes the time of the game.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(821D7400, game_time_write_begin, {
    constexpr uint32_t kGameStateSetGameTimeGlobals = 0x821D6EC8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kGameTimeGlobals, kGameStateSetGameTimeGlobals);
})

// The same as the function before, without the text that says what for.
//   In:  r3 scope: gets which piece it is
//        r4 bytes: and r5: only handed on
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(821D74A0, game_time_write_begin_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t scope = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, game_time_write_begin, scope, name, kPlace, bytes);
})

// Ends the writing of the time of the game.
//   In:  r3 scope: +4 which piece it is
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821D74B8, game_time_write_end, {
    const uint32_t scope = ctx.r3.u32;
    const uint32_t buffer = Load32(scope + 4);
    Store32(tls::kGameTimeGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, buffer);
})

// Makes the tables for players when the program starts: 16 players with 880 bytes each, what is known about all together, and who sits
// at this console.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821D7578, players_initialize, {
    constexpr uint32_t kPlayersName = 0x8203CC7C, kGlobalsName = 0x8203CC84, kMappingName = 0x8203D5AC, kPlayersUser = 0x8275DD9C,
        kGlobalsUser = 0x8275DDA8, kMappingUser = 0x8275E284;
    GuestFrame frame(ctx, base, 16);
    // Each table belongs to a part of the state of the game, so that it is stored in saved games and films
    const uint32_t players = Call(ctx, base, data_make, kPlayersName, 16u, 880u, 0u, kPlayersUser);
    Store32(Load32(ctx.r13.u32) + tls::kPlayers, players);
    const uint32_t state = Call(ctx, base, players_globals_write_begin, kGlobalsUser, kGlobalsName, 0u, 284u);
    Store32(Load32(ctx.r13.u32) + tls::kPlayersGlobals, state);
    const uint32_t users = Call(ctx, base, player_mapping_take_state, kMappingUser, kMappingName, 0u, 232u);
    Store32(Load32(ctx.r13.u32) + tls::kPlayerMappingGlobals, users);
    return Call(ctx, base, player_mapping_clear);
})

// Forgets the tables for players when the program ends.
H3_REPLACE_INT(821D7628, players_dispose, {
    if (TlsSlot(ctx, tls::kPlayerMappingGlobals) != 0)
        Store32(Load32(ctx.r13.u32) + tls::kPlayerMappingGlobals, 0);
    if (TlsSlot(ctx, kPlayers) != 0)
        Store32(Load32(ctx.r13.u32) + tls::kPlayers, 0);
    if (TlsSlot(ctx, tls::kPlayersGlobals) == 0)
        return ctx.r3.u32;
    Store32(Load32(ctx.r13.u32) + tls::kPlayersGlobals, 0);
    return ctx.r3.u32;
})

// Sets the players back when a level begins. If the state goes on from the level before, only a few things are cleared.
H3_REPLACE_INT(821D7670, players_initialize_for_new_map, {
    constexpr uint32_t kForwardX = 0x8203AACC, kForwardY = 0x8203AAD0, kForwardZ = 0x8203AAD4;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (Load8(kLevelIsKept) != 0)
    {
        const uint32_t controls = TlsSlot(ctx, tls::kPlayersGlobals) + 164;
        // Begin with everything 0
        Call(ctx, base, memory_fill, controls, 0u, 44u);
        Store16(TlsSlot(ctx, tls::kPlayersGlobals) + 212, 0);
        Store8(TlsSlot(ctx, tls::kPlayersGlobals) + 120, 0);
        return controls;
    }
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kPlayersGlobals), 0u, 284u);
    Call(ctx, base, player_mapping_clear);
    const double largest = Real(kLargest);
    // No place where all came back to life so far, and the usual directions
    StoreFloat(TlsSlot(ctx, tls::kPlayersGlobals) + 128, largest);
    StoreFloat(TlsSlot(ctx, tls::kPlayersGlobals) + 132, largest);
    StoreFloat(TlsSlot(ctx, tls::kPlayersGlobals) + 136, largest);
    Store32(TlsSlot(ctx, tls::kPlayersGlobals) + 140, Load32(kForwardX));
    Store32(TlsSlot(ctx, tls::kPlayersGlobals) + 144, Load32(kForwardY));
    Store32(TlsSlot(ctx, tls::kPlayersGlobals) + 148, Load32(kForwardZ));
    Store8(TlsSlot(ctx, tls::kPlayersGlobals) + 152, kNone);
    Store8(TlsSlot(ctx, tls::kPlayersGlobals) + 153, kNone);
    Store32(TlsSlot(ctx, tls::kPlayersGlobals) + 156, kNone);
    Store32(TlsSlot(ctx, tls::kPlayersGlobals) + 160, kNone);
    Store32(TlsSlot(ctx, tls::kPlayersGlobals) + 208, kNone);
    Store16(TlsSlot(ctx, tls::kPlayersGlobals) + 122, 0);
    // No players yet
    Store8(TlsSlot(ctx, kPlayers) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, kPlayers));
    const uint32_t done = Call(ctx, base, ai_player_states_initialize);
    Store32(TlsSlot(ctx, tls::kPlayersGlobals) + 116, kNone);
    return done;
})

// Makes the lists of players empty when a level ends.
//   In:  r3 first: given back
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(821D7760, players_dispose_from_old_map, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The same level goes on after this (a part of it was begun again): keep them
    if (Load8(kLevelIsKept) != 0)
        return first;
    Store8(TlsSlot(ctx, kPlayers) + 41, 0);
    Call(ctx, base, ai_player_states_initialize);
    Store32(TlsSlot(ctx, tls::kPlayersGlobals), 0);
    return Call(ctx, base, player_mapping_clear);
})

// Moves players who are too far away to the others when the level loads other parts, so that nobody stays behind (campaign with several
// players).
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821D7868, players_bring_together_at_switch, {
    constexpr uint32_t kForward = 0x8203AACC;                                              // the direction (1, 0, 0)
    constexpr uint32_t kWasAsked = 124, kPlace = 128, kDirection = 140;                    // in kPlayersGlobals, whose first number is how many play
    constexpr uint32_t kLastSwitch = 152, kWantedSwitch = 153, kLeader = 156, kOrder = 160;  // the switches have one byte each, -1 for none
    constexpr uint32_t kNoCluster = 255;                                                   // a place outside of the level
    constexpr uint32_t kSwitchSize = 8, kWithVehicles = 1 << 0;                            // a switch in the level, and a bit of it
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t globals = TlsSlot(ctx, tls::kPlayersGlobals), walk = frame.Address(32);
    // Players walk through "switches" of the level, which load its next part. Which one counts now?
    int32_t number = Byte(globals + kWantedSwitch);
    if (number == -1)
        number = Byte(globals + kLastSwitch);
    Store8(globals + kWasAsked, 0);
    if (number != -1)
    {
        // The leader is the player who went through it first. Alone there is nobody who could stay behind
        const uint32_t leader = TlsElement(ctx, kPlayers, Load32(globals + kLeader), kPlayerSize);
        const bool hasOthers = int32_t(Load32(globals)) > 1;
        BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
        while (hasOthers && NextPlayer(ctx, base, walk) != 0)
        {
            const uint32_t player = Load32(walk + 8), character = Load32(TlsElement(ctx, kPlayers, player, kPlayerSize) + kPlayerUnit);
            const uint32_t leaderCharacter = Load32(leader + kPlayerUnit);
            if (character == kNone || leaderCharacter == kNone || player == Load32(globals + kLeader))
                continue;
            // In which parts of the level are both? {(byte) which cluster, ..}
            const uint32_t cluster = frame.Address(0), leaderCluster = frame.Address(4), middle = frame.Address(16);
            Call(ctx, base, object_get_center_of_mass, character, middle);
            Call(ctx, base, cluster_reference_from_point, cluster, middle);
            Call(ctx, base, object_get_root_location, leaderCharacter, leaderCluster);
            // They must come along if one of them is outside of the level, or if this player went through a switch that leads somewhere else
            bool mustMove = Load8(cluster) == kNoCluster || Load8(leaderCluster) == kNoCluster;
            if (const uint32_t lastAt = frame.Address(12), wantedAt = frame.Address(8); !mustMove)
                mustMove = True(Call(ctx, base, scenario_find_zone_switch, character, lastAt, wantedAt))
                    && !True(Call(ctx, base, zone_switches_lead_to_same_set, Load32(lastAt), Load32(wantedAt), uint32_t(Byte(globals + kLastSwitch)),
                        uint32_t(Byte(globals + kWantedSwitch))));
            if (!mustMove)
                continue;
            // Put them to the leader; the switch says whether their vehicle comes along
            const uint32_t scenario = Load32(kScenario);
            const bool isKnown = number >= 0 && number < int32_t(Load32(scenario + 632));
            const uint32_t withVehicle = isKnown ? Load16(Load32(scenario + 636) + uint32_t(number) * kSwitchSize) & kWithVehicles : 0;
            Call(ctx, base, player_move_to_player, player, Load32(leader + kPlayerUnit), globals + kPlace, globals + kDirection, withVehicle);
        }
        // Forget the place and the switches
        const double nowhere = Real(kLargest);
        WriteVector(globals + kPlace, { nowhere, nowhere, nowhere });
        Copy(globals + kDirection, kForward, 12);
        Store8(globals + kLastSwitch, kNone);
        Store8(globals + kWantedSwitch, kNone);
        Store32(globals + kLeader, kNone);
        Store32(globals + kOrder, kNone);
    }
    // The other players have no switch of their own any more, either
    BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
    for (uint32_t entry = NextPlayer(ctx, base, walk); entry != 0; entry = NextPlayer(ctx, base, walk))
        Store16(entry + 36, kNone);
    return 0;
})

// Adds a player from the options of the game to the list.
//   In:  r3 index: their place in the list
//        r4 options: what is known about them; +1 is 1 if they aren't there any more
//        r5 isLate: 1 if they come later
//   Out: r3 = the player
// (name unconfirmed)
H3_REPLACE_INT(821D7C38, player_add_at_begin, {
    const uint32_t index = ctx.r3.u32, options = ctx.r4.u32, isLate = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t atIndex = Call(ctx, base, data_new_at_index, TlsSlot(ctx, kPlayers), index);
    // The place is taken already
    if (atIndex == kNone)
        return atIndex;
    Call(ctx, base, player_begin, atIndex, 1u, isLate, options);
    // Somebody who has left already: they are only in the list, so that their points can be shown
    if (Load8(options + 1) != 0)
        return atIndex;
    Store32(TlsSlot(ctx, tls::kPlayersGlobals), Load32(TlsSlot(ctx, tls::kPlayersGlobals)) + 1);
    Call(ctx, base, simulation_player_added, atIndex);
    Call(ctx, base, ai_player_state_add, atIndex);
    Call(ctx, base, engine_player_was_added, atIndex);
    return atIndex;
})

// Gives a player their colors, armor and name, and corrects what isn't allowed.
//   In:  r3 the player
//        r4 the look, 272 bytes
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821D7FD8, player_set_look, {
    const uint32_t player_ = ctx.r3.u32, wished = ctx.r4.u32;
    constexpr int32_t kLastBody = 2;       // three kinds of bodies
    constexpr uint32_t kBody = 36, kLimited = 83;  // in the look; the meaning of the second is unknown: 0 to 8 become 4
    GuestFrame frame(ctx, base, 592);
    // Keep the old look, to see later what has changed
    const uint32_t player = TlsElement(ctx, kPlayers, player_, kPlayerSize), look = player + kPlayerLook, now = frame.Address(0),
        old = frame.Address(kLookSize);
    ClearLook(ctx, base, old);
    Call(ctx, base, memory_copy, old, look, kLookSize);
    Call(ctx, base, memory_copy, player + kPlayerWishedLook, wished, kLookSize);
    Call(ctx, base, memory_copy, now, wished, kLookSize);
    // Correct what isn't allowed. In the campaign everybody is in team 1
    if (Load32(TlsSlot(ctx, kGame) + 16) == kCampaign)
        Store32(now + kLookTeam, 1);
    const int32_t body = Byte(now + kBody), limited = Byte(now + kLimited);
    Store8(now + kBody, body < 0 ? 0 : body > kLastBody ? kLastBody : body);
    if (limited >= 0 && limited < 9)
        Store8(now + kLimited, 4);
    Call(ctx, base, engine_player_changes_team, player_, Load32(now + kLookTeam));
    Call(ctx, base, memory_copy, look, now, kLookSize);
    // (The original compares the names, and does nothing with the answer)
    Call(ctx, base, game_wcsncmp, old + kLookName, look + kLookName, 16u);
    // If they are in another team now, others need to know
    if (const uint32_t oldTeam = Load32(old + kLookTeam), team = Load32(player + kPlayerTeam); oldTeam != team)
        Call(ctx, base, engine_player_changed_team, player_, oldTeam, team);
    if (const uint32_t character = Load32(player + kPlayerUnit); character != kNone)
        return Call(ctx, base, player_color_object, player_, character);
    return ctx.r3.u32;
})

// Adds a player who comes while the game runs.
//   In:  r3 player: the player's place
//        r4 options: what is known about them
//        r5 waits: 1 if they have to wait before they play
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821D8130, player_add_later, {
    const uint32_t player = ctx.r3.u32, options = ctx.r4.u32, waits = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // The same as at the beginning, but the rules of the match are told that they come late
    Call(ctx, base, player_begin, player, 0u, waits, options);
    Store32(TlsSlot(ctx, tls::kPlayersGlobals), Load32(TlsSlot(ctx, tls::kPlayersGlobals)) + 1);
    Call(ctx, base, simulation_player_added, player);
    Call(ctx, base, engine_player_was_added_later, player);
    return Call(ctx, base, ai_player_state_add, player);
})

// Fills in the entry of a new player: where they sit, their number and look, and the usual values for all else.
//   In:  r3 player_: the player's place
//        r4 isAtBegin: 1 if the game just begins
//        r5 waits: 1 if they have to wait before they play
//        r6 options: what is known about them
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821D82B8, player_begin, {
    const uint32_t player_ = ctx.r3.u32, isAtBegin = ctx.r4.u32, waits = ctx.r5.u32, options = ctx.r6.u32;
    // in kPlayersGlobals: +8 one bit for each console that takes part, +12 their addresses, +116 this one
    constexpr uint32_t kConsoles = 16, kAddressSize = 6;
    constexpr uint32_t kColors = 4, kColor = 687;         // the colors of the players in the campaign
    constexpr uint32_t kTraits = 696;                     // what the kind of match changes for a player, 96 bytes
    GuestFrame frame(ctx, base, 112);
    // What is known about them: {.., +1 (byte) 1 if they have left already, +2 (2 bytes) which user of their console, +4 which controller, +8 the
    // address
    // of their console, +14 their own number, .., +24 how they look}
    const uint32_t hasLeft = options + 1;

    // At which console are they? Compare the addresses
    uint32_t console = kNone;
    if (Load8(hasLeft) == 0)
    {
        const uint32_t globals = TlsSlot(ctx, tls::kPlayersGlobals), consoles = Load32(globals + 8);
        for (uint32_t i = 0; i < kConsoles && console == kNone; ++i)
            if ((consoles & ShiftBit(i)) != 0 && CompareBytes(options + 8, globals + 12 + i * kAddressSize, kAddressSize) == 0)
                console = i;
    }
    // (The original goes through all players here, and does nothing with them)
    const uint32_t walk = frame.Address(0);
    BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
    while (NextPlayer(ctx, base, walk) != 0)
    {
    }

    // Their bits: whoever is there at the begin may play right away, but in the campaign not if they have to wait
    const uint32_t player = TlsElement(ctx, kPlayers, player_, kPlayerSize);
    Store32(player + kPlayerBits, 0);
    const bool isInCampaign = Load32(TlsSlot(ctx, kGame) + 16) == kCampaign;
    if (True(isAtBegin) && !(isInCampaign && True(waits)))
        Store32(player + kPlayerBits, kWasThereAtBegin);
    const uint32_t bits = Load32(player + kPlayerBits);
    Store32(player + kPlayerBits, True(waits) ? bits | kMustWait : bits & ~kMustWait);
    // Who they are, and where they sit
    Store32(player + 16, kNone);
    CopyBytes(player + 8, options + 14, 8);
    Store16(player + kPlayerConsole, console);
    CopyBytes(player + 20, options + 8, kAddressSize);
    Store16(player + 28, Load16(options + 2));
    Store32(player + 32, Load32(options + 4));
    // No character yet, and nothing around them that they could use
    Store32(player + kPlayerUnit, kNone);
    Store32(player + kPlayerOldUnit, kNone);
    Store32(player + 48, kNone);
    Store8(player + 58, 0);
    Store8(player + 59, 0);
    Store16(player + 36, kNone);
    Store32(player + 656, kNone);
    Store16(player + 666, 0);
    Store16(player + 664, 0);
    Store32(player + 652, 0);
    Store16(player + 684, 0);
    Store8(player + 628, 0);
    Store8(player + 629, 0);
    Store32(player + 624, 0);
    Store32(player + 648, 0);
    Store32(player + 672, kNone);
    Store16(player + 676, kNone);
    Store32(player + 680, 0);

    // What the match changes for them: nothing yet
    Call(ctx, base, memory_fill, player + kTraits, 0u, 96u);
    Store32(player + 760, kNone);
    Store16(player + 700, kNone);
    Store32(player + 696, kNone);
    Store32(player + 712, kNone);
    Store8(player + 704, kNone);
    Store16(player + 710, kNone);
    Store32(player + 716, kNone);
    // The usual traits of a player. The order is probably: how much damage they take, how fast their shield loads, whether they get health back from
    // damage, whether hits on the head count, how strong the shield is; grenades (2 bytes), the two weapons, how much damage they do, whether
    // grenades
    // come back, endless shots, taking weapons up; speed, gravity, use of vehicles; how well they can be seen; the motion tracker (2 and 2 bytes)
    constexpr uint8_t kUsualTraits[] = { 4, 7, 1, 2, 2, 0, 0, 0, 0, 1, 255, 255, 6, 2, 1, 1, 5, 3, 3, 0, 1, 2, 1, 1, 0, 3, 0, 3 };
    for (uint32_t i = 0; i < sizeof(kUsualTraits); ++i)
        Store8(player + 720 + i, kUsualTraits[i]);
    // When they have taken each kind of powerup
    for (uint32_t i = 0; i < 3; ++i)
        Store32(player + 748 + i * 4, 0);

    // Counters, and eight places in which nothing is noted yet
    if (True(isAtBegin))
        Store16(player + 872, 0);
    Store8(player + 792, 0);
    Store8(player + 793, 0);
    Store16(player + 794, 0);
    Store16(player + 796, 0);
    Store8(player + 798, 0);
    Store32(player + 800, kNone);
    Store32(player + 804, 0);
    for (uint32_t i = 0; i < 8; ++i)
        Store16(player + 808 + i * 8, kNone);

    // In the campaign everybody gets another color: the first one that nobody has
    Store8(player + kColor, kNone);
    if (Load32(TlsSlot(ctx, kGame) + 16) == kCampaign)
    {
        BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
        uint32_t taken = 0;
        while (True(Call(ctx, base, players_iterator_next_active, walk)))
            if (Load32(walk + 8) != player_)
                if (const uint32_t color = Byte(Load32(walk) + kColor); color >= 0 && color < int32_t(kColors))
                    taken |= ShiftBit(color);
        for (uint32_t color = 0; color < kColors; ++color)
            if ((taken & ShiftBit(color)) == 0)
            {
                Store8(player + kColor, color);
                break;
            }
    }
    Call(ctx, base, player_set_look, player_, options + 24);

    // They sit at this console: connect them with a controller
    const uint32_t globals = TlsSlot(ctx, tls::kPlayersGlobals);
    if (const uint32_t theirs = SignedShort(player + kPlayerConsole); theirs != kNone && theirs == Load32(globals + 116))
    {
        const uint32_t game = TlsSlot(ctx, kGame);
        const bool isLoaded = game != 0 && (Load8(game) != 0 || Load8(game + 1) != 0);
        if (isLoaded && Load16(game + 320) != 0)
        {
            // A film is watched. Only for the first player of this console, all controllers are given out anew
            BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
            bool isFirst = true;
            while (isFirst && True(Call(ctx, base, players_iterator_next_active, walk)))
                isFirst = Load32(walk + 8) == player_ || SignedShort(Load32(walk) + kPlayerConsole) != Load32(globals + 116);
            if (isFirst && Load8(hasLeft) == 0)
                Call(ctx, base, controllers_give_to_players, 1u);
        }
        else
        {
            Call(ctx, base, player_set_local_place, player_, SignedShort(options + 2));
            Call(ctx, base, player_mapping_set_controller, player_, Load32(options + 4));
            Call(ctx, base, controller_set_player, SignedShort(options + 2), player_);
        }
    }
    // They have left already: note that it was just now
    if (Load8(hasLeft) != 0)
    {
        Store32(player + kPlayerBits, Load32(player + kPlayerBits) | kHasLeft);
        Store32(player + 16, Load32(TlsSlot(ctx, kGameTime) + 12));
    }
    return ctx.r3.u32;
})

// Swaps two players in the list, or moves one to an empty place, and tells all who know players by their number.
//   In:  r3 first: the first place
//        r4 second: the second place
// (name unconfirmed)
H3_REPLACE_INT(821D87D8, players_swap_places, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    constexpr uint32_t kCameras = 4, kCameraSize = 352, kForgetPlayer = 24;  // the camera's function
    GuestFrame frame(ctx, base, 1872);
    // A table: {.., +36 how large an entry is, .., +56 how many, .., +68 the entries}. An entry that is in use begins with a number that isn't 0
    const auto Find = [&](uint32_t place) -> uint32_t {
        const uint32_t table = TlsSlot(ctx, kPlayers);
        if (int32_t(place) < 0 || int32_t(place) >= int32_t(Load32(table + 56)))
            return 0;
        const uint32_t entry = Load32(table + 36) * place + Load32(table + 68);
        return Load16(entry) != 0 ? entry : 0;
    };
    const uint32_t firstEntry = Find(first), secondEntry = Find(second);
    // Room for a copy of each. (Their looks are emptied first, although all of it is overwritten or not used)
    const uint32_t firstCopy = frame.Address(0), secondCopy = frame.Address(kPlayerSize);
    for (const uint32_t copy : { firstCopy, secondCopy })
    {
        ClearLook(ctx, base, copy + kPlayerLook);
        ClearLook(ctx, base, copy + kPlayerWishedLook);
    }

    // Copy both away and delete them
    const auto TakeOut = [&](uint32_t entry, uint32_t place, uint32_t copy) {
        if (entry == 0)
            return kNone;
        // A handle has the entry's number in the upper half, and the place in the list in the lower one
        const uint32_t table = TlsSlot(ctx, kPlayers), player = uint32_t(Load16(entry)) << 16 | place;
        Call(ctx, base, memory_copy, copy, entry, kPlayerSize);
        Call(ctx, base, datum_delete, table, player);
        return player;
    };
    const uint32_t firstPlayer = TakeOut(firstEntry, first, firstCopy), secondPlayer = TakeOut(secondEntry, second, secondCopy);
    // Make them again, each at the place of the other one. They get new handles
    const auto PutIn = [&](uint32_t player, uint32_t copy, uint32_t place) {
        if (player == kNone)
            return kNone;
        const uint32_t playerNow = Call(ctx, base, data_new_at_index, TlsSlot(ctx, kPlayers), place), entry = TlsElement(ctx, kPlayers, playerNow,
            kPlayerSize);
        Call(ctx, base, memory_copy, entry, copy, kPlayerSize);
        Store16(entry, playerNow >> 16);
        return playerNow;
    };
    const uint32_t firstNow = PutIn(firstPlayer, firstCopy, second), secondNow = PutIn(secondPlayer, secondCopy, first);

    // Tell everybody who knows them: the points, the match, the objects and the cameras
    Call(ctx, base, engine_players_swap_points, first, second);
    const auto Tell = [&](uint32_t player, uint32_t playerNow) {
        if (player == kNone)
            return;
        Call(ctx, base, engine_players_swap, player, playerNow);
        Call(ctx, base, objects_note_player_gone, player);
        for (uint32_t i = 0; i < kCameras; ++i)
            CallMethod(ctx, base, TlsSlot(ctx, tls::kDirectors) + i * kCameraSize, kForgetPlayer, player);
    };
    Tell(firstPlayer, firstNow);
    Tell(secondPlayer, secondNow);
    return ctx.r3.u32;
})

// Deletes a player who has left the game, and tells all who know them.
//   In:  r3 the player
// (name unconfirmed)
H3_REPLACE_INT(821D8AF0, player_remove, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, player_set_unit, player, kNone);
    Call(ctx, base, player_set_local_place, player, kNone);
    // The lists of who plays at this console: +36 the player of each user, +52 the user of each player, +2 how many
    const uint32_t userIndex = uint32_t(uint16_t(player)) + 13;
    const uint32_t userOffset = userIndex << 2;
    const uint32_t user = Load32(userOffset + TlsSlot(ctx, tls::kPlayerMappingGlobals));
    // If they sat at this console, their controller is free
    if (user != kNone)
    {
        Store32(((user + 9) << 2) + TlsSlot(ctx, tls::kPlayerMappingGlobals), kNone);
        Store32(userOffset + TlsSlot(ctx, tls::kPlayerMappingGlobals), kNone);
        Store16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 2, uint32_t(Load16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 2)) - 1);
    }
    Call(ctx, base, player_mapping_forget_player, player);
    Call(ctx, base, controllers_give_to_players, 0u);
    Call(ctx, base, datum_delete, TlsSlot(ctx, kPlayers), player);
    Call(ctx, base, engine_player_was_removed, player);
    Call(ctx, base, objects_note_player_gone, player);
    uint32_t cameraAt = 0;
    // The 4 cameras, 352 bytes each: function 24 forgets this player
    do
    {
        const uint32_t camera = cameraAt + TlsSlot(ctx, tls::kDirectors);
        CallMethod(ctx, base, camera, 24, player);
        cameraAt = cameraAt + 352;
    } while (int32_t(cameraAt) < 1408);
    return ctx.r3.u32;
})

// Gives the whole number of the player at a place in the list.
//   In:  r3 index: the place
//   Out: r3 = the player, or kNone if nobody is there
H3_REPLACE_INT(821D9B70, player_from_index, {
    const uint32_t index = ctx.r3.u32;
    if (index == kNone)
        return kNone;
    if (int32_t(index) < 0)
        return kNone;
    // A table: {.., +36 how large an entry is, .., +56 how many, .., +68 the entries}
    if (int32_t(index) >= int32_t(Load32(TlsSlot(ctx, kPlayers) + 56)))
        return kNone;
    const uint32_t entries = Load32(TlsSlot(ctx, kPlayers) + 68);
    if (Load16(Load32(TlsSlot(ctx, kPlayers) + 36) * index + entries) == 0)
        return kNone;
    // A handle: the number at the beginning of the entry in the upper half, the place in the lower one
    return std::rotl(uint32_t(Load16(Load32(TlsSlot(ctx, kPlayers) + 36) * index + entries)), 16) | index;
})

// Finds which character a player controls, such as a Spartan or an Elite, and in which variant.
//   In:  r3 the player
//        r4 unitOut: gets the tag of the character, or kNone; or 0 if nobody wants to know
//        r5 variantOut: the same for the name of the variant of its model
//   Out: r3 = which entry of the game's list of characters for players it is
H3_REPLACE_INT(821D9BD8, player_get_model_tags, {
    const uint32_t player = ctx.r3.u32, unitOut = ctx.r4.u32, variantOut = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t representation = Call(ctx, base, player_get_representation, player);
    uint32_t unitTag = kNone;
    uint32_t variant = kNone;
    if (int32_t(representation) >= 0)
    {
        const uint32_t globals = Load32(kGameGlobalsTag);
        if (int32_t(representation) < int32_t(Load32(globals + 356)))
        {
            // The entries have 84 bytes: {.., +44 the tag of the character, +48 the name of the variant, ..}
            const uint32_t looks = Load32(globals + 360);
            const uint32_t offset = representation * 84;
            const uint32_t look = looks + offset;
            // In the campaign the third player (+687 is 2) gets the usual variant (the name number 1 is "default") of the fifth character
            const uint32_t variantNow = Load32(TlsSlot(ctx, kGame) + 16) == 1 && representation == 4
                && Load8(TlsElement(ctx, kPlayers, player, 880) + 687) == 2 ? 1 : Load32(look + 48);
            unitTag = Load32(look + 44);
            variant = variantNow;
        }
    }
    // Only tell what somebody wants to know
    if (unitOut != 0)
        Store32(unitOut, unitTag);
    if (variantOut == 0)
        return representation;
    Store32(variantOut, variant);
    return representation;
})

// Moves a player near to another one, together with the vehicle if that is wanted.
//   In:  r3 player_: the player to move
//        r4 leader: the character to go to
//        r5 place_: where
//        r6 forward: the direction to look in
//        r7 withVehicle: 1 if they can keep their vehicle
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821DA0B8, player_move_to_player, {
    const uint32_t player_ = ctx.r3.u32, leader = ctx.r4.u32, place = ctx.r5.u32, forward = ctx.r6.u32, withVehicle = ctx.r7.u32;
    constexpr uint32_t kUp = 0x8203AAE4;      // (0, 0, 1)
    constexpr uint32_t kCantBeMoved = 5;      // a way in which a vehicle moves
    constexpr uint32_t kArrival = 624;        // in the player's entry, see below
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t player = TlsElement(ctx, kPlayers, player_, kPlayerSize), character = Load32(player + kPlayerUnit);
    if (character == kNone)
        return player_;
    // Do they sit in something else than the leader? {.., +16 what a thing hangs on}
    const uint32_t data = Data(ctx, character);
    if (const uint32_t seat = Load32(data + 16); seat != kNone && Outermost(ctx, seat) != Outermost(ctx, leader))
    {
        // Move the whole vehicle, if that is wanted and works
        const uint32_t vehicle = Outermost(ctx, character);
        if (True(withVehicle) && Load8(ObjectEntry(ctx, vehicle) + 3) == kVehicleType
            && Call(ctx, base, vehicle_get_physics_type, vehicle) != kCantBeMoved)
        {
            Call(ctx, base, object_move_and_tell, vehicle, 0u, forward, kUp, 0u, 0u);
            if (True(Call(ctx, base, player_move_next_to, player_, kNone, place, 0u, 1u)))
                return 1;
        }
        // It didn't work: they have to get out
        Call(ctx, base, unit_begin_plain_task, Load32(player + kPlayerUnit), actions::kVehicleExitImmediate);
    }
    // Still in a vehicle: they are where they should be, or on their way out
    if (Load32(data + 16) != kNone)
        return 1;

    // Move them alone
    Call(ctx, base, object_move_and_tell, Load32(player + kPlayerUnit), 0u, forward, kUp, 0u, 0u);
    Call(ctx, base, unit_set_aiming_and_looking, Load32(player + kPlayerUnit), forward, forward);
    const uint32_t isPlaced = Call(ctx, base, player_move_next_to, player_, leader, place, 1u, 1u);
    if (True(isPlaced))
        return isPlaced;
    const uint32_t characterNow = Load32(player + kPlayerUnit);
    if (characterNow == kNone)
    {
        // They have died in the meantime: they come back to life at the leader's place
        Store8(player + kArrival + 4, 1);
        Store8(player + kArrival + 5, 1);
        Store32(player + kArrival, 0);
        return isPlaced;
    }
    // There is no free place around: put them right into the leader, so that the middle of their body is where the leader's middle is. They can
    // walk through each other then
    const uint32_t group = Outermost(ctx, leader), own = Outermost(ctx, characterNow);
    const uint32_t location = frame.Address(0), ownMiddleAt = frame.Address(8), ownPlaceAt = frame.Address(24), middleAt = frame.Address(40);
    Call(ctx, base, object_get_root_location, group, location);
    Call(ctx, base, object_get_center_of_mass, group, middleAt);
    Call(ctx, base, object_get_center_of_mass, own, ownMiddleAt);
    Call(ctx, base, object_get_origin, own, ownPlaceAt);
    const Vector middle = ReadVector(middleAt), ownMiddle = ReadVector(ownMiddleAt), ownPlace = ReadVector(ownPlaceAt);
    WriteVector(ownPlaceAt, { Single(middle.x + Single(ownPlace.x - ownMiddle.x)), Single(middle.y + Single(ownPlace.y - ownMiddle.y)),
        Single(middle.z + Single(ownPlace.z - ownMiddle.z)) });
    Call(ctx, base, object_move_and_tell, own, ownPlaceAt, 0u, 0u, location, 0u);
    return Call(ctx, base, player_arrive, player_, leader, 1u);
})

// Gives a player's character a number that goes from 0 to 15 with each new life, so that other machines notice it.
//   In:  r3 the player
// (name unconfirmed)
H3_REPLACE_INT(821DAB48, player_change_spawn_number, {
    const uint32_t player_ = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t player = TlsElement(ctx, kPlayers, player_, 880);
    const uint32_t character = Load32(player + 40);
    uint32_t answer = player_;
    if (character != kNone)
    {
        // Bit 31 of what has changed: this number
        Store8(Data(ctx, character) + 520, Load8(player + 58));
        answer = Call(ctx, base, object_changed, Load32(player + 40), 0x80000000);
    }
    Store8(player + 58, (uint32_t(Load8(player + 58)) + 1) & 0xF);
    return answer;
})

// Chooses where a player comes to life: in multiplayer the best place for them now, in the campaign the first one in the level that isn't
// blocked.
//   In:  r3 the player
//        r4 placeOut: gets the place
//        r5 yawOut: gets which way they look
//        r6 pitchOut: gets how far up or down they look
//   Out: r3 = 1 if there is a place
// (name unconfirmed)
H3_REPLACE_INT(821DABD0, player_get_spawn_place, {
    const uint32_t player_ = ctx.r3.u32, placeOut = ctx.r4.u32, yawOut = ctx.r5.u32, pitchOut = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) == 2)
    {
        const uint32_t spawnPoint = Call(ctx, base, player_choose_spawn_point, player_);
        // The place, turned as the thing that it belongs to
        if (spawnPoint != kNone)
        {
            Call(ctx, base, object_get_spawn_place, spawnPoint, placeOut, frame.Address(24), frame.Address(8));
            Call(ctx, base, matrix4x3_from_forward_and_up, frame.Address(48), frame.Address(24), frame.Address(8));
            Store32(frame.Address(88), Load32(placeOut));
            Store32(frame.Address(92), Load32(placeOut + 4));
            Store32(frame.Address(96), Load32(placeOut + 8));
            Call(ctx, base, matrix_get_angles, frame.Address(48), frame.Address(24));
            StoreFloat(yawOut, Real(frame.Address(24)));
            StoreFloat(pitchOut, Real(kZero));
            Call(ctx, base, player_get_model_tags, player_, frame.Address(0), 0u);
            const uint32_t unitTag = Load32(frame.Address(0));
            if (unitTag != kNone)
            {
                Call(ctx, base, spawn_point_get_place, spawnPoint, unitTag, placeOut);
                return 1;
            }
        }
    }
    else
    {
        const uint32_t scenario = Load32(kScenario);
        Call(ctx, base, player_get_model_tags, player_, frame.Address(0), 0u);
        if (int32_t(Load32(scenario + 596)) > 0)
        {
            const uint32_t unitTagToo = Load32(frame.Address(0));
            uint32_t offset = 0;
            uint32_t point = 0;
            // One after the other until one is free
            while (true)
            {
                // (The campaign's places are always free, so it is the first one)
                const uint32_t isFree = Call(ctx, base, spawn_place_has_room, unitTagToo, Load32(scenario + 600) + offset);
                if (!True(isFree))
                {
                    const uint32_t nextPoint = point + 1;
                    if (int32_t(nextPoint) >= int32_t(Load32(scenario + 596)))
                        break;
                    offset = offset + 24;
                    point = nextPoint;
                    continue;
                }
                if (point == kNone)
                    break;
                const uint32_t player = TlsElement(ctx, kPlayers, player_, 880);
                Store16(player + 872, uint32_t(Load16(player + 872)) + 1);
                const uint32_t points = Load32(Load32(kScenario) + 600);
                // {the place, +12 which way, +16 how far up or down, ..}, 24 bytes for each point
                const uint32_t pointOffset = point * 24;
                const uint32_t pointEntry = points + pointOffset;
                Store32(placeOut, Load32(pointEntry));
                Store32(placeOut + 4, Load32(pointEntry + 4));
                Store32(placeOut + 8, Load32(pointEntry + 8));
                const double pitch = Real(pointEntry + 16);
                StoreFloat(yawOut, Real(pointEntry + 12));
                StoreFloat(pitchOut, pitch);
                return 1;
            }
        }
    }
    return 0;
})

// Tells whether a switch for parts of the level would change nothing, or whether two switches lead to the same parts.
//   In:  r3 first: the first switch: is what it begins with loaded already? kNone to compare the other two
//        r4 second: the second one
//        r6 third: the third one
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821DC610, zone_switches_lead_to_same_set, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, third = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t scenario = Load32(kScenario);
    if (first != kNone)
    {
        // A switch has 8 bytes: {bits, +2 the parts that it begins to load, +4 where it is, +6 the parts that it leads to}
        const uint32_t switches = Load32(scenario + 636);
        const uint32_t beginZoneSet = Load16(switches + (first << 3) + 2);
        // Which parts are loaded now
        Store32(frame.Address(0), 1);
        Store32(frame.Address(4), Load32(kZoneSet));
        Store32(frame.Address(12), Load32(kActiveParts));
        Store32(frame.Address(8), Load32(kActiveZonesExtra));
        Store32(frame.Address(16), Load32(kActiveZones));
        Store32(frame.Address(20), Load32(kActiveCinematics));
        Store32(frame.Address(24), Load32(kActiveCinematicsExtra));
        const uint32_t isLoaded = Call(ctx, base, zone_set_state_needs_switch, frame.Address(0), Signed16(beginZoneSet));
        if (True(isLoaded))
            return 0;
        return 1;
    }
    // Do both lead to the same parts?
    if (third == kNone)
        return 0;
    const uint32_t switchesToo = Load32(scenario + 636);
    if (Load16((third << 3) + switchesToo + 6) != uint32_t(Load16((second << 3) + switchesToo + 6)))
        return 0;
    return 1;
})

// Tells whether a player may pick up a weapon that they walk over.
//   In:  r3 the player
//        r4 the weapon
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821DCBF0, player_may_pick_up_weapon, {
    const uint32_t player_ = ctx.r3.u32, weapon = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t player = TlsElement(ctx, kPlayers, player_, 880);
    const uint32_t nextWeapon = Call(ctx, base, unit_choose_next_weapon, Load32(player + 40), kNone, kNone, 0u);
    // They have no other weapon at all
    if (int16_t(nextWeapon) == -1)
    {
        const uint32_t isSupportOrMustBeReadied = Call(ctx, base, weapon_is_support_or_must_be_readied, weapon);
        if (!True(isSupportOrMustBeReadied))
            return 1;
    }
    // In multiplayer the kind of game decides
    if (Load32(TlsSlot(ctx, kGame) + 16) == 2)
    {
        const uint32_t mode = EngineOfMatch(ctx);
        if (mode == 0)
            return 0;
        return CallMethod(ctx, base, mode, 132, player_, weapon);
    }
    const uint32_t rulesNow = Load32(player + 40);
    // In the campaign: yes, if they have only one weapon and don't hold one in each hand (+602 and +603 the slots of both hands)
    const uint32_t firstOtherWeapon = Call(ctx, base, unit_get_first_other_weapon, rulesNow);
    if (firstOtherWeapon != kNone)
        return 0;
    const uint32_t data = Data(ctx, rulesNow);
    if (!(Load8(data + 602) != 255 && Load8(data + 603) != 255))
        return 1;
    return 0;
})

// Offers something that a player can do now, such as "Press RB to pick up". Of several things the most important one stays, and among
// equal ones the nearest.
//   In:  r3 the player
//        r4 offer: {what kind, .., +4 which object}
//        r5 best: the best offer so far; is changed
//   Out: r3 = 1 if this one is better
H3_REPLACE_INT(821DD388, player_offer_action, {
    const uint32_t player_ = ctx.r3.u32, offer = ctx.r4.u32, best = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t player = TlsElement(ctx, kPlayers, player_, kPlayerSize);
    // The kind is the importance, too: 10 turn a vehicle over, 9 and 1 a weapon, 7 swap weapons, 3 press a switch, 2 equipment
    const uint32_t kind = Load16(offer), bestKind = Load16(best);
    bool isBetter = kind > bestKind;
    if (kind == bestKind)
    {
        // Equally important: a smaller value is better, that is the nearer thing
        const auto Value = [&](uint32_t thing) {
            Call(ctx, base, player_get_value_of_thing_to_use, Load32(player + kPlayerUnit), Load32(thing + 4));
            return ctx.f1.f64;
        };
        const double bestValue = Value(best);
        isBetter = Value(offer) < bestValue;
    }
    if (!isBetter)
        return 0;
    Copy(best, offer, 8);
    // A console that only takes part asks how this thing really is at the moment
    if (True(Call(ctx, base, object_player_is_here_on_client, Load32(player + kPlayerUnit), 1u)))
        Call(ctx, base, object_ask_for_refresh, Load32(offer + 4));
    return 1;
})

// Looks what a player can do with a vehicle near them: turn it over, or board it if an enemy drives.
//   In:  r3 the player
//        r4 the vehicle
//        r5 best: the best offer so far; is changed
//   Out: r3 = 1 if there is something new
// (name unconfirmed)
H3_REPLACE_INT(821DD5E0, player_check_vehicle_nearby, {
    const uint32_t player_ = ctx.r3.u32, vehicle = ctx.r4.u32, best = ctx.r5.u32;
    constexpr uint32_t kIsDestroyed = 1 << 2, kCantBeTurned = 1 << 5;  // bits of a vehicle (+276, and +1096 with 2 bytes)
    constexpr uint32_t kTurnOver = 10;                                  // a kind of offer
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t data = Data(ctx, vehicle), player = TlsElement(ctx, kPlayers, player_, kPlayerSize);
    uint32_t isNew = 0;
    if ((Load32(data + 276) & kIsDestroyed) != 0)
        return isNew;
    // It lies on its back, and nobody is turning it over (+664): offer that, if the balls around both touch {.., +32 the middle, +44 how large}
    if (True(Call(ctx, base, object_is_upended, vehicle)))
    {
        const uint32_t character = Load32(player + kPlayerUnit), ownData = Data(ctx, character);
        if ((Load16(data + 1096) & kCantBeTurned) == 0 && Load32(data + 664) == kNone)
        {
            const Vector middle = ReadVector(data + 32), own = ReadVector(ownData + 32);
            const double dx = Single(middle.x - own.x), dy = Single(middle.y - own.y), dz = Single(middle.z - own.z);
            const double reach = Single(Real(ownData + 44) + Real(data + 44));
            if (Single(dx * dx + Single(dy * dy + Single(dz * dz))) < Single(reach * reach)
                && True(Call(ctx, base, player_can_reach_seat, character, vehicle)))
            {
                // {what kind (2 bytes), +4 the object}
                const uint32_t offer = frame.Address(0);
                Store32(offer, kTurnOver << 16);
                Store32(offer + 4, vehicle);
                isNew = Call(ctx, base, player_offer_action, player_, offer, best);
            }
        }
    }
    // Who sits in it? An enemy can be thrown out
    if (Load8(ObjectEntry(ctx, Load32(player + kPlayerUnit)) + 3) != kCharacterType)
        return isNew;
    const uint32_t search = frame.Address(16);
    Call(ctx, base, vehicle_passenger_iterator_new, search, vehicle);
    while (True(Call(ctx, base, object_passenger_iterator_next, search)))
    {
        const uint32_t rider = Load32(search + 16);
        if (Load8(ObjectEntry(ctx, rider) + 3) != kCharacterType)
            continue;
        if (True(Call(ctx, base, teams_are_enemies, Load32(player + kPlayerTeam), Load32(Data(ctx, rider) + 376))))
            Store32(best + 8, Call(ctx, base, melee_choose_target, Load32(player + kPlayerUnit), rider, Load32(best + 8)));
    }
    return isNew;
})

// Looks what a player can do with a character near them: jump on an enemy, or swap weapons with a friend.
//   In:  r3 the player
//        r4 the character
//        r5 best: the best offer so far; is changed
//   Out: r3 = 1 if there is something new
// (name unconfirmed)
H3_REPLACE_INT(821DD7D8, player_check_character_nearby, {
    const uint32_t player_ = ctx.r3.u32, character = ctx.r4.u32, best = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, character);
    const uint32_t player = TlsElement(ctx, kPlayers, player_, 880);
    // Only a character on its own feet, and only as long as the other one lives (bit 2)
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, Load32(player + 40)) + 3))) & 1) == 0 || ((Load32(data + 276) >> 2) & 1) != 0)
        return 0;
    const uint32_t areEnemies = Call(ctx, base, teams_are_enemies, Load32(player + 312), Load32(data + 376), best, 1u, 168u);
    // +8 of the best offer: at which place one could jump on an enemy
    if (True(areEnemies))
    {
        const uint32_t seat = Call(ctx, base, melee_choose_target, Load32(player + 40), character, Load32(best + 8));
        Store32(best + 8, seat);
    }
    else
    {
        const uint32_t canSwapWeaponWith = Call(ctx, base, player_can_swap_weapon_with, player_, character);
        if (True(canSwapWeaponWith))
        {
            Store32(frame.Address(0), 0);
            Store32(frame.Address(4), 0);
            Store32(frame.Address(4), character);
            Store16(frame.Address(0), 7);
            return Call(ctx, base, player_offer_action, player_, frame.Address(0), best);
        }
    }
    return 0;
})

// Looks whether a player can press a switch near them.
//   In:  r3 the player
//        r4 control: the switch
//        r5 best: the best offer so far; is changed
//   Out: r3 = 1 if there is something new
// (name unconfirmed)
H3_REPLACE_INT(821DD8D8, player_check_control_nearby, {
    const uint32_t player_ = ctx.r3.u32, control = ctx.r4.u32, best = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t player = TlsElement(ctx, kPlayers, player_, 880);
    const uint32_t character = Load32(player + 40);
    const uint32_t data = Data(ctx, control);
    const uint32_t data2 = Data(ctx, character);
    // Do they look at it? A line from the eyes along the direction of aiming (+424) must meet the ball around the switch
    Call(ctx, base, unit_get_eye_place, character, frame.Address(8));
    ctx.f1.f64 = Real(data + 44);
    const uint32_t forward = data2 + 424;
    const uint32_t isInReach = Call(ctx, base, ray_intersects_sphere, frame.Address(8), forward, data + 32);
    if (!True(isInReach))
        return 0;
    const uint32_t canBeUsed = Call(ctx, base, device_can_be_used, control, frame.Address(8), forward);
    if (!True(canBeUsed))
        return 0;
    const uint32_t team = SignedShort(data + 212);
    // Some switches are only for one team
    if (team != kNone && Load32(player + 312) != team)
        return 0;
    Store32(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(4), control);
    // What is offered: {kind 3 press the switch, .., +4 the switch}
    Store16(frame.Address(0), 3);
    return Call(ctx, base, player_offer_action, player_, frame.Address(0), best);
})

// Looks whether a player can take a piece of equipment near them instead of the one that they have.
//   In:  r3 the player
//        r4 equipment: the piece
//        r5 best: the best offer so far; is changed
//   Out: r3 = 1 if there is something new
// (name unconfirmed)
H3_REPLACE_INT(821DDBD8, player_check_equipment_nearby, {
    const uint32_t player_ = ctx.r3.u32, equipment = ctx.r4.u32, best = ctx.r5.u32;
    constexpr uint32_t kReach = 0x82022DB8;                                // 0.4
    // in the data of a piece of equipment (the second is a guess), and of a character
    constexpr uint32_t kIsHeld = 353, kThrownAwayBy = 356, kOwnPiece = 640;
    constexpr uint32_t kEquipmentOffer = 2;                                // a kind of offer
    constexpr uint32_t kKeepsHandsBusy = 1 << 13;                          // bit of a vehicle
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t player = TlsElement(ctx, kPlayers, player_, kPlayerSize), character = Load32(player + kPlayerUnit);
    const uint32_t data = Data(ctx, equipment), ownData = Data(ctx, character);
    if (Load8(data + kIsHeld) != 0 || Load32(data + kThrownAwayBy) == character)
        return 0;
    // Is it near enough? {.., +32 the middle, +44 how large}
    const Vector middle = ReadVector(data + 32), own = ReadVector(ownData + 32);
    const double dx = Single(middle.x - own.x), dy = Single(middle.y - own.y), dz = Single(middle.z - own.z);
    const double reach = Single(Real(ownData + 44) + Real(kReach));
    if (!(Single(dx * dx + Single(dz * dz + Single(dy * dy))) < Single(reach * reach)))
        return 0;
    // Without a piece of their own they don't have to choose: they just take it when they walk over it
    if (Load32(ownData + kOwnPiece) == kNone || !True(Call(ctx, base, unit_can_take_equipment, character, equipment)))
        return 0;
    // Not from inside of some vehicles
    const uint32_t vehicle = Call(ctx, base, object_find_seat_value, character, 0u);
    if (vehicle != kNone && (Load32(TagData(Load32(Data(ctx, vehicle))) + 428) & kKeepsHandsBusy) != 0)
        return 0;

    // Offer it {what kind (2 bytes), +4 the object}
    const uint64_t before = Load64(best);
    const uint32_t offer = frame.Address(0);
    Store32(offer, kEquipmentOffer << 16);
    Store32(offer + 4, equipment);
    const uint32_t isNew = Call(ctx, base, player_offer_action, player_, offer, best);
    // If something is in between, take the offer back
    if (True(isNew) && !True(Call(ctx, base, player_can_reach_seat, Load32(player + kPlayerUnit), equipment)))
    {
        Store64(best, before);
        return 0;
    }
    return isNew;
})

// Picks up the weapon that is offered to a player, into the right or the left hand. A machine that doesn't decide asks the one that
// does.
//   In:  r3 the player
//        r4 rightHand: 1 for the right hand, 0 for the left one
//        r5 offer: what is offered; +4 the weapon
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821DDDF8, player_take_offered_weapon, {
    const uint32_t player_ = ctx.r3.u32, rightHand = ctx.r4.u32, offer = ctx.r5.u32;
    constexpr uint32_t kPickUp = 1, kPickUpToo = 9, kWeapons = 1 << 2;  // two kinds of offers; the type of the object
    constexpr uint32_t kIsHeldBy = 364;                                  // in a weapon's data
    constexpr uint32_t kHoldsUp = 1 << 3;                                // bit of a weapon: "must be put down" before another one can be taken
    constexpr uint32_t kActionSize = 52;
    GuestFrame frame(ctx, base, 144);
    // Is it an offer for a weapon, and has nobody else taken that in the meantime?
    if (Load16(offer) != kPickUp && Load16(offer) != kPickUpToo)
        return 0;
    if (!True(Call(ctx, base, reference_object_is_type, player_, kWeapons, offer)))
        return 0;
    const uint32_t weapon = Load32(offer + 4);
    if (Load32(Data(ctx, weapon) + kIsHeldBy) != kNone)
        return 0;
    // In which ways can they take it? One byte for each: into the right hand, into the left one, instead of the one in the right hand, instead of the
    // one in the left hand
    const uint32_t player = TlsElement(ctx, kPlayers, player_, kPlayerSize), ways = frame.Address(0), hand = True(rightHand) ? 0 : 1;
    if (!True(Call(ctx, base, unit_get_ways_to_take_weapon, Load32(player + kPlayerUnit), weapon, kNone, ways)))
        return 0;
    // Some weapons have to be put down first
    if (!IsClient(ctx))
        if (const uint32_t held = WeaponInHand(Data(ctx, Load32(player + kPlayerUnit)), hand);
            held != kNone && (Load32(TagData(Load32(Data(ctx, held))) + 428) & kHoldsUp) != 0)
            Call(ctx, base, player_put_weapon_down, player_, rightHand);
    // The number of the way: 3 into the right hand, 4 instead of the right one, 5 and 6 the same for the left hand
    uint32_t way = 3 + hand * 2;
    if (Load8(ways + hand) == 0)
    {
        if (Load8(ways + 2 + hand) == 0)
            return 0;
        ++way;
    }
    // Ask the console that decides
    if (IsClient(ctx))
    {
        Call(ctx, base, player_tell_weapon_pickup, Load32(player + kPlayerUnit), weapon, way);
        return 1;
    }
    // This one decides: take it. {which action, +4 the weapon, +8 how}
    const uint32_t action = frame.Address(16);
    SetToZero(action, kActionSize);
    Store32(action, actions::kWeaponPickup);
    Store32(action + 4, weapon);
    Store32(action + 8, way);
    return True(Call(ctx, base, object_submit_action, Load32(player + kPlayerUnit), action)) ? 1 : 0;
})

// Lets a player exchange the weapon in one hand for another one of their own that they carry.
//   In:  r3 the player
//        r4 rightHand: 1 for the right hand, 0 for the left one
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821DE068, player_reload_or_swap, {
    const uint32_t player_ = ctx.r3.u32, hand = True(ctx.r4.u32) ? 0 : 1;
    GuestFrame frame(ctx, base, 48);
    const uint32_t player = TlsElement(ctx, kPlayers, player_, kPlayerSize), character = Load32(player + kPlayerUnit);
    if (character == kNone)
        return 0;
    const uint32_t weapon = WeaponInHand(Data(ctx, character), hand);
    if (weapon == kNone)
        return 0;
    // May this hand hold it at all? The answer has one byte for each hand
    const uint32_t ways = frame.Address(0);
    if (!True(Call(ctx, base, unit_get_ways_to_take_weapon, character, weapon, kNone, ways)) || Load8(ways + hand) == 0)
        return 0;
    // A console that only takes part asks the one that decides
    if (IsClient(ctx))
    {
        Call(ctx, base, network_ask_weapon_pick_up, Load32(player + kPlayerUnit), hand);
        return 1;
    }
    return True(Call(ctx, base, unit_draw_weapon, Load32(player + kPlayerUnit), hand, 0u)) ? 1 : 0;
})

// Lets a player put the weapon in one of their hands down.
//   In:  r3 the player
//        r4 rightHand: 1 for the right hand, 0 for the left one
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821DE180, player_put_weapon_down, {
    const uint32_t player = ctx.r3.u32, hand = True(ctx.r4.u32) ? 0 : 1;
    GuestFrame frame(ctx, base, 16);
    const uint32_t character = Load32(TlsElement(ctx, kPlayers, player, kPlayerSize) + kPlayerUnit);
    if (character == kNone || WeaponInHand(Data(ctx, character), hand) == kNone)
        return 0;
    // A console that only takes part asks the one that decides
    if (IsClient(ctx))
    {
        Call(ctx, base, network_ask_weapon_drop, character, hand);
        return 1;
    }
    return Call(ctx, base, unit_begin_plain_task, character, hand == 0 ? uint32_t(actions::kPrimaryWeaponDrop)
        : uint32_t(actions::kSecondaryWeaponDrop));
})

// A player touches a "powerup", a ball that makes them stronger for a while: note the time, show it, play the sound, and delete the ball.
//   In:  r3 the player
//        r4 powerup: the ball
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821DE918, player_take_powerup, {
    const uint32_t player_ = ctx.r3.u32, powerup = ctx.r4.u32;
    constexpr uint32_t kGameText = 0x8203CD44, kWhatHappened = 0x8203CD4C;
    constexpr uint32_t kIsDeleted = 1 << 4;                    // bit of an object
    constexpr uint32_t kLastTime = 748;                        // in the player's entry: when they have taken each kind of powerup
    // the first kind; in the character's data: (2 bytes) how long the shield doesn't load yet
    constexpr uint32_t kWorksOnBody = 0, kWaitForShield = 272;
    constexpr uint32_t kUsers = 4;
    GuestFrame frame(ctx, base, 160);
    // Not twice
    const uint32_t data = Data(ctx, powerup), settings = Load32(TagData(Load32(data)) + 468);
    if ((Load8(ObjectEntry(ctx, powerup) + 2) & kIsDeleted) != 0)
        return player_;
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12), player = TlsElement(ctx, kPlayers, player_, kPlayerSize);
    Store32(player + kLastTime + Load32(settings) * 4, now);
    Call(ctx, base, argument_list_initialize, frame.Address(48), 0u, kWhatHappened, 1u, kGameText);
    // Show its text to each user at this console who has this player, but not if two or more play here
    for (uint32_t user = kNone; player_ != kNone;)
    {
        user = Call(ctx, base, player_next_user_get, player_, user);
        if (user == kNone)
            break;
        if (Short(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180) < 2 && user < kUsers)
            Call(ctx, base, chud_show_pickup_text, user, Load32(TagData(Load32(data)) + 280), 0u);
    }
    Call(ctx, base, player_begin_aim_effect, player_, Load32(data));
    // One kind works on the character itself: the shield loads right away
    if (Load32(settings) == kWorksOnBody && !IsClient(ctx))
        if (const uint32_t character = Load32(player + kPlayerUnit); character != kNone)
            Store16(Data(ctx, character) + kWaitForShield, 0);
    Call(ctx, base, object_break_completely, powerup, 0u, 0u, 0u, 0u);
    return Call(ctx, base, player_tell_picked_up_equipment, Load32(player + kPlayerUnit), Load32(data));
})

// A player touches a piece of equipment and takes it.
//   In:  r3 the player
//        r4 equipment: the piece
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821DEAD0, player_take_equipment, {
    const uint32_t player_ = ctx.r3.u32, equipment = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t data = Data(ctx, equipment);
    SetToZero(frame.Address(0), 52);
    Store32(frame.Address(4), equipment);
    // The action "take equipment", number 58
    Store32(frame.Address(0), 58);
    const uint32_t player = TlsElement(ctx, kPlayers, player_, 880);
    Call(ctx, base, object_submit_action, Load32(player + 40), frame.Address(0));
    Call(ctx, base, player_begin_aim_effect, player_, Load32(data));
    uint32_t user = kNone;
    // For each user at this console that has this player
    while (true)
    {
        if (player_ != kNone)
            user = Call(ctx, base, player_next_user_get, player_, user);
        if (user == kNone)
            break;
        if (Short(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180) >= 2 || int32_t(user) < 0 || int32_t(user) >= 4)
            continue;
        Call(ctx, base, chud_show_pickup_text, user, Load32(TagData(Load32(data)) + 280), 0u);
    }
    return Call(ctx, base, player_tell_picked_up_equipment, Load32(player + 40), Load32(data));
})

// Writes down which weapon somebody carries, and how full it is, so that they have it in the next level again.
//   In:  r3 the weapon
//        r4 out: gets {its number in the lists of weapons, rounds left, rounds in it, how much energy in hundredths}
// (name unconfirmed)
H3_REPLACE_INT(821DF078, weapon_remember_for_next_level, {
    constexpr uint32_t kHundred = 0x82022BA4;  // 100.0
    const uint32_t weapon = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, weapon);
    const uint32_t definition = TagData(Load32(data));
    uint32_t listNumber = 0;
    if (int32_t(Load32(definition + 1116)) > 0)
    {
        const uint32_t trigger = Load32(definition + 1120);
        const uint32_t projectile = Load32(trigger + 164);
        // The number may be in the tag of its shots, its trigger, or in its own
        if (projectile == kNone)
        {
            if (Load32(trigger + 196) == kNone)
                listNumber = uint32_t(Load8(definition + 828));
            else
            {
                const uint32_t fromTrigger = Load8(trigger + 148);
                listNumber = fromTrigger == 0 ? uint32_t(Load8(definition + 828)) : fromTrigger;
            }
        }
        else
        {
            const uint32_t fromProjectile = Load8(TagData(projectile) + 424);
            listNumber = fromProjectile == 0 ? uint32_t(Load8(definition + 828)) : fromProjectile;
        }
    }
    else
        listNumber = uint32_t(Load8(definition + 828));
    // The number is the "damage reporting type", which is different for each weapon
    Store16(out, listNumber);
    const double used = Real(data + 400);
    const double one = Real(kOne);
    const double hundred = Real(kHundred);
    const double half = Real(kHalf);
    Store16(out + 6, ToWhole(Single(Single(one - used) * hundred + half)));
    // Weapons with a battery have no magazines
    if (int32_t(Load32(definition + 1092)) <= 0)
        return ctx.r3.u32;
    Store16(out + 2, Load16(data + 570));
    Store16(out + 4, Load16(data + 574));
    return ctx.r3.u32;
})

// Makes a weapon again that somebody had in the level before, if this level has such a weapon.
//   In:  r3 source: what was written down
//        r4 owner: who gets it
//        r5 missingOut: gets 1 if there is no such weapon here
//   Out: r3 = the weapon, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821DF410, weapon_make_from_last_level, {
    const uint32_t source = ctx.r3.u32, owner = ctx.r4.u32, missingOut = ctx.r5.u32;
    constexpr uint32_t kAlmostOne = 0x82028BEC, kHundredth = 0x820334A8;
    constexpr uint32_t kUsed = 400, kShotsBesides = 570, kShotsInMagazine = 574;  // in a weapon's data: how much of its energy is gone; its shots
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 464);
    // {which kind of weapon it was (see weapon_remember_for_next_level), 0 for none, +2 its shots besides, +4 those in the magazine, +6 its energy in
    // percent}, 2 bytes each
    const uint32_t wanted = SignedShort(source);
    if (wanted == 0)
        return kNone;
    // Compare the number with each weapon in the list of the level: 48 bytes for each, +12 the tag
    const uint32_t scenario = Load32(kScenario), count = Load32(scenario + 296), list = Load32(scenario + 300);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t tag = Load32(list + i * 48 + 12);
        if (tag == kNone)
            continue;
        // The number can be in three places: with its shots, with its barrel if that does damage without a shot, or in the weapon itself
        const uint32_t definition = TagData(tag);
        bool isSame = false;
        if (int32_t(Load32(definition + 1116)) > 0)
        {
            const uint32_t barrel = Load32(definition + 1120), shot = Load32(barrel + 164);
            if (shot != kNone)
                isSame = Load8(TagData(shot) + 424) == wanted;
            else if (Load32(barrel + 196) != kNone)
                isSame = Load8(barrel + 148) == wanted;
        }
        if (!isSame && Load8(definition + 828) != wanted)
            continue;

        // This is it: make one, with the usual settings
        const uint32_t description = frame.Address(16);
        Store16(description + 340, 0);
        Store8(description + 347, 0);
        Call(ctx, base, object_description_begin, description, tag, owner, 0u);
        const uint32_t weapon = Call(ctx, base, object_new, description);
        if (weapon == kNone)
            break;
        // Give it the same shots, if it is a weapon with a magazine
        const uint32_t data = Data(ctx, weapon);
        if (int32_t(Load32(TagData(Load32(data)) + 1092)) > 0)
        {
            Store16(data + kShotsInMagazine, Load16(source + 4));
            Store16(data + kShotsBesides, Load16(source + 2));
        }
        // And the same energy. What is almost full counts as full, and what is almost empty as empty
        const double hundredth = Real(kHundredth), isGone = Single(ToReal(100u - SignedShort(source + 6)) * hundredth);
        StoreFloat(data + kUsed, isGone);
        if (isGone < hundredth)
            StoreFloat(data + kUsed, Real(kZero));
        if (Real(data + kUsed) > Real(kAlmostOne))
            StoreFloat(data + kUsed, Real(kOne));
        return weapon;
    }
    // This level doesn't have it
    Store8(missingOut, 1);
    return kNone;
})

// Gives a character the weapons and grenades that their player had in the level before.
//   In:  r3 source: what was written down; +0 1 if there is something
//        r4 the character
//   Out: r3 = 1 if they got everything
// (name unconfirmed)
H3_REPLACE_INT(821DF5D8, player_give_things_from_last_level, {
    const uint32_t source = ctx.r3.u32, character = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    if (Load8(source) == 0)
        return 0;
    const uint32_t data = Data(ctx, character);
    Call(ctx, base, unit_empty_hands, character);
    Store8(frame.Address(0), 0);
    // {(byte) is there something, +2, +10 and +18 the weapons, 8 bytes each, +26 how many grenades of each kind}
    const uint32_t firstWeapon = Call(ctx, base, weapon_make_from_last_level, source + 2, character, frame.Address(0));
    const uint32_t thirdWeapon = Call(ctx, base, weapon_make_from_last_level, source + 18, character, frame.Address(0));
    const uint32_t secondWeapon = Call(ctx, base, weapon_make_from_last_level, source + 10, character, frame.Address(0));
    const uint32_t isMissing = Load8(frame.Address(0));
    // Four kinds of grenades; the first one that they have is ready
    for (uint32_t grenadeKind = 0; grenadeKind < 4; ++grenadeKind)
    {
        const uint32_t grenades = data + 652;
        Store8(grenades + grenadeKind, 0);
        const uint32_t count = Load8(source + 26 + grenadeKind);
        Store8(grenades + grenadeKind, count);
        if (Load8(data + 651) == 255 && int8_t(count) > 0)
        {
            Store8(data + 650, Signed8(grenadeKind));
            Store8(data + 651, Signed8(grenadeKind));
        }
    }
    uint32_t answer = (isMissing == 0 ? 1u : 0u);
    // Now the weapons
    if (firstWeapon != kNone)
    {
        const uint32_t isGiven = Call(ctx, base, unit_give_weapon, character, firstWeapon, 1u);
        if (!True(isGiven))
        {
            Call(ctx, base, object_delete, firstWeapon);
            answer = 0;
        }
    }
    if (secondWeapon != kNone)
    {
        const uint32_t isGivenToo = Call(ctx, base, unit_give_weapon, character, secondWeapon, 1u);
        if (!True(isGivenToo))
        {
            Call(ctx, base, object_delete, secondWeapon);
            answer = 0;
        }
    }
    if (thirdWeapon == kNone)
        return answer;
    // (7: on the back, for the third weapon. It doesn't matter if that fails)
    const uint32_t isGivenThird = Call(ctx, base, unit_give_weapon, character, thirdWeapon, 7u);
    if (!True(isGivenThird))
    {
        Call(ctx, base, object_delete, thirdWeapon);
        return 0;
    }
    return answer;
})

// Lets a player who changes the map put down what they hold, and leave the state in which they fly around.
//   In:  r3 the player
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821DF760, forge_player_let_go, {
    const uint32_t player = ctx.r3.u32;
    constexpr uint32_t kMainThread = 1, kMayChange = 3;
    constexpr uint32_t kPlaceOfMap = 24;  // in an object's data (2 bytes): which thing of the map it is, 0xFFFF for none
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Only while the map is changed in Forge, and only if they do that and don't walk around as a normal player
    if (!True(Call(ctx, base, forge_is_running)))
        return ctx.r3.u32;
    const uint32_t heldAt = frame.Address(0);
    Store32(heldAt, kNone);
    if (!True(Call(ctx, base, player_is_forge_monitor, player, heldAt, 0u)))
        return ctx.r3.u32;
    // They hold a thing of the map: let go of it
    if (const uint32_t held = Load32(heldAt); held != kNone)
        if (const uint32_t data = Data(ctx, held); Load16(data + kPlaceOfMap) != 0xFFFF)
        {
            // May this thread change the world just now?
            const bool mayChange = Load8(Load32(ctx.r13.u32) + 548) == 0 && TlsSlot(ctx, tls::kThreadIndex) == kMainThread
                && True(Call(ctx, base, game_state_heap_mapped_unlocked, kMayChange));
            ctx.f1.f64 = Real(kZero);
            Call(ctx, base, forge_let_go_of_index, SignedShort(data + kPlaceOfMap), 0u, mayChange ? 0u : 1u);
        }
    // They fly around in a body for builders: that one goes away
    const uint32_t flyingBody = Call(ctx, base, player_find_hidden_body, player);
    if (flyingBody != kNone && !IsClient(ctx))
        Call(ctx, base, object_delete, flyingBody);
    return Call(ctx, base, forge_player_change_mode, player);
})

// A player leaves the game: their character dies or goes away, and nobody at this console belongs to them any more.
//   In:  r3 the player
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821DF898, player_leave_game, {
    const uint32_t player_ = ctx.r3.u32;
    constexpr uint32_t kUnits = 4099;                                     // characters, vehicles and creatures
    constexpr uint32_t kLastEnemy = 804;                                  // in a unit's data: the player who has hit it last
    constexpr uint32_t kIsRemoved = 1 << 12, kIsOldBody = 1 << 1;         // bits of a unit (+276), and of a dead one (+282, byte)
    constexpr uint32_t kUsers = 4, kAiStateSize = 44;                     // the users of a console, and what the AI knows about each
    constexpr uint32_t kUserOfPlayer = 13 * 4, kPlayerOfUser = 9 * 4;     // in kPlayerMappingGlobals: two lists, and at +2 how many players there are
    constexpr uint32_t kIsActive = 1 << 0;                                // bit of a player
    GuestFrame frame(ctx, base, 112);
    const uint32_t scope = frame.Address(0), search = frame.Address(16);
    Store32(scope, Call(ctx, base, resource_loader_hold_for_thread));
    Call(ctx, base, forge_player_let_go, player_);
    // Their character is taken out of the world
    const uint32_t player = TlsElement(ctx, kPlayers, player_, kPlayerSize);
    if (const uint32_t character = Load32(player + kPlayerUnit); character != kNone)
    {
        const uint32_t data = Data(ctx, character);
        Store32(data + 276, Load32(data + 276) | kIsRemoved);
        Call(ctx, base, object_wake, character);
    }
    // On a console that doesn't decide: nobody may think any more that this player has hit them
    if (IsClient(ctx))
    {
        BeginObjectSearch(search, kUnits);
        while (True(Call(ctx, base, object_iterator_next, search)))
            if (const uint32_t unit = Load32(search); Load32(unit + kLastEnemy) == player_)
                Store32(unit + kLastEnemy, kNone);
    }
    Call(ctx, base, player_set_unit, player_, kNone);
    // The body of their last life may go away from now on
    if (const uint32_t body = Load32(player + kPlayerOldUnit); body != kNone)
        if (const uint32_t data = Data(ctx, body); (Load8(data + 282) & kIsOldBody) != 0)
            Store32(data + 288, Load32(TlsSlot(ctx, kGameTime) + 12));
    Store32(player + kPlayerOldUnit, kNone);
    Call(ctx, base, simulation_player_removed, player_);

    // They have no console, no address and no controller now
    Store16(player + kPlayerConsole, kNone);
    SetToZero(player + 20, 6);
    Store16(player + 28, kNone);
    Store32(player + 32, kNone);
    Call(ctx, base, player_set_local_place, player_, kNone);
    const uint32_t mapping = TlsSlot(ctx, tls::kPlayerMappingGlobals), userAt = mapping + kUserOfPlayer + uint32_t(uint16_t(player_)) * 4;
    if (const uint32_t user = Load32(userAt); user != kNone)
    {
        Store32(mapping + kPlayerOfUser + user * 4, kNone);
        Store32(userAt, kNone);
        Store16(mapping + 2, Load16(mapping + 2) - 1u);
    }
    Call(ctx, base, player_mapping_forget_player, player_);
    // Note that they have left, and when. There is one player less
    Store32(player + kPlayerBits, (Load32(player + kPlayerBits) | kHasLeft) & ~kIsActive);
    Store32(player + 16, Load32(TlsSlot(ctx, kGameTime) + 12));
    const uint32_t globals = TlsSlot(ctx, tls::kPlayersGlobals);
    Store32(globals, Load32(globals) - 1);
    Call(ctx, base, engine_player_leaves, player_);
    // In the campaign the AI forgets them, too
    if (Load32(TlsSlot(ctx, kGame) + 16) == kCampaign)
        for (uint32_t i = 0; i < kUsers; ++i)
            if (const uint32_t state = TlsSlot(ctx, tls::kAiPlayerStates) + i * kAiStateSize; Load32(state) == player_)
                Store32(state, kNone);
    Call(ctx, base, controllers_give_to_players, 0u);
    return Call(ctx, base, thread_scratch_release, scope);
})

// Checks whether all numbers in the description of a player's look are in their range. It may come from another machine.
//   In:  r3 the look
//   Out: r3 = 1 or 0
H3_REPLACE_INT(821E0460, player_look_is_valid, {
    const uint32_t look = ctx.r3.u32;
    constexpr uint32_t kSymbols = 80, kBackgrounds = 48, kArmors = 32, kArmorParts = 2 * 4;  // four parts of armor for each kind of body
    constexpr uint32_t kKnownBits = 7;
    // Is this number of the look at least "least", and smaller than "end"?
    const auto IsBetween = [&](uint32_t at, int32_t least, int32_t end) { return Byte(look + at) >= least && Byte(look + at) < end; };
    // The colors of the armor: 0 to 31, or -1 for none
    for (uint32_t i = 0; i < 3; ++i)
        if (!IsBetween(1 + i, -1, 32))
            return 0;
    // The kind of body: 0 a human, 1 an Elite
    if (!IsBetween(4, 0, 2))
        return 0;
    // Their symbol: a picture in front of another one
    if (Load8(look + 6) >= kSymbols || Load8(look + 7) >= kBackgrounds)
        return 0;
    for (uint32_t i = 0; i < kArmorParts; ++i)
        if (Load8(look + 14 + i) >= kArmors)
            return 0;
    // Only three bits have a meaning
    if ((Load8(look + 8) & ~kKnownBits) != 0)
        return 0;
    // The three colors of the symbol
    for (uint32_t i = 0; i < 3; ++i)
        if (!IsBetween(9 + i, 0, 32))
            return 0;
    // This must be empty
    return Load16(look + 12) == 0 ? 1 : 0;
})

// Gets a new piece of memory in which the main thread writes the table of players.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(821E08B8, players_state_write_begin, {
    constexpr uint32_t kGameStateConnectPlayers = 0x821D7550;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kPlayers, kGameStateConnectPlayers);
})

// Ends the writing of the table of players.
//   In:  r3 scope: +4 which piece it is
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E0958, players_state_write_end, {
    const uint32_t scope = ctx.r3.u32;
    Store32(tls::kPlayers + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(scope + 4));
})

// Gets a new piece of memory in which the main thread writes what is known about all players together.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(821E0978, players_globals_write_begin, {
    constexpr uint32_t kGameStateSetPlayersGlobals = 0x821D7568;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kPlayersGlobals, kGameStateSetPlayersGlobals);
})

// The same as the function before, without the text that says what for.
//   In:  r3 scope: gets which piece it is
//        r4 bytes: and r5: only handed on
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(821E0A18, players_globals_write_begin_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t scope = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, players_globals_write_begin, scope, name, kPlace, bytes);
})

// Ends the writing of what is known about all players together.
//   In:  r3 scope: +4 which piece it is
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E0A30, players_globals_write_end, {
    const uint32_t scope = ctx.r3.u32;
    const uint32_t buffer = Load32(scope + 4);
    Store32(tls::kPlayersGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, buffer);
})

// Prepares the part for saved films when the program starts, and makes the folder for them if there is none.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E0A50, saved_film_begin_program, {
    constexpr uint32_t kFolder = 0x8203E674, kBuffersUser = 0x8275DDC0, kUnknown8295E5A8 = 0x8295E5A8, kUnknown8295E5B1 = 0x8295E5B1,
        kUnknown8295E601 = 0x8295E601, kUnknown8295E602 = 0x8295E602;
    GuestFrame frame(ctx, base, 288);
    // The film's file, and 64 KB of memory for it
    Call(ctx, base, film_streams_clear, kFilmFile);
    Call(ctx, base, stream_buffers_make, kFilmStream, kBuffersUser, 0x10000u);
    // No film is written or played
    Store8(kFilm, 0);
    Store8(kUnknown8295E5B1, 1);
    Store8(kUnknown8295E601, 0);
    Store8(kFilmMayWrite, 0);
    Store8(kFilmIsOpen, 0);
    Store32(kFilmFirstPlace, kNone);
    Store8(kUnknown8295E5A8, 0);
    Store8(kUnknown8295E602, 0);
    Call(ctx, base, film_state_clear);
    // The folder where the last matches are kept by themselves
    const uint32_t folder = Call(ctx, base, file_reference_make, frame.Address(0), kFolder, 1u);
    if (folder != 0)
    {
        const uint32_t exists = Call(ctx, base, file_exists, frame.Address(0));
        if (!True(exists))
            Call(ctx, base, folder_make_all, frame.Address(0));
    }
    Store8(kFilmsAreReady, 1);
    Store32(kFilmStates, 0);
    Call(ctx, base, film_states_clear);
    return Call(ctx, base, film_clip_forget);
})

// Prepares the film for a new level. When a film is played, the level must be exactly the one that it was recorded in; otherwise the
// player gets a message.
//   In:  r3 first: only handed back
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821E0B68, saved_film_initialize_for_new_map_helper, {
    constexpr uint32_t kFilmChecksumSize = 0x8294E5CC, kFilmChecksum = 0x8294E5D0;  // of the level that the film was recorded in
    constexpr uint32_t kChecksumBytes = 60, kIsAnotherLevel = 15;                   // the message for the player
    GuestFrame frame(ctx, base, 64);
    // Not in the menu, and not if the same level goes on
    if (Load32(TlsSlot(ctx, kGame) + 16) == kMainMenu || Load8(kLevelIsKept) != 0)
        return ctx.r3.u32;
    Call(ctx, base, film_state_clear);
    if (!True(Call(ctx, base, game_is_playback)))
        return ctx.r3.u32;

    if (True(Call(ctx, base, game_is_playback_not_3)))
    {
        // Compare the checksum of the level with the one in the film
        const uint32_t size = frame.Address(0), where = frame.Address(4);
        Store32(size, 0);
        Store32(where, 0);
        bool isRight = false;
        if (True(Call(ctx, base, kept_memory_get_level_checksum, size, where)))
        {
            // (In the campaign not everything of it has to be the same)
            const bool isBegun = True(Call(ctx, base, game_is_begun)), isInCampaign = isBegun && Load32(TlsSlot(ctx, kGame) + 16) == kCampaign;
            isRight = Load32(size) == kChecksumBytes
                && True(Call(ctx, base, level_checksum_is_same, Load32(where), Load32(kFilmChecksumSize), kFilmChecksum, isInCampaign ? 0u : 1u));
        }
        if (!isRight && Load8(kFilmHasProblem) == 0)
        {
            Store8(kFilmHasProblem, 1);
            Store32(kFilmProblem, kIsAnotherLevel);
        }
    }
    // Remember the numbers that the film begins with, and forget everything about the last film
    Store32(kFilmShownTick, Load32(TlsSlot(ctx, kGame) + 324));
    Call(ctx, base, film_states_clear);
    Store32(kFilmStatesLast, Load32(TlsSlot(ctx, kGame) + 328));
    Call(ctx, base, film_clip_forget);
    Call(ctx, base, XEnableScreenSaver, 0u);
    Store8(kFilmSoundWaits, 0);
    return ctx.r3.u32;
})

// Makes what is needed to read a film from the hard disk, but only where films can be.
//   In:  r3 stage: where the program is
// (name unconfirmed)
H3_REPLACE_INT(821E0CE8, film_streams_begin, {
    constexpr uint32_t kHistoryFile = 0x82040954;
    const uint32_t stage = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Films are only possible in these two stages of the program: probably a match and the campaign
    if (!(stage == 3 || stage == 5))
        return stage;
    // 19 MB for states of the game, so that one can go back in a film. They are kept in this file, too
    Call(ctx, base, film_buffers_allocate, kFilmBuffers);
    const uint32_t file = Call(ctx, base, downloaded_file_get);
    const uint32_t users = Load32(kFilmBuffersHolds);
    const uint32_t usersLeft = users - 1;
    Store32(kFilmBuffersHolds, usersLeft);
    if (usersLeft == 0)
        Store32(kFilmBuffersLess, usersLeft);
    Call(ctx, base, stream_open, file, kHistoryFile, 2u, 0u);
    // And what is needed to cut pieces out of a film
    const uint32_t worked = Call(ctx, base, stream_buffers_make, kClipFile, kFilmStreamMemoryUser, 4096u);
    if (!True(worked))
        return worked;
    Call(ctx, base, film_streams_clear, kClipFilm);
    return Call(ctx, base, stream_buffers_make, kClipStream, kFilmStreamMemoryUser, 0x10000u);
})

// Closes everything that is needed to read a film.
// (name unconfirmed)
H3_REPLACE_INT(821E0DC0, film_streams_end, {
    constexpr uint32_t kFiles = 2, kReadingFiles = 0x82F02D20, kFileSize = 152;  // two files behind each other, which several places use
    constexpr uint32_t kIsWritten = 1;                                           // state of the file with a clip
    GuestFrame frame(ctx, base, 32);
    // A clip is being made: write what is still missing. Then close all files, and forget their buffers
    if (Load32(kClipFileState) == kIsWritten)
        Call(ctx, base, film_clip_fill_block);
    Call(ctx, base, stream_close, kClipFile);
    Call(ctx, base, stream_buffers_dispose, kClipFile, kFilmStreamMemoryUser);
    Call(ctx, base, film_file_finish, kClipFilm);
    Call(ctx, base, film_file_finish, kClipFilm);
    Call(ctx, base, stream_buffers_dispose, kClipStream, kFilmStreamMemoryUser);
    Call(ctx, base, film_clip_forget);
    // One user less for the memory of films. After the last one, nothing is taken away from it any more
    const auto LetGo = [] {
        const uint32_t usersLeft = Load32(kFilmBuffersHolds) - 1;
        Store32(kFilmBuffersHolds, usersLeft);
        if (usersLeft == 0)
            Store32(kFilmBuffersLess, 0);
    };
    if (Load8(kFilmBuffers) != 0)
    {
        for (uint32_t i = 0; i < kFiles; ++i)
            Call(ctx, base, stream_finish_reading, kReadingFiles + i * kFileSize);
        const uint32_t file = Call(ctx, base, downloaded_file_get);
        LetGo();
        Call(ctx, base, stream_close, file);
    }
    // The states of the film are still open
    const uint32_t states = Load32(kFilmStates);
    uint32_t left = states;
    if (states != 0)
    {
        left = Call(ctx, base, stream_finish_reading, states);
        LetGo();
        Store32(kFilmStates, 0);
    }
    if (Load8(kFilmBuffers) == 0)
        return left;
    // Give the memory back {(byte) 1 it is there, .., +4 where, +8 how large}
    for (uint32_t i = 0; i < kFiles; ++i)
        Call(ctx, base, stream_buffers_dispose, kReadingFiles + i * kFileSize, 0u);
    Store32(kFilmBuffers + 4, 0);
    Store32(kFilmBuffers + 8, 0);
    Store8(kFilmBuffers, 0);
    return ctx.r3.u32;
})

// Tells whether points are counted in a game: always in multiplayer, and in the campaign when the level's description says so.
//   In:  r3 options: the options of the game
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821E10C0, game_options_allow_scoring, {
    const uint32_t options = ctx.r3.u32;
    GuestFrame frame(ctx, base, 880);
    const uint32_t gameKind = Load32(options);
    if (gameKind != 1)
    {
        if (gameKind != 2)
            return 0;
        return 1;
    }
    // Look the campaign's level up in the table of levels; bit 3 of its description
    const uint32_t isFound = Call(ctx, base, level_table_find, Load32(kCampaignLevels), Load32(options + 32), frame.Address(0));
    if (True(isFound))
        return (uint32_t(Load16(frame.Address(2))) >> 3) & 1;
    return 0;
})
