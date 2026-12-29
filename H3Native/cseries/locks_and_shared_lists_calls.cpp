// Functions for work that several threads share: the game's numbered locks, lists that any thread may add to, who may use the graphics
// chip, and what has to be done with all threads at the beginning of a level.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cstdint>

H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(8209CDC8, heap_current_lock_owned_by_thread);
H3_GAME_FUNCTION(820A3EA0, status_line_print);
H3_GAME_FUNCTION(82141DF8, signal_release);
H3_GAME_FUNCTION(82142468, thread_notes_clear);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(8219B760, game_state_load_from_storage);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(8219F488, noted_events_close);
H3_GAME_FUNCTION(821A83E8, sound_start_waiting_ones);
H3_GAME_FUNCTION(821A8480, draw_times_update);
H3_GAME_FUNCTION(821AA350, main_loop_requests_clear);
H3_GAME_FUNCTION(821AAD00, intro_film_play_at_start);
H3_GAME_FUNCTION(821B8B08, game_has_several_players);
H3_GAME_FUNCTION(821C1DD8, wait_list_enter);
H3_GAME_FUNCTION(821D5A08, buffer_queue_take);
H3_GAME_FUNCTION(821D5B30, buffer_queue_end_reading);
H3_GAME_FUNCTION(821D6C70, restricted_region_lock);
H3_GAME_FUNCTION(821D6D48, restricted_region_unlock);
H3_GAME_FUNCTION(821E3A10, level_load_file);
H3_GAME_FUNCTION(821E3E38, level_end_and_change_memory);
H3_GAME_FUNCTION(821E3F70, memory_stage_push_twice);
H3_GAME_FUNCTION(821E4320, main_begin_menu);
H3_GAME_FUNCTION(821E43F0, level_start_in_memory);
H3_GAME_FUNCTION(821E4770, game_note_end_in_log);
H3_GAME_FUNCTION(821EEC10, stream_write_buffer);
H3_GAME_FUNCTION(821EECC0, file_reader_read_next);
H3_GAME_FUNCTION(822197A0, argument_list_initialize);
H3_GAME_FUNCTION(82232AB0, shared_list_clear_256);
H3_GAME_FUNCTION(8223CC18, queue_for_each_complete);
H3_GAME_FUNCTION(8223CC98, shared_bit_set);
H3_GAME_FUNCTION(823213C8, shared_list_clear_2048);
H3_GAME_FUNCTION(82448640, device_give_to_other_thread);
H3_GAME_FUNCTION(824486B8, device_take_for_this_thread);
H3_GAME_FUNCTION(8246FE78, next_game_set_description);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // The game's locks, 36 bytes each {.., +4 which thread has it, +8 how often it took it, +12 the console's own lock}
    constexpr uint32_t kLockSize = 36;

    uint32_t LockAt(uint32_t lock) { return kLocks + lock * kLockSize; }
    // Lets a lock go that this thread has. Gives what the console's function left
    uint32_t ReleaseLock(PPCContext& ctx, uint8_t* base, uint32_t lock)
    {
        atomics::Add(base, LockAt(lock) + 8, -1);
        return Call(ctx, base, __imp__RtlLeaveCriticalSection, LockAt(lock) + 12);
    }
    void StoreSlot(PPCContext& ctx, uint32_t slot, uint32_t value) { Store32(Load32(ctx.r13.u32) + slot, value); }

    // 1 while nobody uses the graphics chip, 0 while somebody does, 2 when it can't be taken
    constexpr uint32_t kTookChip = 2, kStoppedDrawing = 1;  // what graphics_chip_take gives, one bit each
}

// Takes one of the game's locks: waits until no other thread has it.
//   In:  r3 which lock
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820846A8, lock_take, {
    const uint32_t lock = LockAt(ctx.r3.u32);
    const uint32_t result = Call(ctx, base, __imp__RtlEnterCriticalSection, lock + 12);
    atomics::Exchange(base, lock + 4, TlsSlot(ctx, tls::kThreadIndex));
    atomics::Add(base, lock + 8, 1);
    return result;
})

// Lets one of the game's locks go.
//   In:  r3 which lock, -1 for none
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820847D0, lock_release, {
    const uint32_t lock = ctx.r3.u32;
    return lock == kNone ? lock : ReleaseLock(ctx, base, lock);
})

// Takes hold of the list of loaded resources as it is now, so that it isn't given up while somebody reads it.
//   In:  r3 {the present list, .., +400 passed on}
//   Out: r3 = the list {.., +48 how many use it}, or 0
// (name unconfirmed)
H3_REPLACE_INT(82088BD8, resource_list_hold, {
    constexpr uint32_t kResourceLock = 47;
    const uint32_t lists = ctx.r3.u32;
    Call(ctx, base, wait_list_enter, Load32(lists + 400));
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kResourceLock);
    const uint32_t list = Load32(lists);
    atomics::Barrier();
    if (list != 0)
        atomics::Add(base, list + 48, 1);
    // Now the other threads may use it again
    Call(ctx, base, lock_release, kResourceLock);
    return list;
})

// Lets a list of loaded resources go. When it was the last one who used it, and it is an old one, somebody is told.
//   In:  r3 {.., +176 whom to tell, .., +224 three lists, 56 bytes each, .., +400 passed on}; r4 the list, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82088EF8, resource_list_release, {
    constexpr uint32_t kFirst = 224, kListSize = 56;
    const uint32_t lists = ctx.r3.u32, list = ctx.r4.u32, place = list - (lists + kFirst);
    const bool isKnown = list != 0 && place < 3 * kListSize && place % kListSize == 0;
    // One user less. If it was the last one, the list goes to those that can be used again
    if (isKnown && atomics::Add(base, list + 48, -1) == 0)
        if (const uint32_t next = Load32(list + 52); next != 0)
        {
            atomics::Barrier();
            Call(ctx, base, InterlockedPushEntrySList, lists + 176, next);
        }
    // Wake up who waits for that
    return Call(ctx, base, signal_release, Load32(lists + 400));
})

// Ends the use of the fonts by this thread, and lets their lock go.
//   In:  r3 (byte) was it taken? Becomes 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218EA38, font_lock_release, {
    constexpr uint32_t kSlot = 244, kLock = 37;  // what this thread may use of the fonts, and their lock
    const uint32_t taken = ctx.r3.u32;
    if (Load8(taken) == 0)
        return taken;
    // This thread has nothing any more
    StoreSlot(ctx, kSlot, 0);
    const uint32_t result = ReleaseLock(ctx, base, kLock);
    Store8(taken, 0);
    return result;
})

// Ends the use of the stored settings (slot 152), and lets their lock go.
//   In:  r3 (byte) were they taken? Becomes 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219F408, stored_settings_release, {
    constexpr uint32_t kSlot = 152, kLock = 57;
    const uint32_t taken = ctx.r3.u32;
    if (Load8(taken) == 0)
        return taken;
    // This thread has nothing any more
    StoreSlot(ctx, kSlot, 0);
    const uint32_t result = ReleaseLock(ctx, base, kLock);
    Store8(taken, 0);
    return result;
})

// Takes the graphics chip for this thread, so that it can work with pictures itself. If this thread isn't the one that draws, the others
// are stopped and the pictures that wait are thrown away.
//   In:  r3 and r4 a file's name and a line in it, for people who look for mistakes; not used
//   Out: r3 = what was done, for graphics_chip_release: 1 the drawing was stopped, 2 the chip was taken
// (name unconfirmed)
H3_REPLACE_INT(82142720, graphics_chip_take, {
    constexpr uint32_t kPictures = kHeldStates + 9624;  // the pictures that wait {.., +108 how many, +112 a lock}
    constexpr uint32_t kMemory = 60;  // slots
    constexpr uint32_t kDrawingThread = 2, kMainThread = 1;
    if (Load32(kChipUser) == 2 || Load32(kThreadsRun) == 0 || (Load32(kHeldStates + 6508) & 1) == 0
        || TlsSlot(ctx, tls::kThreadIndex) == kDrawingThread)
        return 0;
    GuestFrame frame(ctx, base, 80);
    const uint32_t scratch = frame.Address(0);
    uint32_t done = atomics::ExchangeIf(base, kChipUser, 1, 0) == 1 ? kTookChip : 0;
    if (TlsSlot(ctx, tls::kDrawState) == 0)
    {
        Call(ctx, base, restricted_region_lock, 2u);
        Call(ctx, base, restricted_region_lock, 4u);
        Call(ctx, base, device_take_for_this_thread);
        done |= kStoppedDrawing;
        if (Load32(kThreadsHaveCrashed + 8) != 1)
        {
            Call(ctx, base, restricted_region_unlock, 3u);
            if (const uint32_t lock = Load32(kPictures + 112); lock != kNone)
                // From here on, no other thread may change it
                Call(ctx, base, lock_take, lock);
            const uint32_t lock = Load32(kPictures + 112);
            int32_t waiting = int32_t(Load32(kPictures + 108));
            if (lock != kNone)
                ReleaseLock(ctx, base, lock);
            // Go through all of them once
            for (; waiting != 0; --waiting)
            {
                const uint32_t memory = Call(ctx, base, buffer_queue_take, kPictures);
                StoreSlot(ctx, kMemory, memory);
                if (memory == 0)
                    continue;
                Store32(scratch, Call(ctx, base, resource_loader_hold_for_thread));
                Call(ctx, base, draw_times_update, 0u);
                Call(ctx, base, thread_scratch_release, scratch);
                if (!True(Call(ctx, base, heap_current_lock_owned_by_thread, kPictures)))
                    continue;
                StoreSlot(ctx, kMemory, 0);
                Call(ctx, base, buffer_queue_end_reading, kPictures, 1u);
            }
            Call(ctx, base, restricted_region_lock, 3u);
        }
    }
    if (TlsSlot(ctx, tls::kThreadIndex) == kMainThread && TlsSlot(ctx, tls::kSharedState) != 0)
        Call(ctx, base, sound_start_waiting_ones);
    return done;
})

// Undoes graphics_chip_take: lets the drawing go on.
//   In:  r3 what graphics_chip_take gave
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82192420, graphics_chip_release, {
    const uint32_t done = ctx.r3.u32;
    uint32_t result = done;
    // Undo only what was done, in the opposite order
    if ((done & kStoppedDrawing) != 0)
    {
        Call(ctx, base, device_give_to_other_thread);
        Call(ctx, base, restricted_region_unlock, 4u);
        result = Call(ctx, base, restricted_region_unlock, 2u);
    }
    if ((done & kTookChip) != 0)
        atomics::ExchangeIf(base, kChipUser, 0, 1);
    return result;
})

// Calls three functions, one after the other, before a stored state of the game is used, and lets the graphics chip draw again.
//   In:  r3 passed on to them
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D6890, game_state_change_tell_first, {
    constexpr uint32_t kFunctions = 0x8274B130, kCount = 3;
    const uint32_t passedOn = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t scratch = frame.Address(0);
    // Sounds may play again
    atomics::Exchange(base, kSoundsAreStopped, 0);
    Store32(scratch, Call(ctx, base, resource_loader_hold_for_thread));
    // Tell the parts of the program
    for (uint32_t i = 0; i < kCount; ++i)
        CallIndirect(ctx, base, Load32(kFunctions + i * 4), passedOn);
    // Now the state may be used, and the chip draws again
    Call(ctx, base, thread_scratch_release, scratch);
    atomics::Barrier();
    atomics::Exchange(base, kStateIsChanging, 0);
    return Call(ctx, base, graphics_chip_release, Load32(kStateIsChanging + 4));
})

// Calls 27 functions, one after the other, after a stored state of the game was loaded, and lets the graphics chip draw again.
//   In:  r3 passed on to them
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D6A58, game_state_loaded_tell_all, {
    constexpr uint32_t kFunctions = 0x8274B150, kCount = 27;
    const uint32_t passedOn = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t scratch = frame.Address(0);
    // Sounds may play again
    atomics::Exchange(base, kSoundsAreStopped, 0);
    Store32(scratch, Call(ctx, base, resource_loader_hold_for_thread));
    for (uint32_t i = 0; i < kCount; ++i)
        CallIndirect(ctx, base, Load32(kFunctions + i * 4), passedOn);
    Call(ctx, base, thread_scratch_release, scratch);
    atomics::Barrier();
    // Now the state isn't changing any more
    atomics::Exchange(base, kStateIsChanging, 0);
    return Call(ctx, base, graphics_chip_release, Load32(kStateIsChanging + 4));
})

// Asks the thread that reads files to begin with something new, unless it has something to do already.
//   In:  nothing
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821F54C8, file_thread_ask_for_start, {
    constexpr uint32_t kStep = 12320, kWish = 12324, kAsked = 12340;
    constexpr uint32_t kNothing = 0, kStarting = 20;
    const uint32_t step = Load32(kLevelCopying + kStep);
    // Only while it does one of the steps that can be broken off
    if (step == kNothing || int32_t(step) >= int32_t(kStarting))
        return ctx.r3.u32;
    atomics::Barrier();
    // Ask, note what is wanted, and go to the first step
    atomics::Exchange(base, kLevelCopying + kAsked, 1);
    Store32(kLevelCopying + kWish, 2);
    Store32(kLevelCopying + kStep, kStarting);
    return ctx.r3.u32;
})

// Forgets four entries that are shared by threads.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82202C80, shared_entries_clear, {
    constexpr uint32_t kEntrySize = 40, kLock = 49;
    Call(ctx, base, lock_take, kLock);
    for (uint32_t i = 0; i < 4; ++i)
        Store8(kNewestDirections + i * kEntrySize, 0);
    return ReleaseLock(ctx, base, kLock);
})

// Empties a queue that is shared by threads.
//   In:  r3 the queue {.., +6 (2 bytes) how many are in it}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220E4E8, shared_queue_clear, {
    constexpr uint32_t kLock = 24;
    const uint32_t queue = ctx.r3.u32;
    Call(ctx, base, lock_take, kLock);
    Store16(queue + 6, 0);
    return ReleaseLock(ctx, base, kLock);
})

// Sets or clears one bit of a long row of bits, also while other threads change the bits beside it.
//   In:  r3 the bits; r4 which one; r5 (byte) 1 set it, 0 clear it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8223CC98, shared_bit_set, {
    const uint32_t bits = ctx.r3.u32, number = ctx.r4.u32, bit = 1u << (number & 31);
    const bool isSet = True(ctx.r5.u32);
    atomics::Barrier();
    atomics::Change(base, bits + uint32_t(int32_t(number) >> 5) * 4, [&](uint32_t word) { return isSet ? word | bit : word & ~bit; });
    return bits;
})

// Puts something at the end of a list that several threads add to. A bit tells whether an entry is complete.
//   In:  r3 the list {how many, +4 one bit for each entry, +68 the entries}; r4 the new entry, 92 bytes
//   Out: r3 = 1, or 0 when the list is full
// (name unconfirmed)
H3_REPLACE_INT(8223CB78, shared_list_add_92, {
    constexpr uint32_t kEntrySize = 92, kMost = 512;
    const uint32_t list = ctx.r3.u32, entry = ctx.r4.u32, count = Load32(list);
    atomics::Barrier();
    // Full
    if (int32_t(count + 1) >= int32_t(kMost))
        return 0;
    atomics::Barrier();
    const uint32_t place = atomics::Add(base, list, 1) - 1;
    // The entry isn't complete until its bit is 1
    Call(ctx, base, shared_bit_set, list + 4, place, 0u);
    Call(ctx, base, memory_copy, list + 68 + place * kEntrySize, entry, kEntrySize);
    Call(ctx, base, shared_bit_set, list + 4, place, 1u);
    return 1;
})

// Puts something at the end of a list that several threads add to. A bit tells whether an entry is complete.
//   In:  r3 the list {how many, +4 one bit for each entry, +260 the entries}; r4 the new entry, 8 bytes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82321420, shared_list_add_8, {
    const uint32_t list = ctx.r3.u32, entry = ctx.r4.u32;
    atomics::Barrier();
    const uint32_t place = atomics::Add(base, list, 1) - 1;
    Call(ctx, base, shared_bit_set, list + 4, place, 0u);
    Copy(list + 260 + place * 8, entry, 8);
    return Call(ctx, base, shared_bit_set, list + 4, place, 1u);
})

// Empties a list that several threads add to, one with room for 256 entries.
//   In:  r3 the list {how many, +4 one bit for each entry}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82232AB0, shared_list_clear_256, {
    constexpr uint32_t kWords = 8;
    const uint32_t list = ctx.r3.u32;
    for (uint32_t i = 0; i <= kWords; ++i)
    {
        atomics::Barrier();
        atomics::Exchange(base, list + i * 4, 0);
    }
    return list;
})

// Empties a list that several threads add to, one with room for 2048 entries.
//   In:  r3 the list {how many, +4 one bit for each entry}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823213C8, shared_list_clear_2048, {
    constexpr uint32_t kWords = 64;
    const uint32_t list = ctx.r3.u32;
    for (uint32_t i = 0; i <= kWords; ++i)
    {
        atomics::Barrier();
        atomics::Exchange(base, list + i * 4, 0);
    }
    return list;
})

// Takes the next entry out of a list that one thread fills and others empty.
//   In:  r3 the list {entries of 536 bytes from +8 on, .., +13944 how many were put in, +13948 how many were taken out}; r4 where the
//        entry goes
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(822286F8, shared_list_take_next, {
    constexpr uint32_t kPutIn = 13944, kTakenOut = 13948, kEntrySize = 536;
    const uint32_t list = ctx.r3.u32, entry = ctx.r4.u32, putIn = Load32(list + kPutIn);
    atomics::Barrier();
    // Empty
    if (int32_t(putIn) <= int32_t(Load32(list + kTakenOut)))
        return 0;
    atomics::Barrier();
    // Take a number that no other thread gets, and copy the entry
    const uint32_t number = atomics::Add(base, list + kTakenOut, 1);
    Call(ctx, base, memory_copy, entry, list + number * kEntrySize - 528, kEntrySize);
    return 1;
})

// Goes on to the next of the buffers of a file reader, and lets the one that was read be filled again. In the other way of working
// (writing) it stores the buffer that is full and takes the next empty one.
//   In:  r3 the reader {how many buffers, +4 those, 32 bytes each {.., +12, +16, +20 how much was read, +24 how much was wanted, +28 is it
//        done}, .., +108 1 reading, +112 file, .., +128 which buffer, .., +134 (byte) the file is broken}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821EED68, file_reader_next_buffer, {
    constexpr uint32_t kIsNotZero = 0x82084F90;  // sub_82084F90, a question to wait with
    constexpr uint32_t kReading = 1, kWhich = 128, kIsBroken = 134;
    const uint32_t reader = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The buffer that is used now
    const auto Buffer = [&] { return reader + 4 + Load32(reader + kWhich) * 32; };
    // Goes to the next one, and waits until it is done
    const auto WaitForNext = [&] {
        const int32_t next = int32_t(Load32(reader + kWhich) + 1);
        Store32(reader + kWhich, Remainder(uint32_t(next), Load32(reader)));
        return Call(ctx, base, wait_until_done, Buffer() + 28, kIsNotZero, 0u, 0u, 0u, 0u);
    };
    // Marks a buffer as empty, so that it can be filled again
    const auto MakeEmpty = [&](uint32_t buffer) {
        atomics::Barrier();
        atomics::Exchange(base, buffer + 20, 0);
        Store32(buffer + 24, 0);
        Store32(buffer + 16, 0);
        Store32(buffer + 12, 0);
        atomics::Barrier();
        atomics::Exchange(base, buffer + 28, 1);
    };
    // Wait for the next buffer. It must have as much in it as was wanted
    if (Load32(reader + 108) == kReading)
    {
        Call(ctx, base, stream_write_buffer, reader, Load32(reader + kWhich));
        const uint32_t result = WaitForNext(), buffer = Buffer(), read = Load32(buffer + 20);
        atomics::Barrier();
        if (Load32(buffer + 24) == read)
            MakeEmpty(buffer);
        else
            Store8(reader + kIsBroken, 1);
        return result;
    }
    // Reading: let this one be filled again, and take the next
    MakeEmpty(Buffer());
    Call(ctx, base, file_reader_read_next, reader, Load32(reader + kWhich));
    return WaitForNext();
})

// Begins a level, or ends the last one when there is none to begin: loads it, prepares the game's settings, and stores the state at its
// beginning.
//   In:  r3 the game's settings for it {kind, .., +28 and +32 a place to begin at, +36 the level's name, .., +304 (2 bytes) which
//        insertion point}, or 0
//   Out: r3 = 1, or 0 when it can't be loaded
// (name unconfirmed)
H3_REPLACE_INT(821E35B0, level_begin, {
    // Texts for people who look for mistakes
    constexpr uint32_t kLine = 0x8203CF6C, kBegin = 0x8203CF70, kLoaded = 0x8203CF7C, kFailed = 0x8203CFB4;
    constexpr uint32_t kChecksumLine = 0x8203CF8C, kChecksum = 0x8203CF88, kStored = 0x8203CF9C, kStoredFrom = 0x8203B254, kStoredBy = 0x8203CD44;
    constexpr uint32_t kReason = 0x8203CFA8;
    constexpr uint32_t kDoTask = 0x825BEC98;                                 // sub_825BEC98
    constexpr uint32_t kCampaign = 1, kMenu = 3;
    const uint32_t level = ctx.r3.u32, name = level + 36;
    GuestFrame frame(ctx, base, 144);
    const uint32_t record = frame.Address(48);
    const uint32_t taken = Call(ctx, base, graphics_chip_take);
    const auto DoTasks = [&] { Call(ctx, base, queue_for_each_complete, TlsSlot(ctx, tls::kEffectMessages), kDoTask, 0u); };
    // Forget what threads still wanted to do
    Call(ctx, base, shared_list_clear_2048, TlsSlot(ctx, tls::kObjectMessages));
    Call(ctx, base, thread_notes_clear, 0u);
    Call(ctx, base, shared_list_clear_256, TlsSlot(ctx, tls::kDecalMessages));
    DoTasks();
    // End the last level
    Call(ctx, base, level_end_and_change_memory, level);
    DoTasks();
    Call(ctx, base, main_loop_requests_clear);
    DoTasks();
    Call(ctx, base, status_line_print, kLine, 0u);
    // Nothing to begin
    if (level == 0)
    {
        Call(ctx, base, memory_stage_push_twice);
        Call(ctx, base, graphics_chip_release, taken);
        return 1;
    }

    Call(ctx, base, memory_fill, kInputButtons, 0u, 240u);
    Call(ctx, base, status_line_print, kLine, kBegin, name);
    DoTasks();
    // Load the file, then build the level in the memory
    bool isLoaded = True(Call(ctx, base, level_load_file, level));
    if (isLoaded)
    {
        DoTasks();
        isLoaded = True(Call(ctx, base, level_start_in_memory, level));
    }
    // It didn't work: go to the menu
    if (!isLoaded)
    {
        Call(ctx, base, status_line_print, kLine, kFailed, name);
        Call(ctx, base, main_begin_menu);
        Call(ctx, base, graphics_chip_release, taken);
        return 0;
    }
    Call(ctx, base, status_line_print, kLine, kLoaded, name);
    Call(ctx, base, status_line_print, kChecksumLine, kChecksum, Load32(kScenario) != 0 ? Load32(kLevelChecksum) : kNone);
    Call(ctx, base, argument_list_initialize, record, 0u, kStored, 2u, kStoredFrom, kStoredBy);
    Call(ctx, base, noted_events_close);
    const uint32_t kind = Load32(level);
    if (kind == kCampaign)
    {
        Call(ctx, base, game_note_end_in_log, kReason);
        if (Load32(level) == kCampaign && Load32(level + 32) != kNone)
            Call(ctx, base, next_game_set_description, Load32(level + 28), Load32(level + 32));
        // Go on from a stored game, but only at the beginning of a level and with one player
        if (Load16(level + 304) == 0 && !True(Call(ctx, base, game_has_several_players)))
        {
            const uint32_t stored = Load32(kMenuState + 4);
            atomics::Barrier();
            if (stored != kNone)
            {
                Call(ctx, base, game_state_load_from_storage, stored);
                atomics::Barrier();
                atomics::Exchange(base, kMenuState + 4, kNone);
            }
        }
    }
    else if (kind == kMenu)
    {
        if (!True(Call(ctx, base, intro_film_play_at_start)))
        {
            const uint32_t delay = Load32(kMenuState + 8);
            atomics::Barrier();
            atomics::Exchange(base, kMenuState + 12, delay);
        }
        Call(ctx, base, __imp__XNotifyDelayUI, 0u);
    }
    Call(ctx, base, graphics_chip_release, taken);
    return 1;
})
