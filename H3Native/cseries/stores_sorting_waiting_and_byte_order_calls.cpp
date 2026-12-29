// Data that is loaded while the game runs, sorting, bytes in the other order, waiting for other parts of the console, and adding screens
// to the menus.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "replace_behind_hook.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82138DE8, texture_set_prepare);
H3_GAME_FUNCTION(82138F38, slot_clear);
H3_GAME_FUNCTION(82141690, store_entry_get_room);
H3_GAME_FUNCTION(82141DF8, signal_release);
H3_GAME_FUNCTION(8214DE98, device_begin_command_list);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821AE380, file_get_size_by_name);
H3_GAME_FUNCTION(821B5A78, kept_blocks_order_three_by_file);
H3_GAME_FUNCTION(8221A188, data_turn_bytes);
H3_GAME_FUNCTION(822283F0, stored_file_search_begin);
H3_GAME_FUNCTION(822286F8, shared_list_take_next);
H3_GAME_FUNCTION(8229EC68, leaders_compare_teams);
H3_GAME_FUNCTION(822AC118, store_entry_change_state);
H3_GAME_FUNCTION(822AD008, data_source_get_size);
H3_GAME_FUNCTION(822AD5F8, sort_long_choose_middles);
H3_GAME_FUNCTION(82408B50, stream_end_current);
H3_GAME_FUNCTION(82408CD0, stream_send_question);
H3_GAME_FUNCTION(82408F30, http_stream_read);
H3_GAME_FUNCTION(82442360, socket_check_connecting);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259E540, Sleep);
PPC_EXTERN_FUNC(__imp__KeAcquireSpinLockAtRaisedIrql);  // the console's own
PPC_EXTERN_FUNC(__imp__KeQueryPerformanceFrequency);  // the console's own
PPC_EXTERN_FUNC(__imp__KeRaiseIrqlToDpcLevel);  // the console's own
PPC_EXTERN_FUNC(__imp__KeReleaseSpinLockFromRaisedIrql);  // the console's own
PPC_EXTERN_FUNC(__imp__KfLowerIrql);  // the console's own
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);  // the console's own
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;
    using h3::native::With;

    // ---- data that is loaded while the game runs ----

    // An entry of a store: {.., +2 (byte) bits, +3 (byte) how far it is, .., +6 (2 bytes) how many use it, .., 20 bytes}
    enum { kIsOrdered = 2, kIsLate = 4, kCountsBytes = 8 };                       // its bits
    enum { kNotHere = 1, kIsRead = 2, kIsInMemory = 3, kIsForChip = 4 };          // how far it is

    uint32_t StoreEntry(uint32_t store, uint32_t handle) { return Load32(Load32(store) + 68) + (handle & 0xFFFF) * 20; }

    // Notes that an entry is less far than before, and takes it out of the two lists with a bit for each entry
    void LowerEntry(uint32_t store, uint32_t handle, uint32_t to)
    {
        const uint32_t entry = StoreEntry(store, handle), before = Load8(entry + 3), index = handle & 0xFFFF;
        Store8(entry + 3, to);
        const auto TakeOut = [&](uint32_t list) {
            const uint32_t word = Load32(list) + (index >> 5) * 4;
            Store32(word, Load32(word) & ~(1u << (index & 31)));
        };
        if (before >= kIsForChip)
            TakeOut(store + 36);
        if (before >= kIsInMemory)
            TakeOut(store + 28);
    }

    // ---- sorting ----

    // The middle step of sorting, the same for all kinds of things: everything from `first` to `end` that is smaller than the one in the middle goes
    // to the front, and what is larger to the end. The equal ones are collected in the middle, from equalFirst to equalEnd; that part grows and
    // moves.
    // comesBefore(a, b) and exchange(a, b) get addresses
    struct Middle
    {
        uint32_t first, end;
    };
    template <typename Before, typename Exchange>
    Middle Split(uint32_t first, uint32_t end, uint32_t middle, uint32_t size, Before comesBefore, Exchange exchange)
    {
        uint32_t equalFirst = middle, equalEnd = middle + size;
        const auto AreEqual = [&](uint32_t a, uint32_t b) { return !comesBefore(a, b) && !comesBefore(b, a); };
        while (first < equalFirst && AreEqual(equalFirst - size, equalFirst))
            equalFirst -= size;
        while (equalEnd < end && AreEqual(equalEnd, equalFirst))
            equalEnd += size;

        uint32_t right = equalEnd, left = equalFirst;  // what is already in order reaches from left to right
        while (true)
        {
            // To the right as long as they are larger, and to the left as long as they are smaller
            for (; right < end; right += size)
            {
                if (comesBefore(equalFirst, right))
                    continue;
                if (comesBefore(right, equalFirst))
                    break;
                exchange(equalEnd, right);
                equalEnd += size;
            }
            for (; first < left; left -= size)
            {
                if (comesBefore(left - size, equalFirst))
                    continue;
                if (comesBefore(equalFirst, left - size))
                    break;
                equalFirst -= size;
                exchange(equalFirst, left - size);
            }
            if (left == first && right == end)
                return {equalFirst, equalEnd};

            if (left == first)
            {
                // Nothing left to exchange it with: move the equal ones to the right
                if (equalEnd != right)
                    exchange(equalFirst, equalEnd);
                equalEnd += size;
                exchange(equalFirst, right);
                equalFirst += size;
                right += size;
            }
            else if (right == end)
            {
                left -= size;
                equalFirst -= size;
                if (left != equalFirst)
                    exchange(left, equalFirst);
                equalEnd -= size;
                exchange(equalFirst, equalEnd);
            }
            else
            {
                left -= size;
                exchange(right, left);
                right += size;
            }
        }
    }

    constexpr uint32_t kBlockSize = 24;

    int32_t BlocksBetween(uint32_t first, uint32_t end) { return int32_t(end - first) / int32_t(kBlockSize); }
    void ExchangeWords(uint32_t a, uint32_t b, uint32_t words)
    {
        for (uint32_t i = 0; i < words * 4; i += 4)
        {
            const uint32_t kept = Load32(a + i);
            Store32(a + i, Load32(b + i));
            Store32(b + i, kept);
        }
    }

    // Writes 8 bytes so that no other thread can come in between
    void Exchange64(uint8_t* base, uint32_t address, uint64_t value)
    {
        __atomic_exchange_n(reinterpret_cast<uint64_t*>(base + address), __builtin_bswap64(value), __ATOMIC_SEQ_CST);
    }

    // The console's processor counts time; the kernel tells how many counts a second has
    uint64_t CountsPerSecond(PPCContext& ctx, uint8_t* base)
    {
        Call(ctx, base, __imp__KeQueryPerformanceFrequency);
        return ctx.r3.u64;
    }
}

// Looks at all blocks that are being read, and notes those that are ready or have failed.
//   In:  r3 store: {+0 its entries, .., +24 the table of blocks that are being read, +28 and +36 bits for each entry, .., +44 the
//          reader, +48 and +52 where the data comes from, .., +92 how many bytes have come}
//        r4 now: the time, is handed on
//   Out: r3 = nothing of use
H3_REPLACE_BEHIND_HOOK_INT(820852B0, stream_store_finish_reading, {
    enum { kFailed = 0, kIsReady = 1, kIsAsked = 2 };  // how the reading of a block went
    constexpr uint32_t kStillReading = 259;
    const uint32_t store = ctx.r3.u32, now = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t search = frame.Address(0), source = frame.Address(16), about = frame.Address(32);
    // {the entry that was found, +4 the table, +8 its handle, +12 how far the search is}
    const auto Begin = [&] {
        Store32(search + 12, kNone);
        Store32(search + 8, kNone);
        Store32(search + 4, Load32(store + 24));
    };
    const auto Next = [&] {
        // Go through all entries of the table that are in use
        const uint32_t found = Call(ctx, base, data_iterator_next, search + 4);
        Store32(search, found);
        return found;
    };

    // If one is done, the reader shall look at it first
    Begin();
    while (const uint32_t block = Next())
    {
        if (Load32(block + 36) != kIsAsked || Load32(block + 12) == kStillReading)
            continue;
        const uint32_t reader = Load32(store + 44);
        CallMethod(ctx, base, reader, 0);
        break;
    }

    Begin();
    while (const uint32_t block = Next())
    {
        // Now look at each block {.., +4 its handle, .., +12 how the reading went, .., +36 the same as one of three answers}
        const uint32_t state = Load32(block + 36), handle = Load32(block + 4), sources = Load32(store + 48),
            entry = StoreEntry(store, handle);
        Store32(source + 12, Load32(store + 52));
        Store32(source, handle);
        Store32(source + 8, sources);
        Store32(source + 4, entry);
        // Is it one whose bytes are counted?
        const auto Counts = [&] { return Load16(entry + 6) == 0 && (Load8(entry + 2) & kCountsBytes) != 0; };
        // It is there: count its bytes
        if (state == kIsReady)
        {
            Call(ctx, base, store_entry_change_state, store, handle, 1u, now);
            if (Counts())
            {
                const bool isKnown = True(CallMethod(ctx, base, sources, 0, handle, about));
                Store32(store + 92, Load32(store + 92) + (isKnown ? Load32(about + 4) : 0));
            }
        }
        else
        {
            if (state != kFailed)
                continue;
            // It must be ordered again
            LowerEntry(store, handle, kNotHere);
            Store8(entry + 2, Load8(entry + 2) | uint32_t(kIsOrdered));
            if (Counts())
            {
                const uint32_t size = Call(ctx, base, data_source_get_size, source);
                Store32(store + 92, size + Load32(store + 92));
            }
        }
        // It isn't being read any more
        Call(ctx, base, datum_delete, Load32(store + 24), Load32(search + 8));
    }
    return 0;
})

// Orders one block of data to be read, if there is room for it and nobody has ordered it yet.
//   In:  r3 store: see stream_store_finish_reading
//        r4 entry: the handle of the block; kNone: does nothing
//        r5 reader: who reads it
//        r6 room: is handed on
H3_REPLACE_BEHIND_HOOK_INT(821414E0, stream_store_begin_reading, {
    const uint32_t store = ctx.r3.u32, handle = ctx.r4.u32, reader = ctx.r5.u32, room = ctx.r6.u32;
    if (handle == kNone)
        return store;
    GuestFrame frame(ctx, base, 192);
    const uint32_t about = frame.Address(0), order = frame.Address(48), entry = StoreEntry(store, handle);
    // Make room for it first. That may take a while, so look twice whether somebody has ordered it
    uint32_t roomToo = Call(ctx, base, store_entry_get_room, store, handle, room);
    if (Load8(entry + 3) != kNotHere)
        return roomToo;
    const uint32_t sources = Load32(store + 48), entryNow = StoreEntry(store, handle);
    Store64(order, 0);
    if (Load8(entryNow + 3) != kNotHere)
        return roomToo;

    // What to read: {+0 where its data goes (8 bytes), +8 where it is in the file (8 bytes), +16 what the source tells about it, 40 bytes}
    CallMethod(ctx, base, sources, 0, handle, about);
    Store64(order, Load64(entryNow + 12));
    CallMethod(ctx, base, sources, 12, handle);
    Store64(order + 8, ctx.r3.u64);
    Copy(order + 16, about, 40);
    roomToo = CallMethod(ctx, base, reader, 0, handle, order);
    // The reader takes no more orders now
    if (!True(roomToo))
        return roomToo;
    // Note that it is on its way
    LowerEntry(store, handle, kIsRead);
    Store8(entry + 2, Load8(entry + 2) & ~uint32_t(kIsLate | kIsOrdered));
    return roomToo;
})

// Ends the use of a piece of memory with new data for the graphics chip, by this thread.
//   In:  r3 buffer: {.., +76 and +84 what each thread uses, .., +92 a lock, .., +100 the pieces}
//        r4 wasUsed: (bool) the chip will read it: it is free again when the chip has come so far
//   Out: r3 = the piece that this thread has used, or 0
H3_REPLACE_INT(82088DF8, upload_buffer_end_use, {
    constexpr uint32_t kCount = 3, kPieceSize = 56;  // {.., +40 when it is free again (8 bytes: 1, and the number of the command list), ..}
    const uint32_t buffer = ctx.r3.u32;
    const bool wasUsed = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 32);
    // What has this thread used? It lets go of it
    const uint32_t own = TlsSlot(ctx, tls::kThreadIndex) * 4;
    const uint32_t piece = Load32(Load32(buffer + 84) + own);
    Store32(Load32(buffer + 76) + own, 0);
    Store32(Load32(buffer + 84) + own, 0);
    const uint32_t pieces = Load32(buffer + 100) + 224;
    // The chip still reads it: note after which list of commands it is free
    if (piece != 0 && wasUsed)
    {
        uint32_t found = 0;
        for (uint32_t i = 0; i < kCount && found == 0; ++i)
            if (pieces + i * kPieceSize == piece)
                found = piece;
        const uint32_t list = Call(ctx, base, device_begin_command_list, Load32(kDevice));
        Exchange64(base, found + 40, uint64_t(1) << 32 | list);
    }
    Call(ctx, base, signal_release, Load32(buffer + 92));
    return piece;
})

// Puts a number into a heap: a list in which each number is at least as large as the two at twice its place. The place that is free
// moves down first, then the number goes up from there.
//   In:  r3 numbers: the list, 8 bytes each
//        r4 free: the place that is free
//        r5 count: how many numbers the list has
//        r6 number: (8 bytes) the number
H3_REPLACE_INT(822AD798, numbers_heap_put, {
    const uint32_t numbers = ctx.r3.u32, count = ctx.r5.u32;
    const uint64_t number = ctx.r6.u64;
    const auto At = [&](uint32_t place) { return numbers + place * 8; };
    const auto Half = [](uint32_t place) { return uint32_t(int32_t(place - 1) / 2); };
    // Down: the larger one of the two below moves up into the free place
    const uint32_t top = ctx.r4.u32;
    uint32_t free = top, below = (free + 1) * 2;
    while (int32_t(below) < int32_t(count))
    {
        if (Load64(At(below)) < Load64(At(below - 1)))
            --below;
        Store64(At(free), Load64(At(below)));
        free = below;
        below = (free + 1) * 2;
    }
    if (below == count)
    {
        // There is only one below
        Store64(At(free), Load64(At(count - 1)));
        free = count - 1;
    }
    // Up again, until the one above isn't smaller
    while (int32_t(top) < int32_t(free))
    {
        const uint32_t above = Half(free);
        const uint64_t its = Load64(At(above));
        if (its >= number)
            break;
        Store64(At(free), its);
        free = above;
    }
    Store64(At(free), number);
    return ctx.r3.u32;
})

// Splits a part of a list for sorting: smaller numbers to the front, larger ones to the end, equal ones into the middle.
//   In:  r3 middle: gets where the equal ones begin and end
//        r4 first: the first number, 8 bytes each
//        r5 end: behind the last one
//   Out: r3 = middle
H3_REPLACE_INT(822AD420, numbers_split, {
    const uint32_t to = ctx.r3.u32, first = ctx.r4.u32, end = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t middle = first + uint32_t((int32_t(end - first) >> 3) / 2) * 8;  // sorted with the first and the last one
    Call(ctx, base, sort_long_choose_middles, first, middle, end - 8);
    // How two numbers are compared, and how they change places
    const Middle equal = Split(first, end, middle, 8, [](uint32_t a, uint32_t b) { return Load64(a) < Load64(b); },
        [](uint32_t a, uint32_t b) {
        const uint64_t kept = Load64(a);
        Store64(a, Load64(b));
        Store64(b, kept);
    });
    Store32(to, equal.first);
    Store32(to + 4, equal.end);
    return to;
})

// Splits a part of a list of blocks for sorting by their files (the first 16 bytes): smaller ones to the front, larger ones to the end,
// equal ones into the middle.
//   In:  r3 middle: gets where the equal ones begin and end
//        r4 first: the first block, 24 bytes each
//        r5 end: behind the last one
H3_REPLACE_INT(821B4E00, kept_blocks_split_by_file, {
    constexpr int32_t kMany = 40;
    const uint32_t to = ctx.r3.u32, first = ctx.r4.u32, end = ctx.r5.u32, last = end - kBlockSize;
    GuestFrame frame(ctx, base, 304);
    // The one in the middle should be neither the smallest nor the largest: the middle one of three, for long lists of three times three
    const uint32_t middle = first + uint32_t(BlocksBetween(first, end) / 2) * kBlockSize;
    uint32_t low = first, high = last;
    if (const int32_t count = BlocksBetween(first, last); count > kMany)
    {
        const uint32_t step = uint32_t((count + 1) / 8) * kBlockSize;
        Call(ctx, base, kept_blocks_order_three_by_file, first, first + step, first + step * 2);
        Call(ctx, base, kept_blocks_order_three_by_file, middle - step, middle, middle + step);
        Call(ctx, base, kept_blocks_order_three_by_file, last - step * 2, last - step, last);
        low = first + step;
        high = last - step;
    }
    Call(ctx, base, kept_blocks_order_three_by_file, low, middle, high);
    // How two blocks are compared, and how they change places
    const Middle equal = Split(
        first, end, middle, kBlockSize, [](uint32_t a, uint32_t b) { return int32_t(CompareBytes(a, b, 16)) < 0; },
        [](uint32_t a, uint32_t b) { ExchangeWords(a, b, kBlockSize / 4); });
    Store32(to, equal.first);
    Store32(to + 4, equal.end);
    return to;
})

// Exchanges the front and the back of a list without other memory: each block goes straight to its new place, and what was there goes on
// to its own.
//   In:  r3 first: the first block, 24 bytes each
//        r4 middle: the one that shall be the first
//        r5 end: behind the last one
H3_REPLACE_INT(821B5D80, kept_blocks_exchange_halves, {
    const uint32_t first = ctx.r3.u32, middle = ctx.r4.u32, end = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const int32_t count = BlocksBetween(first, end), front = BlocksBetween(first, middle);
    // The blocks move in circles. The largest number that divides both tells how many circles there are
    uint32_t circles = uint32_t(count);
    for (uint32_t divisor = uint32_t(front); divisor != 0;)
    {
        const uint32_t rest = circles - Divide(circles, divisor) * divisor;
        circles = divisor;
        divisor = rest;
    }
    // Nothing to exchange, one half is empty
    if (int32_t(circles) >= count)
        return ctx.r3.u32;
    for (int32_t i = int32_t(circles); i > 0; --i)
    {
        // Take one block out, and fill the hole with the one that belongs there, until the circle is closed
        const uint32_t begin = first + uint32_t(i) * kBlockSize, step = uint32_t(front) * kBlockSize;
        uint32_t kept[kBlockSize / 4];
        for (uint32_t k = 0; k < kBlockSize / 4; ++k)
            kept[k] = Load32(begin + k * 4);
        uint32_t free = begin, next = begin + step == end ? first : begin + step;
        while (next != begin)
        {
            Copy(free, next, kBlockSize);
            free = next;
            // The block for the free place is "front" further on, and behind the end it goes on at the beginning
            const int32_t untilEnd = BlocksBetween(next, end);
            next = front < untilEnd ? next + step : first + uint32_t(front - untilEnd) * kBlockSize;
        }
        // (six numbers of 4 bytes)
        for (uint32_t k = 0; k < kBlockSize / 4; ++k)
            // The one that was taken out closes the circle
            Store32(free + k * 4, kept[k]);
    }
    return ctx.r3.u32;
})

// Turns the bytes of numbers round, because PC and console have them the other way round. A list of codes says which numbers the data
// has: -2, -4 and -8 a number of so many bytes, above 0 so many bytes that stay, -100 a list in it with its own codes, -102 the codes of
// something else, -101 the end.
//   In:  r3 name: what it is, is handed on
//        r4 the data; 0: only find out how large it is
//        r5 codes: {-100, how often, the codes ..}
//        r6 sizeOut: gets how many bytes the data has; 0: not wanted
//        r7 countOut: gets how many codes there are; 0: not wanted
//   Out: r3 = nothing of use
H3_REPLACE_INT(8221A188, data_turn_bytes, {
    enum : int32_t { kTwoBytes = -2, kFourBytes = -4, kEightBytes = -8, kList = -100, kEnd = -101, kOther = -102 };
    const uint32_t name = ctx.r3.u32, data = ctx.r4.u32, codes = ctx.r5.u32, sizeOut = ctx.r6.u32, countOut = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t innerCount = frame.Address(0), innerSize = frame.Address(4), otherSize = frame.Address(8);
    const uint32_t times = Load32(codes + 4);
    uint32_t leftover = name, size = 0, code = 0;
    if (int32_t(times) <= 0)
        code = Load32(otherSize);  // the original has forgotten to set it here: whatever is on the stack
    for (uint32_t i = 0; int32_t(i) < int32_t(times); ++i)
    {
        // Go through the codes again for each time
        code = 2;
        for (bool isDone = false; !isDone;)
        {
            const uint32_t at = codes + code * 4, here = data != 0 ? data + size : 0;
            switch (const int32_t kind = int32_t(Load32(at)))
            {
            case kEnd:
                ++code;
                isDone = true;
                break;
            // A list in the list: this function does that, too, and tells how much it was
            case kList:
                leftover = Call(ctx, base, data_turn_bytes, name, here, at, innerSize, innerCount);
                code += Load32(innerCount);
                size += Load32(innerSize);
                break;
            // Something else that has its own codes {name, .., +8 codes}
            case kOther:
            {
                const uint32_t other = Load32(at + 4);
                leftover = Call(ctx, base, data_turn_bytes, other, here, Load32(other + 8), otherSize, 0u);
                code += 2;
                size += Load32(otherSize);
                break;
            }
            // The numbers themselves
            case kTwoBytes:
                if (here != 0)
                    Store16(here, __builtin_bswap16(Load16(here)));
                size += 2;
                ++code;
                break;
            case kFourBytes:
                if (here != 0)
                    Store32(here, __builtin_bswap32(Load32(here)));
                size += 4;
                ++code;
                break;
            case kEightBytes:
                if (here != 0)
                    Store64(here, __builtin_bswap64(Load64(here)));
                size += 8;
                ++code;
                break;
            default:
                // Bytes that stay as they are. (With a code that doesn't exist it would never end)
                if (kind > 0)
                {
                    size += uint32_t(kind);
                    ++code;
                }
            }
        }
    }
    // How large it all was
    if (sizeOut != 0)
        Store32(sizeOut, size);
    if (countOut != 0)
        Store32(countOut, code);
    return leftover;
})

// Makes an object of a certain kind: looks for the kind in a table, and calls the function that makes it.
//   In:  r4 the kind: 16 bytes
//   Out: r3 = the object; 0 if there is no such kind
H3_REPLACE_INT(82220218, factory_make, {
    constexpr uint32_t kKinds = 0x82035944, kCount = 2;  // for each kind of object where its 16 bytes are, and the function that makes one
    const uint32_t kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t object = 0;
    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t its = Load32(kKinds + i * 8);
        // Are all 16 bytes the same?
        uint32_t same = 0;
        while (same < 16 && Load32(kind + same) == Load32(its + same))
            same += 4;
        if (same == 16)
            object = CallIndirect(ctx, base, Load32(kKinds + i * 8 + 4), object);
    }
    return object;
})

// Tells whether a team is behind another one. The first rule in which they differ decides.
//   In:  r3 one: a team
//        r4 other: another team
//        r5 rules: {+0 the rules, a byte each, 255 is the end, +4 (byte) is handed on}
//   Out: r3 = (bool) it is behind
H3_REPLACE_INT(8229F058, teams_compare_by_rules, {
    constexpr uint32_t kEnd = 255;
    const uint32_t one = ctx.r3.u32, other = ctx.r4.u32, rules = Load32(ctx.r5.u32), how = Load8(ctx.r5.u32 + 4);
    GuestFrame frame(ctx, base, 48);
    for (uint32_t i = 0; Load8(rules + i) != kEnd; ++i)
        if (const int32_t difference = int32_t(Call(ctx, base, leaders_compare_teams, one, other, uint32_t(Load8(rules + i)),
            how)); difference != 0) return difference > 0 ? 1u : 0u;
    return 0;
})

// The end of crash_dump_get_game_state (82219A80), which also runs when something fails in the middle of it: gives the graphics chip
// free again.
//   Out: r3 = nothing of use
H3_REPLACE_INT(82219AFC, crash_dump_get_game_state_end, {
    const uint32_t itsFrame = ctx.r12.u32 - 112;  // the part of the stack of crash_dump_get_game_state
    GuestFrame frame(ctx, base, 16);
    return Call(ctx, base, graphics_chip_release, Load32(itsFrame + 80));
})

// Gives from where it is called: the address of that instruction. For reports about crashes.
//   Out: r3 = the address
H3_REPLACE_INT(822A7020, program_place_get, {
    return uint32_t(ctx.lr) - 4;
})

// Goes on with a question to a server: waits for the connection, sends the question, and reads the answer.
//   In:  r3 stream: {.., +48 the connection, .., +4168 when it was updated (8 bytes), +4176 when before that, .., +4188 what it does: 1
//          connects, 2 asks, 3 and 4 read the answer}
//        r4 isDoneAt: gets a byte 1 when everything has come
//        r5 buffer: for the answer
//        r6 sizeAt: gets how much has come
//        r7 statusAt: gets the server's status
//   Out: r3 = (bool) it goes on well
H3_REPLACE_INT(82408BD8, http_stream_update, {
    enum { kConnects = 1, kAsks = 2, kReadsHead = 3, kReadsAnswer = 4 };
    const uint32_t stream = ctx.r3.u32, isDoneAt = ctx.r4.u32, buffer = ctx.r5.u32, sizeAt = ctx.r6.u32, statusAt = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    Store8(isDoneAt, 0);
    // Remember when it was updated
    Store64(stream + 4176, Load64(stream + 4168));
    Store64(stream + 4168, __rdtsc());
    // What it does depends on how far it has come
    const uint32_t does = Load32(stream + 4188);
    bool isGood = false;
    if (does == kConnects)
    {
        const uint32_t isConnectedAt = frame.Address(0);
        Store8(isConnectedAt, 0);
        if (sizeAt != 0)
            Store32(sizeAt, 0);
        isGood = True(Call(ctx, base, socket_check_connecting, Load32(stream + 48), isConnectedAt));
        if (isGood && Load8(isConnectedAt) != 0)
            Store32(stream + 4188, kAsks);
    }
    else if (does == kAsks)
    {
        if (sizeAt != 0)
            Store32(sizeAt, 0);
        isGood = True(Call(ctx, base, stream_send_question, stream));
    }
    else if (does == kReadsHead || does == kReadsAnswer)
    {
        isGood = True(Call(ctx, base, http_stream_read, stream, isDoneAt, buffer, sizeAt, statusAt));
    }
    // An error, or everything has come: it is over
    if (!isGood || Load8(isDoneAt) != 0)
        Call(ctx, base, stream_end_current, stream);
    return isGood ? 1u : 0u;
})

// Waits until the console's sound decoders are ready, but not longer than an eighth of a second. Then it starts them again.
//   In:  r3 set: {how many, +4 bits, .., +8 the decoders}
//   Out: r3 = 1 if it had to start them again
H3_REPLACE_INT(82138D20, sound_decoders_prepare, {
    constexpr uint32_t kDecoderControl = 0x7FEA1804, kStart = 0x03000000;  // a register of the sound decoder
    constexpr uint32_t kWasRestarted = 0x80000;
    const uint32_t set = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint64_t begin = __rdtsc();
    while (Call(ctx, base, texture_set_prepare, set) == 0)
    {
        const uint64_t waited = __rdtsc() - begin;
        if (waited <= CountsPerSecond(ctx, base) / 8)
            continue;
        // Too long: start it again, and clear all of them
        PPC_MM_STORE_U32(kDecoderControl, 0);
        PPC_MM_STORE_U32(kDecoderControl, kStart);
        Call(ctx, base, texture_set_prepare, set);
        for (uint32_t i = 0; i < Load32(set); ++i)
            Call(ctx, base, slot_clear, set, i);
        Store32(set + 4, Load32(set + 4) | kWasRestarted);
        return 1;
    }
    return 0;
})

// Waits until the thread for sounds doesn't use something any more. While it waits it gives back what this thread keeps locked, so that
// the other one can go on.
//   In:  r3 owner: {.., +144 the six things that are used now, .., +300 the thread for sounds, .., +332 a thread for each processor}
//        r4 thing: what shall be free
H3_REPLACE_INT(821389E8, sound_wait_until_free, {
    // {+0 the lock, +4 how often it is taken, +8 by which processor, +12 (byte) what it did before}
    constexpr uint32_t kLock = 0x827CEBD8;
    constexpr uint32_t kSection = 0x8272BD84;  // another lock {.., +20 how often it is taken}
    constexpr uint32_t kUsedCount = 6;
    const uint32_t owner = ctx.r3.u32, thing = ctx.r4.u32, processor = ctx.r13.u32;
    const uint32_t thread = Load32(processor + 256), number = Load8(processor + 268);
    if (thread == Load32(owner + 300) || thread == Load32(owner + 332 + number * 4))
        return owner;  // it can't wait for itself
    GuestFrame frame(ctx, base, 64);
    const auto IsUsed = [&] {
        for (uint32_t i = 0; i < kUsedCount; ++i)
            if (Load32(owner + 144 + i * 4) == thing)
                return true;
        return false;
    };
    const auto IsOurs = [&] { return Load32(kLock + 4) != 0 && Load32(kLock + 8) == processor; };
    while (IsUsed())
    {
        // Give back everything that this thread has locked, and take it again
        if (IsOurs())
        {
            const uint32_t left = Load32(kLock + 4) - 1;
            Store32(kLock + 4, left);
            if (left == 0)
            {
                const uint32_t before = Load8(kLock + 12);
                Store8(kLock + 12, 0);
                Store32(kLock + 8, 0);
                Call(ctx, base, __imp__KeReleaseSpinLockFromRaisedIrql, kLock);
                Call(ctx, base, __imp__KfLowerIrql, before);
            }
        }
        const uint32_t taken = Load32(kSection + 20);
        for (uint32_t i = 0; i < taken; ++i)
            Call(ctx, base, __imp__RtlLeaveCriticalSection, kSection);
        for (uint32_t i = 0; i < taken; ++i)
            Call(ctx, base, __imp__RtlEnterCriticalSection, kSection);
        const uint32_t before = Call(ctx, base, __imp__KeRaiseIrqlToDpcLevel);
        if (!IsOurs())
        {
            Call(ctx, base, __imp__KeAcquireSpinLockAtRaisedIrql, kLock);
            Store32(kLock + 8, processor);
            Store8(kLock + 12, before);
        }
        Store32(kLock + 4, Load32(kLock + 4) + 1);
    }
    return ctx.r3.u32;
})

// Tells how far something is, in percent.
//   In:  r3 now: how much is done
//        r4 all: how much there is to do
//   Out: r3 = the percent: 0 to 100
H3_REPLACE_INT(82219DD8, task_tell_progress, {
    // {.., +4 a function and +12 what it gets, .., +20 and +28 the same, to be asked first, +32 (byte) be quiet, +33 (byte) somebody wants
    // to know, .., +292 the percent and +296 when}
    constexpr uint32_t kProgress = 0x827E8788;
    const int32_t now = int32_t(ctx.r3.u32), all = int32_t(ctx.r4.u32);
    GuestFrame frame(ctx, base, 32);
    const uint32_t time = Call(ctx, base, system_milliseconds);
    const int32_t done = std::min(std::max(now, 0), all);
    const uint32_t percent = uint32_t(int64_t(done) * 100 / std::max(all, 1));
    if (Load8(kProgress + 33) == 0)
        return percent;
    Store32(kProgress + 292, percent);
    Store32(kProgress + 296, time);
    if (Load8(kProgress + 32) != 0)
        return percent;
    if (const uint32_t tell = Load32(kProgress + 20); tell != 0)
        CallIndirect(ctx, base, tell, kProgress + 34, 0u, percent, Load32(kProgress + 28));
    else if (const uint32_t otherTell = Load32(kProgress + 4); otherTell != 0)
        CallIndirect(ctx, base, otherTell, kProgress + 34, 0u, percent, Load32(kProgress + 12));
    return percent;
})

// Orders the first 12,288 bytes of a file to be read in the background.
//   In:  r3 the file
//        r4 to: where the bytes go
//        r8 importance: how important it is
//        r9 task: is handed on
//        r10 isDoneAt: gets a number when it is done
H3_REPLACE_INT(821ED5D0, file_read_head_later, {
    constexpr uint32_t kHeadSize = 12288, kReadPart = 0x821EF200;  // the function that does it in the background
    const uint32_t file = ctx.r3.u32, to = ctx.r4.u32, importance = ctx.r8.u32, task = ctx.r9.u32, isDoneAt = ctx.r10.u32;
    GuestFrame frame(ctx, base, 352);
    // {the file, +4 where to, +8 how much, +12 from where in the file, +16 the task, ..}
    const uint32_t work = frame.Address(0);
    Barrier();
    // Begin with everything 0
    Call(ctx, base, memory_fill, work, 0u, 288u);
    Store32(work, file);
    Store32(work + 4, to);
    Store32(work + 12, 0);
    Store32(work + 16, task);
    Store32(work + 8, kHeadSize);
    return Call(ctx, base, file_work_add, importance, work, 1u, kReadPart, isDoneAt, 0u);
})

// Lists the files of the player in the console's storage. Another thread finds them, this one takes them as they come.
//   In:  r3 kind: 0 screenshots or so, 1 rules of matches, 2 films
//        r4 files: gets the files, 536 bytes each
//        r5 sizes: gets how large each one is; 0: not wanted
//        r6 most: how many there is room for
//        r7 countAt: gets how many there are
//        r8 largestAt: gets how large such a file can be; 0: not wanted
//   Out: r3 = 1
H3_REPLACE_INT(82228F08, stored_files_list, {
    enum { kPictures = 15, kRules = 10, kFilms = 11 };            // kinds of files
    enum { kNotBegun = 0, kEnded = 3 };                           // what the other thread does
    constexpr uint32_t kFileSize = 536, kIsZero = 0x82084F90;
    const uint32_t kind = ctx.r3.u32, files = ctx.r4.u32, sizes = ctx.r5.u32, most = ctx.r6.u32, countAt = ctx.r7.u32,
        largestAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 14944);
    // What both threads know: {.., +4 what the other one does, .., +13944 how many it has found, +13948 how many were taken, .., +14856
    // .., +14860 (it has ended), +14864 (it shall end)}
    const uint32_t search = frame.Address(0), hasEnded = search + 14860, shallEnd = search + 14864;
    Store32(search + 4, kNotBegun);
    Store32(search + 13944, 0);
    Store32(search + 13948, 0);
    Store32(hasEnded, 1);
    Store32(search, kNone);
    Store32(search + 14856, kNone);
    Store32(shallEnd, 0);
    Store32(countAt, 0);
    Call(ctx, base, stored_file_search_begin, search, uint32_t(kind == 0 ? kPictures : kind == 1 ? kRules : kFilms));
    if (largestAt != 0)
        Store32(largestAt, kind == 0 ? 956 : kind == 1 ? 57840 : 100 << 20);

    const auto IsRunning = [&] { return Load32(search + 4) != kNotBegun && Load32(search + 4) != kEnded; };
    const auto HasFound = [&] { return int32_t(Load32(search + 13944)) > int32_t(Load32(search + 13948)); };
    while ((IsRunning() || HasFound()) && int32_t(Load32(countAt)) < int32_t(most))
    {
        if (!HasFound() || !True(Call(ctx, base, shared_list_take_next, search, files + Load32(countAt) * kFileSize)))
        {
            Call(ctx, base, Sleep, 0u);  // let others work
            continue;
        }
        const uint32_t count = Load32(countAt);
        if (sizes == 0 || True(Call(ctx, base, file_get_size_by_name, files + count * kFileSize, sizes + count * 4)))
            Store32(countAt, Load32(countAt) + 1);
    }
    Barrier();
    Exchange(base, shallEnd, 1);
    Call(ctx, base, wait_until_done, hasEnded, kIsZero, 1u, 0u, 0u, 0u);
    return 1;
})

// Adds a screen to those of a window. The later ones are drawn over the earlier ones.
//   In:  r4 the window: each has room for 10
//        r5 the screen
//        r6 above: 0x1000D: under all others; 0x1000C: over all others; else the name of the screen that it shall be over
H3_REPLACE_INT(82481E40, menu_screens_add, {
    constexpr uint32_t kMost = 10;
    constexpr uint32_t kMenus = 0x83142940;  // {.., +8 for each window its screens, .., +208 for each window how many}
    const uint32_t window = ctx.r4.u32, screen = ctx.r5.u32, above = ctx.r6.u32;
    const uint32_t countAt = kMenus + 208 + window * 4, screens = kMenus + 8 + window * kMost * 4;
    GuestFrame frame(ctx, base, 80);
    // Moves those from a place on one further, and puts the screen there
    const auto PutAt = [&](uint32_t place, uint32_t count) {
        for (uint32_t i = count; int32_t(i) > int32_t(place); --i)
            Store32(screens + i * 4, Load32(screens + i * 4 - 4));
        Store32(screens + place * 4, screen);
        Barrier();
        Add(base, countAt, 1);
    };
    if (above == menu::kBottomMost)
    {
        PutAt(0, Load32(countAt));
        return ctx.r3.u32;
    }
    if (above != menu::kTopMost)
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(countAt)); ++i)
        {
            // Over the first one with this name that isn't about to go
            const uint32_t other = Load32(screens + i * 4);
            if (Load32(other + 64) == above && !True(CallMethod(ctx, base, other, 188)))
            {
                PutAt(i + 1, Load32(countAt));
                return ctx.r3.u32;
            }
        }
    const uint32_t count = Load32(countAt);
    PutAt(count, count);
    return ctx.r3.u32;
})

// Writes commands for the graphics chip that bring it into a known state: two small shaders, and values for its registers.
//   In:  r4 to: where the commands go
//   Out: r3 = how many words they are
H3_REPLACE_INT(8214C3F8, commands_write_first_state, {
    constexpr uint32_t kFirstShader = 0x820051F0, kSecondShader = 0x82005250;
    constexpr uint32_t kFirstWords = 24, kSecondWords = 9;
    const uint32_t to = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    uint32_t at = to;
    const auto Write = [&](std::initializer_list<uint32_t> words) {
        for (const uint32_t word : words)
        {
            Store32(at, word);
            at += 4;
        }
    };
    const auto WriteShader = [&](uint32_t shader, uint32_t words) {
        Call(ctx, base, memory_copy, at, shader, words * 4);
        at += words * 4;
    };
    // Commands with a name (0xC0.. {how many words follow, less one} {the name} 00): forget what was, and take a shader for corners and
    // one for points
    Write({ 0xC0003B00, 0x300 });
    Write({ 0xC0192B00, 0, kFirstWords });
    WriteShader(kFirstShader, kFirstWords);
    Write({ 0xC00A2B00, 1, kSecondWords });
    WriteShader(kSecondShader, kSecondWords);
    // Values for registers: {how many follow, less one (16 bits), the first register (16 bits)}, the values
    Write({ 0x00012180, 0x1000000E, 0 });          // how the shaders are fed
    Write({ 0x00022100, 0xFFFF, 0, 0 });           // the largest, the smallest and the first number of a corner
    Write({ 0x00002293, 0 });
    Write({ 0x00022204, 0x10000, 0x10000, 0x300 });  // don't cut off what is outside, and take places as they are
    Write({ 0x00002312, 0xFFFF });
    Write({ 0x0000200D, 0 });
    Write({ 0x00002200, 0 });                      // depth
    Write({ 0x00002203, 0 });
    Write({ 0x00002208, 4 });                      // draw colors and depth
    Write({ 0x00002104, 0 });                      // but change no color
    Write({ 0x00002280, 0x80008 });
    Write({ 0x00002302, 4 });
    Write({ 0x00022080, 0, 0, 0x100010 });         // a part of the picture of 16 by 16 points
    return (at - to) >> 2;
})
