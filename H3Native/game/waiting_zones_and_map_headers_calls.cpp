// Functions for the frame of the game: waiting for slow work, changing the parts of a level, and checking map files.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82087AF0, tag_get);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(82141D58, code_read_and_compare);
H3_GAME_FUNCTION(82141EA0, crash_write_report);
H3_GAME_FUNCTION(8219F058, sha1_make);
H3_GAME_FUNCTION(8219F1D0, signature_is_right);
H3_GAME_FUNCTION(821A2C18, sound_step_if_late);
H3_GAME_FUNCTION(821A9940, main_idle);
H3_GAME_FUNCTION(821F5E98, map_header_clear_late_fields);
H3_GAME_FUNCTION(8221DDC0, resource_cache_change_size);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8259E430, SwitchToThread);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::TlsSlot;

    // Places in the game's memory
    // 92 systems (48 bytes each) that can have a function to call when parts are loaded or removed
    constexpr uint32_t kZoneListeners = 0x82039818;
}

// Checks whether two descriptions of a level choice are the same. A saved game uses it to find out whether it belongs to the level that
// is being played.
//   In:  r3 one: the first description (seven numbers)
//        r4 two: the second one
//   Out: r3 = 1 if all seven numbers are the same
// (name unconfirmed)
H3_REPLACE_INT(8219A060, level_choice_equal, {
    const uint32_t one = ctx.r3.u32, two = ctx.r4.u32;
    return Load32(one) != Load32(two) || Load32(one + 4) != Load32(two + 4) || Load32(one + 12) != Load32(two + 12)
        || Load32(one + 8) != Load32(two + 8) || Load32(one + 16) != Load32(two + 16) || Load32(one + 20) != Load32(two + 20)
        || Load32(one + 24) != Load32(two + 24) ? 0 : 1;
})

// Waits until some slow work is finished, for example reading a file. It asks a function that the caller gives again and again, and does
// the things in between that can't wait: writing a crash report, sound, and the program's own idle work.
//   In:  r3 work: what to wait for; it is handed to the function
//        r4 isDone: the function that answers whether the work is done
//        r5 withSound: 1 to keep the sound going
// (name unconfirmed)
H3_REPLACE_INT(8219EFC0, wait_until_done, {
    const uint32_t work = ctx.r3.u32, isDone = ctx.r4.u32, withSound = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Ask twice before starting to wait: most work is done at once
    const uint32_t done = CallIndirect(ctx, base, isDone, work, isDone, withSound);
    if (True(done))
        return done;
    const uint32_t doneNow = CallIndirect(ctx, base, isDone, work);
    if (True(doneNow))
        return doneNow;
    uint32_t question = isDone;
    // Not done yet: do the things that can't wait, then ask again
    while (true)
    {
        Call(ctx, base, SwitchToThread);
        if (Load32(kFilesAreOff) == 1)
            Call(ctx, base, crash_write_report);
        if (True(withSound))
            Call(ctx, base, sound_step_if_late);
        Call(ctx, base, main_idle);
        const uint32_t isDoneAtLast = CallIndirect(ctx, base, question, work);
        if (True(isDoneAtLast))
            break;
    }
    return ctx.r3.u32;
})

// Checks the signature of a map file's header, which shows that nobody has changed the file. The header stands between the words "head"
// and "foot". The signature is worked out for a copy in which the fields that were filled in after signing are zero.
//   In:  r3 the header, 0x3000 bytes
//   Out: r3 = 1 if the signature is right
H3_REPLACE_INT(821A10B0, cache_file_header_verify_signature, {
    const uint32_t header = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 12608);
    // The words "head" and "foot" at the start and the end
    if (Load32(header) != 0x68656164 || Load32(header + 12284) != 0x666F6F74)
        return 0;
    // Room for the copy, with its texts and lists empty
    Store8(frame.Address(316), 0);
    Store8(frame.Address(572), 0);
    Store8(frame.Address(684), 0);
    Store8(frame.Address(720), 0);
    Store8(frame.Address(1000), 0);
    Store32(frame.Address(1040), 0);
    Store32(frame.Address(1044), 0);
    Store32(frame.Address(1048), 0);
    Store32(frame.Address(1052), 0);
    Store32(frame.Address(1056), 0);
    Store32(frame.Address(1060), 0);
    Store32(frame.Address(1064), 0);
    Store32(frame.Address(1068), 0);
    Store32(frame.Address(1072), 0);
    Store32(frame.Address(1076), 0);
    Store32(frame.Address(1080), 0);
    Store32(frame.Address(1084), 0);
    // Copy the header, and clear the fields that don't belong to the signed part
    Call(ctx, base, memory_copy, frame.Address(288), header, 0x3000u);
    Call(ctx, base, map_header_clear_late_fields, frame.Address(288));
    const uint32_t savedHash = header + 816;
    // Compare the hash of the copy with the one in the header
    const uint32_t isUnchanged = Call(ctx, base, code_read_and_compare, frame.Address(288), 0x3000u, 1u, savedHash, 0u);
    if (!True(isUnchanged))
        return 0;
    // The hash is right; now check that the hash itself was signed with the key of the game's makers
    Call(ctx, base, sha1_make, savedHash, 60u, 1u, frame.Address(0));
    Call(ctx, base, memory_copy, frame.Address(32), header + 876, 256u);
    const uint32_t isSigned = Call(ctx, base, signature_is_right, frame.Address(0), frame.Address(32));
    if (True(isSigned))
        return 1;
    return 0;
})

// Tells the system that looks after a kind of data (a "tag group") about one piece of data, if that system wants to know and the data is
// loaded.
//   In:  r3 zones: the loaded parts of the level
//        r4 tag: the number of the data
//        r5 kind: the kind of data
//        r6 extra: handed on to the system
// (name unconfirmed)
H3_REPLACE_INT(821B26E8, tag_kind_notify, {
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeExtra{ctx.r6.u64};
    const uint32_t zones = ctx.r3.u32, tag = ctx.r4.u32, kind = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t system = Load32(((kind + 0xAB16) << 2) + zones);
    // Not every kind of data has a system, and not every system has a function for this
    if (system == 0)
        return zones;
    const uint32_t callback = Load32(system + 20);
    if (callback == 0)
        return zones;
    // Only data that is really in memory
    const uint32_t data = Call(ctx, base, tag_get,
        Load32(((SignedShort((Signed16(tag) << 3) + Load32(kTagAddresses))) << 4) + Load32(Load32(kTagTable) + 4)), tag);
    if (data == 0)
        return 0;
    return CallIndirect(ctx, base, callback, tag, wholeExtra, callback);
})

// Takes memory from a store. If the store has none left, it first asks for as much room as is missing, and then tries again.
//   In:  r3 the store; its first function takes memory
//        r4 size: how many bytes
//   Out: r3 = the memory, or 0
// (name unconfirmed)
H3_REPLACE_INT(821B2E68, memory_take_after_making_room, {
    const uint32_t size = ctx.r4.u32;
    // Handed on with all 8 bytes, because two numbers may be packed in one (an address and a size)
    const h3::native::Whole wholeSize{ctx.r4.u64};
    const uint32_t store = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The usual case: there is room
    const uint32_t memory = CallMethod(ctx, base, store, 0);
    if (memory != 0)
        return memory;
    // How much is missing, but never more than what is wanted
    const uint32_t end = Load32(store + 175300);
    const uint32_t start = Load32(store + 175296);
    const uint32_t used = Load32(store + 175292);
    const uint32_t whole = end - start;
    const uint32_t free = whole - used;
    if (free < size)
    {
        const uint32_t missing = size - free;
        const uint32_t toFree = missing > size ? size : missing;
        Call(ctx, base, resource_cache_change_size, store + 0x2ACE0, toFree);
    }
    // Try again
    return CallMethod(ctx, base, store, 0, wholeSize);
})

// Tells every system of the game that parts of the level were loaded or removed. Nothing happens if the loaded parts are the same as
// before.
//   In:  r3 change: the sets of parts: +0 and +4 before, +8 and +12 now (one bit for each part)
//   Out: r3 = always 1
H3_REPLACE_INT(821998F0, game_zones_changed, {
    constexpr uint32_t kSystems = 0x820397F0;
    const uint32_t change = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Is anything different?
    if (Load32(change + 4) == Load32(change + 12) && Load32(change) == Load32(change + 8))
        return 1;
    const uint32_t scratch = Call(ctx, base, resource_loader_hold_for_thread);
    const uint32_t before = Load32(change);
    const uint32_t now = Load32(change + 8);
    const uint32_t beforeSecond = Load32(change + 4);
    const uint32_t first = Load32(kActiveZonesExtra);
    const uint32_t nowSecond = Load32(change + 12);
    Store32(frame.Address(0), scratch);
    const uint32_t second = Load32(kActiveCinematics);
    // The parts that are new: in the set now, but not before
    Store32(frame.Address(8), now & ~before);
    const uint32_t addedSecond = nowSecond & ~beforeSecond;
    Store32(frame.Address(12), addedSecond);
    // Remember which parts are loaded now
    Store32(TlsSlot(ctx, kGame) + 8, first);
    Store32(TlsSlot(ctx, kGame) + 12, second);
    uint32_t left = 92;
    uint32_t listener = kZoneListeners;
    // Call the function of each system that has one. It gets the address of the new parts; the other values were only left in the registers
    do
    {
        const uint32_t callback = Load32(listener);
        if (callback != 0)
            CallIndirect(ctx, base, callback, frame.Address(8), now, before, 128u, addedSecond, kSystems, second, first);
        left = left - 1;
        listener = listener + 48;
    } while (left != 0);
    Call(ctx, base, thread_scratch_release, frame.Address(0));
    return 1;
})
