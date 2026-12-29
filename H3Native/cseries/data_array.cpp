// Data arrays: the tables the game keeps almost everything in (docs/ROADMAP.md 6.2).
//
// Actors, objects, effects, sounds: each kind has one table with a fixed number of places. An element is found by its
// handle: the low 16 bits are its place, the high 16 its "salt", a number that is different every time the place is
// used again. When an element is deleted, old handles to it have the wrong salt, so using one gives "not found"
// instead of some other object that took its place.
//
// The array's header (cseries/data_array.h) also has one bit per place that says whether it is in use, the first
// place that might be free, and how many are in use. Names marked "ElDorito" follow that project's research into Halo
// Online, where the code is the same; the others are guesses. H3Native/README.md explains how to read these
// functions.

#include "cseries/data_array.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(821EC740, datum_initialize);
H3_GAME_FUNCTION(8258E5C0, memory_fill);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using cseries::DataElement;
    using cseries::DataIndexActive;
    using cseries::DataNextHandle;
    using cseries::DataNextIndex;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::TlsSlot;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace da = h3::native::cseries::data_array;
    using h3::native::Call;
    using h3::native::GuestFrame;
}

// Finds the element a handle stands for, if it still exists.
//   In:  r3 data array; r4 handle
//   Out: r3 = the element's address; 0 for NONE, or when the element was deleted (another may be there now)
// (ElDorito: DataArrayBase::Get)
H3_REPLACE_INT(820AC7C0, datum_try_and_get, {
    // All the work is in DatumTryAndGet (cseries/data_array.h)
    return cseries::DatumTryAndGet(ctx.r3.u32, ctx.r4.u32);
})

// Finds the next element in use.
//   In:  r3 data array; r4 where to start looking (that index counts too)
//   Out: r3 = its index, or -1 when there are no more
// (ElDorito: DataArray_GetNextIndex)
H3_REPLACE_INT(821EC7B0, data_next_index, {
    return uint32_t(DataNextIndex(ctx.r3.u32, ctx.r4.s32));
})

// Finds an object by its handle, if it still exists and is one of the kinds wanted.
//   In:  r3 object handle; r4 the kinds, one bit per object type (4099 is every unit, for example)
//   Out: r3 = the object's data, or 0
// (name unconfirmed)
H3_REPLACE_INT(820AC748, object_try_and_get_and_verify_type, {
    // Look the handle up in the table of all objects. That gives the object's small header, or 0
    const uint32_t array = TlsSlot(ctx, objects::kTlsObjects);
    const uint32_t header = cseries::DatumTryAndGet(array, ctx.r3.u32);
    if (header == 0)
        return 0;
    // The header's byte 3 is the object's type. Turn it into a single bit and see if the caller wants that kind
    if ((ShiftBit(Load8(header + 3)) & ctx.r4.u32) == 0)
        return 0;
    // The header knows where the object's real data is
    return Load32(header + 12);
})

namespace
{
    // An iterator (12 bytes): +0 the data array, +4 the handle of the element where it is, +8 its place. At the end it has no
    // element and a place behind the last one, so that it stays there
    uint32_t IteratorEnd(uint32_t iterator, uint32_t array)
    {
        Store32(iterator + 4, kNone);
        Store32(iterator + 8, Load32(array + da::kMaximumCount));
        return 0;
    }

    // Moves an iterator to an element and gives that element's address. A handle has the salt (the first two bytes of the element) on
    // top, the place below
    uint32_t IteratorAt(uint32_t iterator, uint32_t array, uint32_t index)
    {
        const uint32_t element = DataElement(array, index);
        Store32(iterator + 8, index);
        Store32(iterator + 4, uint32_t(Load16(element)) << 16 | index);
        return element;
    }

    // Every place has one bit that says "in use", 32 in a word
    void SetInUse(uint32_t array, uint32_t index, bool isInUse)
    {
        const uint32_t word = Load32(array + da::kActiveBits) + uint32_t(int32_t(index) >> 5) * 4, bit = 1u << (index & 31);
        Store32(word, isInUse ? Load32(word) | bit : Load32(word) & ~bit);
    }

    // Makes an element ready for use: all zero, with a new salt. The array counts the salts up. After 65535 it goes on at 32768 and not
    // at 0, because the salt 0 means "this place is empty"
    void InitializeElement(PPCContext& ctx, uint8_t* base, uint32_t array, uint32_t element)
    {
        Call(ctx, base, memory_fill, element, 0, Load32(array + da::kElementBytes));
        if (Load16(array + da::kNextSalt) == 0xFFFF)
            Store16(array + da::kNextSalt, 0x8000);
        Store16(element, Load16(array + da::kNextSalt));
        Store16(array + da::kNextSalt, Load16(array + da::kNextSalt) + 1);
    }
}

// Moves on to the next element in use. Loops over a whole data array call this until it gives 0.
//   In:  r3 iterator {+0 data array, +4 handle, +8 place}; starts with -1 in both
//   Out: r3 = the element's address, or 0 at the end; the iterator now has its handle and place
// (ElDorito: DataIteratorBase::Next)
H3_REPLACE_INT(82084740, data_iterator_next, {
    const uint32_t iterator = ctx.r3.u32;
    // Look for the next place in use, starting one past the last one
    const uint32_t array = Load32(iterator);
    const int32_t index = DataNextIndex(array, int32_t(Load32(iterator + 8) + 1));
    return index == -1 ? IteratorEnd(iterator, array) : IteratorAt(iterator, array, uint32_t(index));
})

// Like data_iterator_next, but skips elements whose flags aren't the ones wanted.
//   In:  r3 iterator; r4 where in the element the flags are; r5 which flags matter; r6 what they must be (of both only the lowest byte counts)
//   Out: as data_iterator_next
// (name unconfirmed)
H3_REPLACE_INT(820D61B0, data_iterator_next_with_flags, {
    const uint32_t iterator = ctx.r3.u32, offset = ctx.r4.u32, mask = ctx.r5.u32, wanted = ctx.r6.u32;
    const uint32_t array = Load32(iterator);
    int32_t index = int32_t(Load32(iterator + 8) + 1);
    if (index >= 0)
    {
        // Go up to the first place that was never used
        for (const int32_t end = int32_t(Load32(array + da::kFirstUnallocated)); index < end; index++)
        {
            // The place has to be in use, and its flags have to be the wanted ones
            if (DataIndexActive(array, index) && (Load8(DataElement(array, uint32_t(index)) + offset) & mask & 0xFF) == (wanted & 0xFF))
                return IteratorAt(iterator, array, uint32_t(index));
        }
    }
    return IteratorEnd(iterator, array);
})

// Deletes an element, so that its place can be used again.
//   In:  r3 data array; r4 handle
//   Out: its salt becomes 0, so old handles to it no longer work; r3 is a leftover
// (ElDorito: DataArrayBase::Delete)
H3_REPLACE_INT(82085528, datum_delete, {
    const uint32_t array = ctx.r3.u32, handle = ctx.r4.u32;
    constexpr uint32_t kFillWhenDeleted = 8, kFill = 0xBA;
    GuestFrame frame(ctx, base, 32);
    const uint32_t index = handle & 0xFFFF, size = Load32(array + da::kElementBytes);
    uint32_t element = DataElement(array, index), left = array;
    // Some arrays fill the place with a certain byte: who still reads the element then gets nonsense, which shows the mistake
    if ((Load16(array + da::kFlags) & kFillWhenDeleted) != 0)
        left = Call(ctx, base, memory_fill, element, kFill, size);
    SetInUse(array, index, false);
    Store16(element, 0);
    // datum_new starts looking at "next index", so move that down if this free place comes earlier
    if (int32_t(index) < int32_t(Load32(array + da::kNextIndex)))
        Store32(array + da::kNextIndex, index);
    // "First unallocated" is one past the last place in use. If that was the last one, go down over every empty place (salt 0) until
    // one is in use, or the start is reached
    if (index + 1 == Load32(array + da::kFirstUnallocated))
    {
        do
        {
            Store32(array + da::kFirstUnallocated, Load32(array + da::kFirstUnallocated) - 1);
            element -= Load32(array + da::kElementBytes);
        } while (int32_t(Load32(array + da::kFirstUnallocated)) > 0 && Load16(element) == 0);
    }
    // One element less
    Store32(array + da::kActualCount, Load32(array + da::kActualCount) - 1);
    return left;
})

// Makes an element ready for use: all zero, with a new salt.
//   In:  r3 data array; r4 the element's address
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(821EC740, datum_initialize, {
    const uint32_t array = ctx.r3.u32, element = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    InitializeElement(ctx, base, array, element);
    return element;
})

// Creates an element at a chosen place, with a chosen handle. Lets every console in a network game use the same handle for
// the same thing.
//   In:  r3 data array; r4 the handle to give it
//   Out: r3 = the handle, or NONE when the place is taken or doesn't exist
// (name unconfirmed)
H3_REPLACE_INT(821018A0, datum_new_at_index, {
    const uint32_t array = ctx.r3.u32, handle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The low 16 bits of the handle are the place it wants. A salt that isn't 0 means that it is taken
    const uint32_t index = handle & 0xFFFF;
    if (int32_t(index) >= int32_t(Load32(array + da::kMaximumCount)) || Load16(DataElement(array, index)) != 0)
        return kNone;
    SetInUse(array, index, true);
    Store32(array + da::kActualCount, Load32(array + da::kActualCount) + 1);
    // "First unallocated" has to stay one past the last place in use
    if (int32_t(index) >= int32_t(Load32(array + da::kFirstUnallocated)))
        Store32(array + da::kFirstUnallocated, index + 1);
    // Clear the element and give it the salt from the handle, so the handle works
    const uint32_t element = DataElement(array, index);
    Call(ctx, base, datum_initialize, array, element);
    Store16(element, handle >> 16);
    return handle;
})

// Gets a data array ready after the game state was loaded, and puts its address in its game state slot. The array stores
// where its two parts are as distances from its start; this turns them into addresses.
//   In:  r3 the slot's address; r4 data array, or 0
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(821EC830, data_array_connect, {
    const uint32_t slot = ctx.r3.u32, array = ctx.r4.u32;
    // First the elements, then the bits. A distance of 0 means that there is none
    constexpr uint32_t kParts[][2] = {{da::kElementsOffset, da::kElements}, {da::kActiveBitsOffset, da::kActiveBits}};
    for (const auto& [distance, address] : kParts)
    {
        if (array != 0)
            Store32(array + address, Load32(array + distance) != 0 ? array + Load32(array + distance) : 0);
    }
    Store32(slot, array);
    return slot;
})

// Creates an element in the first free place.
//   In:  r3 data array
//   Out: r3 = its handle, or NONE when the array is full. The element is all zero except for its salt
// (ElDorito: Datum_New)
H3_REPLACE_INT(820AAE70, datum_new, {
    const uint32_t array = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Look for a hole from "next index" (no free place comes before it) up to the last place that was ever used
    const int32_t first = int32_t(Load32(array + da::kFirstUnallocated));
    int32_t index = int32_t(Load32(array + da::kNextIndex));
    while (index < first && DataIndexActive(array, index))
        index++;
    // No holes: use the place after the last one, if the array has room for it
    if (index >= first || index == -1)
    {
        if (first >= int32_t(Load32(array + da::kMaximumCount)) || first == -1)
            return kNone;
        index = first;
    }
    const uint32_t element = DataElement(array, uint32_t(index));
    SetInUse(array, uint32_t(index), true);
    // The next search can start after this place, and there is one element more
    Store32(array + da::kNextIndex, uint32_t(index) + 1);
    Store32(array + da::kActualCount, Load32(array + da::kActualCount) + 1);
    if (int32_t(Load32(array + da::kFirstUnallocated)) <= index)
        Store32(array + da::kFirstUnallocated, uint32_t(index) + 1);
    // Clear the element and give it a new salt. Salt and place together are its handle
    InitializeElement(ctx, base, array, element);
    return uint32_t(Load16(element)) << 16 | uint32_t(index);
})

// Gives the handle of the next element in use.
//   In:  r3 data array; r4 where to start: a handle or index, which doesn't count itself (NONE to begin)
//   Out: r3 = the handle, or NONE when there are no more
// (name unconfirmed)
H3_REPLACE_INT(820D04C8, data_next_handle, {
    return cseries::DataNextHandle(ctx.r3.u32, ctx.r4.u32);
})

// Goes through the script threads, one each call.
//   In:  r3 where the next thread's handle is kept
//   Out: r3 = that handle, or NONE at the end or while scripts are off; the place now has the one after it
// (name unconfirmed)
H3_REPLACE_INT(820D45D0, hs_thread_array_cursor_next, {
    const uint32_t cursor = ctx.r3.u32;
    // Scripts are switched off, or the last call gave the last thread
    if (Load8(TlsSlot(ctx, tls::kScriptRuntime)) == 0 || Load32(cursor) == kNone)
        return kNone;
    // Already look up the next one. That way the caller may delete the thread it gets now
    const uint32_t thread = Load32(cursor);
    Store32(cursor, DataNextHandle(TlsSlot(ctx, tls::kScriptThreads), thread));
    return thread;
})
