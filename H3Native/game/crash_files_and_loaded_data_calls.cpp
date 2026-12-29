// Functions that write a crash file (a "minidump"), ask the console about its programs, and keep track of data that is loaded.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(821018A0, datum_new_at_index);
H3_GAME_FUNCTION(82141348, scenario_lightmap_get_bsp_data);
H3_GAME_FUNCTION(8215F880, scenario_structure_bsp_lightmap_valid);
H3_GAME_FUNCTION(821F0998, loading_progress_note);
H3_GAME_FUNCTION(82205CC0, memory_test_readable);
H3_GAME_FUNCTION(82219D28, status_line_begin);
H3_GAME_FUNCTION(82219DD8, task_tell_progress);
H3_GAME_FUNCTION(82219ED8, status_line_end);
H3_GAME_FUNCTION(822A9898, minidump_write_word);
H3_GAME_FUNCTION(822A9E58, minidump_wants_memory);
H3_GAME_FUNCTION(822AD230, numbers_sort_64);
H3_GAME_FUNCTION(822AE5B0, cache_entry_unlink);
H3_GAME_FUNCTION(822AEB40, pooled_reference_drop);
H3_GAME_FUNCTION(82317420, fiber_holder_release);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(82589EF0, SuspendThread);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259FB28, ResumeThread);
H3_GAME_FUNCTION(826F2D98, system_threads_list);
H3_GAME_FUNCTION(826F30A8, system_modules_count);
H3_GAME_FUNCTION(826F3200, system_module_count_sections);
H3_GAME_FUNCTION(826F3250, system_module_find_section);
H3_GAME_FUNCTION(826F32F0, system_memory_find_next);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;

    // Places in the game's memory
    constexpr uint32_t kMemoryReaderFunctions = 0x8203E3C0;  // the functions of an object that reads the program's memory
    // "XXminidump could not resolve this memoryXX", written in place of memory that can't be read
    constexpr uint32_t kNotReadable = 0x820414BC;
    constexpr uint32_t kLoadingText = 0x82041570;  // "loading resources (blocking)"
    constexpr uint32_t kCopyUnpackerFunctions = 0x82041678;  // the functions of the simplest unpacker, which copies and unmasks: begin, add, finish
    constexpr uint32_t kCopyUnpackers = 0x82793A58;  // the object that makes such unpackers
    constexpr uint32_t kInflateUnpackers = 0x82793A88;  // the object that makes unpackers for data that is really packed ("deflate")
    constexpr uint32_t kCopyBuffer = 0x8319A5C0;  // room for one piece (1024 bytes) of the memory that is copied

    // Does the same with every other thread of the program: stops it, or lets it go on. Gives what the last function leaves in r3.
    //   what: a function that gets the handle of a thread
    uint32_t ForAllOtherThreads(PPCContext& ctx, uint8_t* base, const GuestFrame& frame, PPCFunc& what)
    {
        constexpr uint32_t kAllButThisOne = 2;
        // {how many, +4 their handles}
        const uint32_t threads = frame.Address(0), answer = Call(ctx, base, system_threads_list, kAllButThisOne, threads);
        if (Load32(threads) == 0)
            return answer;
        for (uint32_t i = 0; i < Load32(threads); ++i)
        {
            const uint32_t threadAt = threads + 4 + i * 4;
            Call(ctx, base, what, Load32(threadAt));
            Call(ctx, base, CloseHandle, Load32(threadAt));
        }
        return ctx.r3.u32;
    }
}

// Writes a text into a crash file: letters of 16 bits, with their length in front and a 0 at the end.
//   In:  r3 writer: who writes: +0 the file, +20 the order of the bytes (0 = the lowest first)
//        r4 the text, one byte for each letter; at most 259 letters are used
//   Out: r3 = 1 if everything was written
H3_REPLACE_INT(822A99F8, minidump_write_text, {
    const uint32_t writer = ctx.r3.u32, text = ctx.r4.u32;
    GuestFrame frame(ctx, base, 560);
    constexpr uint32_t kIsOpen = 8, kWrite = 12, kMostLetters = 259;  // the first two are functions of the file
    if (text == 0 || !True(CallMethod(ctx, base, Load32(writer), kIsOpen, text)))
        return 0;
    // Make each letter 16 bits wide
    const uint32_t wide = frame.Address(0);
    Store16(wide, 0);
    Call(ctx, base, memory_fill, wide + 2, 0u, kMostLetters * 2);
    uint32_t count = 0;
    for (; count < kMostLetters && Load8(text + count) != 0; ++count)
        Store16(wide + count * 2, Signed8(Load8(text + count)));
    Store16(wide + count * 2, 0);
    // First the length
    const uint32_t bytes = Call(ctx, base, ustrlen, wide) * 2;
    const bool isWritten = True(Call(ctx, base, minidump_write_word, writer, bytes));
    // The file wants the lower byte of each letter first
    if (Load32(writer + 20) == 0)
        for (uint32_t at = wide; Load16(at) != 0; at += 2)
            Store16(at, __builtin_bswap16(uint16_t(Load16(at))));
    // Then the letters, and the 0 at the end
    if (!isWritten || !True(CallMethod(ctx, base, Load32(writer), kWrite, wide, bytes)))
        return 0;
    return True(CallMethod(ctx, base, Load32(writer), kWrite, wide + bytes, 2u)) ? 1 : 0;
})

// Writes a piece of the program's memory into a crash file. Where the memory can't be read, a text that says so is written instead.
//   In:  r3 writer: who writes: +0 the file, +12 the one who reads the memory
//        r4 address: where the memory begins
//        r5 size: how many bytes
//   Out: r3 = 1 if everything was written
H3_REPLACE_INT(822A9B70, minidump_write_memory, {
    const uint32_t writer = ctx.r3.u32, address = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kMostBytes = 1024, kIsOpen = 8, kWrite = 12, kMustCopy = 80, kRead = 84;  // the last four are functions
    if (Load32(writer + 12) == 0 || !True(CallMethod(ctx, base, Load32(writer), kIsOpen, address, size)) || address == 0 || int32_t(size) <= 0)
        return 0;
    // The simple case: write it all at once. But some memory has to be copied before it can be written
    if (!True(CallMethod(ctx, base, Load32(writer + 12), kMustCopy)))
        return CallMethod(ctx, base, Load32(writer), kWrite, address, size);
    const uint32_t count = frame.Address(0);
    uint32_t isFine = 1;
    for (uint32_t done = 0; True(isFine) && done < size; done += Load32(count))
    {
        const uint32_t piece = std::min(size - done, kMostBytes);
        Store32(count, 0);
        if (!True(CallMethod(ctx, base, Load32(writer + 12), kRead, address + done, piece, kCopyBuffer, count)))
        {
            // Not readable: fill the piece with the text, again and again
            uint32_t letters = 0;
            while (Load8(kNotReadable + letters) != 0)
                ++letters;
            for (uint32_t filled = 0; filled < piece;)
            {
                const uint32_t toFill = std::min(piece - filled, letters);
                Call(ctx, base, csstrncpy, kCopyBuffer + filled, kNotReadable, toFill);
                filled += toFill;
            }
            Store32(count, piece);
        }
        isFine = CallMethod(ctx, base, Load32(writer), kWrite, kCopyBuffer, Load32(count));
    }
    return isFine;
})

// Notes one more part ("stream") of a crash file: its kind, where it stands in the file and how long it is. There is room for eight.
//   In:  r3 writer: who writes: +636 how many parts there are
//        r4 position: where it stands in the file
//        r5 size: how many bytes
//        r6 kind: what is in the part
// (name unconfirmed)
H3_REPLACE_INT(822A9DF8, minidump_add_stream, {
    const uint32_t writer = ctx.r3.u32, position = ctx.r4.u32, size = ctx.r5.u32, kind = ctx.r6.u32;
    const uint32_t count = Load32(writer + 636);
    // 12 bytes for each part, from +28 on: {the kind, +4 the size, +8 the position}
    if (count >= 8)
        return ctx.r3.u32;
    Store32(count * 12 + writer + 36, position);
    Store32(Load32(writer + 636) * 12 + writer + 32, size);
    Store32(Load32(writer + 636) * 12 + writer + 28, kind);
    Store32(writer + 636, Load32(writer + 636) + 1);
    return ctx.r3.u32;
})

// Says whether a piece of memory belongs into the crash file. That depends on how large the file may get.
//   In:  r3 writer: who writes: +16 the choice (0, 1 and 3 nothing, 2 only the memory in a list, others everything), +124 the list, +644
//          its length
//        r4 address: where the memory begins
//        r5 size: how many bytes
//   Out: r3 = 1 if it must be written
H3_REPLACE_INT(822A9E58, minidump_wants_memory, {
    const uint32_t writer = ctx.r3.u32, address = ctx.r4.u32, size = ctx.r5.u32;
    enum : uint32_t { kFromList = 2 };
    const uint32_t choice = Load32(writer + 16);
    if (choice == 0 || choice == 1 || choice == 3)
        return 0;
    // A large crash file has everything
    if (choice != kFromList)
        return 1;
    // Does the first byte or the one behind the last lie in one of the pieces of the list {where, +4 how long}?
    for (uint32_t i = 0; i < Load32(writer + 644); ++i)
    {
        const uint32_t piece = writer + 124 + i * 8, from = Load32(piece), to = from + Load32(piece + 4);
        const auto IsInside = [&](uint32_t place) { return place >= from && place <= to; };
        if (IsInside(address) || IsInside(address + size))
            return 1;
    }
    return 0;
})

// Goes through the program's pieces of memory and counts those that the crash file leaves out.
//   In:  r3 writer: who writes: +0 the file, +12 the one who reads the memory
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(822A9F28, minidump_count_memory_left_out, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t sizeAt = frame.Address(0), addressAt = frame.Address(4);
    Store32(addressAt, 0);
    Store32(sizeAt, 0);
    if (!True(CallMethod(ctx, base, Load32(writer), 8)) || Load32(writer + 12) == 0)
        return 0;
    // The reader's functions 16, 19 and 17 are: begin the search, give the next piece, end the search
    constexpr uint32_t kBegin = 64, kGetNext = 76, kEnd = 68;
    if (!True(CallMethod(ctx, base, Load32(writer + 12), kBegin)))
        return 0;
    // Ask about each piece of memory whether it is to be written
    uint32_t count = 0;
    while (True(CallMethod(ctx, base, Load32(writer + 12), kGetNext, addressAt, sizeAt)))
        if (!True(Call(ctx, base, minidump_wants_memory, writer, Load32(addressAt), Load32(sizeAt))))
            ++count;
    CallMethod(ctx, base, Load32(writer + 12), kEnd);
    return count;
})

// The end of a C++ object that reads the program's memory. If the lowest bit of the second number is set, its memory is given back too.
//   In:  r3 reader: the object
//        r4 flags: 1 = give the memory back
//   Out: r3 = the object
H3_REPLACE_INT(822AA040, minidump_reader_free, {
    const uint32_t reader = ctx.r3.u32, flags = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // This is what a compiler writes for the end of every object: first its functions, then the memory
    Store32(reader, kMemoryReaderFunctions);
    if ((flags & 1) != 0)
    {
        const uint32_t library = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, library, 0u, reader);
    }
    return reader;
})

// Stops all other threads of the program, so that nothing changes while the crash file is written.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(822AA098, threads_stop_others, {
    GuestFrame frame(ctx, base, 288);
    return ForAllOtherThreads(ctx, base, frame, SuspendThread);
})

// Lets all threads go on that were stopped for the crash file.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(822AA108, threads_continue_others, {
    GuestFrame frame(ctx, base, 288);
    return ForAllOtherThreads(ctx, base, frame, ResumeThread);
})

// Makes a list of the program's threads.
//   In:  r4 list: where the threads go
//        r5 most: how many have room there
//        r6 countAt: where to note how many there are, or 0
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822AA178, threads_list, {
    const uint32_t list = ctx.r4.u32, most = ctx.r5.u32, countAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 288);
    // 1: all threads. The list has their handles, 4 bytes each
    const uint32_t answer = Call(ctx, base, system_threads_list, 1u, frame.Address(0));
    const uint32_t found = Load32(frame.Address(0));
    uint32_t count = found;
    // No more than fit
    if (found > most)
    {
        Store32(frame.Address(0), most);
        count = most;
    }
    if (countAt != 0)
        Store32(countAt, count);
    if (list == 0)
        return answer;
    return Call(ctx, base, memory_copy, list, frame.Address(4), count << 2);
})

// Asks how many modules (program files) are loaded.
//   In:  r4 countAt: where to put the number
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(822AA2E8, modules_get_count, {
    const uint32_t countAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Nobody wants to know it
    if (countAt == 0)
        return ctx.r3.u32;
    const uint32_t count = Call(ctx, base, system_modules_count);
    Store32(countAt, count);
    return count;
})

// Begins a search from the start.
//   In:  r3 the search: +4 where it is
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(822AA500, module_search_begin, {
    const uint32_t search = ctx.r3.u32;
    Store32(search + 4, 0);
    return 1;
})

// Ends a search.
//   In:  r3 the search: +4 where it is
// (name unconfirmed)
H3_REPLACE_INT(822AA518, memory_search_end, {
    const uint32_t search = ctx.r3.u32;
    Store32(search + 4, 0);
    return ctx.r3.u32;
})

// Counts the pieces of memory that the program uses below address 7FFFFFFF.
//   In:  r4 countAt: where to put the number
//   Out: r3 = what the last question gave: 0 at the end
H3_REPLACE_INT(822AA528, memory_count_pieces, {
    const uint32_t countAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (countAt == 0)
        return ctx.r3.u32;
    Store32(countAt, 0);
    const uint32_t first = Call(ctx, base, system_memory_find_next, 0u, frame.Address(0));
    if (first == 0)
        return 0;
    uint32_t position = first;
    // The console names one piece after the other
    do
    {
        // Above that lies the memory that is shared with the graphics chip; it isn't counted
        if (Load32(frame.Address(0)) < 0x7FFFFFFF)
            Store32(countAt, Load32(countAt) + 1);
        position = Call(ctx, base, system_memory_find_next, position, frame.Address(0));
    } while (position != 0);
    return position;
})

// Finds the program's next piece of memory below address 7FFFFFFF.
//   In:  r3 the search: +4 where it is
//        r4 addressAt: where to put the address of the piece
//        r5 sizeAt: where to put its size
//   Out: r3 = 1 if there was one
H3_REPLACE_INT(822AA5C0, memory_search_next, {
    const uint32_t search = ctx.r3.u32, addressAt = ctx.r4.u32, sizeAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kEnd = 0x7FFFFFFF;
    if (addressAt == 0 || sizeAt == 0)
        return 0;
    // The console gives one piece after the other: {address, +4 size}. Skip the pieces that lie higher
    const uint32_t piece = frame.Address(0);
    uint32_t place = Call(ctx, base, system_memory_find_next, Load32(search + 4), piece);
    while (place != 0 && Load32(piece) >= kEnd)
        place = Call(ctx, base, system_memory_find_next, place, piece);
    if (place != 0)
    {
        Store32(addressAt, Load32(piece));
        Store32(sizeAt, Load32(piece + 4));
    }
    // The next search goes on from here
    Store32(search + 4, place);
    return place != 0 ? 1 : 0;
})

// Copies memory, but only if all of it can be read and the two places don't overlap.
//   In:  r4 from: where the memory is
//        r5 size: how many bytes
//        r6 to: where to
//        r7 copiedAt: where to note how many bytes were copied
//   Out: r3 = 1 if it was copied
H3_REPLACE_INT(822AA678, memory_copy_if_readable, {
    const uint32_t from = ctx.r4.u32, size = ctx.r5.u32, to = ctx.r6.u32, copiedAt = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    if (from == 0 || to == 0 || copiedAt == 0 || size == 0 || ((from + size) > to && (size + to) > from))
        return 0;
    // One byte that can't be read would let the program crash again, while it writes about the first crash
    const uint32_t isBad = Call(ctx, base, memory_test_readable, from, size);
    if (True(isBad))
        return 0;
    Call(ctx, base, memory_copy, to, from, size);
    Store32(copiedAt, size);
    return 1;
})

// Asks how many sections (parts) a program file has.
//   In:  r4 module: the program file
//        r5 countAt: where to put the number
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(822AA718, module_get_section_count, {
    const uint32_t module = ctx.r4.u32, countAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Nobody wants to know it
    if (countAt == 0)
        return ctx.r3.u32;
    const uint32_t count = Call(ctx, base, system_module_count_sections, module);
    Store32(countAt, count);
    return count;
})

// Begins a search through the sections (parts) of a program file.
//   In:  r3 the search: +8 the file, +12 the next section, +16 how many there are
//        r4 module: the program file
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(822AA758, module_sections_begin, {
    const uint32_t search = ctx.r3.u32, module = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(search + 8, 0);
    Store32(search + 12, 0);
    Store32(search + 16, 0);
    Store32(search + 8, module);
    // Asked once, at the beginning
    const uint32_t count = Call(ctx, base, system_module_count_sections, module);
    Store32(search + 16, count);
    return 1;
})

// Gives the address and the size of the next section of a program file.
//   In:  r3 the search: +8 the file, +12 the next section, +16 how many there are
//        r4 addressAt: where to put the address
//        r5 sizeAt: where to put the size
//   Out: r3 = 1 if there was one more
// (name unconfirmed)
H3_REPLACE_INT(822AA7B0, module_sections_next, {
    const uint32_t search = ctx.r3.u32, addressAt = ctx.r4.u32, sizeAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 320);
    // Both places must be there
    if (addressAt != 0 && sizeAt != 0)
    {
        const uint32_t index = Load32(search + 12);
        if (index < Load32(search + 16))
        {
            // The console gives {address, +4 size} for the number of a section
            const uint32_t isFound = Call(ctx, base, system_module_find_section, Load32(search + 8), index, frame.Address(0));
            if (isFound != 0)
            {
                const uint32_t size = Load32(frame.Address(4));
                Store32(addressAt, Load32(frame.Address(0)));
                Store32(sizeAt, size);
                Store32(search + 12, Load32(search + 12) + 1);
                return 1;
            }
        }
    }
    return 0;
})

// Reads all waiting resources from the disc and waits for them. They are sorted first, so that the disc has to turn as little as
// possible.
//   In:  r3 reads: the list of what to read: +8 the entries (8 bytes each), +96016 how many
//   Out: r3 = 1 if everything went well
// (name unconfirmed)
H3_REPLACE_INT(822AB0C8, resource_reads_run_now, {
    const uint32_t reads = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (int32_t(Load32(reads + 96016)) <= 0)
        return 1;
    const uint32_t total = Load32(reads + 108032);
    // Tell the others that the disc is busy
    if (Load8(kLoadingIsShown) != 0)
    {
        Store32(kLoadingStage, 2);
        Call(ctx, base, loading_progress_note, total);
    }
    // Show that the game is loading
    Call(ctx, base, status_line_begin, kLoadingText);
    Store32(reads + 108036, 0);
    // Sort the entries by their place on the disc
    const uint32_t count = Load32(reads + 12008);
    const uint32_t first = reads + 8;
    const uint32_t bytes = count << 3;
    const uint32_t end = bytes + first;
    Call(ctx, base, numbers_sort_64, first, end, uint32_t(int32_t(end - first) >> 3));
    // Read them
    const uint32_t reader = Load32(reads + 108052);
    const uint32_t wasRead = CallMethod(ctx, base, reader, 8, reads + 4);
    Call(ctx, base, status_line_end);
    if (Load8(kLoadingIsShown) != 0)
    {
        Call(ctx, base, loading_progress_note, 0u);
        Store32(kLoadingStage, kNone);
    }
    return wasRead;
})

// Goes back to the first entry of a list of resources to read, and forgets how much was read.
//   In:  r3 reads: the list: +108032 bytes read, +108036 the next entry
// (name unconfirmed)
H3_REPLACE_INT(822AB1C0, resource_reads_restart, {
    const uint32_t reads = ctx.r3.u32;
    Store32(reads + 108036, 0);
    Store32(reads + 108032, 0);
    return ctx.r3.u32;
})

// Gives the next resource of a list of resources to read.
//   In:  r3 reads: the list: +12004 how many entries, +12012 the resources (56 bytes each), +108036 the next entry
//        r4 to: where the description goes (56 bytes)
//        r5 indexAt: where to put the number of the resource
//   Out: r3 = 1 if there was one more
H3_REPLACE_INT(822AB1E0, resource_reads_next, {
    const uint32_t reads = ctx.r3.u32, to = ctx.r4.u32, indexAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t next = Load32(reads + 108036);
    if (next >= Load32(reads + 12004))
        return 0;
    // The order in which they are read stands from +4 on, 8 bytes each. Resources that lie side by side come one after the other
    const uint64_t which = Load64((next << 3) + reads + 4);
    Copy(to, uint32_t(which) * 56 + reads + 0x2EEC, 56);
    Store32(indexAt, uint32_t(which));
    Store32(reads + 108036, Load32(reads + 108036) + 1);
    return 1;
})

// Adds to the number of bytes that were read, and shows how much is done.
//   In:  r3 reads: the list: +108028 the bytes of everything, +108032 the bytes read
//        r4 bytes: how many bytes were read now
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822AB250, resource_reads_add_progress, {
    const uint32_t reads = ctx.r3.u32, bytes = ctx.r4.u32;
    // For the bar on the loading screen
    const uint32_t all = Load32(reads + 108028);
    const uint32_t before = Load32(reads + 108032);
    const uint32_t now = bytes + before;
    Store32(reads + 108032, now);
    return Call(ctx, base, task_tell_progress, now, all);
})

// Notes how the reading of a resource went.
//   In:  r3 reads: the list: +102024 one number for each resource
//        r4 index: the number of the resource
//        r5 result: what to note
// (name unconfirmed)
H3_REPLACE_INT(822AB280, resource_reads_note_result, {
    const uint32_t reads = ctx.r3.u32, index = ctx.r4.u32, result = ctx.r5.u32;
    Store32(((index + 0x63A2) << 2) + reads, result);
    return ctx.r3.u32;
})

// Makes the entry of a resource in the table of its users, and asks at once whether the resource is there already.
//   In:  r3 the table: +8 the entries (8 bytes each: {salt, +2 bits: 32 it is there, +3 its state, +4 its address}), +12 a bit for
//        each entry of the second half, +76 who has the resources, +80 more lists of bits
//        r4 handle: the number of the entry
//   Out: r3 = what the last question gave
// (name unconfirmed)
H3_REPLACE_INT(822AE650, resource_user_entry_make, {
    constexpr uint32_t kWasReady = 4;                                       // a state of an entry
    constexpr uint32_t kIsThere = 0x20, kMark = 0x10;                       // bits of an entry
    constexpr uint32_t kSecondHalf = 0x80000000;                            // of a handle
    constexpr uint32_t kAskFirst = 36, kAskSecond = 40, kGiveFirst = 44, kGiveSecond = 48;  // functions of the owner
    const uint32_t table = ctx.r3.u32, wanted = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t handle = Call(ctx, base, datum_new_at_index, Load32(table + 8), wanted), index = handle & 0xFFFF;
    const uint32_t owner = Load32(table + 76), entry = Load32(Load32(table + 8) + 68) + index * 8;
    const uint32_t oldState = Load8(entry + 3);
    Store8(entry + 3, 0);
    // One bit for each entry, 32 in a word
    const uint32_t wordOffset = index / 32 * 4, itsBit = 1u << (index % 32);
    // It was ready, but that isn't true any more
    if (oldState == kWasReady)
    {
        const uint32_t readyBits = Load32(Load32(table + 80) + 20) + wordOffset;
        Store32(readyBits, Load32(readyBits) & ~itsBit);
    }
    Store8(entry + 2, Load8(entry + 2) & ~kMark);
    // Every resource has two halves, and so two entries here: number * 2 and number * 2 + 1. The handle of the resource itself is made from
    // that of the entry: half the number, and the salt turned around
    const uint32_t resource = 0x80000000 | (~handle & 0x7FFF0000) | (handle >> 1 & 0x7FFF);
    const bool isSecond = (handle & kSecondHalf) != 0;
    // Is the resource there? The first and the second half have their own questions
    uint32_t answer = CallIndirect(ctx, base, Load32(Load32(owner) + (isSecond ? kAskSecond : kAskFirst)), owner, resource);
    const uint32_t bits = True(answer) ? Load8(entry + 2) | kIsThere : Load8(entry + 2) & ~kIsThere;
    Store8(entry + 2, bits);
    if ((bits & kIsThere) != 0)
    {
        // It is: note where
        const uint32_t ownerNow = Load32(table + 76);
        answer = CallIndirect(ctx, base, Load32(Load32(ownerNow) + (isSecond ? kGiveSecond : kGiveFirst)), ownerNow, resource);
        Store32(entry + 4, answer);
    }
    // Mark the second halves
    if (isSecond)
    {
        const uint32_t secondBits = Load32(table + 12) + wordOffset;
        Store32(secondBits, Load32(secondBits) | itsBit);
    }
    return answer;
})

// Takes a resource out of the table of its users.
//   In:  r3 the table: +8 the entries (8 bytes each), +12 a bit for each entry of the second half
//        r4 handle: the number of the entry
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822AE7B0, resource_user_entry_delete, {
    const uint32_t table = ctx.r3.u32, handle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t entries = Load32(Load32(table + 8) + 68);
    const uint32_t offset = uint32_t(uint16_t(handle)) << 3;
    const uint32_t entry = offset + entries;
    const uint32_t bits = Load8(entry + 2);
    // Bits 2 and 4: it isn't in use any more
    Store8(entry + 2, bits & 0xFD);
    Store8(entry + 2, bits & 0xF9);
    Call(ctx, base, cache_entry_unlink, table, handle);
    Call(ctx, base, pooled_reference_drop, table, handle);
    // It was a second half: clear its bit
    if (((uint32_t(int32_t(handle) >> 16) >> 15) & 1) != 0)
    {
        const uint32_t secondBits = Load32(table + 12);
        const uint32_t word = uint32_t(int32_t(uint32_t(uint16_t(handle))) >> 5);
        const uint32_t wordOffset = word << 2;
        Store32(wordOffset + secondBits, Load32(wordOffset + secondBits) & ~ShiftBit(handle & 0x1F));
    }
    return Call(ctx, base, datum_delete, Load32(table + 8), handle);
})

// Says how much memory a list of numbers needs, with room to start at a multiple of 4.
//   In:  r3 the list: +8 how many numbers (4 bytes each)
//   Out: r3 = the size in bytes
H3_REPLACE_INT(822AEEE0, numbers_get_size, {
    const uint32_t list = ctx.r3.u32;
    return (Load32(list + 8) << 2) + 3;
})

// Notes the address of a resource. A resource has two halves, and the handle says which one is meant.
//   In:  r3 addresses: the table: +8 the entries (20 bytes each: +0 the handle, +4 the address of the first half, +8 of the second)
//        r4 handle: the resource and the half
//        r5 address: where it lies in memory
// (name unconfirmed)
H3_REPLACE_INT(822AF1E8, resource_addresses_set, {
    const uint32_t addresses = ctx.r3.u32, handle = ctx.r4.u32, address = ctx.r5.u32;
    // The highest bit of a handle says which half it is. The handle of the resource itself has that bit always, and the salt turned around
    constexpr uint32_t kEntryBytes = 20, kIsSecond = 0x80000000, kSalt = 0x7FFF0000;
    const uint32_t index = handle >> 1 & 0x7FFF, entry = Load32(addresses + 8) + index * kEntryBytes;
    Store32(entry + ((handle & kIsSecond) != 0 ? 8 : 4), address);
    Store32(entry, kIsSecond | (~handle & kSalt) | index);
    return ctx.r3.u32;
})

// Forgets the address of a resource, or of one half of it.
//   In:  r3 addresses: the table: +8 the entries (20 bytes each), +28 a bit for each half
//        r4 handle: the resource and the half
// (name unconfirmed)
H3_REPLACE_INT(822AF250, resource_addresses_clear, {
    const uint32_t addresses = ctx.r3.u32, handle = ctx.r4.u32;
    // The highest bit of a handle says which half it is: the address of the first one is at +4, that of the second one at +8
    constexpr uint32_t kEntryBytes = 20;
    const uint32_t entry = Load32(addresses + 8) + (handle >> 1 & 0x7FFF) * kEntryBytes;
    Store32(entry + (handle >> 31 != 0 ? 8 : 4), 0);
    // 32 bits in each word
    const uint32_t word = Load32(addresses + 28) + ((handle & 0xFFFF) >> 5) * 4;
    Store32(word, Load32(word) & ~ShiftBit(handle & 0x1F));
    return ctx.r3.u32;
})

// Says how much memory a list of entries needs (20 bytes each), with room to start at a multiple of 4.
//   In:  r3 the list: +8 how many entries
//   Out: r3 = the size in bytes
H3_REPLACE_INT(822AF2B8, entries20_get_size, {
    const uint32_t list = ctx.r3.u32;
    return Load32(list + 8) * 20 + 3;
})

// Gives a list of entries (20 bytes each) its part of a larger block of memory.
//   In:  r3 the list: +4 where to note {how many, the address}, +8 how many entries
//        r4 the block: +8 the next free address
H3_REPLACE_INT(822AF2D0, entries20_take_memory, {
    const uint32_t list = ctx.r3.u32, block = ctx.r4.u32;
    const uint32_t count = Load32(list + 8);
    const uint32_t result = Load32(list + 4);
    // No entries: no memory
    if (count == 0)
    {
        Store32(result, count);
        Store32(result + 4, 0);
        return ctx.r3.u32;
    }
    // Start at a multiple of 4, and move the free address behind the list
    const uint32_t free = Load32(block + 8);
    const uint32_t rounded = free + 3;
    Store32(block + 8, count * 20 + (rounded & 0xFFFFFFFC));
    Store32(result + 4, rounded & 0xFFFFFFFC);
    Store32(result, count);
    return ctx.r3.u32;
})

// Says how much memory a list of entries needs (8 bytes each), with room to start at a multiple of 8.
//   In:  r3 the list: +8 how many entries
//   Out: r3 = the size in bytes
H3_REPLACE_INT(822AF320, entries8_get_size, {
    const uint32_t list = ctx.r3.u32;
    return (Load32(list + 8) << 3) + 7;
})

// Gives a list of entries (8 bytes each) its part of a larger block of memory.
//   In:  r3 the list: +4 where to note {how many, the address}, +8 how many entries
//        r4 the block: +8 the next free address
H3_REPLACE_INT(822AF330, entries8_take_memory, {
    const uint32_t list = ctx.r3.u32, block = ctx.r4.u32;
    const uint32_t count = Load32(list + 8);
    const uint32_t result = Load32(list + 4);
    // No entries: no memory
    if (count == 0)
    {
        Store32(result, count);
        Store32(result + 4, 0);
        return ctx.r3.u32;
    }
    // Start at a multiple of 8, and move the free address behind the list
    const uint32_t free = Load32(block + 8);
    const uint32_t rounded = free + 7;
    Store32(block + 8, (count << 3) + (rounded & 0xFFFFFFF8));
    Store32(result + 4, rounded & 0xFFFFFFF8);
    Store32(result, count);
    return ctx.r3.u32;
})

// Says how much memory a list of entries needs (32 bytes each), with room to start at a multiple of 4.
//   In:  r3 the list: +8 how many entries
//   Out: r3 = the size in bytes
H3_REPLACE_INT(822AF378, entries32_get_size, {
    const uint32_t list = ctx.r3.u32;
    return (Load32(list + 8) << 5) + 3;
})

// Gives a list of entries (32 bytes each) its part of a larger block of memory.
//   In:  r3 the list: +4 where to note {how many, the address}, +8 how many entries
//        r4 the block: +8 the next free address
H3_REPLACE_INT(822AF388, entries32_take_memory, {
    const uint32_t list = ctx.r3.u32, block = ctx.r4.u32;
    const uint32_t count = Load32(list + 8);
    const uint32_t result = Load32(list + 4);
    // No entries: no memory
    if (count == 0)
    {
        Store32(result, count);
        Store32(result + 4, 0);
        return ctx.r3.u32;
    }
    // Start at a multiple of 4, and move the free address behind the list
    const uint32_t free = Load32(block + 8);
    const uint32_t rounded = free + 3;
    Store32(block + 8, (count << 5) + (rounded & 0xFFFFFFFC));
    Store32(result + 4, rounded & 0xFFFFFFFC);
    Store32(result, count);
    return ctx.r3.u32;
})

// Gives the list of the placed pieces of geometry of a part of the level. The one with the light that was worked out before is better,
// if it is there.
//   In:  r3 level: the level's data
//        r4 part: the number of the part
//   Out: r3 = where the list is
// (name unconfirmed)
H3_REPLACE_INT(822AF3D0, level_part_get_instances, {
    const uint32_t level = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t levelData = TagData(level);
    const uint32_t parts = Load32(levelData + 24);
    // 108 bytes for each part of the level, with its tag at +12
    const uint32_t partTag = Load32(parts + part * 108 + 12);
    const uint32_t partData = TagData(partTag);
    const uint32_t hasLight = Call(ctx, base, scenario_structure_bsp_lightmap_valid, level, part);
    // +304 there and +736 in the part itself are the same kind of list
    if (True(hasLight))
    {
        const uint32_t lightData = Call(ctx, base, scenario_lightmap_get_bsp_data, Load32(levelData + 1788), part);
        return lightData + 304;
    }
    return partData + 736;
})

// Counts how many steps a piece of data (a "tag") is away from another one that it was made from.
//   In:  r3 tag: where to start
//        r4 ancestor: the one to look for
//   Out: r3 = the number of steps, or 7FFFFFFF if it is not one of the parents
// (name unconfirmed)
H3_REPLACE_INT(822AF458, tag_parent_distance, {
    const uint32_t tag = ctx.r3.u32, ancestor = ctx.r4.u32;
    constexpr uint32_t kNever = 0x7FFFFFFF, kEntryBytes = 16;
    // The table {how many, +4 the entries: {a tag, +4 its parent, ..}} is sorted: halve the part to search each time
    const uint32_t table = Load32(kTagTable);
    const auto ParentOf = [&](uint32_t child) -> uint32_t
    {
        uint32_t start = table != 0 ? Load32(table + 4) : 0;
        int32_t size = table != 0 ? int32_t(Load32(table)) : 0;
        while (size != 0)
        {
            const uint32_t middle = start + uint32_t(size >> 1) * kEntryBytes;
            const int32_t difference = int32_t(child - Load32(middle));
            if (difference == 0)
                return Load32(middle + 4);
            if (difference > 0)
            {
                // It lies in the upper half: go on behind the middle
                start = middle + kEntryBytes;
                --size;
            }
            size >>= 1;
        }
        return kNone;
    };
    // Go from each tag to its parent until the wanted one comes
    uint32_t steps = 0;
    for (uint32_t current = tag; current != kNone; current = ParentOf(current))
    {
        if (current == ancestor)
            return steps;
        ++steps;
    }
    return kNever;
})

// The simplest unpacker has got everything: says whether all that was wanted has come.
//   In:  r3 unpacker: {its functions, +4 the place and its size, +12 where it is now, +16 how much is still missing, +20 the secret byte}
//        r4 lastBytes: gets 0 and 0, because there are no bytes that it had kept back
//   Out: r3 = 1 if nothing is missing
// (name unconfirmed)
H3_REPLACE_INT(822AF5F0, copy_unpacker_finish, {
    const uint32_t unpacker = ctx.r3.u32, lastBytes = ctx.r4.u32;
    if (Load32(unpacker + 16) != 0)
        return 0;
    Store32(lastBytes, 0);
    Store32(lastBytes + 4, 0);
    return 1;
})

// Makes the simplest unpacker, for data that was only masked with a secret byte, in the memory that is given. It begins at a multiple of 4.
//   In:  r3 maker: the object that makes unpackers: +40 the secret byte
//        r4 room: the memory; +24 gets the address of the unpacker
// (name unconfirmed)
H3_REPLACE_INT(822AF618, copy_unpacker_construct, {
    const uint32_t maker = ctx.r3.u32, room = ctx.r4.u32;
    const uint32_t secret = Load8(maker + 40);
    const uint32_t rounded = room + 3;
    // {its functions, +4 the place and its size, +12 where it is now, +16 how much is still missing, +20 the secret byte}
    if ((rounded & 0xFFFFFFFC) != 0)
    {
        Store32(rounded & 0xFFFFFFFC, kCopyUnpackerFunctions);
        Store32((rounded & 0xFFFFFFFC) + 4, 0);
        Store32((rounded & 0xFFFFFFFC) + 8, 0);
        Store32((rounded & 0xFFFFFFFC) + 12, 0);
        Store32((rounded & 0xFFFFFFFC) + 16, 0);
        Store8((rounded & 0xFFFFFFFC) + 20, secret);
        Store32(room + 24, rounded & 0xFFFFFFFC);
        return ctx.r3.u32;
    }
    // No memory: no unpacker
    Store32(room + 24, 0);
    return ctx.r3.u32;
})

// Gives the object that makes the simplest unpackers: for data that was only masked with a secret byte. The game's table at 0x82035944
// has such an object for each way in which data in a level's file can be packed: {16 bytes that name the way, this function}.
//   Out: r3 = the object {its functions, .., +8 room for one unpacker, .., +32 the unpacker, or 0, .., +40 the secret byte}
H3_REPLACE_INT(822AF668, copy_unpackers_get, {
    return kCopyUnpackers;
})

// Says whether that object has no unpacker yet.
//   In:  r3 owner: the object: +32 the unpacker
//   Out: r3 = 1 if there is none
H3_REPLACE_INT(822AF678, copy_unpacker_is_missing, {
    const uint32_t owner = ctx.r3.u32;
    return (Load32(owner + 32) == 0 ? 1u : 0u);
})

// Makes the unpacker and gives its address.
//   In:  r3 owner: the object: +8 the room for it, +32 the unpacker
//   Out: r3 = the unpacker
// (name unconfirmed)
H3_REPLACE_INT(822AF688, copy_unpacker_make, {
    const uint32_t owner = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    CallMethod(ctx, base, owner, 16, owner + 8);
    return Load32(owner + 32);
})

// Makes the unpacker, tells it where the unpacked bytes go, and gives its address.
//   In:  r3 owner: the object: +8 the room for it, +32 the unpacker
//        r4 start: the place for the bytes and its size, handed to the unpacker's first function
//   Out: r3 = the unpacker
// (name unconfirmed)
H3_REPLACE_INT(822AF6C8, copy_unpacker_make_and_begin, {
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeStart{ctx.r4.u64};
    const uint32_t owner = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    CallMethod(ctx, base, owner, 16, owner + 8);
    const uint32_t list = Load32(owner + 32);
    CallMethod(ctx, base, list, 0, wholeStart);
    return Load32(owner + 32);
})

// Forgets the unpacker. It has nothing that must be given back.
//   In:  r3 owner: the object: +32 the unpacker
// (name unconfirmed)
H3_REPLACE_INT(822AF730, copy_unpacker_forget, {
    const uint32_t owner = ctx.r3.u32;
    Store32(owner + 32, 0);
    return ctx.r3.u32;
})

// Gives the object that makes unpackers for data that is really packed ("deflate"). See copy_unpackers_get above.
//   Out: r3 = the object {its functions, .., +8 room for one unpacker, .., +39000 the unpacker, or 0}
// (name unconfirmed)
H3_REPLACE_INT(822AFA38, inflate_unpackers_get, {
    return kInflateUnpackers;
})

// Makes the unpacker for packed data, tells it where the unpacked bytes go, and gives its address.
//   In:  r3 owner: the object: +8 the room for it, +39000 the unpacker
//        r4 start: the place for the bytes and its size, handed to the unpacker's first function
//   Out: r3 = the unpacker
// (name unconfirmed)
H3_REPLACE_INT(822AFA48, inflate_unpacker_make_and_begin, {
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeStart{ctx.r4.u64};
    const uint32_t owner = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    CallMethod(ctx, base, owner, 16, owner + 8);
    const uint32_t list = Load32(owner + 39000);
    CallMethod(ctx, base, list, 0, wholeStart);
    return Load32(owner + 39000);
})

// Ends the unpacker for packed data that was made in a piece of memory: its thread of its own (a "fiber") is taken away.
//   In:  r3 room: the memory: +38992 the address of the unpacker, or 0
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822AFAB8, inflate_unpacker_destroy, {
    const uint32_t room = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t unpackerAt = room + 38992, unpacker = Load32(unpackerAt);
    // There is none
    if (unpacker == 0)
        return room;
    // The fiber stands at +6192. It is ended twice, but the second time there is nothing left to do
    const uint32_t fiber = unpacker + 6192;
    Call(ctx, base, fiber_holder_release, fiber);
    const uint32_t last = Call(ctx, base, fiber_holder_release, fiber);
    Store32(unpackerAt, 0);
    return last;
})
