// The main loop of the game, and small parts that it needs for drawing: the notes about pictures that are shown, the marks that the graphics
// chip writes when it has come to a certain place, which parts of the drawing state exist, and the work for the pieces of a level in memory.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"
#include "types/variables_drawing.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(82080278, round_notes_hand_over);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081708, wait_for_object);
H3_GAME_FUNCTION(820852B0, stream_store_finish_reading);
H3_GAME_FUNCTION(820855F0, waiting_jobs_cancel);
H3_GAME_FUNCTION(82088058, resource_changes_begin_view);
H3_GAME_FUNCTION(82101518, used_list_begin_round);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(821A81B8, render_frame_time_update);
H3_GAME_FUNCTION(821A83E8, sound_start_waiting_ones);
H3_GAME_FUNCTION(821A8838, main_loop_initialize);
H3_GAME_FUNCTION(821A8ED8, main_loop_step);
H3_GAME_FUNCTION(821A9558, main_loop_draw_when_alone);
H3_GAME_FUNCTION(821A9678, game_dispose);
H3_GAME_FUNCTION(821D6C70, restricted_region_lock);
H3_GAME_FUNCTION(821D6D48, restricted_region_unlock);
H3_GAME_FUNCTION(8221C5D8, signal_take_all_places);
H3_GAME_FUNCTION(8221C690, signal_release_as_often_as_needed);
H3_GAME_FUNCTION(8221CB40, resource_loader_drop_wish_list);
H3_GAME_FUNCTION(8221CF58, stream_memory_make_room);
H3_GAME_FUNCTION(8221DD50, resource_cache_tick);
H3_GAME_FUNCTION(822AB6F8, stream_cache_load_each);
H3_GAME_FUNCTION(822ABBF8, resource_loader_step);
H3_GAME_FUNCTION(822AC770, block_store_compact);
H3_GAME_FUNCTION(822AE110, resources_need_all_ready);
H3_GAME_FUNCTION(82447F50, fraction_10_bits_to_linear);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
H3_GAME_FUNCTION(825A9A58, device_set_picture_shown_callback);
PPC_EXTERN_FUNC(__imp__RtlNtStatusToDosError);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace atomics = h3::native::cseries::atomics;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::LoadFour;
    using h3::native::StoreFour;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    // Places in the game's memory
    constexpr uint32_t kPictureWasShown = 0x8294A370;  // a signal of the system for that
}

// The main loop: runs the game round after round until it is left. In one round the world makes as many ticks as time has passed, and
// notes for the thread that draws what there is to see.
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A9790, main_loop_run, {
    constexpr uint32_t kDoesNotWait = 0x828A1EF3;                     // (byte) 1: rounds as fast as possible
    constexpr uint32_t kDrawsHere = 0x82948F70;                       // not 0: the main thread wants to draw; bit 0 only for one round
    constexpr uint32_t kIsLeft = kMainRequests + 4, kRoundBegan = kMainRequests + 124;
    constexpr uint32_t kMainThread = 1, kAlwaysMainThread = 2;        // see kChipUser
    constexpr uint32_t kForSounds = 2, kForDrawing = 4;               // two states that the threads share
    GuestFrame frame(ctx, base, 112);
    const auto PicturesShown = [] {
        const uint64_t pictures = Load64(kScreenPictures);
        atomics::Barrier();
        return pictures;
    };
    Call(ctx, base, main_loop_initialize);
    Call(ctx, base, restricted_region_unlock, kForDrawing);
    Call(ctx, base, restricted_region_unlock, kForSounds);
    uint64_t lastPicture = PicturesShown();
    uint32_t chip = Load32(frame.Address(0));  // what graphics_chip_take has answered
    while (Load8(kIsLeft) == 0)
    {
        // Wait until the television has shown another picture
        const uint64_t picture = PicturesShown();
        if (Load8(kDoesNotWait) == 0 && picture == lastPicture)
            if (const uint32_t signal = Load32(kPictureWasShown); signal != 0)
                Call(ctx, base, wait_for_object, signal, kNone, 0u);
        lastPicture = PicturesShown();
        Store32(kRoundBegan, Call(ctx, base, system_milliseconds));
        atomics::Change(base, kDrawsHere, [](uint32_t bits) { return bits & ~1u; });

        // The usual round. When no second thread draws, this one does it, too
        const bool isUsual = Load32(kChipUser) == kMainThread || Load32(kChipUser) == kAlwaysMainThread;
        Call(ctx, base, sound_start_waiting_ones);
        if (isUsual)
        {
            Call(ctx, base, round_notes_hand_over);
            Call(ctx, base, main_loop_step);
            Call(ctx, base, round_notes_hand_over);
        }
        else
            Call(ctx, base, main_loop_draw_when_alone);

        // Shall it be the other way from now on?
        const bool drawsHere = Load32(kDrawsHere) != 0;
        if (drawsHere && isUsual)
            chip = Call(ctx, base, graphics_chip_take);
        else if (!drawsHere && !isUsual)
            Call(ctx, base, graphics_chip_release, chip);
    }

    // The game is left
    atomics::ExchangeIf(base, kChipUser, kMainThread, 0);
    Call(ctx, base, restricted_region_lock, kForSounds);
    Call(ctx, base, restricted_region_lock, kForDrawing);
    return Call(ctx, base, game_dispose);
})

// Switches one bit of a number on or off, so that no other thread can come in between.
//   In:  r3 address: where the number is
//        r4 bit: which bit, from 0 on
//        r5 on: 1 or 0
//   Out: r3 = the number before
H3_REPLACE_INT(821AC700, atomic_set_bit, {
    const uint32_t address = ctx.r3.u32, bit = ShiftBit(ctx.r4.u32);
    const bool on = True(ctx.r5.u32);
    uint32_t before = 0;
    // What this thread has written until now must be there before the bit
    atomics::Barrier();
    atomics::Change(base, address, [&](uint32_t number) {
        before = number;
        return on ? number | bit : number & ~bit;
    });
    return before;
})

// Notes an error of the system for this thread, as the number that programs ask for (GetLastError).
//   In:  r3 status: the error in the system's own numbers
//   Out: r3 = the error in the numbers for programs
H3_REPLACE_INT(82101DB0, set_last_error_from_status, {
    constexpr uint32_t kIsNoThread = 336, kThread = 256;  // in what the processor knows about the thread that it works on
    constexpr uint32_t kLastError = 352;
    GuestFrame frame(ctx, base, 16);
    const uint32_t error = Call(ctx, base, __imp__RtlNtStatusToDosError, ctx.r3.u32);
    // Not while the system itself works on something urgent
    if (Load32(ctx.r13.u32 + kIsNoThread) == 0)
        Store32(Load32(ctx.r13.u32 + kThread) + kLastError, error);
    return error;
})

// Prepares the notes about the pictures that are shown (when, and for how long), and asks the system to tell of each new one.
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824489E0, screen_notes_initialize, {
    constexpr uint32_t kSize = 120, kTimesSize = 4960;
    constexpr uint32_t kLastRefreshes = 92, kIsReady = 96;
    // Notes of 96 bytes each {+0 the next one in its list, ..}: 45 for the pictures, and 4 copies for whoever wants to read them. Behind them
    // are lists (8 bytes each): in use, free; and for the copies two that wait, and free ones
    constexpr uint32_t kNoteSize = 96, kNotes = 96, kNoteCount = 45, kUsed = 4416, kFree = 4424, kNotesAreReady = 4432, kHowMany = 4436;
    constexpr uint32_t kCopies = 4448, kCopyCount = 4, kOldCopies = 4832, kNewCopies = 4840, kFreeCopies = 4848, kCopiesAreReady = 4856;
    constexpr uint32_t kPictureShown = 0x824482A0;  // picture_shown_callback
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, memory_fill, kScreenPictures, 0u, kSize);
    atomics::Barrier();
    __atomic_store_n(reinterpret_cast<uint64_t*>(base + kScreenPictures), 0, __ATOMIC_SEQ_CST);

    // All notes are free. (The last one is put into the list first, so that the first one comes out first)
    Call(ctx, base, memory_fill, kFrameTimes, 0u, kTimesSize);
    Store64(kFrameTimes + kUsed, 0);
    Store64(kFrameTimes + kFree, 0);
    for (uint32_t i = 0; i < kNoteCount; ++i)
        Store32(kFrameTimes + kNotes + i * kNoteSize, 0);
    Store8(kFrameTimes + kNotesAreReady, 1);
    Store32(kFrameTimes + kHowMany, kNoteCount);
    for (uint32_t i = kNoteCount; i-- > 0;)
    {
        atomics::Barrier();
        Call(ctx, base, InterlockedPushEntrySList, kFrameTimes + kFree, kFrameTimes + kNotes + i * kNoteSize);
    }

    // And the copies
    Store64(kFrameTimes + kOldCopies, 0);
    Store64(kFrameTimes + kNewCopies, 0);
    Store64(kFrameTimes + kFreeCopies, 0);
    for (uint32_t i = 0; i < kCopyCount; ++i)
        Store32(kFrameTimes + kCopies + i * kNoteSize, 0);
    atomics::Barrier();
    for (uint32_t i = 0; i < kCopyCount; ++i)
        Call(ctx, base, InterlockedPushEntrySList, kFrameTimes + kFreeCopies, kFrameTimes + kCopies + i * kNoteSize);

    const uint32_t device = Load32(kGraphicsDevice);
    Store8(kFrameTimes + kCopiesAreReady, 1);
    Store32(kScreenPictures + kLastRefreshes, 5);
    Store8(kScreenPictures + kIsReady, 1);
    return Call(ctx, base, device_set_picture_shown_callback, device, kPictureShown);
})

// One round of work for the pieces of a level that are kept in memory: what was read from the disc is taken over, the next ones are asked for,
// and if the menu or the level has changed, everything that is needed now is loaded at once.
//   In:  r3 the loader
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(820850D0, resource_loader_update, {
    constexpr uint32_t kReader = 4, kStore = 8, kUsedList = 20, kResources = 108, kUser = 208, kDisc = 304;
    constexpr uint32_t kSignal = 716, kIsShut = 736;  // whoever wants to read waits for this signal while it is shut
    // Marks (bytes). kLoadsAll: load all at once; kMayWait: that can wait until the disc is free; kIsChanging: the lists are being changed
    constexpr uint32_t kLoadsAll = 768, kMayWait = 770, kHasNews = 771, kIsChanging = 772, kWithWanted = 775, kIsRunning = 776;
    // Hears of each piece that was loaded. {its functions, +4 to +7 (bytes) .., +8 (byte) it is over}
    constexpr uint32_t kListenerFunctions = 0x8203BEBC;
    const uint32_t loader = ctx.r3.u32, reader = loader + kReader, store = loader + kStore;
    GuestFrame frame(ctx, base, 80);
    const uint32_t listener = frame.Address(0);

    // Take over what has come from the disc, and ask for the next
    Call(ctx, base, stream_store_finish_reading, store, reader);
    Store8(loader + kIsChanging, 1);
    Call(ctx, base, waiting_jobs_cancel, loader, 0u);
    Store8(loader + kIsChanging, 0);
    Call(ctx, base, resource_loader_step, store, reader);

    if (Load8(loader + kLoadsAll) != 0)
    {
        // Is the disc free?
        if ((Load8(loader + kMayWait) == 0 || Load8(loader + kIsRunning) == 0) && True(CallMethod(ctx, base, Load32(loader + kDisc), 0)))
        {
            if (Load8(loader + kIsRunning) == 0)
            {
                // Nobody may read now. Throw out what isn't needed, and push the rest together
                Call(ctx, base, signal_take_all_places, loader + kSignal);
                Store8(loader + kIsShut, 1);
                Store8(loader + kIsChanging, 1);
                Call(ctx, base, resource_loader_drop_wish_list, loader);
                Call(ctx, base, waiting_jobs_cancel, loader, 1u);
                Call(ctx, base, stream_memory_make_room, loader, 1u);
                Call(ctx, base, block_store_compact, store);
                // Load everything
                const uint32_t withWanted = Load8(loader + kWithWanted);
                SetToZero(listener + 4, 5);
                Store32(listener, kListenerFunctions);
                Call(ctx, base, stream_cache_load_each, store, reader, withWanted, 0u, listener);
                Call(ctx, base, resources_need_all_ready, loader + kResources, loader + kUser);
                Call(ctx, base, resource_cache_tick, loader);
                Call(ctx, base, resource_changes_begin_view, loader);
                // The others may read again
                Call(ctx, base, signal_release_as_often_as_needed, loader + kSignal);
                Store8(loader + kIsShut, 0);
                Store8(listener + 8, 1);
                Store8(loader + kIsChanging, 0);
                // That has taken long: the time until now doesn't count
                Call(ctx, base, render_frame_time_update);
                Store32(listener, kListenerFunctions);
            }
            else
                Call(ctx, base, stream_memory_make_room, loader, 1u);
        }
        const uint32_t used = Load32(loader + kUsedList);
        Store8(loader + kLoadsAll, 0);
        return Call(ctx, base, used_list_begin_round, used);
    }

    // The usual round: have pieces come or gone? Then all threads get a new list of what is there
    if (Load8(loader + kIsRunning) != 0 && True(Call(ctx, base, resource_cache_tick, loader)))
    {
        Store8(loader + kIsChanging, 1);
        Call(ctx, base, waiting_jobs_cancel, loader, 0u);
        Call(ctx, base, resource_changes_begin_view, loader);
        Store8(loader + kIsChanging, 0);
        Store8(loader + kHasNews, 0);
    }
    return Call(ctx, base, used_list_begin_round, Load32(loader + kUsedList));
})

// Writes commands with which the graphics chip notes how far it has come: it writes two numbers into memory when it gets there.
//   In:  r3 device: the chip's state {.., +48 the last command, .., +10896 where the chip writes, {how many pieces are done, +4 which
//          commands are done}, .., +10908 the number for the next piece, .., +14904 in which order the chip reads bytes (2 bits)}
//        r4 to: where the commands go
//   Out: r3 = the place behind them
// (name unconfirmed)
H3_REPLACE_INT(82148158, device_write_mark, {
    // Two commands for the chip: "forget what you have kept of the memory", and "write a number into memory when all until here is done"
    constexpr uint32_t kForgetKept = 0xC0003B00, kAllKinds = 0x7FFF, kWriteWhenDone = 0xC0025800;
    constexpr uint32_t kWhenPictureIsWritten = 3, kTurnBytes = 2;
    constexpr uint32_t kLastCommand = 48, kChipWrites = 10896, kNumber = 10908, kBits = 10941, kDoesNothing = 1 << 1;
    constexpr uint32_t kSentCommand = 13224, kSentOrder = 13228, kOrder = 14904, kIsThreaded = 21516;
    const uint32_t device = ctx.r3.u32, to = ctx.r4.u32;
    const uint32_t order = Load32(device + kOrder), last = Load32(device + kLastCommand), written = Load32(device + kChipWrites);
    // What the chip shall write: the number of this piece, and the last command with the order of the bytes in its lowest bits
    const uint32_t number = Load32(device + kNumber), lastAndOrder = last | (order & 3);
    Store32(device + kSentOrder, order);
    Store32(device + kSentCommand, last);
    const uint32_t commands[] = { kForgetKept, kAllKinds,
        kWriteWhenDone, kWhenPictureIsWritten, ChipPlace(written + 4) | kTurnBytes, lastAndOrder,
        kWriteWhenDone, kWhenPictureIsWritten, ChipPlace(written) | kTurnBytes, number };
    uint32_t at = to;
    for (const uint32_t command : commands)
    {
        Store32(at, command);
        at += 4;
    }
    // When the chip does nothing at all, it counts as done at once
    if (Load32(device + kIsThreaded) == 0 && (Load8(device + kBits) & kDoesNothing) != 0)
    {
        Store32(Load32(device + kChipWrites), number);
        Store32(Load32(device + kChipWrites) + 4, lastAndOrder);
    }
    Store32(device + kNumber, number + 2);
    return at;
})

// Notes which parts of the drawing state exist, as bits of three lists: one for the numbers of shaders, one for textures and other settings,
// one for the settings of the chip itself (I am not sure which is which).
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82456F00, drawing_state_make_masks, {
    constexpr uint32_t kFirst = kShaderRecords + 0x47040, kSecond = kFirst + 40, kThird = kSecond + 40;  // 5 numbers of 8 bytes each
    constexpr uint32_t kWords = 5;
    for (const uint32_t list : { kThird, kSecond, kFirst })
        for (uint32_t i = 0; i < kWords; ++i)
            Store64(list + i * 8, 0);
    // The first 25, and four others
    Store64(kSecond, ((1ull << 25) - 1) | 1ull << 27 | 1ull << 52 | 1ull << 53 | 1ull << 23);
    Store64(kFirst, (1ull << 4) - 1);
    Store64(kThird, (1ull << 58) - 1);
    return 0;
})

// Copies three rows of four numbers, as in a matrix.
//   In:  r3 to: where to, a multiple of 16
//        r4 from: where from, a multiple of 16
//   Out: r3 = the same as r3
H3_REPLACE_INT(82259CB0, four_numbers_copy_3, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    for (uint32_t i = 0; i < 48; i += 16)
        StoreFour(to + i, LoadFour(from + i));
    return to;
})

// Translates the color of one point of the picture, 10 bits for each of red, green and blue, into three numbers from 0 to 255.
//   In:  r3 out: gets red, green and blue (2 bytes each)
//        r4 the color, with its 4 bytes the other way round
//   Out: r3 = the same as r3
// (name unconfirmed)
H3_REPLACE_INT(82447DA8, color_10_bits_to_bytes, {
    constexpr uint32_t kLargest = 0x82000A2C;  // 255
    const uint32_t out = ctx.r3.u32, color = __builtin_bswap32(ctx.r4.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    for (uint32_t i = 0; i < 3; ++i)
        Store16(out + i * 2, 0);
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t bits = color >> (20 - i * 10) & 0x3FF;
        const double largest = Real(kLargest), zero = Real(kZero);
        // (The original works the number out again each time it needs it)
        const auto Value = [&] {
            Call(ctx, base, fraction_10_bits_to_linear, bits);
            return objects::Single(ctx.f1.f64 * largest);
        };
        const double kept = Value() > zero && Value() >= largest ? largest : Value() > zero ? Value() : zero;
        Store64(frame.Address(0), uint64_t(int64_t(kept)));
        Store16(out + i * 2, Load8(frame.Address(7)));
    }
    return out;
})
