// Functions for threads and locks, for the beginning and end of a level, for shapes of the physics that are deleted, and for texts in
// levels.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081708, wait_for_object);
H3_GAME_FUNCTION(82081770, mutant_release);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082218, game_strpbrk);  // strpbrk
H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A2DC0, bitstream_write_finish);
H3_GAME_FUNCTION(820A3EA0, status_line_print);
H3_GAME_FUNCTION(820AC230, marker_volume_contains_point);
H3_GAME_FUNCTION(820D9CC8, player_can_reach_seat);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(82103AD8, get_current_thread_id);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(82141DF8, signal_release);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(8219BCB0, saved_game_make_code);
H3_GAME_FUNCTION(8219D2E8, angles_to_forward_and_up);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(8219F058, sha1_make);
H3_GAME_FUNCTION(821ACC40, crash_note_first);
H3_GAME_FUNCTION(821B5FE8, thread_set_name);
H3_GAME_FUNCTION(821B6358, thread_set_priority);
H3_GAME_FUNCTION(821B84F8, four_players_write_if_any);
H3_GAME_FUNCTION(821C1360, hkConvexVerticesShape_clear);
H3_GAME_FUNCTION(821C1D80, signal_wait);
H3_GAME_FUNCTION(821C1E98, lock_release_if_owned);
H3_GAME_FUNCTION(821C1F40, thread_release_all_locks);
H3_GAME_FUNCTION(821C2878, rules_write_to_network);
H3_GAME_FUNCTION(821C2950, game_rules_copy_as_kind);
H3_GAME_FUNCTION(821C29C8, game_rules_copy);
H3_GAME_FUNCTION(821C2DB0, game_rules_begin);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821CE478, multiplayer_object_note_in_map);
H3_GAME_FUNCTION(821CE628, forge_make_marker);
H3_GAME_FUNCTION(821CE8D0, map_variant_construct);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821CF728, map_variant_place_on_parent);
H3_GAME_FUNCTION(821CFE20, map_variant_find_quota);
H3_GAME_FUNCTION(821CFF58, map_variant_write_to_network);
H3_GAME_FUNCTION(821D0388, map_variant_read);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821D2758, map_variant_set_entry);
H3_GAME_FUNCTION(821D4038, forge_map_copy_for_storing);
H3_GAME_FUNCTION(821D4480, map_variant_give_object_its_settings);
H3_GAME_FUNCTION(821D44E0, object_set_multiplayer_settings);
H3_GAME_FUNCTION(821D46A0, placement_read_settings_from_object);
H3_GAME_FUNCTION(821D53B8, scenario_get_multiplayer_settings);
H3_GAME_FUNCTION(821D5708, state_list_dispose);
H3_GAME_FUNCTION(821D5CF0, listeners_call_all);
H3_GAME_FUNCTION(821D5D50, buffer_queue_tell_listeners);
H3_GAME_FUNCTION(821D5DA8, shared_buffer_give_back_all);
H3_GAME_FUNCTION(821D82B8, player_begin);
H3_GAME_FUNCTION(821DD388, player_offer_action);
H3_GAME_FUNCTION(821DF898, player_leave_game);
H3_GAME_FUNCTION(821EBDA8, big_memory_release);
H3_GAME_FUNCTION(821ED668, file_write_begin);
H3_GAME_FUNCTION(821ED718, file_set_size_begin);
H3_GAME_FUNCTION(822068D8, game_engine_begin_on_level);
H3_GAME_FUNCTION(82220D10, fractions_are_same_when_packed);
H3_GAME_FUNCTION(82221030, axes_are_same_when_packed);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82243980, rules_make_valid);
H3_GAME_FUNCTION(8224D940, script_thread_wake);
H3_GAME_FUNCTION(8224DD40, script_thread_find_by_name);
H3_GAME_FUNCTION(82250980, physics_body_set_note_1);
H3_GAME_FUNCTION(82250A20, body_note_number);
H3_GAME_FUNCTION(8225E550, memory_region_contains);
H3_GAME_FUNCTION(8225FCE8, level_shape_construct);
H3_GAME_FUNCTION(82265878, game_names_copy);
H3_GAME_FUNCTION(8226E160, forge_object_is_fixed);
H3_GAME_FUNCTION(822735E8, object_note_for_clean_up);
H3_GAME_FUNCTION(82274638, map_variant_count_objects_of_kind);
H3_GAME_FUNCTION(82277148, engine_player_was_added_later);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(82329390, unit_get_ways_to_take_weapon);
H3_GAME_FUNCTION(82331088, object_placement_describe);
H3_GAME_FUNCTION(823322B0, definition_block_element_get);
H3_GAME_FUNCTION(8239FAA0, simulation_player_added);
H3_GAME_FUNCTION(823A1298, random_bytes_make);
H3_GAME_FUNCTION(823A9CB0, network_note_map_place_change);
H3_GAME_FUNCTION(823AA190, game_mode_objects_attach);
H3_GAME_FUNCTION(823AD490, file_read_header_block);
H3_GAME_FUNCTION(823AD5A0, file_read_block);
H3_GAME_FUNCTION(823ADE48, place_is_same_when_packed);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82448640, device_give_to_other_thread);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(824FACC0, ai_player_state_add);
PPC_EXTERN_FUNC(sub_82580C78);
H3_GAME_FUNCTION(82589FC0, XSetThreadProcessor);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825903C0, game_fopen);
H3_GAME_FUNCTION(82590608, game_fscanf);
H3_GAME_FUNCTION(82590670, game_fgets);
PPC_EXTERN_FUNC(sub_8258FA90);
H3_GAME_FUNCTION(8259E540, Sleep);
H3_GAME_FUNCTION(8259EF98, VirtualFree);
H3_GAME_FUNCTION(8259F000, RaiseException);
H3_GAME_FUNCTION(8259F348, CreateMutexA);
H3_GAME_FUNCTION(8259F3D0, CreateEventA);
H3_GAME_FUNCTION(8259F470, CreateSemaphoreA);
H3_GAME_FUNCTION(825A2948, device_note_all_changed);
H3_GAME_FUNCTION(8260A1B0, havok_memory_give_back);
H3_GAME_FUNCTION(8260A298, havok_memory_allocate);
H3_GAME_FUNCTION(8260A380, havok_memory_free);
PPC_EXTERN_FUNC(sub_8261F338);
PPC_EXTERN_FUNC(sub_8261F608);
H3_GAME_FUNCTION(82620618, havok_shape_dispose);
H3_GAME_FUNCTION(82620A10, havok_mopp_shape_construct);
PPC_EXTERN_FUNC(sub_82648EC8);
PPC_EXTERN_FUNC(sub_82649E58);
PPC_EXTERN_FUNC(__imp__KeTlsGetValue);  // the console's own
PPC_EXTERN_FUNC(__imp__RtlInitializeCriticalSectionAndSpinCount);  // the console's own
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // A level that was changed in Forge ("changed map"): which things stand where, and how many of each kind there may be
    namespace changed
    {
        constexpr uint32_t kOwnCount = 250;    // (2 bytes) how many entries belong to things that the level itself has: the first ones
        constexpr uint32_t kEntryCount = 252;  // (2 bytes) how many entries are in use
        constexpr uint32_t kQuotaCount = 254;  // (2 bytes) how many kinds of things the list of quotas has
        constexpr uint32_t kMoney = 288, kLevelCheckSum = 300;
        // The things, 84 bytes each
        constexpr uint32_t kEntries = 304, kEntrySize = 84, kMostEntries = 640;
        constexpr uint32_t kObject = 4, kQuota = 12, kPlace = 16, kForward = 28, kUp = 40, kHangsOn = 52, kSettings = 60, kSizes = 68;
        // The bits at the beginning of an entry
        constexpr uint32_t kIsThere = 1, kIsChanged = 2, kIsOfLevel = 8, kIsTakenAway = 0x20, kIsUnwanted = 0x40, kHasParent = 0x100;
        constexpr uint32_t kIsFixed = 0x200, kAnyUse = 0x3FF;
        // For each type of object the number of its first entry (2 bytes)
        constexpr uint32_t kFirstOfType = 54064;
        // How many things of each kind there may be, 12 bytes each: {the tag, +4 at least, +5 at most, +6 present, +7 allowed, +8 the price}
        constexpr uint32_t kQuotas = 54092, kQuotaSize = 12;
        // How well the other consoles know the entries, 80 numbers for 8 entries each
        constexpr uint32_t kSharedParts = 57164, kPartCount = 80;

        // Only these types of objects can be moved in Forge: vehicles, weapons, equipment, scenery and crates
        inline bool HasType(uint32_t type)
        {
            using namespace h3::native::game::object;
            return type == kVehicle || type == kWeapon || type == kEquipment || type == kScenery || type == kCrate;
        }
    }

    // ---- The locks of the program lie in four lists, one after the other. Each lock begins with {the number of the thread that has it, or kNone,
    // +4 how often it has taken it, +8 the console's object}
    struct LockList
    {
        uint32_t first, count, size;
    };
    constexpr LockList kSimpleLocks = { kLockOwners, 58, 36 };      // short ones: whoever waits tries again and again for a while
    constexpr LockList kWholeLocks = { kWorkLocks - 4, 3, 12 };     // locks that one thread may take several times (mutants)
    constexpr LockList kSignals = { kEventObjects - 8, 7, 12 };     // what threads wait for until another one says "go on" (events)
    constexpr LockList kCounters = { kCounterObjects - 8, 5, 48 };  // locks that several threads can have at once (semaphores). +12: for each of
                                                                    // nine threads how often it has it

    // Nobody has the lock
    void SetFree(uint8_t* base, uint32_t lock)
    {
        Exchange(base, lock, kNone);
        Exchange(base, lock + 4, 0u);
    }

    // ---- Streams of bits: {the memory, +4 its end, +8 its size, .., +16 it is being written, +20 (byte) it is broken, +24 how many bits are in the
    // memory, .., +40 how many still wait, +44 where to write, ..}, 160 bytes

    void SetUpStream(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t memory, uint32_t size)
    {
        Store32(stream, memory);
        Store32(stream + 4, memory + size);
        Store32(stream + 8, size);
        Store32(stream + 12, 1);
        Call(ctx, base, bitstream_reset, stream, 0u);
    }

    void BeginWriting(uint32_t stream)
    {
        Store32(stream + 12, 1);
        Store32(stream + 16, 1);
        Store8(stream + 20, 0);
        FillWords(stream + 24, 0, 5);
        Store32(stream + 44, Load32(stream));
        Store32(stream + 48, 0);
        Store32(stream + 52, 0);
        Store32(stream + 152, 0);
        Store32(stream + 156, 0);
    }

    // How many bytes the stream has now
    uint32_t BytesUsed(uint32_t stream)
    {
        return uint32_t(int32_t(Load32(stream + 40) + Load32(stream + 24) + 7) / 8);
    }

    // ---- The things of the physics library (Havok): {functions, +4 (2 bytes) size, or 0 if nobody counts, +6 (2 bytes) how many use it, ..}

    // Memory for a new one. use: a number that says what the memory is for
    uint32_t NewShared(PPCContext& ctx, uint8_t* base, uint32_t size, uint32_t use)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        const uint32_t thing = Call(ctx, base, havok_memory_allocate, memory, size, use);
        Store16(thing + 4, size);
        return thing;
    }

    // One user less. The last one deletes it, unless it lies in the level's file. Gives what is in r3 afterwards
    uint32_t GiveUpHold(PPCContext& ctx, uint8_t* base, uint32_t thing, uint32_t result)
    {
        if (Load16(thing + 4) == 0)
            return result;
        const uint32_t users = Load16(thing + 6) - 1u;
        Store16(thing + 6, users);
        if (uint16_t(users) != 0)
            return result;
        const uint32_t stays = Call(ctx, base, memory_region_contains, thing);
        if (!True(stays))
            return CallMethod(ctx, base, thing, 0, 1u);
        Store16(thing + 6, 1);
        return stays;
    }
}

// Puts an entry into a heap (a list in which each entry stands above two others that come before it): the new one moves up as long as it
// comes later than the one above.
//   In:  r3 first: the first entry
//        r4 hole: the free place
//        r5 top: the highest place it may reach
// (name unconfirmed)
H3_REPLACE_INT(821B5EF8, kept_blocks_heap_push_up_by_file, {
    const uint32_t first = ctx.r3.u32, hole = ctx.r4.u32, top = ctx.r5.u32;
    const uint32_t callersPlace = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t entry3 = ctx.r8.u64;
    const uint64_t entry2 = ctx.r7.u64;
    const uint64_t entry1 = ctx.r6.u64;
    Store64(callersPlace + 48, entry1);
    Store64(callersPlace + 56, entry2);
    Store64(callersPlace + 64, entry3);
    uint32_t place = hole;
    if (int32_t(top) < int32_t(hole))
    {
        uint32_t above = uint32_t(int32_t(hole - 1) / 2);
        do
        {
            uint32_t newAt = callersPlace + 48;
            const uint32_t aboveBytes = above * 24;
            const uint32_t aboveEntry = aboveBytes + first;
            uint32_t aboveAt = aboveEntry;
            uint32_t difference = 0;
            do
            {
                difference = uint32_t(Load8(aboveAt)) - uint32_t(Load8(newAt));
                newAt = newAt + 1;
                aboveAt = aboveAt + 1;
            } while (difference == 0 && aboveAt != (aboveEntry + 16));
            // It is in its place
            if (int32_t(difference) >= 0)
                break;
            // The one above comes down
            Copy(place * 24 + first, aboveEntry, 24);
            place = above;
            above = uint32_t(int32_t(above - 1) / 2);
        } while (int32_t(top) < int32_t(place));
    }
    // Here the new one goes
    Copy(place * 24 + first, callersPlace + 48, 24);
    return ctx.r3.u32;
})

// Gives a thread a name that a debugger shows. That is done with a special error, which a debugger catches.
//   In:  r3 thread: the number of the thread
//        r4 the name
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821B5FE8, thread_set_name, {
    const uint32_t thread = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(frame.Address(0), 4096);
    Store32(frame.Address(4), name);
    Store32(frame.Address(8), thread);
    Store32(frame.Address(12), 0);
    // The number that debuggers know
    return Call(ctx, base, RaiseException, 0x406D1388u, 0u, 4u, frame.Address(0));
})

// What a thread does that has crashed: it stops the drawing, gives back the states of the game that it holds, frees its locks, keeps
// what is known about the crash, and then sleeps forever.
//   In:  r3 error: what the system says about the crash
//        r4 kind: which thread
H3_REPLACE_INT(821B6060, thread_crashed, {
    const uint32_t error = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    Exchange(base, (kind << 2) + kThreadsHaveCrashed, 1u);
    // It was the one that draws
    if (Load32(kDeviceThread) == TlsSlot(ctx, tls::kThreadIndex))
    {
        Call(ctx, base, device_note_all_changed, Load32(kGraphicsDevice));
        Call(ctx, base, device_give_to_other_thread);
        Store32(kDrawingDepth, kNone);
    }
    uint32_t heldState = Load32(ctx.r13.u32) + tls::kHeapBases;
    uint32_t stateList = kHeldStates;
    do
    {
        const uint32_t marks = Load32(stateList + 92);
        Store32(heldState, 0);
        if ((marks & 1) != 0)
            Call(ctx, base, shared_buffer_give_back_all, stateList);
        heldState = heldState + 4;
        stateList = stateList + 3208;
    } while (int32_t(stateList) < int32_t(kHeldStates + 5 * 3208));
    // Give back all locks
    Call(ctx, base, thread_release_all_locks);
    if (Load8(Load32(ctx.r13.u32) + 550) != 0)
    {
        if (error == 0)
        {
            const uint32_t recordOnly = Load32(error);
            if (recordOnly != 0)
                Store32(recordOnly, 0x61737274);
        }
        else
        {
            const uint32_t record = Load32(error);
            if (record != 0)
            {
                Store32(record + 20, TlsSlot(ctx, tls::kCheckNumber1));
                Store32(record + 24, TlsSlot(ctx, tls::kCheckNumber2));
                Store32(record + 28, TlsSlot(ctx, tls::kCheckNumber3));
                Store32(record + 32, TlsSlot(ctx, tls::kCheckNumber4));
                Store32(Load32(error) + 16, 4);
                const uint32_t recordNow = Load32(error);
                if (recordNow != 0)
                {
                    // "asrt": a check in the program itself has failed
                    Store32(recordNow, 0x61737274);
                }
            }
        }
    }
    Call(ctx, base, crash_note_first, error);
    while (true)
    {
        // Nothing more happens in this thread
        Call(ctx, base, Sleep, 1000u);
    }
})

// Clears the list of the threads of the program and enters the first one, the main thread.
//   Out: r3 = the number of the main thread
H3_REPLACE_INT(821B6258, threads_initialize, {
    constexpr uint32_t kMainThreadName = 0x8203BCA4, kMainThreadNumber = 0x828A1F0C, kMainThreadSystemNumber = 0x828A1F30;
    GuestFrame frame(ctx, base, 32);
    const uint32_t thread = Call(ctx, base, get_current_thread_id);
    Call(ctx, base, thread_set_name, thread, kMainThreadName);
    uint32_t threadAt = 0;
    // 9 threads: none runs, none has crashed, none has to end
    do
    {
        Store32(kThreadHandles + threadAt, kNone);
        Exchange(base, threadAt + kThreadsHaveCrashed, 0u);
        Exchange(base, threadAt + kThreadsMustEnd, 0u);
        threadAt = threadAt + 4;
    } while (int32_t(threadAt) < 36);
    // The main thread
    Store32(kThreadHandles, kNone);
    Store32(tls::kThreadIndex + Load32(ctx.r13.u32), 1);
    Store32(kThreadNumbers, kNone);
    Store32(kMainThreadNumber, 0xFFFFFFFE);
    const uint32_t threadNow = Call(ctx, base, get_current_thread_id);
    Store32(kMainThreadSystemNumber, threadNow);
    Exchange(base, kThreadsRun, 1u);
    return threadNow;
})

// Starts one of the threads of the program, which are described in a list: its function, its name, how important it is and on which
// processor it runs.
//   In:  r3 kind: which thread
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821B6400, thread_start, {
    constexpr uint32_t kThreadNames = 0x8203A940, kThreadProcessors = 0x8203A944, kThreadFunctions = 0x8203A950, kThreadBegin = 0x821B61B0,
        kThreadNotes = 0x828A1F50;
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t kindBytes = kind << 2;
    Exchange(base, kindBytes + kThreadsMustEnd, 0u);
    Exchange(base, kindBytes + kThreadsHaveCrashed, 0u);
    const uint32_t entryBytes = kind * 24;
    // It has no function: nothing to start
    if (Load32(kThreadFunctions + entryBytes) == 0)
        return kind;
    // Its description says how large its stack is, too
    const uint32_t thread = Call(ctx, base, sub_82580C78, 0u, Load32(kThreadNames + 8 + entryBytes), kThreadBegin, kind, 0u, frame.Address(0));
    const uint32_t number = Load32(frame.Address(0));
    const uint32_t name = Load32(kThreadNames + entryBytes);
    Store32(kThreadHandles + kindBytes, thread);
    Store32(kThreadNumbers + kindBytes, number);
    Store32(kThreadNotes + kindBytes, 0);
    Call(ctx, base, thread_set_name, Load32(kThreadNumbers + kindBytes), name);
    Call(ctx, base, XSetThreadProcessor, Load32(kThreadHandles + kindBytes), Load32(kThreadProcessors + entryBytes));
    return Call(ctx, base, thread_set_priority, kind, 0u);
})

// Tells a thread that it has to end and, when wanted, waits for that.
//   In:  r3 kind: which thread
//        r4 timeLimit: how long to wait, or none for as long as it takes
//   Out: r3 = 1 when it is over
H3_REPLACE_INT(821B64F8, thread_ask_to_end, {
    const uint32_t kind = ctx.r3.u32, timeLimit = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t kindBytes = kind << 2;
    Exchange(base, kindBytes + kThreadsMustEnd, 1u);
    const uint32_t thread = Load32(kThreadHandles + kindBytes);
    // The thread looks at that note now and then. Wait until it is over, but not longer than wanted
    if (timeLimit != kNone)
        return Call(ctx, base, signal_wait, thread, timeLimit);
    if (thread == 0)
        return 1;
    const uint32_t state = Call(ctx, base, wait_for_object, thread, kNone, 0u);
    // 0: it has ended. 128: it ended while it still held a lock; that is good enough, too
    if (state != 0)
        return ((state - 128) == 0 ? 1u : 0u);
    return 1;
})

// Ends a level: all parts of the game give back what they hold, in the opposite order of the beginning.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821B7258, game_dispose_from_old_map, {
    constexpr uint32_t kLastDisposeFunction = 0x8203A90C, kInstanceNote = 0x8203BD98, kSimulationNote = 0x8203BDA8, kPlaybackNote = 0x8203BDB8;
    GuestFrame frame(ctx, base, 80);
    Store32(TlsSlot(ctx, kGame) + 8, 0);
    Store32(TlsSlot(ctx, kGame) + 12, 0);
    const uint32_t lastResult = Call(ctx, base, graphics_chip_take);
    Store8(TlsSlot(ctx, kGame) + 63520, 0);
    // A list of functions, the last one first
    uint32_t disposeAt = kLastDisposeFunction;
    do
    {
        const uint32_t function = Load32(disposeAt);
        if (function != 0)
            CallIndirect(ctx, base, function, lastResult);
        disposeAt = disposeAt - 48;
    } while (int32_t(disposeAt) >= -2113693700);
    // The notes for reports about crashes are empty again
    Call(ctx, base, status_line_print, kInstanceNote, 0u);
    Call(ctx, base, status_line_print, kSimulationNote, 0u);
    Call(ctx, base, status_line_print, kPlaybackNote, 0u);
    Store8(TlsSlot(ctx, kGame) + 1, 0);
    return Call(ctx, base, graphics_chip_release, lastResult);
})

// Takes over the settings with which a level begins: which level, which kind of game, the start of the random numbers. Puts the most
// important ones into the notes for reports about crashes.
//   In:  r3 the settings
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B7318, game_set_options, {
    constexpr uint32_t kTextFormat = 0x8203AE44, kInstanceFormat = 0x8203BD8C, kInstanceNote = 0x8203BD98, kSimulationNote = 0x8203BDA8,
        kPlaybackNote = 0x8203BDB8, kSimulationNames = 0x8274B578, kPlaybackNames = 0x8274B590;
    const uint32_t settings = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    Call(ctx, base, memory_copy, TlsSlot(ctx, kGame) + 16, settings, 0xF810u);
    Store8(TlsSlot(ctx, kGame) + 314, 0);
    // A multiplayer game gets its rules
    if (Load32(TlsSlot(ctx, kGame) + 16) == 2 || Load32(settings + 552) != 0)
    {
        Call(ctx, base, game_rules_copy, TlsSlot(ctx, kGame) + 568, settings + 552);
        Call(ctx, base, rules_make_valid, TlsSlot(ctx, kGame) + 568);
    }
    const uint32_t randomStart = Load32(TlsSlot(ctx, kGame) + 32);
    // On all consoles the random numbers begin with the same one
    Store32(TlsSlot(ctx, tls::kRandomState), randomStart);
    Store8(TlsSlot(ctx, kGame) + 63521, 0);
    Store8(TlsSlot(ctx, kGame) + 63528, 0);
    Store16(TlsSlot(ctx, kGame) + 65082, 0);
    Store32(TlsSlot(ctx, kGame) + 63536, 0);
    Call(ctx, base, status_line_print, kInstanceNote, kInstanceFormat, h3::native::Whole{Load64(settings + 8)});
    // The names of the kinds of level and of the difficulty
    Call(ctx, base, status_line_print, kSimulationNote, kTextFormat, Load32(kSimulationNames + (Signed8(Load8(settings + 4)) << 2)));
    return Call(ctx, base, status_line_print, kPlaybackNote, kTextFormat, Load32(kPlaybackNames + (SignedShort(settings + 304) << 2)));
})

// Fills in the usual options for a game: the campaign, normal difficulty, the language of the level that is loaded, and no level yet.
//   In:  r3 where to put them, 63504 bytes
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(821B76A8, game_options_new, {
    constexpr uint32_t kIsMakersTest = 0x828A1F02, kOptionsSize = 63504, kLanguageOfTag = 172, kLanguages = 12;
    constexpr uint32_t kCampaign = 1, kNormal = 1, kRules = 552, kMap = 1168, kUsualRate = 60;
    const uint32_t options = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, memory_fill, options, 0u, kOptionsSize);
    // The kind of game, how the consoles work together (only this one), and a test of the makers
    const uint32_t isMakersTest = Load8(kIsMakersTest);
    Store32(options, kCampaign);
    Store8(options + 4, 1);
    Store8(options + 302, isMakersTest);
    Store8(options + 5, 0);
    // Ticks in a second: half as many as the television shows pictures
    const uint32_t rate = ToWhole(Single(Real(Call(ctx, base, video_mode_get) + 20) + Real(kHalf)));
    Store16(options + 6, uint32_t(int32_t(int32_t(rate) > 0 ? rate : kUsualRate) / 2));
    // The language comes from the level, if one is loaded; otherwise it is English
    const uint32_t language = Load32(kScenario) != 0 ? Load32(Load32(kGameGlobalsTag) + kLanguageOfTag) : 0;
    Store32(options + 20, language < kLanguages ? language : 0);
    Store16(options + 316, kNormal);
    // No level (its campaign and its number)
    Store32(options + 28, kNone);
    Store32(options + 32, kNone);
    // Probably the version of the simulation: consoles with another one can't play together
    Store32(options + 24, 1);
    // A number for this game, by chance, and where its random numbers begin
    Call(ctx, base, random_bytes_make, 8u, options + 8);
    Store32(options + 16, 0x78A8);
    Call(ctx, base, game_rules_begin, options + kRules, 0u);
    return Call(ctx, base, map_variant_begin, options + kMap, kNone);
})

// Writes the settings of a game into a message for the other consoles, number by number, each with just as many bits as it needs.
// game_options_read_from_network reads them there.
//   In:  r3 the message
//        r4 the settings
//   Out: r3 = the message
H3_REPLACE_INT(821B7E40, game_options_write, {
    constexpr uint32_t kPath = 36, kPathLetters = 260, kCarried = 332, kRules = 552, kMap = 1168, kConsoles = 0xE520, kPlayers = 0xE590;
    constexpr uint32_t kRoomForTexts = 48;
    const uint32_t message = ctx.r3.u32, settings = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const auto Bits = [&](uint32_t value, uint32_t count) { Call(ctx, base, bitstream_write_bits, message, value, count); };
    const auto Bit = [&](uint32_t at) { Call(ctx, base, bitstream_write_bool, message, uint32_t(Load8(settings + at))); };
    const auto Byte = [&](uint32_t at) { return Signed8(Load8(settings + at)); };
    // {the kind of game, +4 how the consoles work together, +5 how far, +6 ticks in a second, +8 the game's number (64 bits), +16 where the
    // random numbers begin, +20 the language, +24 probably the version of the simulation, +28 the campaign, +32 the level}
    Bits(Load32(settings), 3);
    Bits(Byte(4), 3);
    Bits(Byte(5), 2);
    Bits(SignedShort(settings + 6), 6);
    Call(ctx, base, bitstream_write_memory, message, settings + 8, 64u);
    Bits(Load32(settings + 16), 32);
    Bits(Load32(settings + 20), 4);
    Bits(Load32(settings + 24), 8);
    Bits(Load32(settings + 28), 32);
    Bits(Load32(settings + 32), 32);
    // The path of the level, letter by letter, up to a 0. The message counts how much room its texts could need at most: all letters, or one if
    // there is no path
    const uint32_t mostLetters = Load8(settings + kPath) != 0 ? kPathLetters : 1;
    Store32(message + kRoomForTexts, mostLetters * 8 + Load32(message + kRoomForTexts));
    for (uint32_t i = 0; i < kPathLetters; ++i)
    {
        const uint32_t letter = Load8(settings + kPath + i);
        Bits(letter, 8);
        if (letter == 0)
            break;
    }
    // {+296 which parts of the level are loaded first, +332 what the campaign's players carry at the beginning, +298 to +301 not known, +302 a
    // test of the makers, +304 whether a film is played, +306 not known, +308 and +312 where in the film, +316 the difficulty, +318 where the
    // level begins}
    Bits(SignedShort(settings + 296), 6);
    Call(ctx, base, four_players_write_if_any, message, settings + kCarried);
    Bit(298);
    Bits(Byte(299) + 1, 5);
    Bit(300);
    Bit(301);
    Bit(302);
    Bits(SignedShort(settings + 304), 2);
    Bit(306);
    Bits(Load32(settings + 308), 32);
    Bits(Load32(settings + 312), 32);
    Bits(SignedShort(settings + 316), 2);
    Bits(SignedShort(settings + 318), 2);
    // {+320 how points are counted in the campaign, +322 whether they are, +323 not known, +324 and +328 the skulls that are on, one bit each,
    // +452 the server has put the players together, +460 and from which list, 92 bytes}
    Bits(SignedShort(settings + 320), 2);
    Bit(322);
    Bit(323);
    Bits(Load32(settings + 324), 32);
    Bits(Load32(settings + 328), 32);
    Bit(452);
    Call(ctx, base, bitstream_write_memory, message, settings + 460, 736u);
    // The rules, only if there are any (their first number says of which kind they are)
    Call(ctx, base, bitstream_write_bool, message, Load32(settings + kRules) != 0 ? 1u : 0u);
    if (Load32(settings + kRules) != 0)
        Call(ctx, base, rules_write_to_network, settings + kRules, message);
    // The changed map, the consoles and the players
    Call(ctx, base, map_variant_write_to_network, settings + kMap, message);
    Call(ctx, base, bitstream_write_memory, message, settings + kConsoles, 864u);
    Call(ctx, base, bitstream_write_memory, message, settings + kPlayers, 0x9400u);
    return message;
})

// When a level begins and the program was started with the name of a script, that script is run.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B8A00, level_start_script_from_command_line, {
    constexpr uint32_t kLineEnds = 0x8203B544, kForReading = 0x8203BE94, kLaunchFile = 0x8203BE98, kSkipFormat = 0x8203BEA8;
    GuestFrame frame(ctx, base, 288);
    Store8(TlsSlot(ctx, kGame) + 63520, 1);
    if (Load8(kSimulation) != 0)
    {
        const uint32_t network = Load32(kSimulationWorld);
        if (Load8(network + 54) == 0)
            Store8(network + 54, 1);
    }
    const uint32_t heldState = Call(ctx, base, resource_loader_hold_for_thread);
    Store32(frame.Address(0), heldState);
    Call(ctx, base, game_engine_begin_on_level);
    // A file for the developers. It isn't on the disc of the game
    const uint32_t file = Call(ctx, base, game_fopen, kLaunchFile, kForReading);
    if (file != 0)
    {
        // Skip its first word, then read the line with the name of the script, without the end of the line
        const uint32_t skipped = Call(ctx, base, game_fscanf, file, kSkipFormat);
        if (skipped == 0)
        {
            const uint32_t line = Call(ctx, base, game_fgets, frame.Address(16), 256u, file);
            if (line != 0)
            {
                const uint32_t lineEnd = Call(ctx, base, game_strpbrk, frame.Address(16), kLineEnds);
                if (lineEnd != 0)
                    Store8(lineEnd, 0);
                // Look for a script with this name, and wake it
                const uint32_t script = Call(ctx, base, script_thread_find_by_name, frame.Address(16));
                if (script != kNone)
                    Call(ctx, base, script_thread_wake, script);
            }
        }
        Call(ctx, base, sub_8258FA90, file);
    }
    return Call(ctx, base, thread_scratch_release, frame.Address(0));
})

// Gives back the memory for the physics that belongs to this thread.
//   Out: r3 = the memory
// (name unconfirmed)
H3_REPLACE_INT(821BA6F0, physics_memory_of_thread, {
    return Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
})

// Clears a collector of contacts from the physics library, and gives its memory back when wanted.
//   In:  r3 collector: the object
//        r4 marks: +1: give the memory back
//   Out: r3 = the object
H3_REPLACE_INT(821BA760, hkCdBodyPairCollector_delete, {
    constexpr uint32_t kFunctions = 0x82014E4C;
    const uint32_t collector = ctx.r3.u32, marks = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The functions of the simpler object that it was made from
    Store32(collector, kFunctions);
    if ((marks & 1) == 0)
        return collector;
    const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot), marks, 0u, 0u, 0u, 0u, 0u, marks & 1);
    // In this mode the memory goes back to the system
    if (Load32(kPhysicsMemoryKind) == 1)
    {
        CallMethod(ctx, base, kPhysicsMemoryManager, 16, collector, 8u, 29u);
        return collector;
    }
    // Too many free pieces are kept already
    if (int32_t(Load32(memory + 68)) >= int32_t(Load32(memory + 52)))
        Call(ctx, base, havok_memory_give_back, memory, 1u, 0u);
    const uint32_t nextFree = Load32(memory + 64);
    Store32(memory + 68, Load32(memory + 68) + 1);
    Store32(collector, nextFree);
    Store32(memory + 64, collector);
    return collector;
})

// Puts the walls and floors of a part of the level into the physics: makes a shape of the geometry, a tree to look things up in it quickly,
// and a body that never moves.
//   In:  r3 the part of the level
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821BC690, physics_add_part_of_level, {
    constexpr uint32_t kTreeShapeFunctions = 0x820013C8, kUnusedMark = 0xCABCABB0;
    constexpr uint32_t kForShapes = 37, kForBodies = 43, kShapeSize = 80, kTreeSize = 32, kBodySize = 512, kNeverMoves = 7;
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 240);
    // The shape: it reads the triangles right from the level
    const uint32_t shape = Call(ctx, base, level_shape_construct, NewShared(ctx, base, kShapeSize, kForShapes), part);
    // The tree comes ready-made with the level: {.., +28 the shape}. It uses the shape from now on
    const uint32_t tree = NewShared(ctx, base, kTreeSize, kForShapes);
    const uint32_t parts = Load32(Load32(kScenario) + 24), treeOfLevel = Load32(TagData(Load32(parts + Load32(shape + 64) * 108 + 12)) + 652);
    Call(ctx, base, havok_mopp_shape_construct, tree, shape, treeOfLevel);
    Store32(tree + 28, shape);
    Store32(tree, kTreeShapeFunctions);
    if (Load16(shape + 4) != 0)
        Store16(shape + 6, uint32_t(Load16(shape + 6)) + 1);
    Store32(tree + 8, kUnusedMark);
    // Describe the body: which shape it has, and that it never moves
    const uint32_t description = frame.Address(0);
    Call(ctx, base, sub_82648EC8, description);
    Store32(description + 4, tree);
    Store8(description + 176, kNeverMoves);
    Store32(description, 1);
    const uint32_t body = Call(ctx, base, sub_82649E58, NewShared(ctx, base, kBodySize, kForBodies), description);
    Call(ctx, base, body_note_number, body, part);
    Store32(kPhysicsWorld + part * 4, body);
    const uint32_t result = Call(ctx, base, physics_body_set_note_1, body, kNone);
    // The body uses the tree now, and the tree the shape; this function needs them no longer
    return GiveUpHold(ctx, base, shape, GiveUpHold(ctx, base, tree, result));
})

// Puts together a text about the physics that nobody reads any more; left from the time when the game was made.
//   In:  r5 format: what to write
//   Out: r3 = how many letters
// (name unconfirmed)
H3_REPLACE_INT(821BD590, physics_print_nothing, {
    const uint32_t format = ctx.r5.u32;
    const uint32_t moreArguments = StoreArgumentList(ctx, 3);
    GuestFrame frame(ctx, base, 288);
    return Call(ctx, base, text_format_values, frame.Address(16), 254u, format, moreArguments);
})

// Clears an object of the physics library, and gives its memory back when wanted.
//   In:  r3 the object
//        r4 marks: +1: give the memory back
//   Out: r3 = the object
H3_REPLACE_INT(821C0038, hkReferencedObject_delete, {
    constexpr uint32_t kFunctions = 0x82014854;
    const uint32_t object = ctx.r3.u32, marks = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The functions of the simplest object: from here on it is nothing else
    Store32(object, kFunctions);
    // Each thread has its own memory for the physics; +4 is the size of the object
    if ((marks & 1) != 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot), marks, 0u, 0u, 0u, 0u, 0u, marks & 1);
        Call(ctx, base, havok_memory_free, memory, object, uint32_t(Load16(object + 4)), 37u);
    }
    return object;
})

// Gives up the shapes that a list of shapes holds, and its memory when wanted.
//   In:  r3 the shape
//        r4 marks: +1: give the memory back
//   Out: r3 = the shape
H3_REPLACE_INT(821C01B0, hkListShape_delete, {
    constexpr uint32_t kPartFunctions = 0x8200119C, kListFunctions = 0x82001284, kSimplerFunctions = 0x8200139C;
    const uint32_t shape = ctx.r3.u32, marks = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // (The original goes back to simpler kinds of shapes step by step)
    Store32(shape, kListFunctions);
    Store32(shape + 16, kPartFunctions);
    Store32(shape, kSimplerFunctions);
    Call(ctx, base, havok_shape_dispose, shape);
    // Each thread has its own memory for the physics; +4 is the size of the shape
    if ((marks & 1) != 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        Call(ctx, base, havok_memory_free, memory, shape, uint32_t(Load16(shape + 4)), 37u);
    }
    return shape;
})

// Clears a shape with a tree for quick searches, and gives its memory back when wanted.
//   In:  r3 the shape
//        r4 marks: +1: give the memory back
//   Out: r3 = the shape
H3_REPLACE_INT(821C12F8, hkMoppBvTreeShape_delete, {
    const uint32_t shape = ctx.r3.u32, marks = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, havok_shape_dispose, shape);
    // Each thread has its own memory for the physics; +4 is the size of the shape
    if ((marks & 1) != 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        Call(ctx, base, havok_memory_free, memory, shape, uint32_t(Load16(shape + 4)), 37u);
    }
    return shape;
})

// Clears a shape that is given by its corners, and gives its memory back when wanted.
//   In:  r3 the shape
//        r4 marks: +1: give the memory back
//   Out: r3 = the shape
H3_REPLACE_INT(821C13E8, hkConvexVerticesShape_delete, {
    const uint32_t shape = ctx.r3.u32, marks = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, hkConvexVerticesShape_clear, shape);
    // Each thread has its own memory for the physics; +4 is the size of the shape
    if ((marks & 1) != 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        Call(ctx, base, havok_memory_free, memory, shape, uint32_t(Load16(shape + 4)), 37u);
    }
    return shape;
})

// Clears a box, and gives its memory back when wanted.
//   In:  r3 the shape
//        r4 marks: +1: give the memory back
//   Out: r3 = the shape
H3_REPLACE_INT(821C1450, hkBoxShape_delete, {
    const uint32_t shape = ctx.r3.u32, marks = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, sub_8261F608, shape);
    // Each thread has its own memory for the physics; +4 is the size of the shape
    if ((marks & 1) != 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        Call(ctx, base, havok_memory_free, memory, shape, uint32_t(Load16(shape + 4)), 37u);
    }
    return shape;
})

// Clears a shape that is another one at a different place, and gives its memory back when wanted.
//   In:  r3 the shape
//        r4 marks: +1: give the memory back
//   Out: r3 = the shape
// (name unconfirmed)
H3_REPLACE_INT(821C14B8, hkConvexTranslateShape_delete, {
    const uint32_t shape = ctx.r3.u32, marks = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, sub_8261F338, shape);
    // Each thread has its own memory for the physics; +4 is the size of the shape
    if ((marks & 1) != 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        Call(ctx, base, havok_memory_free, memory, shape, uint32_t(Load16(shape + 4)), 37u);
    }
    return shape;
})

// Gives back the memory for the corners and the sides of a shape. A mark in the size says when the memory belongs to somebody else.
//   In:  r3 the shape
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821C1360, hkConvexVerticesShape_clear, {
    constexpr uint32_t kFunctions = 0x82014854;
    const uint32_t shape = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // +80 the sides, +88 for how many there is room: 16 bytes each. The highest bit: the memory belongs to somebody else
    const uint32_t planeRoom = Load32(shape + 88);
    uint32_t answer = shape;
    if ((planeRoom & 0x80000000) == 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot), 0u, 0u, 0u, 0u, 0u, 0u, planeRoom & 0x80000000);
        answer = Call(ctx, base, havok_memory_free, memory, Load32(shape + 80), planeRoom << 4, 21u);
    }
    // +64 the corners, +72 the room for them: 48 bytes for four corners each
    const uint32_t cornerRoom = Load32(shape + 72);
    if ((cornerRoom & 0x80000000) == 0)
    {
        const uint32_t memory2 = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        answer = Call(ctx, base, havok_memory_free, memory2, Load32(shape + 64), (cornerRoom & 0x3FFFFFFF) * 48, 21u);
    }
    // The functions of the simplest object: from here on it is nothing else
    Store32(shape, kFunctions);
    return answer;
})

// Tells a script whether all players who are alive are inside a region of the level.
//   In:  r3 region: which region
//   Out: r3 = 1 or 0; also 0 when nobody is alive
H3_REPLACE_INT(821C17D0, volume_test_players_all, {
    const uint32_t region = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    // Go through all entries of the table that are in use
    const uint32_t player = Call(ctx, base, data_iterator_next, frame.Address(4));
    Store32(frame.Address(0), player);
    uint32_t areAllInside = 1;
    uint32_t isAnybodyAlive = 0;
    if (player != 0)
    {
        uint32_t player_Now = player;
        do
        {
            const uint32_t unit = Load32(player_Now + 40);
            if (unit != kNone)
            {
                // Is their place inside?
                const uint32_t isInside = Call(ctx, base, marker_volume_contains_point, region, Data(ctx, unit) + 32);
                if (!True(isInside))
                {
                    areAllInside = 0;
                    isAnybodyAlive = 1;
                    break;
                }
                isAnybodyAlive = 1;
            }
            const uint32_t next = Call(ctx, base, data_iterator_next, frame.Address(4));
            Store32(frame.Address(0), next);
            player_Now = next;
        } while (player_Now != 0);
    }
    // One who is outside is enough for a no. The dead don't count
    return !True(areAllInside) || !True(isAnybodyAlive) ? 0 : 1;
})

// Clears the lists of the program's locks, before the locks are made: nobody has one yet.
//   In:  nothing
//   Out: r3 = where the locks lie
H3_REPLACE_INT(821C19C0, locks_clear, {
    Store8(kLocks, 0);
    for (const LockList& list : { kSimpleLocks, kWholeLocks, kSignals, kCounters })
    {
        // The console's object for a simple lock lies in the list itself and is left alone; of the others there is only a handle
        const uint32_t cleared = list.first == kSimpleLocks.first ? 8 : list.size;
        for (uint32_t i = 0; i < list.count; ++i)
        {
            const uint32_t lock = list.first + i * list.size;
            SetToZero(lock, cleared);
            SetFree(base, lock);
        }
    }
    return kLocks;
})

// Makes all locks of the program, and notes for each one that nobody has it.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(821C1B50, locks_initialize, {
    // What the program says about each lock: how long to try again and again, whether this thread has it at once, and so on
    constexpr uint32_t kSimpleLockSettings = 0x8274B1C4, kWholeLockSettings = 0x8274B394, kSignalSettings = 0x8274B3AC, kCounterSettings = 0x8274B3E4;
    GuestFrame frame(ctx, base, 80);
    for (uint32_t i = 0; i < kSimpleLocks.count; ++i)
    {
        const uint32_t lock = kSimpleLocks.first + i * kSimpleLocks.size;
        Call(ctx, base, __imp__RtlInitializeCriticalSectionAndSpinCount, lock + 8, Load32(kSimpleLockSettings + i * 8));
        SetFree(base, lock);
    }
    for (uint32_t i = 0; i < kWholeLocks.count; ++i)
    {
        const uint32_t lock = kWholeLocks.first + i * kWholeLocks.size, settings = kWholeLockSettings + i * 8;
        Store32(lock + 8, Call(ctx, base, CreateMutexA, 0u, uint32_t(Load8(settings)), 0u));
        SetFree(base, lock);
        // Some belong to this thread from the beginning. (Its number is noted in any case; without a count it doesn't matter)
        const uint32_t isTaken = Load8(settings) != 0 ? 1 : 0;
        Exchange(base, lock, TlsSlot(ctx, tls::kThreadIndex));
        Exchange(base, lock + 4, isTaken);
    }
    for (uint32_t i = 0; i < kSignals.count; ++i)
    {
        const uint32_t signal = kSignals.first + i * kSignals.size, settings = kSignalSettings + i * 8;
        Store32(signal + 8, Call(ctx, base, CreateEventA, 0u, uint32_t(Load8(settings)), uint32_t(Load8(settings + 1)), 0u));
        SetFree(base, signal);
    }
    for (uint32_t i = 0; i < kCounters.count; ++i)
    {
        const uint32_t counter = kCounters.first + i * kCounters.size, settings = kCounterSettings + i * 16;
        Store32(counter + 8, Call(ctx, base, CreateSemaphoreA, 0u, Load32(settings), Load32(settings + 4), 0u));
        SetFree(base, counter);
    }
    // Now they can be used
    Store8(kLocks, 1);
    return ctx.r3.u32;
})

// Gives back a lock if a thread has it, as often as it has taken it.
//   In:  r3 thread: the kind of thread
//        r4 lock: which lock
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821C1E98, lock_release_if_owned, {
    const uint32_t thread = ctx.r3.u32, lock = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t owner = 0;
    const uint32_t lockBytes = lock * 36;
    // Who has it? The number of the owner only counts while it is taken
    if (int32_t(Load32(kLockDepths + lockBytes)) > 0)
        owner = Load32(kLockOwners + lockBytes);
    else
        owner = kNone;
    uint32_t answer = thread;
    // Each time that it was taken has to be given back
    if (owner == thread && Load32(kLockDepths + lockBytes) != 0)
    {
        do
        {
            if (lock != kNone)
            {
                const uint32_t countAt = lockBytes + kLockDepths;
                Add(base, countAt, -1);
                answer = Call(ctx, base, __imp__RtlLeaveCriticalSection, lockBytes + kLockObjects);
            }
        } while (Load32(kLockDepths + lockBytes) != 0);
    }
    return answer;
})

// Gives back all locks that this thread has, as often as it has taken each one. Used when a thread has crashed or ends.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(821C1F40, thread_release_all_locks, {
    constexpr uint32_t kCounterIsShared = 0x8274B3EC, kHolds = 12;
    uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // (The locks don't exist before the program has begun and after its end. That is looked at again before each kind of lock)
    const auto LocksExist = [] { return Load8(kLocks) != 0; };
    if (!LocksExist())
        return result;
    uint32_t thread = TlsSlot(ctx, tls::kThreadIndex);
    for (uint32_t i = 0; i < kCounters.count; ++i)
    {
        // Some of them count for each thread by itself, the others for all threads together
        const bool isShared = Load8(kCounterIsShared + i * 16) != 0;
        const uint32_t holds = kCounters.first + i * kCounters.size + kHolds + (isShared ? 0 : thread * 4);
        while (Load32(holds) != 0)
        {
            result = Call(ctx, base, signal_release, i);
            // It didn't work: don't try for ever
            if (result == 0)
                break;
        }
    }
    if (!LocksExist())
        return result;
    thread = TlsSlot(ctx, tls::kThreadIndex);
    for (uint32_t i = 0; i < kWholeLocks.count; ++i)
    {
        const uint32_t lock = kWholeLocks.first + i * kWholeLocks.size;
        const uint32_t owner = int32_t(Load32(lock + 4)) > 0 ? Load32(lock) : kNone;
        if (owner != thread)
            continue;
        while (Load32(lock + 4) != 0)
        {
            Add(base, lock + 4, -1);
            result = Call(ctx, base, mutant_release, Load32(lock + 8));
        }
    }
    if (!LocksExist())
        return result;
    thread = TlsSlot(ctx, tls::kThreadIndex);
    for (uint32_t i = 0; i < kSimpleLocks.count; ++i)
        result = Call(ctx, base, lock_release_if_owned, thread, i);
    return result;
})

// Makes a check sum over the rules of a game. When the rules only differ from built-in ones in a few numbers, the full rules are put
// together first.
//   In:  r3 the rules
//   Out: r3 = the first 8 bytes of the check sum
H3_REPLACE_INT64(821C27C0, game_variant_make_check_sum, {
    const uint32_t rules = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 928);
    if ((uint32_t(Load16(rules + 428)) & 1) != 0)
    {
        Store32(frame.Address(288), 0);
        // Begin with everything 0
        Call(ctx, base, memory_fill, frame.Address(292), 0u, 608u);
        Call(ctx, base, memory_fill, frame.Address(292), 0u, 608u);
        // The built-in rules, with the changes
        Call(ctx, base, game_rules_copy_as_kind, frame.Address(288), rules);
        Call(ctx, base, memory_copy, frame.Address(32), frame.Address(300), 248u);
        Store32(frame.Address(240), 0);
        Store32(frame.Address(244), 0);
        Call(ctx, base, game_names_copy, frame.Address(292), frame.Address(32));
        Call(ctx, base, sha1_make, frame.Address(296), 604u, 0u, frame.Address(0));
        return Load64(frame.Address(0));
    }
    Call(ctx, base, sha1_make, rules + 8, 604u, 0u, frame.Address(0));
    return Load64(frame.Address(0));
})

// Looks for the rules of a game in the content of a file, which is made of pieces with a name and a length ("mpvr" is the one that is
// wanted).
//   In:  r3 file: the content, 956 bytes
//        r4 out: gets the rules
//        r5 isValid: gets whether they are right, may be 0
//   Out: r3 = 1 when they were found
H3_REPLACE_INT(821C2ED0, game_variant_find_in_file, {
    const uint32_t file = ctx.r3.u32, out = ctx.r4.u32, isValid = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    Store32(frame.Address(20), 0);
    // Is it a file of this kind?
    const uint32_t isFile = Call(ctx, base, file_read_header_block, file, 956u, frame.Address(16), frame.Address(20));
    if (!True(isFile))
        return 0;
    const uint32_t headerSize = Load32(frame.Address(20));
    const uint32_t swapsBytes = Load8(frame.Address(16));
    Store32(frame.Address(4), 0);
    Store32(frame.Address(24), 0);
    Store8(frame.Address(16), 0);
    Store32(frame.Address(12), frame.Address(16));
    const uint32_t begin = headerSize + file;
    const uint32_t isPiece = Call(ctx, base, file_read_block, begin, file - begin + 956, swapsBytes, 0x6D707672u, 3u, frame.Address(20),
        frame.Address(24), 0u);
    // Go from piece to piece until the wanted one has come, or the file is at its end
    if (!True(isPiece))
        return 0;
    uint32_t piece = begin;
    uint32_t wantedName = 0x6D707672;
    while (true)
    {
        if (Load8(frame.Address(16)) != 0)
            break;
        // Only a file with the right order of bytes
        if (swapsBytes == 0)
        {
            const uint32_t found = Load32(frame.Address(24));
            if (found != 0)
            {
                Call(ctx, base, game_rules_copy, out, found);
                const uint32_t isRight = Call(ctx, base, rules_make_valid, out);
                if (isValid != 0)
                    Store8(isValid, isRight);
                return 1;
            }
        }
        // The next piece begins where this one ends
        const uint32_t pieceSize = Load32(frame.Address(20));
        Store32(frame.Address(4), 0);
        Store32(frame.Address(12), frame.Address(16));
        const uint32_t next = pieceSize + piece;
        const uint32_t isPiece2 = Call(ctx, base, file_read_block, next, file - next + 956, swapsBytes, wantedName, 3u,
            frame.Address(20), frame.Address(24), 0u);
        piece = next;
        if (!True(isPiece2))
            break;
    }
    return 0;
})

// Looks for a changed map in the content of a file ("mapv" is the piece that is wanted).
//   In:  r3 file: the content, 57,840 bytes
//        r4 out: gets the changed map
//        r5 isValid: gets 1, may be 0
//   Out: r3 = 1 when it was found
H3_REPLACE_INT(821C3000, map_variant_find_in_file, {
    const uint32_t file = ctx.r3.u32, out = ctx.r4.u32, isValid = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    Store32(frame.Address(20), 0);
    // Is it a file of this kind?
    const uint32_t isFile = Call(ctx, base, file_read_header_block, file, 0xE1F0u, frame.Address(16), frame.Address(20));
    // The head tells how large it is, and in which order the bytes of numbers are
    if (!True(isFile))
        return 0;
    const uint32_t headerSize = Load32(frame.Address(20));
    const uint32_t swapsBytes = Load8(frame.Address(16));
    Store32(frame.Address(4), 0);
    Store32(frame.Address(24), 0);
    Store8(frame.Address(16), 0);
    Store32(frame.Address(12), frame.Address(16));
    // The file consists of pieces with names: look for the one with a map from Forge
    const uint32_t begin = headerSize + file;
    const uint32_t isPiece = Call(ctx, base, file_read_block, begin, file - begin + 0xE1F0, swapsBytes, 0x6D617076u, 12u,
        frame.Address(20), frame.Address(24), 0u);
    if (!True(isPiece))
        return 0;
    uint32_t piece = begin;
    uint32_t wantedName = 0x6D617076;
    while (true)
    {
        if (Load8(frame.Address(16)) != 0)
            return 0;
        // A piece that was written on a machine with the other order of bytes doesn't count
        if (swapsBytes == 0)
        {
            const uint32_t found = Load32(frame.Address(24));
            if (found != 0)
            {
                Call(ctx, base, forge_map_copy_for_storing, found + 4, out);
                if (isValid == 0)
                    return 1;
                Store8(isValid, 1);
                return 1;
            }
        }
        // The next piece
        const uint32_t pieceSize = Load32(frame.Address(20));
        Store32(frame.Address(4), 0);
        Store32(frame.Address(12), frame.Address(16));
        const uint32_t next = pieceSize + piece;
        const uint32_t isPiece2 = Call(ctx, base, file_read_block, next, file - next + 0xE1F0, swapsBytes, wantedName, 12u,
            frame.Address(20), frame.Address(24), 0u);
        if (True(isPiece2))
        {
            piece = next;
            continue;
        }
        return 0;
    }
    return 0;
})

// Makes a check sum over a changed map. When it is one of the built-in ones, the full map is put together first.
//   In:  r3 map: the changed map
//   Out: r3 = the first 8 bytes of the check sum
H3_REPLACE_INT64(821CECB8, map_variant_make_check_sum, {
    const uint32_t map = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 57536);
    // +297: it is one of those that come with the game
    if (Load8(map + 297) != 0)
    {
        Call(ctx, base, map_variant_construct, frame.Address(32));
        Call(ctx, base, forge_map_copy_for_storing, map, frame.Address(32));
        Store32(frame.Address(240), 0);
        Store32(frame.Address(244), 0);
        Call(ctx, base, sha1_make, frame.Address(32), 0xE090u, 0u, frame.Address(0));
        return Load64(frame.Address(0));
    }
    Call(ctx, base, sha1_make, map, 0xE090u, 0u, frame.Address(0));
    return Load64(frame.Address(0));
})

// Prepares the changed map of a level: gives each thing that the level has an entry, and notes for each kind of thing that Forge offers how
// many there may be and what one costs.
//   In:  r3 map: the changed map
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821CF8F0, map_variant_initialize_for_scenario, {
    constexpr uint32_t kListInLevel = 10, kPaletteInLevel = 12, kObjectTypeCount = 14;  // of the description of a type; 0xFFFF: the level has none
    constexpr uint32_t kTag = 12, kMost = 20, kPrice = 24, kOfferSize = 48;             // of a thing in the menus of Forge
    // The menus in the level's tag: vehicles, weapons, equipment, scenery, teleporters, places to come back, goals of the games
    constexpr uint32_t kMenus[] = {488, 500, 512, 524, 536, 560, 548};
    const uint32_t map = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t scenario = Load32(kScenario);
    Call(ctx, base, map_variant_begin, map, Load32(scenario + 8));
    // Remember which version of the level's things this map belongs to
    Store32(map + changed::kLevelCheckSum, Call(ctx, base, crc_checksum_buffer, kNone, kLevelUserFiles, 256u));
    // The things of the level get the first entries, type by type
    Store16(map + changed::kEntryCount, 0);
    uint32_t first = 0;
    for (uint32_t type = 0; type < kObjectTypeCount; ++type)
    {
        if (!changed::HasType(type))
            continue;
        const uint32_t description = Load32(kObjectTypes + type * 4);
        if (Load16(description + kListInLevel) == 0xFFFF || Load16(description + kPaletteInLevel) == 0xFFFF)
            continue;
        const uint32_t count = Load32(scenario + SignedShort(description + kListInLevel));
        Store16(map + changed::kFirstOfType + type * 2, first);
        Store16(map + changed::kEntryCount, Load16(map + changed::kEntryCount) + count);
        first += count;
    }
    const uint32_t level = Load32(kScenario);
    Store16(map + changed::kQuotaCount, 0);
    Store16(map + changed::kOwnCount, Load16(map + changed::kEntryCount));
    // Then the kinds of things that Forge offers. A new entry is put together on the stack
    const uint32_t numbers = frame.Address(4), price = frame.Address(8);  // first {at least, at most, present, allowed}: one byte each
    if (level != 0)
    {
        for (const uint32_t menu : kMenus)
        {
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(level + menu)); ++i)
            {
                const uint32_t offer = Load32(level + menu + 4) + i * kOfferSize, tag = Load32(offer + kTag), most = Load32(offer + kMost);
                // 0 means that there may be any number of them: 255 is the largest that fits
                Store32(numbers, most == 0 ? 0xFF : most & 0xFF);
                StoreFloat(price, Real(offer + kPrice));
                const uint32_t count = SignedShort(map + changed::kQuotaCount), quota = map + changed::kQuotas + count * changed::kQuotaSize;
                Store16(map + changed::kQuotaCount, count + 1);
                Store32(quota, tag);
                Store32(quota + 4, Load32(numbers));
                Store32(quota + 8, Load32(price));
            }
        }
    }
    // The money that may be spent on this level
    StoreFloat(map + changed::kMoney, Real(level + 16));
    return ctx.r3.u32;
})

// Prepares two changed maps so that they can be compared byte by byte. Places, directions and sizes may differ a little after storing, so
// they are compared here and then set to 0 in both maps. Numbers that say nothing about how the map looks are cleared, too.
//   In:  r3 map: the changed map
//        r4 other: a second one
//   Out: r3 = 1 when the places, directions and sizes are the same
// (name unconfirmed)
H3_REPLACE_INT(821D08B0, map_variant_clear_what_does_not_count, {
    constexpr uint32_t kLargestArea = 0x82035AD0;  // 60.0
    constexpr uint32_t kWasStored = 296, kBox = 260;  // of a changed map; the second one: how large the level is
    const uint32_t map = ctx.r3.u32, other = ctx.r4.u32, callersPlace = ctx.r1.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    Store32(callersPlace + 20, map);
    // Numbers that only count while the game runs
    Store8(map + kWasStored, 0);
    FillWords(map + changed::kSharedParts, kNone, changed::kPartCount);
    FillWords(other + changed::kSharedParts, kNone, changed::kPartCount);
    // The sizes of an area go from 0 to 60 and are stored in 16 bits
    const auto IsSameSize = [&](uint32_t size, uint32_t otherSize) {
        ctx.f1.f64 = Real(size);
        ctx.f2.f64 = Real(otherSize);
        ctx.f3.f64 = Real(kZero);
        ctx.f4.f64 = Real(kLargestArea);
        return True(Call(ctx, base, fractions_are_same_when_packed, 0u, 0u, 0u, 0u, 16u, 0u, 0u));
    };
    bool isSame = true;
    Store8(frame.Address(0), isSame);
    for (uint32_t i = 0; int32_t(i) < Short(map + changed::kEntryCount); ++i)
    {
        const uint32_t entry = map + changed::kEntries + i * changed::kEntrySize, twin = other + changed::kEntries + i * changed::kEntrySize;
        const uint32_t bits = Load16(entry);
        // The objects in the running game: +4 the thing itself, +8 its marker
        Store32(entry + 8, 0);
        Store32(entry + changed::kObject, 0);
        Store16(entry + 2, 0);
        // (Where the original counts)
        Store32(frame.Address(4), i + 1);
        Store32(frame.Address(8), twin + changed::kEntrySize + changed::kSizes + 12);
        if ((bits & changed::kAnyUse) == 0)
        {
            // An empty entry: nothing but the usual values. It hangs on nothing, both sides may use it, and it belongs to no team (9)
            Call(ctx, base, memory_fill, entry, 0u, changed::kEntrySize);
            Store32(entry + changed::kHangsOn, kNone);
            Store32(entry + changed::kHangsOn + 4, kNone);
            Store8(entry + changed::kSettings + 2, 12);
            Store8(entry + changed::kSettings + 3, 9);
            continue;
        }
        if ((bits & changed::kIsChanged) == 0 && int32_t(i) < Short(map + changed::kOwnCount))
            // It comes with the level and nobody has changed it: its settings say nothing
            FillWords(entry + changed::kSettings, 0, 6);
        else
        {
            // As soon as one thing is different, the rest isn't compared any more
            isSame = isSame && True(Call(ctx, base, place_is_same_when_packed, entry + changed::kPlace, twin + changed::kPlace, 16u, map + kBox))
                && True(Call(ctx, base, axes_are_same_when_packed, entry + changed::kForward, entry + changed::kUp, twin + changed::kForward,
                    twin + changed::kUp));
            for (const uint32_t size : {changed::kSizes + 4, changed::kSizes + 12, changed::kSizes + 8, changed::kSizes})
                isSame = isSame && IsSameSize(entry + size, twin + size);
            Store8(frame.Address(0), isSame);
        }
        // That was compared: place and directions (9 numbers) and the four sizes become 0 in both maps
        for (const uint32_t one : {entry, twin})
        {
            FillWords(one + changed::kPlace, 0, 9);
            FillWords(one + changed::kSizes, 0, 4);
        }
    }
    return isSame ? 1u : 0u;
})

// Tests the storing of a changed map: packs it twice and looks whether the same bytes come out.
//   In:  r3 the changed map
//   Out: r3 = 1 if they are the same
// (name unconfirmed)
H3_REPLACE_INT(821D0C48, map_variant_is_the_same_after_storing, {
    // So large is a changed map before it is packed: it can't become larger
    constexpr uint32_t kMapSize = 0xE090;
    const uint32_t map = ctx.r3.u32;
    GuestFrame frame(ctx, base, 115344);
    const uint32_t stream2 = frame.Address(0), stream1 = frame.Address(160), memory2 = frame.Address(320), memory1 = frame.Address(320 + kMapSize);
    SetUpStream(ctx, base, stream1, memory1, kMapSize);
    SetUpStream(ctx, base, stream2, memory2, kMapSize);
    // Packs the map in the way in which it is sent to other consoles, and says how many bytes that needs
    const auto Pack = [&](uint32_t stream) {
        BeginWriting(stream);
        Call(ctx, base, map_variant_write_to_network, map, stream);
        const uint32_t bytes = BytesUsed(stream);
        Call(ctx, base, bitstream_write_finish, stream);
        return bytes;
    };
    // Twice the same map must give twice the same bytes
    const uint32_t bytes = Pack(stream1);
    if (Pack(stream2) != bytes)
        return 0;
    for (uint32_t i = 0; i < bytes; ++i)
        if (Load8(memory1 + i) != Load8(memory2 + i))
            return 0;
    return 1;
})

// Adds up what all things in a changed map cost, at most as much as there is to spend.
//   In:  r3 the changed map, see the namespace `changed`
//   Out: r3 = the same
H3_REPLACE_INT(821D0EC8, map_variant_count_money, {
    constexpr uint32_t kHowConsolesWork = 20, kSpent = 292;
    const uint32_t map = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // Only the console that decides counts
    if (Load8(TlsSlot(ctx, kGame) + kHowConsolesWork) == simulation::kClient)
        return map;
    double sum = Real(kZero);
    const int32_t kinds = Short(map + changed::kQuotaCount);
    for (int32_t i = 0; i < kinds; ++i)
    {
        const uint32_t quota = map + changed::kQuotas + uint32_t(i) * changed::kQuotaSize;
        const double price = Real(quota + 8);
        if (!(price > Real(kZero)))
            continue;
        // As many as there are, or as many as there may be in a match, if that is more
        const uint32_t present = Load8(quota + 6), most = Load8(quota + 5), count = most > present ? most : present;
        Store64(frame.Address(0), count);
        sum = Single(ToReal(count) * price + sum);
    }
    if (const double money = Real(map + changed::kMoney); sum > money)
        sum = money;
    StoreFloat(map + kSpent, sum);
    return map;
})

// Tells the changed map that a thing of the level is in the game now: notes its object, its place, its direction and its settings. If its
// kind isn't in the list of quotas yet, it is added there.
//   In:  r3 map: the changed map
//        r4 object: the thing
//        r5 isMoved: 1 when the map that the players have loaded puts this thing at another place
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821D11F8, map_variant_set_object, {
    constexpr uint32_t kNoPrice = 0x82032938;  // -1.0
    constexpr uint32_t kLoadedEntries = 1488;  // of the state of the game: the entries of the map that was loaded
    constexpr uint32_t kForge = 5;             // a kind of game
    constexpr uint32_t kLeast = 0, kMost = 1, kAllowed = 3;  // three of the four bytes of a quota
    const uint32_t map = ctx.r3.u32, object = ctx.r4.u32;
    const bool isMoved = True(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t data = Data(ctx, object), type = uint32_t(Byte(data + 154));
    if (!changed::HasType(type))
        return 1u;
    // Each type of object has its row of entries, in the same order as in the level
    const uint32_t index = SignedShort(map + changed::kFirstOfType + type * 2) + SignedShort(data + 22);
    const uint32_t entry = map + changed::kEntries + index * changed::kEntrySize;
    Store16(data + 24, index);
    Store32(entry + changed::kObject, object);
    if ((Load16(entry) & changed::kIsChanged) == 0)
    {
        // Its directions and its place. If it hangs on another thing, those in the entry count from there: leave them
        if ((Load16(entry) & changed::kHasParent) == 0)
        {
            Call(ctx, base, object_get_orientation, object, entry + changed::kForward, entry + changed::kUp);
            Call(ctx, base, object_get_origin, object, entry + changed::kPlace);
        }
        if (isMoved)
        {
            // Does it hang on something in the map that was loaded? Then take over on what, where, and how it is turned
            const uint32_t loaded = index < changed::kMostEntries ? TlsSlot(ctx, kGame) + kLoadedEntries + index * changed::kEntrySize : 0;
            if (const uint32_t loadedBits = Load16(loaded); (loadedBits & changed::kHasParent) != 0)
            {
                CopyBytes(entry + changed::kHangsOn, loaded + changed::kHangsOn, 8);
                Store16(entry, (Load16(entry) & ~changed::kIsFixed) | changed::kHasParent | (loadedBits & changed::kIsFixed));
                CopyBytes(entry + changed::kPlace, loaded + changed::kPlace, 36);
            }
        }
    }
    if (const uint32_t bits = Load16(entry); (bits & changed::kHasParent) != 0)
    {
        // A thing that is fixed may hang on the wrong one at the moment: take it off first
        if ((bits & changed::kIsFixed) != 0 && object != kNone && Load32(data + 16) != kNone)
            Call(ctx, base, objects_detach, object);
        Call(ctx, base, map_variant_place_on_parent, map, index);
    }
    // Which entry of the quotas is for its kind? The numbers are put together on the stack
    const auto Quota = [&](uint32_t number) { return map + changed::kQuotas + number * changed::kQuotaSize; };
    const uint32_t numbers = frame.Address(4), price = frame.Address(8);
    const uint32_t found = Call(ctx, base, map_variant_find_quota, map, Load32(data));
    Store32(entry + changed::kQuota, found);
    StoreFloat(price, Real(kNoPrice));
    Store32(numbers, 0xFF);
    uint32_t tag = Load32(data), itsPrice = Load32(price);
    if (found == kNone)
    {
        // None yet: begin a new one
        const uint32_t count = SignedShort(map + changed::kQuotaCount);
        Store32(entry + changed::kQuota, count);
        Store16(map + changed::kQuotaCount, count + 1);
    }
    else
    {
        tag = Load32(Quota(found));
        itsPrice = Load32(Quota(found) + 8);
        Store32(numbers, Load32(Quota(found) + 4));
    }
    if (Load8(numbers + kMost) == 0)
    {
        // Nobody has said yet how many there may be. The level can do that
        const uint32_t settings = Call(ctx, base, scenario_get_multiplayer_settings, type, SignedShort(data + 22));
        if (settings != 0)
        {
            if (const int32_t least = Byte(settings + 9); least >= 0 && least < int32_t(Load8(numbers + kLeast)))
                Store8(numbers + kLeast, uint32_t(least));
            if (const int32_t most = Byte(settings + 10); most > int32_t(Load8(numbers + kMost)))
                Store8(numbers + kMost, uint32_t(most));
        }
        // If it doesn't, as many as Forge allows. In Forge there are never more than that
        const uint32_t allowed = Load8(numbers + kAllowed);
        if (Load8(numbers + kMost) == 0)
            Store8(numbers + kMost, allowed);
        if (Call(ctx, base, multiplayer_engine_get) != 0)
            if (const uint32_t engine = Call(ctx, base, multiplayer_engine_get);
                CallMethod(ctx, base, engine, 0) == kForge && Load8(numbers + kMost) > allowed)
                Store8(numbers + kMost, allowed);
        const uint32_t quota = Quota(Load32(entry + changed::kQuota));
        Store32(quota, tag);
        Store32(quota + 4, Load32(numbers));
        Store32(quota + 8, itsPrice);
    }
    // Its settings for matches: the entry learns them from the thing, unless a player has changed them. A console that only shows what the host
    // decides always takes them from the thing
    if ((Load16(entry) & changed::kIsChanged) == 0 || Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        Call(ctx, base, placement_read_settings_from_object, entry);
    Call(ctx, base, map_variant_give_object_its_settings, map, index, object);
    // From now on it is a thing of the level that is there
    const uint32_t bits = (Load16(entry) & ~(changed::kIsUnwanted | changed::kIsTakenAway)) | changed::kIsOfLevel | changed::kIsThere;
    Store16(entry, isMoved ? bits | changed::kIsChanged : bits);
    Call(ctx, base, forge_make_marker, index);
    return 1u;
})

// When two things in a level belong together, such as two parts of a building, and one was moved, the other one gets the same movement.
//   In:  r3 object: the thing that has to follow
//        r4 moved: the thing that was moved
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821D2180, forge_move_object_with_another, {
    constexpr uint32_t kZeroVectorY = 0x8203AA94, kZeroVectorZ = 0x8203AA98;
    const uint32_t object = ctx.r3.u32, moved = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    const uint32_t scenario = Load32(kScenario);
    const uint32_t state = Data(ctx, object);
    uint32_t answer = object;
    // Only things that are in the level from the beginning (+22) and in the changed map (+24)
    if (Load16(state + 24) == 0xFFFF || Load16(state + 22) == 0xFFFF || scenario == 0)
        return answer;
    const uint32_t movedState = Data(ctx, moved);
    if (moved == object || Load16(movedState + 22) == 0xFFFF)
        return answer;
    Call(ctx, base, map_placement_construct, frame.Address(112));
    // Where both were in the level at the beginning
    const uint32_t placeInLevel = Call(ctx, base, definition_block_element_get, scenario, Signed8(Load8(state + 154)),
        SignedShort(state + 22));
    const uint32_t movedInLevel = Call(ctx, base, definition_block_element_get, scenario, Signed8(Load8(movedState + 154)),
        SignedShort(movedState + 22));
    Store32(frame.Address(16), Load32(placeInLevel + 8));
    const uint32_t thirdPart = Load32(placeInLevel + 16);
    Store32(frame.Address(20), Load32(placeInLevel + 12));
    Store32(frame.Address(24), thirdPart);
    Store32(frame.Address(32), Load32(movedInLevel + 8));
    const uint32_t thirdPart2 = Load32(movedInLevel + 16);
    Store32(frame.Address(36), Load32(movedInLevel + 12));
    Store32(frame.Address(40), thirdPart2);
    Call(ctx, base, angles_to_forward_and_up, frame.Address(96), frame.Address(64), placeInLevel + 20);
    Call(ctx, base, angles_to_forward_and_up, frame.Address(48), frame.Address(80), movedInLevel + 20);
    Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, SignedShort(state + 24), frame.Address(112));
    // How far apart they were
    StoreFloat(frame.Address(0), Single(Real(frame.Address(32)) - Real(frame.Address(16))));
    StoreFloat(frame.Address(4), Single(Real(frame.Address(36)) - Real(frame.Address(20))));
    StoreFloat(frame.Address(8), Single(Real(frame.Address(40)) - Real(frame.Address(24))));
    // How the moved one is turned now, as a matrix
    Call(ctx, base, matrix4x3_from_forward_and_up, frame.Address(208), frame.Address(48), frame.Address(80));
    Store32(frame.Address(248), Load32(kZeroVector));
    const uint32_t thirdPart3 = Load32(kZeroVectorZ);
    Store32(frame.Address(252), Load32(kZeroVectorY));
    Store32(frame.Address(256), thirdPart3);
    // Place and directions, seen from the other thing: that is what a changed map notes for a thing on another one
    Call(ctx, base, matrix4x3_inverse_transform_vector, frame.Address(208), frame.Address(0), frame.Address(0));
    Call(ctx, base, matrix4x3_inverse_transform_vector, frame.Address(208), frame.Address(96), frame.Address(140));
    Call(ctx, base, matrix4x3_inverse_transform_vector, frame.Address(208), frame.Address(64), frame.Address(152));
    // Bit 8: it stands on the other thing, whose id goes along; bit 9: it isn't fastened there
    const uint32_t marks = Load16(frame.Address(112));
    const uint64_t numbers = Load64(movedState + 148);
    StoreFloat(frame.Address(128), Real(frame.Address(0)));
    StoreFloat(frame.Address(132), Real(frame.Address(4)));
    StoreFloat(frame.Address(136), Real(frame.Address(8)));
    Store64(frame.Address(164), numbers);
    Store16(frame.Address(112), marks | 256);
    const uint32_t isFixed = Call(ctx, base, forge_object_is_fixed, object);
    if (True(isFixed) && ((Load32(state + 172) >> 4) & 1) == 0)
    {
        if (Load8(state + 20) != 255)
            Call(ctx, base, objects_detach, object);
        Store16(frame.Address(112), (marks | 256) | 512);
    }
    // Note it in the changed map, and tell the other consoles
    Call(ctx, base, map_variant_set_entry, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, SignedShort(state + 24), frame.Address(112), 0u);
    Call(ctx, base, map_variant_place_on_parent, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, SignedShort(state + 24));
    return Call(ctx, base, network_note_map_place_change, SignedShort(state + 24), 3u, 0u);
})

// Makes a thing that the changed map asks for: at a certain entry of its list, or at the first free one. There may only be as many things of
// a kind as Forge allows.
//   In:  r3 map: the changed map
//        r4 tag: the kind of thing, or -1
//        r5 onlyTell: 1 to leave the numbers in the list of quotas as they are (see map_variant_count_kind)
//        r6 index: which entry of the list, or -1
//        r7 place: where
//        r8 forward: where its front points, or 0
//        r9 up: where its upper side points, or 0
//        r10 inLevel: its number in the level, or -1 if the level doesn't have it
//        on the stack: +84 its type, when it is in the level; +92 its settings for matches, or 0; +102 more bits for its entry
//   Out: r3 = the new thing, or -1
// (name unconfirmed)
H3_REPLACE_INT(821D2A40, map_variant_place_object, {
    constexpr uint32_t kUsualForward = 0x8203AACC, kUsualUp = 0x8203AAE4;  // {1, 0, 0} and {0, 0, 1}
    constexpr uint32_t kPlaceNow = 28, kForwardNow = 40, kUpNow = 52;      // of the description of a new object
    constexpr uint32_t kVariantState = 66872;                              // of the state of the match: which things are in the game
    constexpr uint32_t kHealthPacks = 236;                                 // of an object's tag
    constexpr uint32_t kSettingsHaveChanged = 4;                           // for network_note_map_place_change
    const uint32_t map = ctx.r3.u32, tag = ctx.r4.u32, onlyTell = ctx.r5.u32, index = ctx.r6.u32, place = ctx.r7.u32, forward = ctx.r8.u32;
    const uint32_t up = ctx.r9.u32, inLevel = ctx.r10.u32;
    const uint32_t type = Load32(ctx.r1.u32 + 84), wantedSettings = Load32(ctx.r1.u32 + 92), newBits = Load16(ctx.r1.u32 + 102);
    GuestFrame frame(ctx, base, 496);
    const auto Entry = [&](uint32_t number) { return map + changed::kEntries + number * changed::kEntrySize; };
    // Is the entry free, or is there any free one behind those of the level's own things?
    bool isFree = false;
    if (index != kNone)
        isFree = Load32(Entry(index) + changed::kObject) == kNone;
    else
        for (int32_t i = Short(map + changed::kOwnCount); i < int32_t(changed::kMostEntries) && !isFree; ++i)
            isFree = (Load16(Entry(uint32_t(i))) & changed::kAnyUse) == 0;
    if (!isFree || tag == kNone)
        return kNone;
    // May there be one more of its kind?
    if (const uint32_t quota = Call(ctx, base, map_variant_find_quota, map, tag); quota != kNone)
    {
        const uint32_t present = Call(ctx, base, map_variant_count_objects_of_kind, TlsSlot(ctx, tls::kGameEngineGlobals) + kVariantState, index,
            tag);
        if (int32_t(present) >= int32_t(Load8(map + changed::kQuotas + quota * changed::kQuotaSize + 7)))
            return kNone;
    }
    // Describe it: as the level does, or as a new thing of this kind
    const uint32_t description = frame.Address(0);
    Store16(description + 340, 0);
    Store8(description + 347, 0);
    if (inLevel == kNone)
        Call(ctx, base, object_description_begin, description, tag, kNone, 0u);
    else
    {
        const uint32_t scenario = Load32(kScenario), palette = scenario + SignedShort(Load32(kObjectTypes + type * 4) + 12);
        const uint32_t thing = Call(ctx, base, definition_block_element_get, scenario, type, inLevel);
        Call(ctx, base, object_placement_describe, type, inLevel, thing, palette, 1u, 0u, description);
    }
    // Where it stands. Without directions it stands upright, and also with some that can't be right
    CopyBytes(description + kPlaceNow, place, 12);
    CopyBytes(description + kForwardNow, forward != 0 ? forward : kUsualForward, 12);
    CopyBytes(description + kUpNow, up != 0 ? up : kUsualUp, 12);
    if (!True(Call(ctx, base, vectors_are_perpendicular_units, description + kForwardNow, description + kUpNow)))
    {
        CopyBytes(description + kForwardNow, kUsualForward, 12);
        CopyBytes(description + kUpNow, kUsualUp, 12);
    }
    // (A thing that heals gets a bit of its own)
    if (int32_t(Load32(TagData(tag) + kHealthPacks)) > 0)
        Store16(description + 342, 8);
    const uint32_t made = Call(ctx, base, object_new, description);
    if (made == kNone)
        return made;
    // Enter it into the list. The bit that it is there is set by the function that notes it
    const uint32_t data = Data(ctx, made);
    if (index != kNone)
        Store16(Entry(index), (Load16(Entry(index)) | newBits) & ~changed::kIsThere);
    Call(ctx, base, multiplayer_object_note_in_map, made, index, onlyTell);
    // +24 of an object is its entry in the changed map. Did it get one?
    if (const uint32_t number = SignedShort(data + 24); number != kNone)
    {
        if (wantedSettings == 0)
        {
            // The settings that this kind of thing has by itself
            Call(ctx, base, placement_read_settings_from_object, Entry(number));
            Call(ctx, base, map_variant_give_object_its_settings, map, SignedShort(data + 24), made);
        }
        else if (inLevel == kNone)
        {
            // Those that the caller wants
            Call(ctx, base, object_set_multiplayer_settings, map, wantedSettings, made);
            Call(ctx, base, placement_read_settings_from_object, Entry(number));
        }
        Call(ctx, base, network_note_map_place_change, SignedShort(data + 24), kSettingsHaveChanged, 1u);
    }
    // Things that lie around are cleaned up some day, and the kind of game wants to know of its things
    Call(ctx, base, object_note_for_clean_up, made);
    Call(ctx, base, game_mode_objects_attach, made);
    return made;
})

// Packs a changed map and unpacks it again, so that its numbers are exactly those that will come out of the file.
//   In:  r3 map: the changed map
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821D3820, map_variant_make_like_stored, {
    const uint32_t map = ctx.r3.u32;
    GuestFrame frame(ctx, base, 28864);
    Store32(frame.Address(0), frame.Address(160));
    Store32(frame.Address(12), 1);
    Store32(frame.Address(4), frame.Address(28832));
    Store32(frame.Address(8), 0x7000);
    Call(ctx, base, bitstream_reset, frame.Address(0), 0u);
    // The message begins empty, with 28,672 bytes of room
    const uint32_t begin = Load32(frame.Address(0));
    Store32(frame.Address(12), 1);
    Store32(frame.Address(16), 1);
    Store32(frame.Address(24), 0);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(52), 0);
    Store8(frame.Address(20), 0);
    Store32(frame.Address(44), begin);
    Store32(frame.Address(48), 0);
    Store32(frame.Address(32), 0);
    Store32(frame.Address(36), 0);
    Store32(frame.Address(40), 0);
    Store32(frame.Address(152), 0);
    Store32(frame.Address(156), 0);
    // Pack
    Call(ctx, base, map_variant_write_to_network, map, frame.Address(0));
    Call(ctx, base, bitstream_write_finish, frame.Address(0));
    Call(ctx, base, bitstream_reset, frame.Address(0), 3u);
    // And unpack
    return Call(ctx, base, map_variant_read, map, frame.Address(0));
})

// Makes the description of a piece of shared memory empty (one thread of the game writes into it, another one reads it to draw a picture).
//   In:  r3 the description: {8 bytes, +8 four copies, 16 bytes each: {who uses it: three numbers, +12 its memory}, .., +92 bits, +100 how
//          large, +104 how much of that is used, +108 how many copies, +112 the lock, or kNone, +116 how many parts, +120 the parts, 24
//          bytes each, +3192 who watches, and the memory for two copies}
//   Out: r3 = the description
H3_REPLACE_INT(821D54E8, state_list_clear, {
    constexpr uint32_t kCopies = 8, kCopySize = 16, kCopyCount = 4, kLock = 112, kPartCount = 116, kEnd = 3204;
    const uint32_t list = ctx.r3.u32;
    SetToZero(list, kCopies);
    for (uint32_t i = 0; i < kCopyCount; ++i)
        SetToZero(list + kCopies + i * kCopySize, 12);
    // (The original leaves out the four bytes at +96)
    SetToZero(list + 72, 24);
    SetToZero(list + 100, 12);
    Store32(list + kLock, kNone);
    SetToZero(list + kPartCount, kEnd - kPartCount);
    // Nobody uses any of the copies. Other processors have to see the three numbers change in this order
    for (uint32_t i = 0; i < kCopyCount; ++i)
    {
        const uint32_t copy = list + kCopies + i * kCopySize;
        Exchange(base, copy, 0u);
        Barrier();
        Exchange(base, copy + 4, 0u);
        Barrier();
        Exchange(base, copy + 8, 0u);
        Store32(copy + 12, 0);
    }
    return list;
})

// Adds a place for a state of the game to the list. The list has its own lock, when it needs one.
//   In:  r3 the list
//        r4 entry: the place
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821D5600, state_list_add, {
    const uint32_t list = ctx.r3.u32, entry = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t lock = Load32(list + 112);
    uint32_t answer = lock;
    if (lock != kNone)
        answer = Call(ctx, base, lock_take, lock);
    // The copies have 16 bytes each, from +8 on: {is it there, .., +8 is it free, +12 the memory}; +108 counts them
    Store32((Load32(list + 108) << 4) + list + 20, entry);
    const uint32_t count = Load32(list + 108);
    Barrier();
    Exchange(base, ((count + 1) << 4) + list, 1u);
    Exchange(base, (Load32(list + 108) << 4) + list + 8, 1u);
    const uint32_t lock2 = Load32(list + 112);
    Store32(list + 108, Load32(list + 108) + 1);
    // Give the lock back
    if (lock2 == kNone)
        return answer;
    const uint32_t lockBytes = lock2 * 36;
    Add(base, lockBytes + kLockDepths, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, lockBytes + kLockObjects);
})

// Gives back the memory of a list of states and clears it.
//   In:  r3 the list
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821D5708, state_list_dispose, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // It isn't in use
    if ((Load32(list + 92) & 1) == 0)
        return list;
    // Give the memory of both copies back to the system
    const uint32_t copy = Load32(list + 3196);
    Store32(list + 88, 0);
    if (copy != 0)
        Call(ctx, base, VirtualFree, copy, Load32(list + 100), 0x8000u);
    const uint32_t secondCopy = Load32(list + 3200);
    Store32(list + 3196, 0);
    uint32_t answer = secondCopy;
    if (secondCopy != 0)
        answer = Call(ctx, base, VirtualFree, secondCopy, Load32(list + 100), 0x8000u);
    Store32(list + 3200, 0);
    // Everything back to nothing. Other threads can look at these numbers, so they are changed one by one
    Exchange(base, list + 72, 0u);
    Exchange(base, list + 76, 0u);
    Exchange(base, list, 0u);
    Exchange(base, list + 4, 0u);
    uint32_t toDo = 4;
    uint32_t user = list + 12;
    do
    {
        Exchange(base, user - 4, 0u);
        Barrier();
        Exchange(base, user, 0u);
        Barrier();
        Exchange(base, user + 4, 0u);
        Store32(user + 8, 0);
        toDo = toDo - 1;
        user = user + 16;
    } while (toDo != 0);
    // No size, no copies, not in use
    Store32(list + 100, 0);
    Store32(list + 108, 0);
    Store32(list + 104, 0);
    Store32(list + 3192, 0);
    Store32(list + 92, 0);
    return answer;
})

// A task for the thread that works in the background: makes the check sum of the saved game and says that it is done.
//   Out: r3 = 1
H3_REPLACE_INT(821D60B8, saved_game_check_sum_work, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, saved_game_make_code, 0u, Load32(kSavedGameTemporary));
    // Only when the sum is in memory may the other thread hear of it
    Barrier();
    Exchange(base, kSavedSumIsDone, 1u);
    return 1;
})

// Goes on with writing a saved game to the disk without holding up the game: first the check sum is made, then the file is written, then the
// memory is given back.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(821D6118, saved_game_write_step, {
    constexpr uint32_t kSavedGameCheckSumWork = 0x821D60B8, kWhichFile = 0x8294A4D2, kFilesAreGood = 0x8294A4D4, kWriteStage = 0x8294A4E0;
    constexpr uint32_t kWriteTask = 0x8294A4E8, kWriteIsDone = 0x8294A4F0, kBytesWritten = 0x8294A4F4;
    enum Stage : uint32_t { kNothingToDo = 0, kMakesCheckSum = 2, kWaitsForCheckSum = 3, kWaitsForFile = 4 };
    uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 336);
    // Is the file written? It is good when all bytes have arrived. (The console sets both numbers, so they are read in this order)
    const auto IsWritten = [&] {
        const uint32_t isDone = Load32(kWriteIsDone);
        Barrier();
        if (isDone == 0)
            return false;
        const uint32_t bytesWritten = Load32(kBytesWritten);
        Barrier();
        Store8(kFilesAreGood + SignedShort(kWhichFile), Load32(kSavedGameSize) == bytesWritten ? 1u : 0u);
        return true;
    };
    bool isOver = true;
    // One call does one step; the game goes on in between
    switch (Load32(kWriteStage))
    {
    case kMakesCheckSum:
    {
        // Let a thread of its own work out the sum
        const uint32_t work = frame.Address(16);
        Call(ctx, base, memory_fill, work, 0u, 288u);
        Store32(kWriteStage, kWaitsForCheckSum);
        Barrier();
        Exchange(base, kSavedSumIsDone, 0u);
        result = Call(ctx, base, file_work_add, 5u, work, 8u, kSavedGameCheckSumWork, kSavedSumIsDone, 1u);
        Store32(kWriteTask, result);
        isOver = result == kNone;
        break;
    }
    case kWaitsForCheckSum:
    {
        const uint32_t isSumMade = Load32(kSavedSumIsDone);
        Barrier();
        if (isSumMade == 0)
            return result;
        // Write the whole saved game into the file whose turn it is. The last two arguments lie on the stack
        const uint32_t file = Load32(kSavedFiles + SignedShort(kWhichFile) * 4);
        Store32(frame.Address(12), kWriteIsDone);
        Store32(frame.Address(4), kBytesWritten);
        Store32(kWriteTask, kNone);
        result = Call(ctx, base, file_write_begin, file, Load32(kSavedGameTemporary), Load32(kSavedGameSize), 0u, 0u, 8u, 5u, 1u);
        Store32(kWriteStage, kWaitsForFile);
        isOver = IsWritten();
        break;
    }
    case kWaitsForFile:
        isOver = IsWritten();
        break;
    }
    if (!isOver)
        return result;
    // Done, or nothing to do: the memory isn't needed any more
    const uint32_t freed = Call(ctx, base, big_memory_release, 3u, Load32(kSavedGameTemporary));
    Store32(kSavedGameTemporary, 0);
    Store32(kWriteStage, kNothingToDo);
    return freed;
})

// Opens the two files on the hard disk for saved games and makes them 8 MB long. They are used in turns, so that one good game is always
// left.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821D6308, saved_game_files_open, {
    constexpr uint32_t kFileName = 0x8203CB70, kNumberIsSet = 0x82084F90, kFileOpenTask = 0x821EEF30;
    GuestFrame frame(ctx, base, 656);
    uint32_t isGood = 0;
    uint32_t answer = 0;
    for (uint32_t index = 0; index < 2; ++index)
    {
        const uint32_t file = kSavedFiles + index * 4;
        Store32(frame.Address(32), 0);
        Store32(frame.Address(36), 0);
        // The name with the number
        Call(ctx, base, text_print_limited, frame.Address(336), 256u, kFileName, index);
        // Begin with everything 0
        Call(ctx, base, memory_fill, frame.Address(48), 0u, 288u);
        Call(ctx, base, csstrncpy, frame.Address(48), frame.Address(336), 256u);
        Store8(frame.Address(303), 0);
        Store32(frame.Address(304), 0xC0000000);
        Store32(frame.Address(308), 0);
        Store32(frame.Address(312), 4);
        Store32(frame.Address(316), 0);
        Store32(frame.Address(320), file);
        Store8(frame.Address(324), 0);
        Call(ctx, base, file_work_add, 9u, frame.Address(48), 8u, kFileOpenTask, frame.Address(32), 1u);
        const uint32_t waited = Call(ctx, base, wait_until_done, frame.Address(32), kNumberIsSet, 0u);
        const uint32_t fileNow = Load32(file);
        const uint32_t isOpen = fileNow == 0 || fileNow == kNone ? 0u : 1u;
        answer = waited;
        if (True(isOpen))
        {
            // Make it as long as it will be
            Call(ctx, base, file_set_size_begin, Load32(file), 0x7E0000u, 0u, 9u, frame.Address(36), frame.Address(32));
            answer = Call(ctx, base, wait_until_done, frame.Address(32), kNumberIsSet, 0u);
        }
        const uint32_t isSizeSet = Load32(frame.Address(36));
        Barrier();
        if (isSizeSet != 1)
        {
            // It didn't work: the program can't go on
            return Call(ctx, base, game_stop_for_bad_disc);
        }
        isGood = isSizeSet;
    }
    Store8(kSavedFilesAreGood, isGood);
    return answer;
})

// Gives back the memory of one of the lists of states of the game, under its lock.
//   In:  r3 which: which list
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(821D6B10, state_lists_dispose_one, {
    const uint32_t which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t listBytes = which * 3208;
    const uint32_t lock = Load32(kHeldStateLocks + listBytes);
    if (lock != kNone)
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, lock);
    const uint32_t disposed = Call(ctx, base, state_list_dispose, listBytes + kHeldStates);
    const uint32_t lock2 = Load32(kHeldStateLocks + listBytes);
    if (lock2 == kNone)
        return disposed;
    const uint32_t lockBytes = lock2 * 36;
    // Give the lock back
    Add(base, lockBytes + kLockDepths, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, lockBytes + kLockObjects);
})

// Takes hold of the newest state of a list and notes in this thread that it uses it.
//   In:  r3 which: which list
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821D6DA8, state_hold_for_thread, {
    const uint32_t which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Barrier();
    const uint32_t listBytes = which * 3208;
    Add(base, listBytes + kHeldStateCounts, 1);
    const uint32_t state = Load32(Load32(kHeldStateData + listBytes) + 12);
    const uint32_t held = Call(ctx, base, listeners_call_all, listBytes + kHeldStates, state);
    // This thread finds the state here now; the byte says that it holds one
    Store32((which << 2) + Load32(ctx.r13.u32) + tls::kHeapBases, state);
    Store8(Load32(ctx.r13.u32) + 68 + which, 1);
    return held;
})

// Lets go of the state that this thread has held.
//   In:  r3 which: which list
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821D6E40, state_let_go_for_thread, {
    const uint32_t which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Barrier();
    const uint32_t listBytes = which * 3208;
    Add(base, listBytes + kHeldStateCounts, -1);
    const uint32_t released = Call(ctx, base, buffer_queue_tell_listeners, listBytes + kHeldStates);
    // This thread has none any more
    Store32((which << 2) + Load32(ctx.r13.u32) + tls::kHeapBases, 0);
    Store8(Load32(ctx.r13.u32) + 68 + which, 0);
    return released;
})

// After a change of the level in the campaign: makes all players new with the settings that they had before.
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821D7AE0, players_add_again_after_level_change, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, kPlayers));
    // Go through all entries of the table that are in use
    const uint32_t player = Call(ctx, base, data_iterator_next, frame.Address(4));
    Store32(frame.Address(0), player);
    uint32_t answer = 0;
    if (player == 0)
        return 0;
    uint32_t playerNow = player;
    do
    {
        // Those who have left the game stay away
        if ((Load32(playerNow + 4) & 2) == 0)
        {
            // What player_begin wants to know: who they are, at which console, and how they look
            Call(ctx, base, memory_fill, frame.Address(40), 0u, 200u);
            Call(ctx, base, memory_fill, frame.Address(240), 0u, 72u);
            Store32(frame.Address(276), kNone);
            Store32(frame.Address(272), kNone);
            Call(ctx, base, memory_fill, frame.Address(16), 0u, 296u);
            Store8(frame.Address(16), 1);
            CopyBytes(frame.Address(24), playerNow + 20, 6);
            Store16(frame.Address(18), Load16(playerNow + 28));
            Store32(frame.Address(20), Load32(playerNow + 32));
            Store64(frame.Address(30), Load64(playerNow + 8));
            Call(ctx, base, memory_copy, frame.Address(40), playerNow + 352, 272u);
            const uint32_t index = Load32(frame.Address(8));
            // Take them out, and put them in again
            Call(ctx, base, player_leave_game, index);
            Call(ctx, base, player_begin, index, 0u, 0u, frame.Address(16));
            Store32(TlsSlot(ctx, tls::kPlayersGlobals), Load32(TlsSlot(ctx, tls::kPlayersGlobals)) + 1);
            Call(ctx, base, simulation_player_added, index);
            Call(ctx, base, engine_player_was_added_later, index);
            Call(ctx, base, ai_player_state_add, index);
        }
        Store32(playerNow + 4, Load32(playerNow + 4) | 8);
        const uint32_t next = Call(ctx, base, data_iterator_next, frame.Address(4));
        Store32(frame.Address(0), next);
        playerNow = next;
        answer = next;
    } while (playerNow != 0);
    return answer;
})

// Works out how well a thing lies in front of a player, so that among several things the best one is offered: the square of the
// distance, made smaller when they look at it.
//   In:  r3 unit: the unit of the player
//        r4 the thing
//   Out: f1 = the smaller, the better
// (name unconfirmed)
H3_REPLACE_DOUBLE(821DD280, player_get_value_of_thing_to_use, {
    constexpr uint32_t kSteepness = 0x82058B58, kCosineOf20Degrees = 0x82058B5C;
    const uint32_t unit = ctx.r3.u32, thing = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t state = Data(ctx, unit);
    Call(ctx, base, unit_get_eye_place, unit, frame.Address(32));
    const double eyeX = Real(frame.Address(32));
    const uint32_t thingState = Data(ctx, thing);
    Store32(frame.Address(16), Load32(thingState + 32));
    const uint32_t y = Load32(thingState + 36);
    const uint32_t z = Load32(thingState + 40);
    StoreFloat(frame.Address(0), Single(Real(frame.Address(16)) - eyeX));
    const double eyeY = Real(frame.Address(36));
    Store32(frame.Address(20), y);
    StoreFloat(frame.Address(4), Single(Real(frame.Address(20)) - eyeY));
    Store32(frame.Address(24), z);
    StoreFloat(frame.Address(8), Single(Real(frame.Address(24)) - Real(frame.Address(40))));
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, frame.Address(0));
    const double distance = ctx.f1.f64;
    const double aimY = Real(state + 428);
    const double toY = Real(frame.Address(4));
    const double toZ = Real(frame.Address(8));
    const double aimZ = Real(state + 432);
    const double toX = Real(frame.Address(0));
    const double aimX = Real(state + 424);
    const double one = Real(kOne);
    const double square = Single(distance * distance);
    double worth = square;
    // Only nearer than 1 the direction counts
    if (!(distance < one))
        return worth;
    const double atLeast = Real(kCosineOf20Degrees);
    const double partX = aimX * toX;
    const double partZ = aimZ * toZ;
    const double partY = Single(aimY * toY);
    const double partYZ = Single(partZ + partY);
    const double cosine = Single(partX + partYZ);
    // Within 20 degrees of where they look: the nearer to the middle, the smaller, down to 0
    if (cosine > atLeast)
        return Single(-Single(Single(cosine - atLeast) * Real(kSteepness) - one) * square);
    // (distance came from the function that gives the direction a length of 1: it is the length before)
    return worth;
})

// Looks whether a player can take up a weapon that lies near them, and notes it as a possible action when it is better than the one
// before.
//   In:  r3 the player
//        r4 the weapon
//        r5 action: the best action until now
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821DD9D0, player_consider_taking_weapon, {
    constexpr uint32_t kReach = 0x82022DB8, kMoreReach = 0x82022DBC;
    const uint32_t player_ = ctx.r3.u32, weapon = ctx.r4.u32, action = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t player = TlsElement(ctx, kPlayers, player_, 880);
    const uint32_t unit = Load32(player + 40);
    const uint32_t weaponState = Data(ctx, weapon);
    const uint32_t unitState = Data(ctx, unit);
    // +1028 of a weapon: which kind it is. All but the usual ones can be reached from 0.1 farther
    const uint32_t kind = SignedShort(TagData(Load32(weaponState)) + 1028);
    double extraReach = 0;
    if (kind == 0)
        extraReach = Real(kZero);
    else
        extraReach = Real(kMoreReach);
    const double unitSize = Real(unitState + 44);
    const double reach = Real(kReach);
    // Nobody else holds it
    // Not if somebody holds it; +356 is probably the one who has just thrown it away
    if (Load8(weaponState + 353) != 0 || Load32(weaponState + 356) == unit)
        return 0;
    const double unitX = Real(unitState + 32);
    const double weaponX = Real(weaponState + 32);
    const double weaponY = Real(weaponState + 36);
    const double unitY = Real(unitState + 36);
    const double unitZ = Real(unitState + 40);
    const double weaponZ = Real(weaponState + 40);
    const double dz = Single(weaponZ - unitZ);
    const double dy = Single(weaponY - unitY);
    const double dx = Single(weaponX - unitX);
    const double sizeAndReach = Single(unitSize + extraReach);
    const double limit = Single(sizeAndReach + reach);
    // Is it near enough? Bit 1 of +214 forbids it
    if (!(Single(dz * dz + Single(dy * dy + Single(dx * dx))) < Single(limit * limit)) || (uint32_t(Load8(weaponState + 214)) & 2) != 0)
        return 0;
    // Take it, change it for another one, or hold two?
    const uint32_t waysToTakeWeapon = Call(ctx, base, unit_get_ways_to_take_weapon, unit, weapon, kNone, frame.Address(0));
    if (!True(waysToTakeWeapon))
        return 0;
    const uint64_t before = Load64(action);
    // Four answers: +0 into the right hand, +1 the left one, +2 and +3 instead of the weapon in the right or the left hand
    uint32_t way = 0;
    if (Load8(frame.Address(0)) == 0)
        way = Load8(frame.Address(2)) != 0 ? 2 : 0;
    else
        way = 1;
    uint32_t ways = 0;
    if (Load8(frame.Address(1)) == 0)
        ways = Load8(frame.Address(3)) != 0 ? way | 8 : way;
    else
        ways = way | 4;
    // What is offered: {kind 1 a weapon, 9 one of the special ones, +2 the ways as bits, +4 the weapon}
    Store32(frame.Address(0), 0);
    Store32(frame.Address(4), 0);
    Store32(frame.Address(4), weapon);
    Store8(frame.Address(2), ways);
    Store16(frame.Address(0), kind != 0 ? 9 : 1);
    const uint32_t result = Call(ctx, base, player_offer_action, player_, frame.Address(0), action);
    if (!True(result))
        return result;
    const uint32_t canReachSeat = Call(ctx, base, player_can_reach_seat, Load32(player + 40), weapon);
    // Something is in between, such as a wall: the offer before stays
    if (!True(canReachSeat))
    {
        Store64(action, before);
        return 0;
    }
    return result;
})
