// More functions of the game's core: data of the level while it is loaded, messages from other consoles, how the AI aims, and the end of
// sounds.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82084468, game_state_get_for_reading);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820880C0, tracked_set_add_view);
H3_GAME_FUNCTION(82088450, shared_thing_change);
H3_GAME_FUNCTION(82088BD8, resource_list_hold);
H3_GAME_FUNCTION(8208F070, network_messages_receive);
H3_GAME_FUNCTION(8208F290, network_receive_from);
H3_GAME_FUNCTION(8208F2B0, network_get_last_error);
H3_GAME_FUNCTION(8208F7E8, wanted_file_step);
H3_GAME_FUNCTION(82093358, level_of_eight_to_five);
H3_GAME_FUNCTION(820952D8, menu_session_find);
H3_GAME_FUNCTION(8209BC18, bsp3d_find_leaf);
H3_GAME_FUNCTION(820A1150, clusters_find_connected);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AAF90, script_thread_evaluate);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820C09B8, projectile_plan_shot);
H3_GAME_FUNCTION(820C0AA8, projectile_get_ai_velocity_scale);
H3_GAME_FUNCTION(820C0B78, points_get_direction_and_distance);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820DF848, animation_state_holds);
H3_GAME_FUNCTION(820DF8C0, animation_state_move_to_frame);
H3_GAME_FUNCTION(820E8A20, animation_graph_search_next);
H3_GAME_FUNCTION(820FA848, sound_release_permutation);
H3_GAME_FUNCTION(82112990, objects_collect_garbage);
H3_GAME_FUNCTION(82120A90, keyed_pair_find);
H3_GAME_FUNCTION(82122D10, structure_bsp_get_resources);
H3_GAME_FUNCTION(82137AA8, recording_use_ended);
H3_GAME_FUNCTION(82137B38, decoded_sound_feed);
H3_GAME_FUNCTION(8213B1A8, sound_end);
H3_GAME_FUNCTION(8219A168, pass_collect_level_numbers);
H3_GAME_FUNCTION(821A76D8, sound_channel_reset);
H3_GAME_FUNCTION(821C1DD8, wait_list_enter);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(82200528, looping_sound_find_newest);
H3_GAME_FUNCTION(8221C4F8, list_pair_second_get);
H3_GAME_FUNCTION(822299D0, structure_bsps_collect_marked_clusters);
H3_GAME_FUNCTION(8224D840, script_thread_stack_allocate);
H3_GAME_FUNCTION(822AA950, waiting_entry_take);
H3_GAME_FUNCTION(822B2F50, solid_tree_search_line);
H3_GAME_FUNCTION(82317420, fiber_holder_release);
H3_GAME_FUNCTION(82340750, aim_with_gravity);
H3_GAME_FUNCTION(823C1150, network_choose_partner);
H3_GAME_FUNCTION(823C13B8, voice_send_own);
H3_GAME_FUNCTION(823C14F8, player_update_voice_state);
H3_GAME_FUNCTION(823C18D8, voice_update_player);
H3_GAME_FUNCTION(823C1B20, voice_choose_rules);
H3_GAME_FUNCTION(823C2168, network_users_refresh);
H3_GAME_FUNCTION(823C22B0, voice_register_players);
H3_GAME_FUNCTION(8241E008, voice_update_listeners);
H3_GAME_FUNCTION(8241FA38, network_statistics_update);
H3_GAME_FUNCTION(824426A8, address_from_system);
H3_GAME_FUNCTION(8255DF98, flock_box_contains);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259FA48, QueryPerformanceCounter);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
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

    // Places in the game's memory
    constexpr uint32_t kThree = 0x820242D4;  // 3
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kThirty = 0x8202AF7C;  // 30 pictures of an animation in a second
    // for each kind of object that scripts know: a bit for each kind of object that is one of them
    constexpr uint32_t kUnitKinds = 0x82034174;
}

// Which level is played or was chosen last: the number of the campaign and the number of the map.
//   In:  r3 campaignAt: gets the campaign's number, 1 if nothing is known
//        r4 mapAt: gets the map's number, 3005 if nothing is known
H3_REPLACE_INT(820843F0, game_state_get_level, {
    const uint32_t campaignAt = ctx.r3.u32, mapAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // {(byte) is something known, +4 the campaign, +8 the map}
    const uint32_t state = Call(ctx, base, game_state_get_for_reading), campaign = Load32(state + 4), map = Load32(state + 8);
    const uint32_t isKnown = Load8(state);
    Store32(campaignAt, campaign);
    Store32(mapAt, map);
    if (isKnown != 0 && campaign != kNone && map != kNone)
        return state;
    // Nothing is known yet: the first map of the campaign
    Store32(campaignAt, 1);
    Store32(mapAt, 3005);
    return state;
})

// Gives back the memory that an object for loading holds, and forgets it.
//   In:  r3 loader: the object {.., +39000 what it holds}
// (name unconfirmed)
H3_REPLACE_INT(82085070, inflate_unpacker_forget, {
    const uint32_t loader = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The original lets both parts go with the same address, one after the other
    const uint32_t memory = Load32(loader + 39000) + 6192;
    Call(ctx, base, fiber_holder_release, memory);
    const uint32_t result = Call(ctx, base, fiber_holder_release, memory);
    Store32(loader + 39000, 0);
    return result;
})

// Does a piece of a resource belong to a block that others use too, and is that block there?
//   In:  r3 resource: {.., +4 the level's lists {.., +12 pairs of 8 bytes}, +8 which of them (2 bytes), .., +24 the blocks that are there}
//        r4 piece: which piece, 64 bytes each {.., +32 bits: 2 it belongs to such a block, +34 which one}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82086918, resource_piece_is_shared, {
    const uint32_t resource = ctx.r3.u32, piece = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t list = Load32(Load32(resource + 4) + 12) + Signed16(Load32(resource + 8)) * 8, pieces = Load32(Load32(list + 4) + 92);
    const uint32_t entry = pieces + uint32_t(uint16_t(piece)) * 64, isShared = Load16(entry + 32) >> 1 & 1;
    // It is only there if the resource knows this block
    if (isShared != 0 && Call(ctx, base, list_pair_second_get, Load32(resource + 24), SignedShort(entry + 34)) == kNone)
        return 0;
    return isShared;
})

// Takes the next empty note from the list of those that nobody uses, writes into it what is loaded now, and makes it the one that all
// threads read.
//   In:  r3 loader: {.., +208 the things that are followed, .., +320 the notes, .., +352 the list of free ones}
//   Out: r3 = what the last function leaves, or 0 if no note was free
// (name unconfirmed)
H3_REPLACE_INT(82088058, resource_changes_begin_view, {
    const uint32_t loader = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t note = Call(ctx, base, waiting_entry_take, loader + 352, 0u);
    if (note == 0)
        return 0;
    Call(ctx, base, tracked_set_add_view, loader + 208, note);
    return Call(ctx, base, shared_thing_change, loader + 320, note);
})

// Holds the list of loaded resources for this thread, so that nothing in it is given up while the thread works with it.
//   Out: r3 = 1, or 0 if the thread holds it already
// (name unconfirmed)
H3_REPLACE_INT(82088B10, resource_loader_hold_for_thread, {
    constexpr uint32_t kLevel = 40, kIsHeld = 176236, kHeldLists = 176244, kWaitList = 176252, kNewestList = 176260;  // in the loader
    GuestFrame frame(ctx, base, 32);
    const auto OfThread = [&](uint32_t row) { return row + TlsSlot(ctx, tls::kThreadIndex) * 4; };  // each thread has a place in these rows
    const uint32_t loader = Load32(kDataLoader), level = Load32(loader + kLevel);
    // Once is enough
    if (level != kNone && Load32(OfThread(Load32(loader + kIsHeld))) != 0)
        return 0;
    // Take the list as it is now, and note it for this thread
    if (level != kNone)
    {
        Call(ctx, base, wait_list_enter, Load32(loader + kWaitList));
        const uint32_t lists = Load32(loader + kHeldLists);
        Store32(OfThread(lists), Call(ctx, base, resource_list_hold, Load32(loader + kNewestList)));
        Store32(OfThread(Load32(loader + kIsHeld)), 1);
    }
    Call(ctx, base, pass_collect_level_numbers, TlsSlot(ctx, tls::kThreadIndex));
    return 1;
})

// Reads all messages that have come from other consoles. The clock stands still meanwhile, so that all of them get the same time.
//   In:  r3 leftover: comes back if there is no network
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8208EFE8, network_read_messages_now, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (Load8(kNetworkIsReady) == 0)
        return leftover;
    // Stop the clock
    Store8(kNetworkIsRead, 1);
    Store8(kClockIsHeld, 1);
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(kHeldTime, now);
    // Read them
    Call(ctx, base, network_messages_receive, Load32(kNetworkLinks));
    // The clock goes on
    Store8(kClockIsHeld, 0);
    const uint32_t later = Call(ctx, base, system_milliseconds);
    Store32(kHeldTime, later);
    Store8(kNetworkIsRead, 0);
    return later;
})

// Takes one packet that has come from another console, and gives its sender.
//   In:  r3 socket: the connection of the operating system
//        r4 buffer: gets the packet, 4096 bytes at most
//        r6 senderAt: gets the sender's address
//   Out: r3 = how many bytes, -3: the network can't be used or an error, -2: nothing has come
// (name unconfirmed)
H3_REPLACE_INT(8208F1C0, network_socket_receive, {
    const uint32_t socket = ctx.r3.u32, buffer = ctx.r4.u32, senderAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    // An empty address
    Store8(frame.Address(16), 0);
    Call(ctx, base, memory_fill, frame.Address(17), 0u, 27u);
    Store32(frame.Address(0), 28);
    const uint32_t isAllowed = Load8(kNetworkCanBeUsed);
    if (isAllowed == 0 || Load8(kNetworkHasBegun) == 0)
        return 0xFFFFFFFD;
    const uint32_t size = Call(ctx, base, network_receive_from, Load32(socket), buffer, 4096u, 0u, frame.Address(16), frame.Address(0));
    // Error 10035: nothing there at the moment
    if (int16_t(size) == -1)
    {
        const uint32_t lastError = Call(ctx, base, network_get_last_error);
        return ((lastError - 10035) == 0 ? 1u : 0u) - 3;
    }
    Call(ctx, base, address_from_system, Load32(frame.Address(0)), frame.Address(16), senderAt);
    return Signed16(size);
})

// How far is a file that was asked for? Before that it does the next step for it.
//   In:  r3 file: {.., +1640 its state, .., +1652 where its data is, .., +1660 how much}
//        r4 dataAt: 0, or gets where the data is
//        r5 sizeAt: 0, or gets how much it is
//   Out: r3 = the state in the simpler form that others use
// (name unconfirmed)
H3_REPLACE_INT(820932E8, wanted_file_get_state, {
    const uint32_t file = ctx.r3.u32, dataAt = ctx.r4.u32, sizeAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Each time that somebody asks, the work goes on a little
    Call(ctx, base, wanted_file_step, file);
    if (dataAt != 0)
        Store32(dataAt, 0);
    // 4 and 5: the data is there
    if (const uint32_t state = Load32(file + 1640); state == 4 || state == 5)
    {
        if (dataAt != 0)
            Store32(dataAt, Load32(file + 1652));
        if (sizeAt != 0)
            Store32(sizeAt, Load32(file + 1660));
    }
    // Others only need to know: 1 it is still on its way, 2 it is there, 3 it has failed, 4 there is no such file
    return Call(ctx, base, level_of_eight_to_five, Load32(file + 1640));
})

// Keeps the voices of all players up to date: who may speak with whom, who listens, and what this console sends.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(820951B0, voices_update, {
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(0), 0);
    Store32(kVoiceSessionKind, 0);
    // For which kind of session is it?
    const uint32_t hasSession = Call(ctx, base, menu_session_find, frame.Address(0));
    if (True(hasSession))
    {
        const uint32_t kind = Load32(Load32(frame.Address(0)) + 20);
        if (kind == 2 || kind == 1)
            Store32(kVoiceSessionKind, kind);
    }
    // Who may speak with whom?
    Call(ctx, base, voice_choose_rules);
    if (Load8(kVoicesAreReady) == 0 || Load32(kVoiceSessionKind) == 0)
        Store32(kVoiceRules, 0);
    // Who is there?
    const uint32_t refreshed = Call(ctx, base, network_users_refresh);
    uint32_t mayTalk = 0;
    if (Load8(kVoicesAreReady) != 0)
        mayTalk = (Load32(kVoiceRules) != 0 ? 1u : 0u);
    uint32_t answer = refreshed;
    if (!True(mayTalk))
        return answer;
    Call(ctx, base, voice_register_players);
    // Each player: bit 4: somebody is there, bit 2: the state of the voice has changed
    for (uint32_t player = 0; player < 16; ++player)
    {
        const uint32_t bits = Load8(kVoicePlayers + player * 36);
        if ((bits & 4) != 0)
        {
            if ((bits & 2) == 0)
                Call(ctx, base, voice_update_player, player);
            else
                Call(ctx, base, player_update_voice_state, player);
        }
    }
    // Send and listen
    Call(ctx, base, network_choose_partner);
    Call(ctx, base, network_statistics_update);
    if (Load8(kMicrophonesAreReady) != 0)
        Call(ctx, base, voice_update_listeners);
    return Call(ctx, base, voice_send_own);
})

// Finds in which part of the level a point is, and in which small piece of it. It looks through all parts that are loaded.
//   In:  r3 the point, three numbers
//        r4 partAt: gets the number of the part
//   Out: r3 = the piece (leaf of the tree that divides the room), or kNone if the point is outside or inside of something solid
H3_REPLACE_INT(8209BB88, level_find_leaf_of_point, {
    const uint32_t point = ctx.r3.u32, partAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kParts = 16;  // a level has at most so many
    const uint32_t loaded = Load32(kActiveParts);
    for (uint32_t part = 0; part < kParts; ++part)
    {
        // Only parts that are loaded
        if ((ShiftBit(part) & loaded) == 0)
            continue;
        // Each part has a tree that divides the room again and again; its last branches are the leaves
        const uint32_t tree = Call(ctx, base, structure_bsp_get_resources, part), leaf = Call(ctx, base, bsp3d_find_leaf, tree, 0u, point);
        if (leaf == kNone)
            continue;
        Store32(partAt, part);
        return leaf;
    }
    return kNone;
})

// Searches the first solid surface that a line hits, in the solid parts of the level or of a model. It fills in the order for the
// search.
//   In:  r3 flags: what counts, one bit for each kind of surface
//        r4 solid: the solid parts
//        r5 about: 0, or what more is known about the solid parts
//        r6 paneCount: how many surfaces there are that can break
//        r7 broken: which of them are broken, one bit each
//        r8 from: where the line begins
//        r9 way: its direction and length
//        f1 farthest: which part of the line is tested at most, 1 = all of it
//        r1 + 84 found: gets what was hit {how far, .., +24 how many rooms the line passed}
//   Out: r3 = 1 if something is in the way
// (name unconfirmed)
H3_REPLACE_INT(8209E5D0, collision_bsp_test_line, {
    const uint32_t flags = ctx.r3.u32, solid = ctx.r4.u32, about = ctx.r5.u32, paneCount = ctx.r6.u32, broken = ctx.r7.u32, from = ctx.r8.u32,
                   way = ctx.r9.u32;
    const uint32_t found = Load32(ctx.r1.u32 + 84);
    const double farthest = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // The order for the search in the tree {the arguments, .., +32 and +40 the surfaces that it came from, +36 (byte) is it inside of something}
    const uint32_t search = frame.Address(0);
    Store32(search, flags);
    Store32(search + 4, solid);
    Store16(search + 8, paneCount);
    Store32(search + 12, broken);
    Store32(search + 16, from);
    Store32(search + 20, way);
    Store32(search + 28, found);
    Store32(search + 24, about);
    const double zero = Real(kZero);
    // Nothing is hit yet, so the farthest place counts, and not less than 0
    StoreFloat(found, farthest > zero ? farthest : zero);
    Store8(search + 36, 0);
    Store32(search + 32, kNone);
    Store32(search + 40, kNone);
    Store32(found + 24, 0);
    // Not beyond the end of the line
    double end = zero;
    if (farthest > zero)
    {
        const double one = Real(kOne);
        end = farthest < one ? farthest : one;
    }
    ctx.f1.f64 = zero;
    ctx.f2.f64 = end;
    return Call(ctx, base, solid_tree_search_line, search, 0u);
})

// The function "begin" of the script language: does one step after another. Each call here does one of them.
//   In:  r4 thread: the script that runs
//        r5 isFirst: 1 when it begins: then the first step has to be found
//   Out: r3 = a leftover
H3_REPLACE_INT(820AB580, hs_begin, {
    const uint32_t thread = ctx.r4.u32, isFirst = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t stepAt = Call(ctx, base, script_thread_stack_allocate, thread, 4u, 2u, 0u);
    const uint32_t answerAt = Call(ctx, base, script_thread_stack_allocate, thread, 4u, 2u, frame.Address(0));
    if (stepAt == 0)
        return answerAt;
    if (answerAt == 0)
        return 0;
    // Which one is the first step?
    if (True(isFirst))
    {
        const uint32_t nodes = Load32(Load32(kScriptNodes) + 68);
        const uint32_t threadData = TlsElement(ctx, tls::kScriptThreads, thread, 1316);
        Store32(stepAt, Load32((uint32_t(uint16_t(Load32((uint32_t(uint16_t(Load32(SignedShort(threadData + 16) + threadData + 36)))) * 24
            + nodes + 16)))) * 24 + nodes + 8));
        Store32(answerAt, 0);
    }
    const uint32_t step = Load32(stepAt);
    // Do it, and note the next one
    if (step != kNone)
    {
        Store32(frame.Address(4), 0);
        Store16(frame.Address(4), 1);
        Store16(frame.Address(6), Load16(frame.Address(0)));
        const uint32_t evaluated = Call(ctx, base, script_thread_evaluate, thread, step, Load32(frame.Address(4)), 0u);
        Store32(stepAt, Load32(uint32_t(uint16_t(Load32(stepAt))) * 24 + Load32(Load32(kScriptNodes) + 68) + 8));
        return evaluated;
    }
    // All done: the last answer is the answer of the whole
    return Call(ctx, base, hs_thread_return, thread, Load32(answerAt));
})

// Finds the room (cluster) of the level in which a point is. It looks through all parts of the level that are loaded.
//   In:  r3 clusterAt: gets {(byte) part of the level, (byte) which cluster, +2 the leaf of the tree}, or kNone
//        r4 the point, three numbers
//   Out: r3 = a leftover
H3_REPLACE_INT(820BAB88, cluster_reference_from_point, {
    const uint32_t clusterAt = ctx.r3.u32, point = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t loaded = Load32(kActiveParts), reference = frame.Address(0);
    Store32(clusterAt, kNone);
    // Go through the parts that are loaded, from the lowest bit on
    for (uint32_t left = loaded; left != 0; left &= left - 1)
    {
        const uint32_t part = uint32_t(std::countr_zero(left));
        const uint32_t tree = Call(ctx, base, structure_bsp_get_resources, part), leaf = Call(ctx, base, bsp3d_find_leaf, tree, 0u, point);
        if (leaf == kNone)
            continue;
        // Found: which room does the leaf belong to? Each leaf has a byte that says it
        Store8(reference, part);
        const uint32_t parts = Load32(Load32(kScenario) + 24), definition = TagData(Load32(parts + part * 108 + 12));
        const uint32_t cluster = Load8(Load32(definition + 52) + leaf);
        Store16(clusterAt + 2, leaf);
        Store8(reference + 1, cluster);
        Store16(clusterAt, Load16(reference));
        return leaf;
    }
    return ctx.r3.u32;
})

// Works out in which direction a weapon has to be held so that its projectile hits a place, if necessary in an arc.
//   In:  r3 the weapon
//        r4 barrel: which of its barrels
//        r5 from: from where it is shot
//        r6 target: the place that should be hit
//        r7 height: how high it should fly at least, or 0
//        r8 isHighArc: 1 = in a high arc
//        r9 directionAt: gets the direction
//        r1 + 84 distanceAt: gets how far it is, or 0
//        r1 + 92 speedAt: gets the speed, or 0
//        r1 + 100 isStraightAt: gets 1 if it flies straight on, or 0
//   Out: r3 = 1 if it can be hit
// (name unconfirmed)
H3_REPLACE_INT(820C0898, weapon_plan_shot, {
    const uint32_t weapon = ctx.r3.u32, barrel = ctx.r4.u32, from = ctx.r5.u32, target = ctx.r6.u32, height = ctx.r7.u32, isHighArc = ctx.r8.u32,
                   directionAt = ctx.r9.u32;
    const uint32_t isStraightAt = Load32(ctx.r1.u32 + 100), speedAt = Load32(ctx.r1.u32 + 92), distanceAt = Load32(ctx.r1.u32 + 84);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Has the weapon this barrel?
    const uint32_t definition = TagData(Load32(Data(ctx, weapon)));
    if (int16_t(barrel) < 0 || int16_t(barrel) >= int32_t(Load32(definition + 1116)))
        return 0;
    const uint32_t projectile = Load32(Load32(definition + 1120) + Signed16(barrel) * 308 + 164);
    // The barrel shoots a projectile that needs time to get there. The last arguments lie on the stack
    if (projectile != kNone)
    {
        Store32(frame.Address(4), directionAt);
        Store32(frame.Address(36), isStraightAt);
        Store32(frame.Address(28), distanceAt);
        Store32(frame.Address(12), speedAt);
        Store32(frame.Address(20), 0);
        Call(ctx, base, projectile_plan_shot, projectile, from, target, 0u, 0u, height, 0u, isHighArc);
        return 1;
    }
    // It hits at once: only the direction counts
    ctx.f1.f64 = Real(kOne);
    const uint32_t canHit = Call(ctx, base, points_get_direction_and_distance, projectile, from, target, directionAt, speedAt, 0u, distanceAt);
    if (isStraightAt != 0)
        Store8(isStraightAt, 1);
    return canHit;
})

// Works out in which direction and how fast a projectile has to start so that it hits a place.
//   In:  r3 projectileTag: what kind of projectile
//        r4 from: from where
//        r5 target: the place that should be hit
//        r6 speedAt: 0, or where the wanted speed is
//        r7 lowestSpeedAt: gets the lowest speed that gets there, or 0
//        r8 height: how high it should fly at least, or 0
//        r9 wantedSpeed: the speed that must be used, or 0
//        r10 isHighArc: 1 = in a high arc
//        r1 + 84 directionAt: gets the direction
//        r1 + 92 usedSpeedAt: gets the speed, or 0
//        r1 + 100 timeAt: gets the time, or 0
//        r1 + 108 wayAt: gets the way, or 0
//        r1 + 116 isStraightAt: gets 1 if it flies straight on and 0 if in an arc, or 0
//   Out: r3 = 1 if it can be hit
// (name unconfirmed)
H3_REPLACE_INT(820C09B8, projectile_plan_shot, {
    const uint32_t projectileTag = ctx.r3.u32, from = ctx.r4.u32, target = ctx.r5.u32, speedAt = ctx.r6.u32, lowestSpeedAt = ctx.r7.u32,
                   height = ctx.r8.u32, wantedSpeed = ctx.r9.u32, isHighArc = ctx.r10.u32;
    const uint32_t home = ctx.r1.u32;
    const uint32_t directionAt = Load32(home + 84), usedSpeedAt = Load32(home + 92), timeAt = Load32(home + 100), wayAt = Load32(home + 108),
                   isStraightAt = Load32(home + 116);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t definition = TagData(projectileTag);  // the tag that says how it flies
    // How fast? The AI's projectiles can be slower than the player's
    double speed = 0;
    if (speedAt == 0)
    {
        Call(ctx, base, projectile_get_ai_velocity_scale, projectileTag);
        speed = Single(ctx.f1.f64 * Real(definition + 572));
    }
    else
        speed = Real(speedAt);
    const auto NoteWhetherStraight = [&](uint32_t isStraight) {
        if (isStraightAt != 0)
            Store8(isStraightAt, isStraight);
    };
    // Does gravity pull at it? Then it flies in an arc. The last arguments lie on the stack
    if ((Load32(definition + 248) >> 1 & 1) != 0)
        if (const double gravity = Real(definition + 548); gravity > Real(kZero))
        {
            Store32(frame.Address(28), wayAt);
            Store32(frame.Address(44), 0);
            Store32(frame.Address(36), 0);
            Store32(frame.Address(20), timeAt);
            Store32(frame.Address(12), usedSpeedAt);
            Store32(frame.Address(4), directionAt);
            ctx.f1.f64 = speed;
            ctx.f2.f64 = gravity;
            const uint32_t canHit = Call(ctx, base, aim_with_gravity, projectileTag, 0u, from, target, lowestSpeedAt, height, wantedSpeed, isHighArc);
            NoteWhetherStraight(0);
            return canHit;
        }
    // Straight on
    ctx.f1.f64 = speed;
    const uint32_t canHit = Call(ctx, base, points_get_direction_and_distance, projectileTag, from, target, directionAt, usedSpeedAt, timeAt, wayAt);
    NoteWhetherStraight(1);
    return canHit;
})

// Makes all flocks fly up that are near to a place, because something loud or dangerous happened there.
//   In:  r3 place: where, three numbers
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(820D3218, flocks_scare_from, {
    const uint32_t place = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const auto IsAiOn = [&ctx] { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; };
    const uint32_t ticksAt = frame.Address(0), search = frame.Address(20);
    if (IsAiOn())
        BeginTableSearch(search, TlsSlot(ctx, tls::kFlocks));
    while (IsAiOn())
    {
        const uint32_t flock = Call(ctx, base, data_iterator_next, search), handle = Load32(search + 4);
        Store32(frame.Address(16), flock);
        Store32(frame.Address(32), handle);
        if (flock == 0)
            return handle;
        // Not every kind can be scared
        if (Load8(flock + 16) == 0)
            continue;
        // How near does it have to be? The kind of flock says it, or else it is three. And one more
        const double radius = Real(TagData(Load32(flock + 4)) + 24);
        ctx.f1.f64 = Single((radius > Real(kZero) ? radius : Real(kThree)) + Real(kOne));
        if (!True(Call(ctx, base, flock_box_contains, handle, place)))
            continue;
        // It flees for three seconds, away from that place
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store64(frame.Address(8), uint64_t(int64_t(int32_t(ticksPerSecond))));
        Store32(ticksAt, ToWhole(Single(ToReal(ticksPerSecond) * Real(kThree) + Real(kHalf))));
        Store16(flock + 48, Load32(ticksAt));
        Copy(flock + 32, place, 12);
        StoreFloat(flock + 44, Real(kTwo));
    }
    return ctx.r3.u32;
})

// Copies for each part of the level the bits of its rooms: for each part 32 bytes, one bit for each room.
//   In:  r3 bits: gets the bits, 512 bytes
//        r4 source: {+0 for each of the 16 parts where its bits are, +64 how many rooms it has}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(820D59D8, cluster_bits_copy_from_level, {
    const uint32_t bits = ctx.r3.u32, source = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, bits, 0u, 512u);
    uint32_t result = bits;
    for (uint32_t part = 0; part < 16; ++part)
    {
        // Round up to whole words
        const uint32_t roomCount = Load32(source + 64 + part * 4);
        if (roomCount != 0)
            result = Call(ctx, base, memory_copy, bits + part * 32, Load32(source + part * 4), uint32_t(int32_t(roomCount + 31) >> 5) << 2);
    }
    return result;
})

// Notes in which rooms (clusters) of the level a thing is, such as an object or a light: each room gets a note for the thing, and the thing one for
// each room. A note is {.., +4 the thing or the room, +8 the next note, +12 more bytes}.
//   In:  r3 lists: {the notes of rooms, +4 the notes of things, +8 the first note of each room}
//        r4 thing: the thing's handle
//        r5 firstNoteAt: the first of the thing's notes
//        r6 center: its center
//        r8 room: the room to begin with
//        r9 marked: 0, or bits of the rooms in which it is
//        r10 extraSize: how many bytes more are kept with each note
//        f1 radius: how large it is
//        r1 + 84 extra: 0, or these bytes
//        r1 + 92 isTooManyAt: gets 1 if the list of rooms was too short
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(820E3AF0, rooms_connect_thing, {
    const uint32_t lists = ctx.r3.u32, thing = ctx.r4.u32, firstNoteAt = ctx.r5.u32, center = ctx.r6.u32, room = ctx.r8.u32, marked = ctx.r9.u32,
                   extraSize = ctx.r10.u32;
    const uint32_t extra = Load32(ctx.r1.u32 + 84), isTooManyAt = Load32(ctx.r1.u32 + 92);
    const double radius = ctx.f1.f64;
    GuestFrame frame(ctx, base, 624);
    // Which rooms? Either they are given, or all that can be reached from the first one within the radius
    const uint32_t inAllAt = frame.Address(0), rooms = frame.Address(16);
    uint32_t count = 0;
    if (marked == 0)
    {
        ctx.f1.f64 = radius;
        count = Call(ctx, base, clusters_find_connected, uint32_t(Load16(room)), center, 0u, 256u, rooms, inAllAt);
    }
    else
        count = Call(ctx, base, structure_bsps_collect_marked_clusters, marked, 0u, rooms, inAllAt);
    Store8(isTooManyAt, int32_t(Load32(inAllAt)) > int32_t(count) ? 1 : 0);
    const uint32_t nowAt = frame.Address(0);  // the room {(byte) which part of the level, (byte) which cluster of it}
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t roomNow = Load16(rooms + i * 2), thingNotes = Load32(lists + 4);
        Store16(nowAt, roomNow);
        // A note for the thing: it is in this room. New notes come first in their list
        if (const uint32_t note = Call(ctx, base, datum_new, thingNotes); note != kNone)
        {
            const uint32_t entry = Element(thingNotes, note, Load32(thingNotes + 36));
            Store32(entry + 4, Signed16(roomNow));
            Store32(entry + 8, Load32(firstNoteAt));
            Store32(firstNoteAt, note);
        }
        // A note for the room: this thing is in it
        const uint32_t firstOfRoom = Load32(lists + 8) + (Signed8(Load8(nowAt)) * 256 + Load8(nowAt + 1)) * 4, roomNotes = Load32(lists);
        if (const uint32_t note = Call(ctx, base, datum_new, roomNotes); note != kNone)
        {
            const uint32_t entry = Element(roomNotes, note, Load32(roomNotes + 36));
            Store32(entry + 4, thing);
            Store32(entry + 8, Load32(firstOfRoom));
            Store32(firstOfRoom, note);
            if (extra != 0)
                Call(ctx, base, memory_copy, entry + 12, extra, extraSize);
        }
    }
    return ctx.r3.u32;
})

// Begins to measure time, with the exact clock of the processor if there is one, otherwise in milliseconds.
//   In:  r3 watch: {+0 how long (8 bytes), +8 when it began (8 bytes), +16 (byte) 1 = stopped}
//   Out: r3 = the same address
// (name unconfirmed)
H3_REPLACE_INT(820EDE70, stopwatch_start, {
    const uint32_t watch = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Store64(watch, 0);
    // The exact clock counts very small steps; only without it, the milliseconds count
    const uint64_t now =
        Call(ctx, base, QueryPerformanceCounter, frame.Address(0)) != 0 ? Load64(frame.Address(0)) : uint64_t(Call(ctx, base, system_milliseconds));
    Store64(watch + 8, now);
    Store8(watch + 16, 0);
    return watch;
})

// Before a level ends: goes through all sounds that belong to objects, and takes the mark away that says which one leads the others of
// the same object.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(820FD270, object_sounds_forget_links, {
    GuestFrame frame(ctx, base, 48);
    uint32_t sound = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kLoopingSounds), kNone);
    if (sound == kNone)
        return sound;
    do
    {
        // Is this sound the leader for its object? Then take its mark (32) away. (The original looks for the leader twice)
        const uint32_t owner = Load32(TlsElement(ctx, tls::kLoopingSounds, sound, 28) + 12);
        if (Call(ctx, base, looping_sound_find_newest, owner) == sound)
        {
            const uint32_t leader = Call(ctx, base, looping_sound_find_newest, owner), entry = TlsElement(ctx, tls::kLoopingSounds, leader, 28);
            if (leader != kNone && Load32(entry + 12) == owner)
                Store16(entry + 4, Load16(entry + 4) & ~32u);
        }
        // The next one: its handle is made of its place and its salt
        const uint32_t table = TlsSlot(ctx, tls::kLoopingSounds), next = Call(ctx, base, data_next_index, table, uint32_t(uint16_t(sound + 1)));
        sound = next != kNone ? Load16(Load32(table + 68) + Load32(table + 36) * next) << 16 | next : kNone;
    } while (sound != kNone);
    return ctx.r3.u32;
})

// Lets an animation go on by one tick, and tells what happened in it on the way.
//   In:  r3 state: {.., +20 its speed, +24 at which picture it is, .., +44 what happened, +48 all that has happened}
//        r4 eventsAt: gets what happened
//        r5 tell: and r6: only handed on
//   Out: r3 = bits: what happened, 0 if the animation stays on its last picture
// (name unconfirmed)
H3_REPLACE_INT(820FE390, animation_state_advance, {
    const uint32_t state = ctx.r3.u32, eventsAt = ctx.r4.u32, tell = ctx.r5.u32, tellData = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Store16(state + 48, uint32_t(Load16(state + 48)) | uint32_t(Load16(state + 44)));
    Store16(state + 44, 0);
    // 30 pictures in a second
    const uint32_t goesOn = Call(ctx, base, animation_state_holds, state);
    if (True(goesOn))
    {
        ctx.f1.f64 = Single(Single(Real(state + 20) * Real(kThirty)) * Real(TlsSlot(ctx, kGameTime) + 8) + Real(state + 24));
        return Call(ctx, base, animation_state_move_to_frame, state, 0u, eventsAt, tell, tellData);
    }
    return 0;
})

// Throws away objects that nobody needs, if somebody asked for that or if memory is short.
//   Out: r3 = a leftover
H3_REPLACE_INT(82112918, objects_collect_garbage_now, {
    GuestFrame frame(ctx, base, 32);
    // Somebody asked for it: always, and maybe all kinds
    if (Load8(TlsSlot(ctx, tls::kObjectGlobals) + 1) != 0)
    {
        const uint32_t collected = Call(ctx, base, objects_collect_garbage,
            ((uint32_t(Load8(TlsSlot(ctx, tls::kObjectGlobals) + 2)) != 0 ? 1u : 0u)) + 1);
        Store8(TlsSlot(ctx, tls::kObjectGlobals) + 1, 0);
        Store8(TlsSlot(ctx, tls::kObjectGlobals) + 2, 0);
        return collected;
    }
    const uint32_t collected2 = Call(ctx, base, objects_collect_garbage, 0u);
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 1, 0);
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 2, 0);
    return collected2;
})

// The functions "unit", "vehicle", "weapon" and so on of the script language: an object as one of these, or nothing if it is of another
// kind.
//   In:  r3 function: which of these functions
//        r4 thread: the script that runs
//        r5 isFirst: 1 when it begins: then the argument has to be worked out first
//   Out: r3 = a leftover
H3_REPLACE_INT(82120138, hs_unit, {
    const uint32_t function = ctx.r3.u32, thread = ctx.r4.u32, isFirst = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t objectAt = Call(ctx, base, script_thread_stack_allocate, thread, 4u, 2u, frame.Address(0));
    if (objectAt == 0)
        return 0;
    // Work out which object is meant
    if (True(isFirst))
    {
        const uint32_t threadData = TlsElement(ctx, tls::kScriptThreads, thread, 1316);
        const uint32_t stackSize = SignedShort(threadData + 16);
        Store32(frame.Address(4), 0);
        const uint32_t nodesTable = Load32(kScriptNodes);
        const uint32_t node = Load32(stackSize + threadData + 36);
        Store16(frame.Address(4), 1);
        const uint32_t nodes = Load32(nodesTable + 68);
        Store16(frame.Address(6), Load16(frame.Address(0)));
        return Call(ctx, base, script_thread_evaluate, thread,
            Load32(uint32_t(uint16_t(Load32(uint32_t(uint16_t(node)) * 24 + nodes + 16))) * 24 + nodes + 8), Load32(frame.Address(4)), 0u);
    }
    // Is it of the right kind?
    const uint32_t object = Load32(objectAt);
    const uint32_t answer = object == kNone
        || (ShiftBit(Signed8(Load8(Data(ctx, object) + 154))) & (SignedShort(kUnitKinds + (Signed16(function - 23) << 1)))) == 0 ? kNone
        : object;
    return Call(ctx, base, hs_thread_return, thread, answer);
})

// Finds the animation that leads from one state into another, such as from standing to running. It tries the exact weapon first, then
// all kinds of them.
//   In:  r3 animationAt: gets {(16 bits) which graph, (16 bits) which animation}, or -1 and -1
//        r4 graph: the animations
//        r5 mode: such as standing or crouching
//        r6 weaponClass: the kind of weapon, or kNone: then nothing is searched
//        r7 the weapon
//        r8 state: the state that it leaves
//        r1 + 84 toState: the state into which it goes
//        r1 + 92 toMode: the mode into which it goes
//   Out: r3 = the same address as argument 1
// (name unconfirmed)
H3_REPLACE_INT(82120980, animation_graph_find_transition, {
    const uint32_t animationAt = ctx.r3.u32, graph = ctx.r4.u32, mode = ctx.r5.u32, weaponClass = ctx.r6.u32, weapon = ctx.r7.u32, state = ctx.r8.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack: that is where the last arguments are
    const uint32_t toState = Load32(home + 84), toMode = Load32(home + 92);
    GuestFrame frame(ctx, base, 128);
    // Nothing is found yet
    Store16(animationAt, kNone);
    Store16(animationAt + 2, kNone);
    if (weaponClass == kNone)
        return animationAt;
    // The order for the search {the animations, +4 mode, +8 weapon class, +12 weapon, ..}, and how far it is
    const uint32_t order = frame.Address(32), first = frame.Address(24), second = frame.Address(20), third = frame.Address(16);
    Store32(order, graph);
    Store32(first, kNone);
    Store32(second, kNone);
    Store32(third, kNone);
    Store32(order + 4, mode);
    Store32(order + 16, 0);
    Store32(order + 20, 0);
    Store32(order + 24, 0);
    Store32(order + 8, weaponClass);
    Store32(order + 12, weapon);
    const auto Next = [&] { return Call(ctx, base, animation_graph_search_next, order, first, second, third); };
    const auto IsFound = [&] { return Load16(animationAt + 2) < 0x8000; };
    uint32_t candidate = Next();
    if (IsFound())
        return animationAt;
    // Until one of the entries has such an animation
    const uint32_t variant = Load8(home + 119), found = frame.Address(28);
    do
    {
        if (candidate == 0)
            return animationAt;
        Store8(frame.Address(15), variant);
        Store8(frame.Address(7), kNone);
        Call(ctx, base, keyed_pair_find, found, candidate, state, 0u, 0u, toState, toMode);
        const uint32_t animation = Load16(found + 2), graphNumber = Load16(found);
        Store16(animationAt + 2, animation);
        Store16(animationAt, graphNumber);
        if (animation >= 0x8000)
            candidate = Next();
    } while (!IsFound());
    return animationAt;
})

// A sound that is unpacked while it plays is done with its first recording: the others in its list move up by one.
//   In:  r3 sound: {(2 bytes) bits 3 to 5: how many recordings are used, 6 to 8 how many wait, 12 to 15 its state: 1 or 3 none is left, 4 only
//          one is left; +2 bits: 8 = decides between 1 and 3, +4 the recordings, up to three}
//        r4 recording: the one that is no longer needed
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82137990, decoded_sound_drop_first_recording, {
    const uint32_t sound = ctx.r3.u32, recording = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kOneUsed = 1 << 3, kUsed = 7 << 3, kOneWaits = 1 << 6, kWait = 7 << 6, kOneIsLeft = 4;
    const auto Bits = [sound] { return uint32_t(Load16(sound)); };
    const auto Waiting = [&] { return uint32_t(int32_t(Bits() << 23) >> 29); };  // bits 6 to 8, with a sign
    const auto SetState = [&](uint32_t state) { Store16(sound, (Bits() & 0xFFF) | state << 12); };
    // Both numbers get smaller by one
    const uint32_t bits = Bits();
    Store16(sound, (bits & ~(kUsed | kWait)) | ((bits - kOneUsed) & kUsed) | ((bits - kOneWaits) & kWait));
    Call(ctx, base, recording_use_ended, recording);
    // The rest moves up, and the free places are cleared
    Call(ctx, base, memory_move, sound + 4, sound + 8, Waiting() * 4);
    const uint32_t waiting = Waiting();
    Call(ctx, base, memory_fill, sound + 4 + waiting * 4, 0u, (2 - waiting) * 4);
    if (Waiting() == 0)
        SetState((Load16(sound + 2) >> 3 & 1) == 0 ? 3 : 1);
    else if (Waiting() == 1)
        SetState(kOneIsLeft);
    return ctx.r3.u32;
})

// Stops a sound: frees the channel on which it is played and its recording, and ends it.
//   In:  r3 sound: the sound's handle
//        r4 reason: why
//   Out: r3 = a leftover
H3_REPLACE_INT(8213B140, sound_stop, {
    const uint32_t sound = ctx.r3.u32, reason = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSoundBytes = 192, kNoChannel = 0xFFFF;
    const uint32_t entry = Element(Load32(kPlayedSounds), sound, kSoundBytes);
    // Is it heard at this moment? Then its channel is free now
    if (const uint32_t channel = Load16(entry + 176); channel != kNoChannel)
    {
        Call(ctx, base, sound_channel_reset, channel);
        Store16(entry + 176, kNone);
    }
    Call(ctx, base, sound_release_permutation, entry);
    return Call(ctx, base, sound_end, sound, reason);
})

// Fills the buffers of all sounds that are unpacked while they play.
//   In:  r3 leftover: comes back if there are none
//   Out: r3 = a leftover
H3_REPLACE_INT(8213E350, decoded_sounds_feed_all, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSoundBytes = 32;
    // The number is read once, before the first one
    const uint32_t count = Load32(kDecodedSoundCount);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        Call(ctx, base, decoded_sound_feed, kSoundPlaces + i * kSoundBytes);
    return ctx.r3.u32;
})
