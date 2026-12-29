// Pieces of the level that are loaded while the game runs ("resources"): getting them ready after loading, and asking about them. Also a texture's
// description, sharing one of three things between threads, and small questions for the console's system.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"

#include <cstdint>

H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82086370, resource_page_lock);
H3_GAME_FUNCTION(820864A8, resource_piece_get_memory);
H3_GAME_FUNCTION(820865A0, resource_handle_get_location);
H3_GAME_FUNCTION(82086780, resource_get_piece);
H3_GAME_FUNCTION(82086990, resource_piece_set_addresses);
H3_GAME_FUNCTION(82086A60, async_result_get);
H3_GAME_FUNCTION(82086B48, resource_piece_make_things);
H3_GAME_FUNCTION(82086CA0, header_24_clear_varargs);
H3_GAME_FUNCTION(82086DF0, texture_describe_for_chip);
H3_GAME_FUNCTION(82087AF0, tag_get);
PPC_EXTERN_FUNC(sub_82582CF0);
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
PPC_EXTERN_FUNC(__imp__InterlockedPopEntrySList);
PPC_EXTERN_FUNC(__imp__NetDll_XNetGetEthernetLinkStatus);
PPC_EXTERN_FUNC(__imp__NtReleaseSemaphore);
PPC_EXTERN_FUNC(__imp__XamUserGetSigninState);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;

    // A piece's handle is {upper half, lower half}. Pieces come in pairs, one of them in memory of its own: then the highest bit is not set
    uint32_t PairOf(uint32_t handle)
    {
        const uint32_t upper = ~uint32_t(int32_t(handle) >> 16) & 0xFFFF;
        return 0x80000000 | (upper << 16 & 0x7FFF0000) | (handle >> 1 & 0x7FFF);
    }

    uint32_t OwnMemoryPiece(uint32_t pair)
    {
        const uint32_t upper = ~uint32_t(int32_t(pair) >> 16) << 16 & 0x7FFF0000;
        return upper | ((pair << 1 & 0x1FFFE) + 1);
    }

    // One of the pieces that a tag has, 64 bytes each. The part {.., +4 {.., +12 all tags}, +8 (short) the tag, .., +24 {where they are}}
    uint32_t PieceOfTag(uint32_t part, uint32_t piece)
    {
        constexpr uint32_t kPieceSize = 64;
        const uint32_t tag = Load32(Load32(part + 4) + 12) + uint32_t(Short(part + 10)) * 8;
        return Load32(Load32(tag + 4) + 92) + (piece & 0xFFFF) * kPieceSize;
    }

    // One of two numbers of a piece's place in the pages {.., +4 one, +8 the other, ..}, if the part has such places
    uint32_t PageNumber(PPCContext& ctx, uint8_t* base, uint32_t has, uint32_t place)
    {
        const uint32_t part = ctx.r3.u32, piece = ctx.r4.u32;
        GuestFrame frame(ctx, base, 32);
        if (!True(CallMethod(ctx, base, part, has, piece)))
            return 0;
        const uint32_t pages = Load32(Load32(Load32(part + 24)) + 20);
        return Load32(pages + uint32_t(Short(PieceOfTag(part, piece) + 34)) * 16 + place);
    }
    using h3::native::Whole;
}

// Gets a piece ready that was just loaded: keeps its memory from being given away, turns the numbers in it that stand for places into real addresses,
// and makes what the graphics chip needs.
//   In:  r3 the store {.., +8 table of pieces, 8 bytes each {.., +2 bits, +3 state, +4 its page}, .., +68 pages, .., +76 who knows the pieces, +80
//        which are waited for, .., +93 (byte) passed on}; r4 the piece's handle, or -1
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82086140, resource_piece_make_ready, {
    enum : uint32_t { kLoaded = 2, kReady = 3, kWaitedFor = 4 };  // states
    enum : uint32_t { kIsReadyAlready = 0x10, kKeepsPages = 0x20 };
    enum : uint32_t { kWhere = 0, kPlaces = 24, kMore = 28, kThings = 32 };  // functions of who knows the pieces
    const uint32_t store = ctx.r3.u32, handle = ctx.r4.u32;
    if (handle == kNone)
        return 0;
    GuestFrame frame(ctx, base, 192);
    const uint32_t knows = Load32(store + 76), waiting = store + 80, pair = PairOf(handle), index = handle & 0xFFFF;
    const uint32_t hasOwnMemory = handle >> 31;
    const uint32_t pieces = Load32(Load32(store + 8) + 68), piece = pieces + index * 8;

    // What the functions below want to know about the piece
    const uint32_t question = frame.Address(16);
    Store32(question, handle);
    Store8(question + 9, Load8(store + 93));
    Store32(question + 20, knows);
    Store32(question + 16, piece);
    Store32(question + 12, waiting);
    Store8(question + 8, hasOwnMemory);
    Store32(question + 4, pair);
    if (Load8(piece + 3) != kLoaded)
        return 0;

    if ((Load8(piece + 2) & kKeepsPages) != 0)
    {
        const auto KeepPage = [&](uint32_t which) { Call(ctx, base, resource_page_lock, Load32(store + 68), Load32(which + 4)); };
        if (hasOwnMemory != 0)
            KeepPage(pieces + ((pair * 2 + 1) & 0xFFFF) * 8);
        KeepPage(piece);
    }
    if ((Load8(piece + 2) & kIsReadyAlready) == 0)
    {
        const auto Ask = [&](uint32_t function, uint32_t out) {
            CallIndirect(ctx, base, Load32(Load32(knows) + function), out, knows, pair, hasOwnMemory);
        };
        // {where it is, +8 where the piece of the pair is, +16 how many places in it must become addresses, +20 which}
        const uint32_t places = frame.Address(48);
        Ask(kWhere, places);
        Call(ctx, base, resource_piece_get_memory, places + 8, question);
        Ask(kPlaces, places + 16);
        uint32_t own = 0;
        if (hasOwnMemory != 0)
        {
            own = frame.Address(0);
            Call(ctx, base, resource_get_piece, own, question);
        }
        Call(ctx, base, resource_piece_set_addresses, places, own);

        // {the same two, +16 its own memory, +24 .., +32 how many things for the graphics chip are in it, +36 which}
        const uint32_t things = frame.Address(80);
        Ask(kWhere, things);
        Call(ctx, base, resource_piece_get_memory, things + 8, question);
        Call(ctx, base, async_result_get, things + 16, question);
        Ask(kMore, things + 24);
        Ask(kThings, things + 32);
        Call(ctx, base, resource_piece_make_things, things);
    }
    const uint32_t before = Load8(piece + 3);
    Store8(piece + 3, kReady);
    if (before == kWaitedFor)
    {
        const uint32_t word = Load32(Load32(waiting) + 20) + (index >> 5) * 4;
        Store32(word, Load32(word) & ~(1u << (index & 31)));
    }
    return 0;
})

// Gives where a piece is in memory and how large it is, without what stands in front of it.
//   In:  r3 where to put it {place, +4 size}; r4 {the piece's handle, +4 the pair, +8 (byte) it has memory of its own, +12 all pieces, .., +20 who
//        knows them}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820864A8, resource_piece_get_memory, {
    constexpr uint32_t kBytesInFront = 52;  // a function
    const uint32_t out = ctx.r3.u32, question = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t handle = Load32(question);
    if (Load8(question + 8) != 0)
        handle = OwnMemoryPiece(PairOf(handle));
    const uint32_t where = frame.Address(0);
    Call(ctx, base, resource_handle_get_location, where, Load32(Load32(question + 12)), handle);
    // The first bytes of some pieces are only for the loader
    const uint32_t knows = Load32(question + 20);
    const uint32_t inFront = CallMethod(ctx, base, knows, kBytesInFront, Load32(question + 4));
    const uint32_t place = Load32(where), size = Load32(where + 4);
    Store32(out, place + inFront);
    Store32(out + 4, size - inFront);
    return out;
})

// Gives the first number of the place where a piece of a tag is stored.
//   In:  r3 the part of the level that has the tag; r4 which piece
//   Out: r3 = the number, or 0
// (name unconfirmed)
H3_REPLACE_INT(82086628, resource_piece_get_first_place, { return PageNumber(ctx, base, 36, 4); })

// Gives the second number of the place where a piece of a tag is stored.
//   In:  r3 the part of the level that has the tag; r4 which piece
//   Out: r3 = the number, or 0
// (name unconfirmed)
H3_REPLACE_INT(82086878, resource_piece_get_second_place, { return PageNumber(ctx, base, 40, 8); })

// Turns the numbers in a loaded piece that stand for places into real addresses.
//   In:  r3 record: {where the piece is, +4 its size, +8 where the other one of the pair is, .., +16 how many places, +20 list: {where in
//          the piece, the number: the upper three bits say what it is counted from}}
//        r4 own: where its own memory is, or 0
//   Out: r3 = the same as r3
// (name unconfirmed)
H3_REPLACE_INT(82086990, resource_piece_set_addresses, {
    enum : uint32_t { kNothing = 0, kPiece = 1, kOther = 2, kOwnMemory = 3 };
    const uint32_t record = ctx.r3.u32, own = ctx.r4.u32;
    // An empty piece has none
    if (Load32(record + 4) == 0)
        return record;
    const uint32_t piece = Load32(record), list = Load32(record + 20);
    const int32_t count = int32_t(Load32(record + 16));
    // Each entry names a place in the piece, and what to put there
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = list + uint32_t(i) * 8, number = Load32(entry + 4), where = Load32(entry);
        uint32_t address = number & 0x1FFFFFFF;
        // From where is it counted?
        switch (number >> 29)
        {
        case kPiece:
            address += piece;
            break;
        case kOther:
            address += Load32(record + 8);
            break;
        case kOwnMemory:
            address = own != 0 ? address + Load32(own) : 0;
            break;
        case kNothing:
        default:
            break;
        }
        Store32(piece + where, address);
    }
    return record;
})

// Makes the things in a loaded piece that belong to the graphics chip, such as textures and buffers.
//   In:  r3 {where the piece is, size, +8 where the other of the pair is, +16 its own memory, +24 memory for the things, +32 how many things, +36
//        list { place, which of four kinds}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82086B48, resource_piece_make_things, {
    constexpr uint32_t kGiverFunctions = 0x82001F90, kKinds = 0x82746030;  // .., +32 size and +36 alignment, +40 function that begins it}
    enum : uint32_t { kAddress = 0, kInPiece = 1 };                         // what a place is counted from
    const uint32_t record = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    // Gives memory, one after the other {functions, where, how much, +12 how much is used}
    const uint32_t giver = frame.Address(16), about = frame.Address(32);
    Store32(giver, kGiverFunctions);
    Store64(giver + 4, Load64(record + 24));
    Store32(giver + 12, 0);
    const auto Both = [&](uint32_t place) { return Whole{Load64(record + place)}; };
    Call(ctx, base, header_24_clear_varargs, about, Both(0), Both(8), Both(16), 0u, 0u, 0u, Both(24));
    const int32_t count = int32_t(Load32(record + 32));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = Load32(record + 36) + uint32_t(i) * 8, number = Load32(entry), kind = Load32(kKinds + Load32(entry + 4) * 4);
        uint32_t thing = 0;
        if (number >> 29 == kAddress)
            thing = number & 0x1FFFFFFF;
        else if (number >> 29 == kInPiece)
            thing = (number & 0x1FFFFFFF) + Load32(record);
        Store32(thing + 4, CallMethod(ctx, base, giver, 0, Load32(kind + 32), Load32(kind + 36)));
        if (const uint32_t begin = Load32(kind + 40); begin != 0)
            CallIndirect(ctx, base, begin, thing, about);
    }
    return ctx.r3.u32;
})

// Makes the description of a flat picture (texture) for the graphics chip, and tells how much memory the picture needs.
//   In:  r3: width
//        r4: height
//        r5: how many smaller versions
//        r6: bits
//        r7: format
//        r9 picture: where the picture is
//        r10 smaller: where its smaller versions are
//        on the stack bytesInRow: bytes in a row
//        on the stack description: where to put the description
//        on the stack size: where to put the size, or 0
//        on the stack smallerSize: where to put the size of the smaller versions, or 0
//   Out: r3 = how many bytes
// (name unconfirmed)
H3_REPLACE_INT(82086D80, texture_describe_flat, {
    constexpr uint32_t kDepth = 1, kUsualBrightness = 2, kFlat = 3;
    const uint32_t stack = ctx.r1.u32, picture = ctx.r9.u32, smaller = ctx.r10.u32;
    // The rest of the arguments lies on the caller's stack
    const uint32_t bytesInRow = Load32(stack + 84), description = Load32(stack + 92), size = Load32(stack + 100), smallerSize = Load32(stack + 108);
    GuestFrame frame(ctx, base, 96);
    // The function for all kinds of pictures does the work. It takes most of this on the stack
    Store32(frame.Address(28), bytesInRow);
    Store32(frame.Address(60), smallerSize);
    Store32(frame.Address(20), smaller);
    Store32(frame.Address(44), description);
    Store32(frame.Address(36), kFlat);
    Store32(frame.Address(12), picture);
    Store32(frame.Address(52), size);
    Store32(frame.Address(4), 0);
    return Call(ctx, base, texture_describe_for_chip, ctx.r3.u32, ctx.r4.u32, kDepth, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, kUsualBrightness,
        0u);
})

// Gives a small number that a tag has for one of its pieces.
//   In:  r3 the part of the level that has the tag; r4 which piece
//   Out: r3 = the number, -128 to 127
// (name unconfirmed)
H3_REPLACE_INT(820879D8, resource_piece_get_small_number, {
    return uint32_t(int32_t(int8_t(Load8(PieceOfTag(ctx.r3.u32, ctx.r4.u32) + 18))));
})

// Gives another number that a tag has for one of its pieces.
//   In:  r3 the part of the level that has the tag; r4 which piece
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(82087A10, resource_piece_get_number, { return Load32(PieceOfTag(ctx.r3.u32, ctx.r4.u32) + 12); })

// Calls the function that belongs to a tag's group and to a certain moment (such as "was loaded"), if there is one.
//   In:  r3 {.., +0x2AC58 for each moment: {.., +16 the function}}; r4 the tag; r5 which moment; r6 passed on
//   Out: r3 = what the function says, 1 without a function, 0 when the group isn't known
// (name unconfirmed)
H3_REPLACE_INT(82087A40, tag_call_group_function, {
    constexpr uint32_t kGroupSize = 16, kMoments = 0xAB16 * 4;
    const uint32_t functions = ctx.r3.u32, tag = ctx.r4.u32, moment = ctx.r5.u32, passedOn = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t group = uint32_t(Short(Load32(kTagAddresses) + uint32_t(int32_t(int16_t(tag))) * 8));
    // The tag's kind must be one that the game knows
    if (Call(ctx, base, tag_get, Load32(Load32(Load32(kTagTable) + 4) + group * kGroupSize)) == 0)
        return 0;
    const uint32_t entry = Load32(functions + kMoments + moment * 4);
    const uint32_t function = entry != 0 ? Load32(entry + 16) : 0;
    return function != 0 ? CallIndirect(ctx, base, function, tag, passedOn) : 1;
})

// Makes one of three things the one that all threads use now, and lets the one before go when nobody uses it any more.
//   In:  r3 shared: {the one that is used now, .., +176 list of free notes, .., +184 list of notes that can be taken, .., +224 the three
//          things, 56 bytes each: {.., +48 how many use it, +52 its note}, .., +392 how often it was changed}
//        r4 wanted: which one, or 0
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82088450, shared_thing_change, {
    constexpr uint32_t kThings = 224, kThingSize = 56, kCount = 3, kUsers = 48, kNote = 52, kLock = 47;
    const uint32_t shared = ctx.r3.u32, wanted = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t thing = 0;
    // Is it really one of the three?
    for (uint32_t i = 0; i < kCount && wanted != 0 && thing == 0; ++i)
        if (shared + kThings + i * kThingSize == wanted)
            thing = wanted;

    // (The original doesn't ask whether there is one: with 0 it writes to the begin of the memory)
    const uint32_t note = Call(ctx, base, __imp__InterlockedPopEntrySList, shared + 184);
    atomics::Barrier();
    Store32(note + 4, thing);
    Store32(thing + kNote, note);
    atomics::Add(base, thing + kUsers, 1);
    Store32(shared + 392, Load32(shared + 392) + 1);

    // Now exchange them. No thread must see something in between
    Call(ctx, base, lock_take, kLock);
    atomics::Barrier();
    const uint32_t before = atomics::Exchange(base, shared, thing);
    // Was this the last one who used the old thing? Then its note is free
    if (before != 0 && atomics::Add(base, before + kUsers, -1) == 0)
        if (const uint32_t itsNote = Load32(before + kNote); itsNote != 0)
        {
            atomics::Barrier();
            Call(ctx, base, InterlockedPushEntrySList, shared + 176, itsNote);
        }
    return Call(ctx, base, lock_release, kLock);
})

// Tells other threads that there is more of something they wait for.
//   In:  r3 the system's counter ("semaphore"); r4 how many more; r5 where to put how many there were, or 0
//   Out: r3 (bool) it worked
// (name unconfirmed)
H3_REPLACE_INT(82088EC0, semaphore_release, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, __imp__NtReleaseSemaphore, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
    if (int32_t(result) >= 0)
        return 1;
    Call(ctx, base, sub_82582CF0, result);  // notes the error
    return 0;
})

// Gives the number of the player who is signed in at a controller, if there is one.
//   In:  r3 which controller; r4 where to put it, 8 bytes; r5 (bool) also a player who is only known at this console
//   Out: r3 (bool) there is one
// (name unconfirmed)
H3_REPLACE_INT(8208A348, controller_get_player_number, {
    constexpr uint32_t kStateSize = 392, kSignedInHere = 0, kSignedInOnline = 1;
    const uint32_t entry = kOwnUsers + ctx.r3.u32 * kStateSize, out = ctx.r4.u32, state = Load32(entry);
    const bool alsoHere = (ctx.r5.u32 & 0xFF) != 0;
    // Is there a player of the kind that is wanted?
    if (alsoHere ? state == kSignedInHere : state != kSignedInOnline)
        return 0;
    for (uint32_t i = 0; i < 8; ++i)
        Store8(out + i, Load8(entry + 4 + i));
    return 1;
})

// Asks the console's system whether a player is signed in.
//   In:  r3 which controller
//   Out: r3 = 0 no, 1 only at this console, 2 online
// (name unconfirmed)
H3_REPLACE_INT(8208A588, controller_get_sign_in_state, { return Call(ctx, base, __imp__XamUserGetSigninState, ctx.r3.u32); })

// Asks the console's system how the network cable is connected.
//   In:  nothing
//   Out: r3 = bits, 0 for not at all
// (name unconfirmed)
H3_REPLACE_INT(8208AA70, network_get_cable_state, {
    constexpr uint32_t kCaller = 1;  // the game itself, not the system
    return Call(ctx, base, __imp__NetDll_XNetGetEthernetLinkStatus, kCaller);
})
