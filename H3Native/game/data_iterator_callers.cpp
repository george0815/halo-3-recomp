// Functions that go through one of the game's lists: all players, all objects, all sounds... and do or look for something.
//
// Such a loop needs a cursor (an "iterator"): a small record on the stack that says which list it is and where in it one
// is. Each step asks for the next element, and gets 0 at the end.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/countdown_bytes.h"
#include "game/game_state_layout.h"
#include "game/network_notify.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82098818);  // game_has_several_coop_players: more than one player in a campaign game

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kMaxSteps = 0x100000;
    constexpr uint32_t kPlaybackKind = 320;  // game globals: the options' s16 +304

    constexpr uint32_t kCountedArray = 0x827E364C;  // an array of what is counted, 28 bytes each
    constexpr uint32_t kSoundArray = 0x827E3650;  // the sounds that play, 292 bytes each
    constexpr uint32_t kPendingArray = 0x827E3654;  // the sounds that wait, 20 bytes each
    constexpr uint64_t kLis827E = 0xFFFFFFFF827E0000ull;
    constexpr uint32_t kTimeStampBundleImport = 0x82000630;  // where the system keeps its clock: at +16 of it, the time in milliseconds
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kPendingCounts = 0x8313E5A4;  // how many wait; three of them, 2408 bytes apart
    constexpr uint32_t kDeadline = 0x8319A3E8;  // when to note it again, in milliseconds
    constexpr uint32_t kDefaultPlacement = 0x827832DC;  // what is taken when there is none
    constexpr uint32_t kSessionStarted = 0x8295E5B2;  // whether it has begun
    constexpr uint32_t kSessionStartTime = 0x8295E5B4;  // when it began, in milliseconds
    constexpr uint32_t kSessionEndTick = 0x8295E5B8;  // its last tick
    constexpr uint32_t kSessionPaused = 0x8294E3F0;  // whether the film is paused
    constexpr uint32_t kSessionTick = 0x8294E3AC;  // the tick we are at

    // The prologue's stores: rN .. r31 at -8 x (33 - N), LR at -8, the back chain (first = 32: LR only). Returns the
    // frame.
    uint32_t PushFrame(StoreOverlay& memory, const PPCContext& ctx, int first, uint32_t bytes)
    {
        const PPCRegister* registers[] = { &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        uint32_t sp = ctx.r1.u32;
        for (int n = first; n <= 31; n++)
            cseries::StoreRegister(memory, sp - 8 * uint32_t(33 - n), registers[n - 23]->u64);
        memory.Store32(sp - 8, uint32_t(ctx.lr));
        memory.Store32(sp - bytes, sp);
        return sp - bytes;
    }

    // The address of something on the console's stack, the way a console register holds it: registers have 64 bits,
    // and the upper half stays what it is in the stack register
    uint64_t FrameRegister(const PPCContext& ctx, uint32_t address) { return (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | address; }

    // A {array, NONE, NONE} iterator in the frame, stored as the originals do.
    void StartIterator(StoreOverlay& memory, uint32_t iterator, uint32_t array)
    {
        // Nowhere yet: before the first element
        memory.Store32(iterator + 8, kNone);
        memory.Store32(iterator + 4, kNone);
        memory.Store32(iterator + 0, array);
    }

    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset);
        return memory.Load32(headers + ((object << 4) & 0x000FFFF0) + 12);
    }

    // An object's data, if the object still exists and is of one of the types in "mask"; or else 0
    uint32_t ObjectTryAndGet(const PPCContext& ctx, uint32_t object, uint32_t mask)
    {
        // Does it still exist, and is it one of the types that are wanted (one bit each)?
        uint32_t header = cseries::DatumTryAndGet(objects::TlsSlot(ctx, tls::kObjects), object);
        if (header == 0 || (objects::ShiftBit(objects::Load8(header + 3)) & mask) == 0)
            return 0;
        return objects::Load32(header + 12);
    }

    // Whether a multiplayer game runs that all consoles work out themselves
    bool GameOption304Active(const PPCContext& ctx)
    {
        // Is a game going on, and does it record a film or play one?
        uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
        if (globals == 0 || (objects::Load8(globals) == 0 && objects::Load8(globals + 1) == 0))
            return false;
        return objects::Load16(globals + kPlaybackKind) != 0;
    }

    uint32_t Milliseconds() { return objects::Load32(objects::Load32(kTimeStampBundleImport) + 16); }

    // On to the next element that doesn't have a certain flag. The original calls a function for this, which
    // leaves some registers on the stack; so do we. 0 at the end
    std::optional<uint32_t> NextSkippingFlag2Call(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint64_t r30,
        uint64_t r31, uint32_t record)
    {
        uint64_t recordRegister = FrameRegister(ctx, record);
        memory.Store32(sp - 8, lr);
        // The original leaves its registers on the stack; so do we
        cseries::StoreRegister(memory, sp - 24, r30);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(sp - 112, sp);
        uint32_t nested = 0x820A7994;
        // On to the next element, until one fits
        for (uint32_t steps = 0; steps < kMaxSteps; steps++)
        {
            std::optional<uint32_t> next =
                cseries::DataIteratorNextCall(memory, sp - 112, nested, recordRegister + 4, recordRegister, recordRegister + 4);
            if (!next)
                return std::nullopt;
            memory.Store32(record, *next);
            // Flag 2: a player who has left the game. Go on to the next one
            if (*next == 0 || (memory.Load32(*next + 4) & 2) == 0)
                return next;
            nested = 0x820A79BC;
        }
        return std::nullopt;
    }

    // On to the next object. The cursor says which types and flags are wanted, and which one is next
    bool ObjectIteratorNext(StoreOverlay& memory, const PPCContext& ctx, uint32_t iterator)
    {
        uint32_t array = objects::TlsSlot(ctx, tls::kObjects);
        // From where it was to the end of the list
        int32_t index = int32_t(memory.Load32(iterator + 16)), end = int32_t(memory.Load32(array + 56));
        uint32_t header = memory.Load32(array + kDataOffset) + (uint32_t(index) << 4), found = 0;
        for (; index < end && found == 0; header += 16)
        {
            // A salt of 0 is a free place. Else all wanted flags have to be there, and the type has to be one of the
            // wanted ones
            int32_t salt = int16_t(memory.Load16(header));
            uint32_t handle = (uint32_t(salt) << 16) | uint32_t(index);
            index++;
            // Empty, without the wanted flags, or of another type: on to the next one
            uint32_t flags = memory.Load32(iterator + 8);
            if (salt == 0 || (memory.Load8(header + 2) & flags) != flags ||
                (objects::ShiftBit(memory.Load8(header + 3)) & memory.Load32(iterator + 4)) == 0)
                continue;
            // Found: remember where to go on, and give out the object
            found = memory.Load32(header + 12);
            memory.Store32(iterator + 20, handle);
            break;
        }
        memory.Store32(iterator + 16, uint32_t(index));
        memory.Store32(iterator, found);
        return found != 0;
    }

    // The object iterator's fields as its callers set them up (+24 a
    // 0x86868686 guard).
    void StartObjectIterator(StoreOverlay& memory, uint32_t iterator, uint32_t mask, uint32_t flags)
    {
        memory.Store32(iterator + 0, 0);
        // A mark by which the original could notice that the cursor was overwritten
        memory.Store32(iterator + 24, 0x86868686);
        memory.Store32(iterator + 8, flags);
        memory.Store32(iterator + 12, 0);
        memory.Store32(iterator + 16, 0);
        memory.Store32(iterator + 20, kNone);
        memory.Store32(iterator + 4, mask);
    }
}

// Goes on to the next element that has something at +40: to the next player with a body.
//   In:  r3 cursor {the element, then the iterator}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(821DAD90, iterator_next_skipping_unowned, {
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32, frame = PushFrame(memory, ctx, 30, 112), lr = 0x821DADB4;
    // The iterator comes right after the element's address
    uint64_t r31 = ctx.r3.u64, r30 = ctx.r3.u64 + 4;
    // A longer list can't be right (it may go round in a circle)
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> element = cseries::DataIteratorNextCall(memory, frame, lr, r30, r31, r30);
        if (!element)
            return std::nullopt;
        memory.Store32(record, *element);
        // The end of the list
        if (*element == 0)
            return 0;
        // This one has something there: done. Otherwise look at the next one
        if (memory.Load32(memory.Load32(record) + 40) != kNone)
            return 1;
        lr = 0x821DADD8;
    }
    return std::nullopt;
})

// Finds a player's unit that is about to leave the area where it is allowed to be, or the like (flag 8 of its
// state).
//   In:  r3 where to put the unit
//   Out: r3 = 1 or 0
// (name unconfirmed: what the flag means isn't known)
H3_REPLACE_STORES(821D9DF8, players_find_flagged_unit, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 128), iterator = frame + 84;
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    // In the campaign this can be turned off
    uint32_t options = memory.Load32(globals + 16) == 1 ? memory.Load32(globals + 340) : 0;
    if (((options >> 1) & 1) != 0)
        return 0;
    // Go over all players, one after another
    StartIterator(memory, iterator, objects::TlsSlot(ctx, tls::kPlayers));
    uint64_t found = 0, r31 = objects::Load32(ctx.r13.u32);
    uint32_t lr = 0x821D9E5C;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        // The next player; at the end give what was found so far
        std::optional<uint32_t> player = cseries::DataIteratorNextCall(memory, frame, lr, found, r31, FrameRegister(ctx, iterator));
        if (!player)
            return std::nullopt;
        memory.Store32(frame + 80, *player);
        if (*player == 0)
            return uint32_t(found);
        uint32_t unit = memory.Load32(*player + 40);
        // The last one that is found stays
        if (unit != kNone && ((memory.Load32(ObjectData(memory, ctx, unit) + 276) >> 3) & 1) != 0)
        {
            found = 1;
            memory.Store32(ctx.r3.u32, unit);
        }
        lr = 0x821D9EAC;
    }
    return std::nullopt;
})

// Goes on to the next part of a tag's data (a "resource") that isn't loaded.
//   In:  r3 cursor {+0 the list, +68 element, +72 iterator, +84 at the end, +96 also those nobody has asked for}
//   Out: r3 = element, 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(822ABF40, pool_walk_next_unloaded, {
    StoreOverlay memory(stores);
    uint32_t walk = ctx.r3.u32, frame = PushFrame(memory, ctx, 28, 128), element = walk;
    if (memory.Load8(walk + 84) != 0)
        // The walk had already reached the end
        return walk;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> next =
            cseries::DataIteratorNextCall(memory, frame, 0x822ABF70, ctx.r3.u64 + 68, ctx.r3.u64, ctx.r3.u64 + 72);
        if (!next)
            return std::nullopt;
        // Remember where we are. With nothing left, the walk is over
        element = *next;
        memory.Store32(walk + 68, element);
        if (element == 0)
            memory.Store8(walk + 84, 1);
        else
        {
            // 20 bytes each: +3 how far it is loaded, +6 how much it is wanted
            uint32_t entry = memory.Load32(memory.Load32(walk) + kDataOffset) + (memory.Load32(walk + 76) & 0xFFFF) * 20;
            bool idle = memory.Load16(entry + 6) == 0 && (memory.Load8(entry + 2) & 8) != 0;
            if (!(memory.Load8(walk + 96) == 0 && idle) && memory.Load8(entry + 3) < 2 && (memory.Load16(entry + 6) == 2 || idle))
                return element;
        }
        if (memory.Load8(walk + 84) != 0)
            return element;
    }
    return std::nullopt;
})

// Marks all resources that are needed as "to be loaded", unless they are already on their way.
//   In:  r3 cache {+8 the list}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_STORES(822AE030, cache_elements_mark_used, {
    StoreOverlay memory(stores);
    uint32_t cache = ctx.r3.u32, frame = PushFrame(memory, ctx, 30, 128), iterator = frame + 84;
    // Set up a cursor over all elements, on the stack
    memory.Store32(iterator, memory.Load32(cache + 8));
    memory.Store32(iterator + 8, kNone);
    memory.Store32(iterator + 4, kNone);
    uint32_t lr = 0x822AE064;
    uint64_t r30 = ctx.r30.u64;
    // Go over all elements
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> next = cseries::DataIteratorNextCall(memory, frame, lr, r30, ctx.r3.u64, FrameRegister(ctx, iterator));
        if (!next)
            return std::nullopt;
        memory.Store32(frame + 80, *next);
        if (*next == 0)
            return 0;
        // The low half of a handle says which place in the array it is
        uint32_t handle = memory.Load32(iterator + 4);
        uint32_t element = ((handle << 3) & 0x0007FFF8) + memory.Load32(memory.Load32(cache + 8) + kDataOffset);
        // Is it wanted? The highest bit of a handle is set for those that belong to the level itself
        uint8_t flags = memory.Load8(element + 2);
        if (((flags & 2) != 0 || (int32_t(handle) >= 0 && (flags & 8) != 0)) && memory.Load8(element + 3) == 0)
            memory.Store8(element + 3, 1);
        lr = 0x822AE0E8;
        r30 = 1;
    }
    return std::nullopt;
})

// Throws away all notes that a sound is needed, and lets go of the sounds.
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_STORES(821F9F28, pending_sounds_release_all, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 27, 144), iterator = frame + 84, lr = 0x821F9F54;
    // Go over all the sounds that wait
    StartIterator(memory, iterator, memory.Load32(kPendingArray));
    uint64_t r31 = ctx.r31.u64;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        std::optional<uint32_t> next = cseries::DataIteratorNextCall(memory, frame, lr, kLis827E, r31, FrameRegister(ctx, iterator));
        if (!next)
            return std::nullopt;
        memory.Store32(frame + 80, *next);
        if (*next == 0)
            return 0;
        // The low half of a handle says which place in the array it is (20 bytes each)
        uint32_t handle = memory.Load32(iterator + 4);
        uint32_t element = memory.Load32(memory.Load32(kPendingArray) + kDataOffset) + (handle & 0xFFFF) * 20;
        r31 = element;
        uint32_t counted = memory.Load32(element + 8);
        // Its sound counts by how many it is used (the upper six bits)
        if (counted != kNone)
        {
            uint32_t entry = memory.Load32(memory.Load32(kCountedArray) + kDataOffset) + (counted & 0xFFFF) * 28;
            uint8_t uses = memory.Load8(entry + 2);
            uses = uint8_t((((uses >> 2) - 1) << 2) | (uses & 3));
            memory.Store8(entry + 2, uses);
            // Nobody needs it any more
            if ((uses & 0xFC) == 0)
                memory.Store8(entry + 3, uint8_t(memory.Load8(entry + 3) & 0xFD));
            if ((memory.Load8(entry + 2) & 0xFC) == 0 &&
                !cseries::DatumDeleteCall(memory, frame, 0x821F9FEC, kLis827E, kLis827E, r31, memory.Load32(kCountedArray), counted))
                return std::nullopt;
            memory.Store32(element + 8, kNone);
        }
        if (!cseries::DatumDeleteCall(memory, frame, 0x821F9FFC, kLis827E, kLis827E, r31, memory.Load32(kPendingArray), handle))
            return std::nullopt;
        lr = 0x821FA004;
    }
    return std::nullopt;
})

// Ends something that a character says.
//   In:  r3 vocalization
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82523D68, vocalization_delete, {
    StoreOverlay memory(stores);
    uint32_t handle = ctx.r3.u32, array = objects::TlsSlot(ctx, 252);
    uint32_t object = memory.Load32(memory.Load32(array + kDataOffset) + (handle & 0xFFFF) * 92 + 4);
    // The one who speaks has to forget it
    if (object != kNone)
    {
        uint32_t data = ObjectData(memory, ctx, object);
        uint32_t block = data + uint32_t(int32_t(int16_t(memory.Load16(data + 1022))));
        if (memory.Load32(block + 20) == handle)
            memory.Store32(block + 20, kNone);
    }
    // Free its entry in the table
    if (!cseries::DatumDeleteCall(memory, ctx.r1.u32, uint32_t(ctx.lr), ctx.r29.u64, ctx.r30.u64, ctx.r31.u64, array, handle))
        return std::nullopt;
    return array;
})

// Whether something has been waiting for more than half a second: loading from the disc, for example.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(8208DB10, pending_count_timed_out, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 29, 112);
    // Three places count what is waiting
    bool any = memory.Load32(kPendingCounts) != 0 || memory.Load32(kPendingCounts + 2408) != 0 ||
        memory.Load32(kPendingCounts + 4816) != 0;
    if (!any)
    {
        memory.Store8(kPendingCounts + 7224, 0);
        return 0;
    }
    // It has just begun: note the time
    if (memory.Load8(kPendingCounts + 7224) == 0)
        memory.Store32(kPendingCounts + 7228, Milliseconds());
    uint32_t start = memory.Load32(kPendingCounts + 7228);
    memory.Store8(kPendingCounts + 7224, 1);
    return Milliseconds() > start + 500 ? 1 : 0;
})

// Turns an object's "persistent" flag on or off: the game shouldn't clear away such an object to make room.
//   In:  r3 unit; r4 1 on, 0 off
//   Out: r3 is what the original leaves there
// (name from the script function object_set_persistent, which calls it)
H3_REPLACE_STORES(820FC7C8, object_set_persistent, {
    StoreOverlay memory(stores);
    // What the original leaves on the stack
    PushFrame(memory, ctx, 32, 96);
    if (ctx.r3.u32 == kNone)
        return kNone;
    // Is it still there?
    uint32_t data = ObjectTryAndGet(ctx, ctx.r3.u32, kNone);
    if (data == 0)
        return 0;
    // Change only this flag
    uint8_t flags = memory.Load8(data + 282);
    memory.Store8(data + 282, (ctx.r4.u32 & 0xFF) != 0 ? uint8_t(flags | 1) : uint8_t(flags & ~1));
    return data;
})

// Finds the entry for a number in a table: which function has to deal with it.
//   In:  r3 number; r4 table {number, function, two more}, 0xFFFF at the end; r5 where to put whether it was found;
//        r6 and r7 where to put the two others, or 0
//   Out: r3 = the function; that of the first entry when there is none
// (name unconfirmed)
H3_REPLACE_STORES(821AC628, keyed_handler_find, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 25, 144);
    uint32_t table = ctx.r4.u32, key = ctx.r3.u32 & 0xFFFF, entry = 0;
    // Go through the table
    for (uint32_t i = 0; memory.Load16(table + i * 16) != 0xFFFF; i++)
    {
        if (i == 0x10000)
            return std::nullopt;
        if (memory.Load16(table + i * 16) == key)
        {
            entry = table + i * 16;
            break;
        }
    }
    uint32_t result = memory.Load32((entry != 0 ? entry : table) + 4);
    uint32_t second = entry != 0 ? memory.Load32(entry + 8) : 0, third = entry != 0 ? memory.Load32(entry + 12) : 0;
    // An unknown number: note that it was seen, once a minute at most
    if (entry == 0 && key != 0 && Milliseconds() > memory.Load32(kDeadline))
        memory.Store32(kDeadline, Milliseconds() + 60000);
    memory.Store8(ctx.r5.u32, entry != 0 ? 1 : 0);
    if (ctx.r6.u32 != 0)
        memory.Store32(ctx.r6.u32, second);
    if (ctx.r7.u32 != 0)
        memory.Store32(ctx.r7.u32, third);
    return result;
})

// Gives of what an object mostly consists (metal, flesh...): for sounds and dust when it falls.
//   In:  r3 where to put it; r4 object
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8225E1F8, object_get_main_material_type, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 29, 112);
    uint32_t out = ctx.r3.u32, object = ctx.r4.u32;
    uint16_t standard = memory.Load16(kDefaultPlacement);
    memory.Store16(out, standard);
    uint32_t data = ObjectData(memory, ctx, object);
    uint32_t definition = objects::RawTagAddress(memory.Load32(data));
    // A biped can have one for when it lives and one for when it is dead
    if (ObjectTryAndGet(ctx, object, 1) != 0)
        memory.Store16(out, memory.Load16(definition + ((memory.Load32(data + 276) & 4) != 0 ? 938 : 936)));
    if (memory.Load16(out) != standard)
        return out;
    // Otherwise the first one its model has
    uint32_t index = memory.Load32(definition + 64);
    if (index == kNone)
        return out;
    uint32_t tag = objects::RawTagAddress(index);
    if (memory.Load32(tag + 136) != 0)
        memory.Store16(out, memory.Load16(memory.Load32(tag + 140) + 222));
    return out;
})

// Gives an actor's unit a place in the list of those whom scripts make more or less visible.
//   In:  r3 actor; r4 passed on
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(824FF158, ai_unit_slot_add, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 32, 96);
    uint32_t actors = objects::TlsSlot(ctx, tls::kActors), globals = objects::TlsSlot(ctx, tls::kAiGlobals);
    uint32_t actor = memory.Load32(actors + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * 2700;
    uint32_t slot = 0;
    // There are eight places
    while (slot < 8 && memory.Load32(globals + slot * 16 + 1020) != kNone)
        slot++;
    // All eight are in use
    if (slot == 8)
        return actors;
    // Fill the free place: whom it is about, what the caller gave, and its counters at 0
    uint32_t at = globals + slot * 16;
    memory.Store16(at + 1028, 0);
    memory.Store32(at + 1020, memory.Load32(actor + 20));
    memory.Store32(at + 1024, ctx.r4.u32);
    memory.Store32(at + 1032, FloatRegisterBits(memory.Load32(kRealZero)));
    memory.Store16(at + 1030, 0);
    // Whom is it about? Somebody without a body needs nothing more
    uint32_t unit = memory.Load32(actor + 20);
    if (unit == kNone)
        return kNone;
    uint32_t data = ObjectTryAndGet(ctx, unit, kNone);
    if (data != 0)
        // Mark the unit: it is in the list
        memory.Store8(data + 282, uint8_t(memory.Load8(data + 282) | 1));
    return data;
})

// Lets a player's screen show for a moment that something was done (a vote, for example), with full strength.
//   In:  r3 which player; r4 who, or NONE
//   Out: r3 = 1 while a film plays, else 0
// (name unconfirmed)
H3_REPLACE_STORES(82277890, engine_player_marker_set, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 32, 96);
    if (GameOption304Active(ctx))
        return 1;
    uint32_t player = ctx.r3.u32;
    // Only when the player sees through their own eyes
    if ((objects::ShiftBit(memory.Load32(objects::TlsSlot(ctx, 268) + player * 12 + 1412)) & 3) == 0 || ctx.r4.u32 == kNone)
        return 0;
    uint32_t engine = objects::TlsSlot(ctx, tls::kGameEngineGlobals), mask = engine + 65536 - 1632;
    // How strong, and one bit for who
    memory.Store32((player + 15972) * 4 + engine, FloatRegisterBits(memory.Load32(kRealOne)));
    memory.Store8(mask, uint8_t(objects::ShiftBit(player) | memory.Load8(mask)));
    return 0;
})

// Goes on to the next sound that has something special (flag 0x20), and tells about it.
//   In:  r3 cursor; r4 where to put it (20 bytes)
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(821F7F60, sound_iterator_next_marked, {
    StoreOverlay memory(stores);
    uint32_t cursor = ctx.r3.u32, out = ctx.r4.u32, frame = PushFrame(memory, ctx, 27, 128);
    // Look at one sound after the other. A longer list can't be right (it may go round in a circle)
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        uint32_t array = memory.Load32(kSoundArray);
        cseries::StoreRegister(memory, frame - 8, array);
        // The next one that is in use, after the one that the cursor is at
        uint32_t handle = cseries::DataNextHandle(array, memory.Load32(cursor));
        memory.Store32(cursor, handle);
        if (handle == kNone)
            return 0;
        // Where its data is: 292 bytes for each sound
        uint32_t element = memory.Load32(array + kDataOffset) + (handle & 0xFFFF) * 292;
        // Nothing special about this one: go on
        if ((memory.Load8(element + 92) & 0x20) == 0)
            continue;
        // Tell the caller about it
        int8_t kind = int8_t(memory.Load8(element + 94));
        uint8_t flag = memory.Load8(element + 92) & 1;
        // A number, three values, and one flag
        memory.Store32(out + 8, FloatRegisterBits(memory.Load32(element + 20)));
        uint32_t first = memory.Load32(element + 4), third = memory.Load32(element + 8);
        memory.Store32(out + 0, first);
        memory.Store32(out + 4, uint32_t(int32_t(kind)));
        memory.Store32(out + 12, third);
        memory.Store8(out + 16, flag);
        return 1;
    }
    return std::nullopt;
})

// Empties what all machines (doors, lifts) know about the ways that lead through them, before it is worked out
// again.
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_STORES(821BE940, objects_zone_entries_reset, {
    StoreOverlay memory(stores);
    uint32_t iterator = PushFrame(memory, ctx, 28, 160) + 80;
    // 128 is the bit of type 7: machines
    StartObjectIterator(memory, iterator, 128, 0);
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        // Take one after the other, until there is none left
        if (!ObjectIteratorNext(memory, ctx, iterator))
            return 0;
        uint32_t data = ObjectData(memory, ctx, memory.Load32(iterator + 20));
        // No first entry, none in all, and no last one
        memory.Store16(data + 562, 0xFFFF);
        memory.Store16(data + 564, 0);
        memory.Store16(data + 566, 0xFFFF);
    }
    // So many machines can't be right: let the original function handle it
    return std::nullopt;
})

// Finds an object with something at +354 among weapons and equipment, in the active part of the level.
//   In:  r3 where to put it
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(8235C388, item_find_with_count_354, {
    StoreOverlay memory(stores);
    uint32_t iterator = PushFrame(memory, ctx, 30, 144) + 80;
    // 12 is the bits of types 2 and 3
    StartObjectIterator(memory, iterator, 12, 1);
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        // Take one after the other, until there is none left
        if (!ObjectIteratorNext(memory, ctx, iterator))
            return 0;
        if (int16_t(memory.Load16(memory.Load32(iterator) + 354)) <= 0)
            continue;
        memory.Store32(ctx.r3.u32, memory.Load32(iterator + 20));
        return 1;
    }
    // So many things can't be right: let the original function handle it
    return std::nullopt;
})

// Notes that no player is new any more: all have got everything about the game (see any_player_is_new).
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_STORES(820A86B0, players_note_none_is_new, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 32, 112), record = frame + 80;
    // Go through all players, from the first one on
    StartIterator(memory, record + 4, objects::TlsSlot(ctx, tls::kPlayers));
    uint32_t lr = 0x820A86E0;
    // A longer list can't be right (it may go round in a circle)
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        // The next one who is in the game. No value: let the original function handle it
        std::optional<uint32_t> element = NextSkippingFlag2Call(memory, ctx, frame, lr, ctx.r30.u64, ctx.r31.u64, record);
        if (!element)
            return std::nullopt;
        if (*element == 0)
            return 0;
        // Only store when there is something to change
        uint32_t flags = memory.Load32(*element + 4);
        if ((flags & 0x2000) != 0)
            memory.Store32(*element + 4, flags & ~0x2000u);
        lr = 0x820A8710;
    }
    return std::nullopt;
})

// Gives how long a film has been recorded, in seconds.
//   In:  r3 where to put it, or 0
//   Out: r3 = 1, or 0 when none is recorded
// (name unconfirmed)
H3_REPLACE_STORES(821E15F0, session_seconds_get, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 29, 128);
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    // Only while a game is really running
    if (globals == 0 || memory.Load8(globals + 63520) == 0 || memory.Load8(globals) != 0 || memory.Load8(globals + 1) == 0)
        return 0;
    // And only if a film is being recorded
    if (!GameOption304Active(ctx) || memory.Load8(kSessionStarted) == 0)
        return 0;
    if (ctx.r3.u32 == 0)
        return 1;
    if (ppc::FlushModeOn())
        return std::nullopt;
    // Milliseconds, divided by 1000
    uint32_t elapsed = Milliseconds() - memory.Load32(kSessionStartTime);
    cseries::StoreRegister(memory, frame + 80, elapsed);
    memory.Store32(ctx.r3.u32, SingleBits(Single(Single(double(elapsed)) * double(memory.LoadFloat(kRealThousandth)))));
    return 1;
})

// Gives how many ticks of a film are left.
//   In:  r3 where to put it
//   Out: r3 = 1, or 0 when none plays
// (name unconfirmed)
H3_REPLACE_STORES(821E1D88, session_ticks_left, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 32, 96);
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    // A game must be running, and it must be over with loading
    if (globals == 0 || memory.Load8(globals + 63520) == 0 || memory.Load8(globals) != 0 || memory.Load8(globals + 1) == 0)
        return 0;
    // A film must play, and not stand still
    if (!GameOption304Active(ctx) || memory.Load32(kSessionPaused) != 0)
        return 0;
    // Its last tick less the present one
    uint32_t end = memory.Load32(kSessionEndTick), now = memory.Load32(kSessionTick);
    if (end == kNone || int32_t(end) < int32_t(now))
        return 0;
    memory.Store32(ctx.r3.u32, end - now);
    return 1;
})

// Hides the effects at an object from one player, or shows them again: one's own muzzle flash, for example, as others
// see it.
//   In:  r3 object; r4 player; r5 1 hide, 0 show
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_STORES(82234D78, effects_player_mask_set, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 25, 144), array = objects::TlsSlot(ctx, tls::kEffects);
    memory.Store32(frame - 8, 0x82234DA4);
    cseries::StoreRegister(memory, frame - 16, ctx.r5.u64);
    memory.Store32(frame - 96, frame);
    cseries::StoreRegister(memory, frame - 104, array);
    // Each effect has one bit for each player
    uint32_t bit = objects::ShiftBit(ctx.r4.u32);
    bool set = (ctx.r5.u32 & 0xFF) != 0;
    uint32_t handle = cseries::DataNextHandle(array, kNone);
    // Go over all effects
    for (uint32_t steps = 0; handle != kNone; steps++)
    {
        if (steps == kMaxSteps)
            return std::nullopt;
        uint32_t effect = memory.Load32(array + kDataOffset) + (handle & 0xFFFF) * 156;
        uint32_t mask = memory.Load8(effect + 65);
        // Only the effects that belong to the object we were asked about
        if (memory.Load32(effect + 48) == ctx.r3.u32)
        {
            if (set && ((memory.Load32(effect + 4) >> 7) & 1) != 0)
                memory.Store8(effect + 65, uint8_t(mask | bit));
            else if (!set && (uint32_t(int32_t(int8_t(mask))) & bit) != 0)
                memory.Store8(effect + 65, uint8_t(mask & ~bit));
        }
        cseries::StoreRegister(memory, frame - 8, array);
        handle = cseries::DataNextHandle(array, handle);
    }
    return kNone;
})

// Brings the records about other players on the screen (the HUD) up to date.
//   In:  r3 eight records (40 bytes each)
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8212CC30, players_screen_bytes_update, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 31, 112), record = frame + 80, records = ctx.r3.u32;
    for (uint32_t i = 0; i < 8; i++)
        // This one wasn't set since last time
        if (memory.Load8(records + i * 40 + 1) == 0)
            memory.Store8(records + i * 40, 0);
    if (memory.Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 16) != 1)
        return records;
    uint64_t r30 = ctx.r30.u64, r31 = objects::Load32(ctx.r13.u32);
    // The rest is only for a campaign with several players
    if ((h3::native::Call(ctx, base, sub_82098818) & 0xFF) == 0)
        return 0;
    // Go over the players; each has 24 bytes with its counters
    StartIterator(memory, record + 4, objects::TlsSlot(ctx, tls::kPlayers));
    uint32_t bytes = objects::TlsSlot(ctx, tls::kChudGlobalData) + 336, lr = 0x8212CD0C;
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        // On to the next player; none left: done
        std::optional<uint32_t> player = NextSkippingFlag2Call(memory, ctx, frame, lr, r30, r31, record);
        if (!player)
            return std::nullopt;
        if (*player == 0)
            return 0;
        // Count down the numbers of this player
        if (!h3::native::game::CountdownBytesUpdate(memory, ctx, frame, bytes))
            return std::nullopt;
        bytes += 24;
        r31 = bytes;
        lr = 0x8212CD38;
    }
    return std::nullopt;
})

// Takes a mark (0x1000) away from all players who are in the game, and tells the others in a network game.
//   Out: r3 is what the original leaves there
// (name unconfirmed: what the mark means isn't known)
H3_REPLACE_STORES(820A7888, players_flag_12_clear, {
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 32, 112), record = frame + 80, lr = 0x820A78E0;
    // Not in this kind of game
    if (memory.Load8(objects::TlsSlot(ctx, tls::kGameGlobals) + 20) == 4)
        return ctx.r3.u32;
    // Go through all players, from the first one on
    StartIterator(memory, record + 4, objects::TlsSlot(ctx, tls::kPlayers));
    // A longer list can't be right (it may go round in a circle)
    for (uint32_t steps = 0; steps < kMaxSteps; steps++)
    {
        // The next one who is in the game. No value: let the original function handle it
        std::optional<uint32_t> player = NextSkippingFlag2Call(memory, ctx, frame, lr, ctx.r30.u64, ctx.r31.u64, record);
        if (!player)
            return std::nullopt;
        if (*player == 0)
            return 0;
        uint32_t flags = memory.Load32(*player + 4);
        if ((flags & 0x1000) != 0)
        {
            // Take the mark away, and note that the others in a network game have to hear about it
            memory.Store32(*player + 4, flags & ~0x1000u);
            if (!h3::native::game::PlayerChanged(memory, ctx, frame, 0x820A7918, memory.Load32(record + 8)))
                return std::nullopt;
        }
        lr = 0x820A7920;
    }
    return std::nullopt;
})

namespace
{
    // Deletes a whole list. The original calls a function for this, which leaves some registers on the stack;
    // so do we
    std::optional<uint32_t> DeleteChain(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, const uint64_t saved[4],
        uint32_t handle, uint64_t slot, uint32_t depth)
    {
        if (depth == 64)
            return std::nullopt;
        uint32_t frame = sp - 128, tlsBlock = objects::Load32(ctx.r13.u32);
        // The original leaves its registers on the stack; so do we
        for (uint32_t i = 0; i < 4; i++)
            cseries::StoreRegister(memory, sp - 40 + i * 8, saved[i]);
        memory.Store32(sp - 8, lr);
        memory.Store32(frame, sp);
        if (handle == kNone)
            return kNone;
        uint32_t array = objects::TlsSlot(ctx, 200);
        // First those behind it: the function calls itself
        uint32_t next = memory.Load32(memory.Load32(array + kDataOffset) + (handle & 0xFFFF) * 20 + 8);
        const uint64_t inner[4] = { slot, handle, 200, tlsBlock };
        if (next != kNone && !DeleteChain(memory, ctx, frame, 0x82235610, inner, next, slot, depth + 1))
            return std::nullopt;
        if (!cseries::DatumDeleteCall(memory, frame, 0x8223561C, handle, 200, tlsBlock, array, handle))
            return std::nullopt;
        // One less of its kind
        uint32_t count = objects::TlsSlot(ctx, 304) + (uint32_t(slot) & 0xFF) * 12 + 4;
        memory.Store32(count, memory.Load32(count) - 1);
        return array;
    }
}

// Deletes an event of an effect, and all that come after it.
//   In:  r3 event; r4 which kind, for counting
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(822355C0, effect_event_chain_delete, {
    StoreOverlay memory(stores);
    const uint64_t saved[4] = { ctx.r28.u64, ctx.r29.u64, ctx.r30.u64, ctx.r31.u64 };
    return DeleteChain(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), saved, ctx.r3.u32, ctx.r4.u64, 0);
})

// Ends what an object says when it is deleted; and what is said to it or about it.
//   In:  r3 object
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82524418, object_vocalizations_delete, {
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, frame = PushFrame(memory, ctx, 23, 160), result = object, tlsBlock = objects::Load32(ctx.r13.u32);
    uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset);
    // Only those that can speak
    if ((objects::ShiftBit(memory.Load8(headers + ((object << 4) & 0x000FFFF0) + 3)) & 6179) == 0)
        return result;
    uint32_t array = objects::TlsSlot(ctx, 252);
    auto elementOf = [&](uint32_t handle) { return memory.Load32(array + kDataOffset) + (handle & 0xFFFF) * 92; };
    // There are two lists: what is said now, and what waits
    for (uint32_t i = 0; i < 2; i++)
    {
        uint32_t list = objects::TlsSlot(ctx, 600) + i * 2012, steps = 0;
        for (uint32_t handle = memory.Load32(list + 2000), next; handle != kNone; handle = next)
        {
            if (++steps > 0x1000)
                return std::nullopt;
            uint32_t element = elementOf(handle);
            next = memory.Load32(element + 88);
            // It speaks itself, or somebody speaks to it. The latter may go on, if it doesn't need the other
            bool remove = memory.Load32(element + 4) == object;
            if (!remove && memory.Load32(element + 44) == object)
            {
                remove = memory.Load8(element + 72) == 0;
                if (!remove)
                    memory.Store32(element + 44, kNone);
            }
            if (!remove)
            {
                if (memory.Load32(element + 48) == 3 && memory.Load32(element + 56) == object)
                    memory.Store32(element + 56, kNone);
                continue;
            }
            // Take it out of its list: find who points to it, and let that point to the next one
            uint32_t link = list + 2000;
            for (uint32_t at = memory.Load32(link), hops = 0; at != kNone && at != handle; at = memory.Load32(link))
            {
                if (++hops > 0x1000)
                    return std::nullopt;
                link = elementOf(at) + 88;
            }
            if (memory.Load32(link) != kNone)
            {
                memory.Store32(link, memory.Load32(element + 88));
                memory.Store16(list + 2004, uint16_t(memory.Load16(list + 2004) - 1));
            }
            // The one who speaks has to forget it
            uint32_t speaker = memory.Load32(element + 4);
            if (speaker != kNone)
            {
                // The number at +1022 says where in the object's data the block about speaking is
                uint32_t data = ObjectData(memory, ctx, speaker);
                uint32_t block = data + uint32_t(int32_t(int16_t(memory.Load16(data + 1022))));
                if (memory.Load32(block + 20) == handle)
                    memory.Store32(block + 20, kNone);
            }
            // Then delete the entry
            if (!cseries::DatumDeleteCall(memory, frame, 0x82524538, next, 252, tlsBlock, array, handle))
                return std::nullopt;
            result = array;
        }
    }
    return result;
})
