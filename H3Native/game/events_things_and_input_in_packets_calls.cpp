// What the packets of a match over the network carry: events, shared things (made, changed, deleted) and what the players do; and what
// the other consoles do with it.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "cseries/bit_streams.h"
#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(821018A0, datum_new_at_index);
H3_GAME_FUNCTION(82110A38, object_delete_at_once);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(823AF0D0, table384_new);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(823B6E28, network_memory_free);
H3_GAME_FUNCTION(823BFE40, simulation_queue_make_room);
H3_GAME_FUNCTION(823BFF68, simulation_queue_free_block);
H3_GAME_FUNCTION(823C0018, simulation_queue_add);
H3_GAME_FUNCTION(823D2398, shared_object_get_object);
H3_GAME_FUNCTION(823EE730, message_types_add_current);
H3_GAME_FUNCTION(82409AD0, thing_sender_write_making);
H3_GAME_FUNCTION(82409C08, shared_thing_read_new);
H3_GAME_FUNCTION(82409F80, shared_thing_take_new);
H3_GAME_FUNCTION(8240A078, shared_thing_read_change);
H3_GAME_FUNCTION(8240A2C8, shared_thing_end);
H3_GAME_FUNCTION(8240A448, shared_thing_free);
H3_GAME_FUNCTION(8240F268, player_input_write);
H3_GAME_FUNCTION(8240FC68, bitstream_write_launch);
H3_GAME_FUNCTION(824167F0, shared_thing_free_if_unused);
H3_GAME_FUNCTION(82416990, event_remove);
H3_GAME_FUNCTION(82416A20, event_add_for_consoles);
H3_GAME_FUNCTION(8241A578, event_sender_settle_packet);
H3_GAME_FUNCTION(8241ABE0, thing_sender_write_new);
H3_GAME_FUNCTION(8241AD88, thing_sender_write_deleted);
H3_GAME_FUNCTION(8241AEB0, thing_sender_write_change);
H3_GAME_FUNCTION(8241B070, thing_sender_note_change);
H3_GAME_FUNCTION(8241B5F8, thing_receiver_make_free);
H3_GAME_FUNCTION(8241BAC8, thing_set_state);
H3_GAME_FUNCTION(8241C468, event_let_things_go);
H3_GAME_FUNCTION(8241C970, event_happened);
H3_GAME_FUNCTION(8241CA80, event_pack);
H3_GAME_FUNCTION(8241D6A0, thing_block_read_head);
H3_GAME_FUNCTION(8241D760, thing_pack_new);
H3_GAME_FUNCTION(8241D910, thing_block_read_new);
H3_GAME_FUNCTION(8241DAF0, thing_pack_change);
H3_GAME_FUNCTION(82446548, event_get_worth);
H3_GAME_FUNCTION(82446D00, input_get_nearness_number);
H3_GAME_FUNCTION(82446E00, console_knows_shared_thing);
H3_GAME_FUNCTION(8257EAD8, heap_get_or_make_room);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(826E3558, voice_engine_create);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::bit_streams;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kVoiceWays = 0x8201AAB8;
    // the address of the game over the network, +0 the consoles, +4 what is sent to them, +8 the kind of game
    constexpr uint32_t kViewImportance = 0x82809578;  // a setting, how important it is to send where a player's camera is
    constexpr uint32_t kInputMilliseconds = 0x8280957C;  // a setting, after how long a player's input must be sent
    constexpr uint32_t kInputImportance = 0x82809580;  // how important it is then
    constexpr uint32_t kLateInputBase = 0x82809584;
    constexpr uint32_t kLateInputFactor = 0x82809588;
    constexpr uint32_t kEarlyInputBase = 0x8280958C;
    constexpr uint32_t kEarlyInputFactor = 0x82809590;
    constexpr uint32_t kVoiceTaskHeap = 0x829E4B64;
    constexpr uint32_t kVoiceTaskName = 0x829E4B78;
    constexpr uint32_t kVoiceWaysNear = 0x830E9FCC;
    constexpr uint32_t kVoiceWaysFar = 0x830E9FD0;

    // Deletes a shared thing on this console: first what stands for it in the game, then what the network knows about it. While that goes on,
    // its place in the list of things is marked (2), and no other console needs it any more (+2, one bit for each); then the place is free.
    void DeleteThing(PPCContext& ctx, uint8_t* base, uint32_t receiver, uint32_t thing, uint32_t isReplaced)
    {
        Call(ctx, base, thing_set_state, receiver, thing, 0u);
        const uint32_t list = Load32(receiver + 24), place = list + ((thing & 0x3FF) + 17) * 4;
        const uint32_t flags = Load8(place);
        Store16(place + 2, 0);
        Store8(place, flags | 2);
        Call(ctx, base, shared_thing_end, Load32(list), thing, isReplaced);
        Call(ctx, base, shared_thing_free, Load32(list), thing);
        Store8(place, Load8(place) & ~1u);
    }

    // The functions of a kind of shared things (a weapon, a player ..), 22 kinds
    uint32_t FunctionsOfKind(uint32_t kind) { return Load32(Load32(kSimulationTypes) + (kind + 1) * 4); }

    // Puts packed bytes into the row of what happens on all consoles at the same moment. Gives the block with them, or 0 if there was no room.
    //   what: 2 a new thing, 3 a change; blockAt: 4 bytes on the stack for the answer
    uint32_t PutIntoRow(PPCContext& ctx, uint8_t* base, uint32_t what, uint32_t packed, uint32_t size, uint32_t blockAt)
    {
        Call(ctx, base, simulation_queue_make_room, Load32(kSimulationWorld), what, size, blockAt);
        const uint32_t block = Load32(blockAt);
        if (block != 0)
            Call(ctx, base, memory_copy, Load32(block + 12), packed, size);
        return block;
    }
}

// Writes an event into a packet and notes that it is under way in it. If it doesn't fit, it is taken back.
//   In:  r3 sender: the sender of events for one console: +9 no memory, +12 its number, +16 the packets that are under way, +24 the list
//          of events
//        r4 the event: +4 its kind, +16 up to two things, +24 its bytes, +28 how many, +36 where it is under way
//        r7 packetNumber: the number of the packet
//        r8 stream: the packet
//        r9 bitsToKeep: how many bits the rest of the packet needs
// (name unconfirmed)
H3_REPLACE_INT(8241A0F0, event_sender_write, {
    const uint32_t sender = ctx.r3.u32, event = ctx.r4.u32, packetNumber = ctx.r7.u32, stream = ctx.r8.u32, bitsToKeep = ctx.r9.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kNoMemory = 9, kPackets = 16, kWaiting = 32, kUnderWay = 36;  // in the sender
    constexpr uint32_t kPlace = 24, kPlaceBytes = 24, kDepth = 52, kPlacesBefore = 56;  // in the packet
    if (Load8(sender + kNoMemory) != 0)
        return sender;
    // The first event in this packet: an entry for the packet {its number, +4 the events in it, +8 the next one}, at the front of the list
    uint32_t packet = Load32(sender + kPackets);
    if (packet == 0 || Load32(packet) != packetNumber)
    {
        packet = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), 12u);
        if (packet == 0)
        {
            // Without memory nothing can be sent this time
            Store8(sender + kNoMemory, 1);
            return 0;
        }
        Store32(packet + 8, Load32(sender + kPackets));
        Store32(sender + kPackets, packet);
        Store32(sender + kPackets + 4, Load32(sender + kPackets + 4) + 1);
        Store32(packet + 4, 0);
        Store32(packet, packetNumber);
    }
    // An entry for the event in the packet {which event, +4 the next one}
    const uint32_t entry = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), 8u);
    if (entry == 0)
    {
        Store8(sender + kNoMemory, 1);
        return 0;
    }
    SetToZero(entry, 8);
    Call(ctx, base, message_types_add_current, stream);
    Call(ctx, base, bitstream_write_bool, stream, 1u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(event + 4), 6u);
    // The two things it has to do with, by their short numbers
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t thing = Load32(event + 16 + i * 4);
        Call(ctx, base, bitstream_write_bool, stream, thing != kNone ? 1u : 0u);
        if (thing == kNone)
            continue;
        Call(ctx, base, bitstream_write_bits, stream, thing & 0x3FF, 10u);
        Call(ctx, base, bitstream_write_bits, stream, thing >> 28, 4u);
    }
    // Its own bytes: each kind of event has its functions
    if (const uint32_t size = Load32(event + 28); int32_t(size) > 0)
    {
        const uint32_t kinds = Load32(Load32(Load32(sender + 24) + 4) + 12) + 136;
        CallMethod(ctx, base, Load32(kinds + Load32(event + 4) * 4), 40, size, Load32(event + 24), stream, 1u);
    }
    const uint32_t freeBits = Load32(stream + 8) * 8 - Load32(stream + 40) - Load32(stream + kPlace), depth = Load32(stream + kDepth) - 1;
    Store32(stream + kDepth, depth);
    if (int32_t(freeBits) < int32_t(bitsToKeep))
    {
        // It doesn't fit: as if nothing had been written
        Call(ctx, base, memory_copy_fast, stream + kPlace, stream + kPlacesBefore + depth * kPlaceBytes, kPlaceBytes);
        return Call(ctx, base, network_memory_free, entry);
    }
    // It does: now it is under way
    Store32(entry + 4, Load32(packet + 4));
    Store32(packet + 4, entry);
    Store32(entry, event);
    Store32(sender + kWaiting, Load32(sender + kWaiting) - 1);
    Store32(sender + kUnderWay, Load32(sender + kUnderWay) + 1);
    Store32(event + 36, ShiftBit(Load32(sender + 12)) | Load32(event + 36));
    return stream + kPlace;
})

// Writes a 0 into a packet: nothing more of this kind follows.
//   In:  r5 stream: the packet
H3_REPLACE_INT(8241A340, contents_write_end, {
    const uint32_t stream = ctx.r5.u32;
    Call(ctx, base, bitstream_write_bool, stream, 0u);
    return stream;
})

// Another console has told about an event: lets the functions of its kind do what is needed, and frees its bytes.
//   In:  r3 receiver: the events of one connection, +24 the list of events
//        r4 the event: +0 its kind, +8 the things, +28 the size of its bytes, +32 the bytes
// (name unconfirmed)
H3_REPLACE_INT(8241A4B8, event_receiver_apply, {
    const uint32_t receiver = ctx.r3.u32, event = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t kind = Load32(event);
    const uint32_t kindFunctions = Load32(Load32(Load32(Load32(receiver + 24) + 4) + 12) + ((kind + 34) << 2));
    // Function +12 of its kind says how many things belong to it, +8 how many bytes it has at least
    const uint32_t thingCount = CallMethod(ctx, base, kindFunctions, 12);
    const uint32_t fewestBytes = CallMethod(ctx, base, kindFunctions, 8);
    // With bytes of its own, or without
    if (int32_t(fewestBytes) > 0)
    {
        const uint32_t size = SignedShort(event + 28);
        const uint32_t bytes = Load32(event + 32);
        // The bytes belong to the function that is called now; afterwards they are given back
        Store32(event + 32, 0);
        const uint32_t things = event + 8;
        const uint32_t told = Call(ctx, base, event_happened, kind, thingCount, things, size, bytes);
        if (bytes == 0)
            return told;
        return Call(ctx, base, network_memory_free, bytes);
    }
    const uint32_t things2 = event + 8;
    return Call(ctx, base, event_happened, kind, thingCount, things2, 0u, 0u);
})

// A packet has arrived: the other console has heard of its events.
//   In:  r3 sender: the sender of events for one console
//        r4 packetNumber: the number of the packet
H3_REPLACE_INT(8241A568, event_sender_packet_arrived, {
    const uint32_t sender = ctx.r3.u32, packetNumber = ctx.r4.u32;
    return Call(ctx, base, event_sender_settle_packet, sender, packetNumber, 1u);
})

// A packet has arrived or was lost: its events are done, or must be sent again.
//   In:  r3 sender: the sender of events for one console
//        r4 packetNumber: the number of the packet
//        r5 hasArrived: 1 if it has arrived
H3_REPLACE_INT(8241A570, event_sender_packet_result, {
    const uint32_t sender = ctx.r3.u32, packetNumber = ctx.r4.u32, hasArrived = ctx.r5.u32;
    return Call(ctx, base, event_sender_settle_packet, sender, packetNumber, hasArrived);
})

// Goes through the events of a packet: if it has arrived, they are done for this console, otherwise they wait again.
//   In:  r3 sender: the sender of events for one console: +12 its number, +16 the packets that are under way, +28 how many have arrived,
//          +32 how many wait, +36 how many are under way
//        r4 packetNumber: the number of the packet
//        r5 hasArrived: 1 if it has arrived
// (name unconfirmed)
H3_REPLACE_INT(8241A578, event_sender_settle_packet, {
    const uint32_t hasArrived = ctx.r5.u32, packetNumber = ctx.r4.u32, sender = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // Find the entry of the packet in the list: {its number, +4 its events, +8 the next packet}
    uint32_t link = sender + 16, packet = Load32(link);
    while (packet != 0 && Load32(packet) != packetNumber)
    {
        link = packet + 8;
        packet = Load32(link);
    }
    if (packet == 0)
        return sender;
    const uint32_t console = Load32(sender + 12), bit = ShiftBit(console);
    for (uint32_t entry = Load32(packet + 4); entry != 0;)
    {
        // This event isn't under way to the console any more
        const uint32_t event = Load32(entry), nextEntry = Load32(entry + 4);
        Store32(event + 36, Load32(event + 36) & ~bit);
        Store32(sender + 36, Load32(sender + 36) - 1);
        if (!True(hasArrived))
            Store32(sender + 32, Load32(sender + 32) + 1);  // it waits again for the next packet
        else
        {
            Store32(sender + 28, Load32(sender + 28) + 1);
            const uint32_t consolesLeft = Load32(event + 32) & ~bit;
            Store32(event + 32, consolesLeft);
            // Nobody else must hear of it: throw it away
            if (consolesLeft == 0)
            {
                const uint32_t events = Load32(sender + 24);
                Call(ctx, base, event_let_things_go, Load32(events + 4), event);
                Call(ctx, base, event_remove, events, event);
            }
        }
        Call(ctx, base, network_memory_free, entry);
        entry = nextEntry;
    }
    // Take the packet out of the list, and give back its memory
    Store32(link, Load32(packet + 8));
    Store32(sender + 20, Load32(sender + 20) - 1);
    return Call(ctx, base, network_memory_free, packet);
})

// Forgets everything that one console knows about the shared things.
//   In:  r3 sender: the sender of shared things for one console: +12 its number, +24 the list of things, +28 the packets that are under
//          way, then 1024 entries of 16 bytes
// (name unconfirmed)
H3_REPLACE_INT(8241A690, thing_sender_reset, {
    constexpr uint32_t kThings = 1024, kEntryBytes = 16, kLists = 0x4028;
    const uint32_t sender = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // All packets that are under way count as lost: function +32 hears that, and takes each one out of the list
    while (Load32(sender + 28) != 0)
        CallMethod(ctx, base, sender, 32, Load32(Load32(sender + 28)), 0u);
    for (uint32_t i = 0; i < kThings; ++i)
    {
        // An entry: {+40 and +42 (2 bytes each) its state, +44 the number of the thing}
        const uint32_t entry = sender + i * kEntryBytes;
        if (Load16(entry + 42) == 0)
            continue;
        const uint32_t thing = Load32(entry + 44), bit = ShiftBit(Load32(sender + 12));
        // This console doesn't need the thing any more. If nobody else does, its place is free
        const uint32_t neededBy = Load32(sender + 24) + ((thing & 0x3FF) + 17) * 4 + 2, consoles = Load16(neededBy);
        if ((consoles & bit) != 0)
        {
            Store16(neededBy, consoles & ~bit);
            Call(ctx, base, shared_thing_free_if_unused, Load32(sender + 24), 0u, thing);
        }
        Store16(entry + 42, 0);
        Store32(entry + 44, kNone);
        Store16(entry + 40, 0);
    }
    Call(ctx, base, memory_fill, sender + kLists, 0u, 128u);
    for (const uint32_t at : {16556u, 16552u, 16564u, 16560u})
        Store32(sender + at, 0);
    return ctx.r3.u32;
})

// Tells whether there is a shared thing that must be made, changed or deleted at the other console.
//   In:  r3 sender: the sender of shared things for one console {.., +9 (byte) it may send, .., +16556, +16564 and +16572 how many there are}
//   Out: r3 = 1 or 0
H3_REPLACE_INT(8241A808, thing_sender_has_something, {
    const uint32_t sender = ctx.r3.u32;
    if (Load8(sender + 9) == 0)
        return 0;
    return (Load32(sender + 16556) | Load32(sender + 16564) | Load32(sender + 16572)) != 0 ? 1 : 0;
})

// Writes news about a shared thing into a packet: that it is new (1), deleted (2) or changed.
//   In:  r3 sender: the sender of shared things for one console: +10 no memory, +28 the packets that are under way, +32 the packet that
//          is being written
//        r4 index: which entry of this console
//        r5 kindOfNews: 1 new, 2 deleted, otherwise changed
//        r6 bitsForState: how many bits its values may take
//        r7 packetNumber: the number of the packet
//        r8 stream: the packet
//        r9 bitsToKeep: how many bits the rest of the packet needs
//   Out: r3 = 1 if it was written
// (name unconfirmed)
H3_REPLACE_INT(8241AAB8, thing_sender_write, {
    const uint32_t sender = ctx.r3.u32, index = ctx.r4.u32, kindOfNews = ctx.r5.u32, bitsForState = ctx.r6.u32, packetNumber = ctx.r7.u32;
    const uint32_t stream = ctx.r8.u32, bitsToKeep = ctx.r9.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kNew = 1, kDeleted = 2, kNewsBytes = 16;
    uint32_t last = sender;
    // The first news in this packet: an entry for it {the packet, +4 .., +8 .., +12 the next one} at the end of the list
    if (Load32(sender + 32) == 0)
    {
        last = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), kNewsBytes);
        Store32(sender + 32, last);
        if (last != 0)
        {
            Store32(last, packetNumber);
            SetToZero(last + 4, 12);
            uint32_t link = sender + 28;
            while (Load32(link) != 0)
                link = Load32(link) + 12;
            Store32(link, last);
        }
        else
            Store8(sender + 10, 1);
    }
    // No memory: nothing can be sent this time
    if (Load8(sender + 10) != 0)
        return last;
    // Each kind of news has its own function
    if (kindOfNews == kNew)
        return Call(ctx, base, thing_sender_write_new, sender, index, bitsForState, stream, bitsToKeep);
    if (kindOfNews == kDeleted)
        return Call(ctx, base, thing_sender_write_deleted, sender, index, 0u, stream, bitsToKeep);
    return Call(ctx, base, thing_sender_write_change, sender, index, bitsForState, stream, bitsToKeep);
})

// Writes a new shared thing into a packet. If it doesn't fit, it is taken back.
//   In:  r3 sender: the sender of shared things for one console: +10 no memory, +24 the list of things, +32 the packet that is being
//          written
//        r4 index: which entry of this console
//        r5 bitsForState: how many bits its values may take
//        r6 stream: the packet
//        r7 bitsToKeep: how many bits the rest of the packet needs
//   Out: r3 = 1 if it was written
// (name unconfirmed)
H3_REPLACE_INT(8241ABE0, thing_sender_write_new, {
    const uint32_t sender = ctx.r3.u32, index = ctx.r4.u32, bitsForState = ctx.r5.u32, stream = ctx.r6.u32, bitsToKeep = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    Store32(frame.Address(0), 0);
    const uint32_t thing = Load32((index << 4) + sender + 44);
    Call(ctx, base, message_types_add_current, stream);
    // 1 stands for "new", then its short number
    Call(ctx, base, bitstream_write_bits, stream, 1u, 3u);
    Call(ctx, base, bitstream_write_bits, stream, thing & 0x3FF, 10u);
    Call(ctx, base, bitstream_write_bits, stream, thing >> 28, 4u);
    const uint32_t isWritten = Call(ctx, base, thing_sender_write_making, Load32(Load32(sender + 24)), thing,
        Load32(((index + 3) << 4) + sender), bitsForState, stream, bitsToKeep, frame.Address(0));
    // No room: as if nothing had been written
    if (!True(isWritten) || int32_t((Load32(stream + 8) << 3) - Load32(stream + 40) - Load32(stream + 24)) < int32_t(bitsToKeep))
    {
        const uint32_t depth = Load32(stream + 52);
        const uint32_t depthBefore = depth - 1;
        Store32(stream + 52, depthBefore);
        Call(ctx, base, memory_copy_fast, stream + 24, depthBefore * 24 + stream + 56, 24u);
        return 0;
    }
    Store32(stream + 52, Load32(stream + 52) - 1);
    const uint32_t newEntry = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), 12u);
    // An entry in the packet: this thing is under way
    if (newEntry != 0)
    {
        Store32(newEntry + 4, 0);
        Store32(newEntry + 8, 0);
    }
    if (newEntry != 0)
    {
        Store32(newEntry + 8, Load32(Load32(sender + 32) + 4));
        Store32(Load32(sender + 32) + 4, newEntry);
        Store32(newEntry, thing);
        Store32(newEntry + 4, 1);
    }
    else
    {
        Store8(sender + 10, 1);
    }
    const uint32_t offset = (thing & 0x3FF) << 4;
    const uint32_t thingEntry = offset + sender;
    Store16(thingEntry + 40, uint32_t(Load16(thingEntry + 40)) | 1);
    Call(ctx, base, thing_set_state, sender, thing, 2u);
    const uint32_t changesWritten = Load32(frame.Address(0));
    // Some of its values are already on their way, too
    if (changesWritten != 0)
        Call(ctx, base, thing_sender_note_change, sender, thing, changesWritten);
    return 1;
})

// Writes into a packet that a shared thing is gone. If it doesn't fit, it is taken back.
//   In:  r3 sender: the sender of shared things for one console: +10 no memory, +32 the packet that is being written
//        r4 index: which entry of this console
//        r6 stream: the packet
//        r7 bitsToKeep: how many bits the rest of the packet needs
//   Out: r3 = 1 if it was written
// (name unconfirmed)
H3_REPLACE_INT(8241AD88, thing_sender_write_deleted, {
    const uint32_t sender = ctx.r3.u32, index = ctx.r4.u32, stream = ctx.r6.u32, bitsToKeep = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t thing = Load32((index << 4) + sender + 44);
    Call(ctx, base, message_types_add_current, stream);
    // 2 stands for "gone", then its short number
    Call(ctx, base, bitstream_write_bits, stream, 2u, 3u);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, thing & 0x3FF, 10u);
    Call(ctx, base, bitstream_write_bits, stream, thing >> 28, 4u);
    const uint32_t depth = Load32(stream + 52);
    // It fits: note that it is under way
    if (int32_t((Load32(stream + 8) << 3) - Load32(stream + 40) - Load32(stream + 24)) >= int32_t(bitsToKeep))
    {
        Store32(stream + 52, depth - 1);
        const uint32_t newEntry = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), 12u);
        if (newEntry != 0)
        {
            Store32(newEntry + 4, 0);
            Store32(newEntry + 8, 0);
            Store32(newEntry + 8, Load32(Load32(sender + 32) + 4));
            Store32(Load32(sender + 32) + 4, newEntry);
            Store32(newEntry, thing);
            Store32(newEntry + 4, 2);
            Call(ctx, base, thing_set_state, sender, thing, 4u);
            return 1;
        }
        Store8(sender + 10, 1);
        Call(ctx, base, thing_set_state, sender, thing, 4u);
        return 1;
    }
    const uint32_t depthBefore = depth - 1;
    Store32(stream + 52, depthBefore);
    Call(ctx, base, memory_copy_fast, stream + 24, depthBefore * 24 + stream + 56, 24u);
    return 0;
})

// Writes into a packet that no more news about shared things follow.
//   In:  r3 sender: the sender of shared things for one console, +32 the packet that is being written
//        r5 stream: the packet
H3_REPLACE_INT(8241B030, thing_sender_end_packet, {
    const uint32_t sender = ctx.r3.u32, stream = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, stream, 0u, 3u);
    Store32(sender + 32, 0);
    return stream;
})

// Reads the news about shared things from a packet, without using them so far.
//   In:  r3 receiver: the shared things of one connection: +10 something is wrong, +24 the list of things
//        r5 stream: the packet
//        r6 room: for how many there is room
//        r7 news: the list, 92 bytes each: +0 the kind of news, +4 the thing, +16 its kind, +20 which values, +24 how many pieces of
//          memory, +28 the pieces
//        r8 countAt: how many there are goes here
//   Out: r3 = 0 if it worked, otherwise what was wrong
// (name unconfirmed)
H3_REPLACE_INT(8241B1D8, thing_receiver_read, {
    enum : uint32_t { kEnd = 0, kNew = 1, kDeleted = 2, kChanged = 3 };     // the kinds of news
    enum : uint32_t { kWorked = 0, kCannotTake = 2, kIsBad = 3 };           // the answer
    constexpr uint32_t kNewsBytes = 92, kPieceBytes = 8, kPiecesBytes = 8 * kPieceBytes, kIsKnown = 3;
    const uint32_t countAt = ctx.r8.u32, news = ctx.r7.u32, room = ctx.r6.u32, stream = ctx.r5.u32, receiver = ctx.r3.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t pieceCountAt = frame.Address(0), isThereAt = frame.Address(16), thingAt = frame.Address(20), kindAt = frame.Address(24),
        changesAt = frame.Address(28), pieces = frame.Address(32);
    if (Load8(receiver + 10) != 0)
    {
        Store32(countAt, 0);
        return kCannotTake;
    }
    uint32_t count = 0, failure = kWorked;
    while (true)
    {
        const uint32_t kindOfNews = Call(ctx, base, bitstream_read_bits, stream, 3u);
        if (kindOfNews == kEnd)
            break;
        // No such kind, or more news than there is room for
        if (kindOfNews > kChanged || int32_t(count) >= int32_t(room))
        {
            failure = kIsBad;
            break;
        }
        for (const uint32_t at : {isThereAt, thingAt, kindAt, changesAt, pieceCountAt})
            Store32(at, 0);
        Store32(isThereAt, 1);

        // Which thing? The lower 10 bits of its number are its place, the highest 4 count how often the place was used
        const uint32_t place = Call(ctx, base, bitstream_read_bits, stream, 10u);
        const uint32_t thing = Call(ctx, base, bitstream_read_bits, stream, 4u) << 28 | place;
        Store32(thingAt, thing);
        const uint32_t things = Load32(Load32(receiver + 24));
        if (kindOfNews == kNew)
        {
            // Read its description and its first values
            failure = Call(ctx, base, shared_thing_read_new, things, thing, kindAt, changesAt, 0u, pieceCountAt, pieces, stream);
        }
        else if (kindOfNews == kChanged)
        {
            // New values can only be used for a thing that this console knows
            const uint32_t known = receiver + place * 16;
            if (Load32(known + 44) != thing || Load16(known + 42) != kIsKnown)
                failure = kCannotTake;
            else
                failure = Call(ctx, base, shared_thing_read_change, things, thing, changesAt, 0u, pieceCountAt, pieces, stream);
        }
        const uint32_t pieceCount = Load32(pieceCountAt);
        if (failure != kWorked)
        {
            // Give back the memory of what has been read so far: a piece is {size, +2 kind (16 bits each), +4 address}
            for (int32_t i = 0; i < int32_t(pieceCount); ++i)
            {
                enum : uint32_t { kStreamBlock = 11, kStandIn = 12 };
                const uint32_t kind = SignedShort(pieces + i * kPieceBytes + 2), addressAt = pieces + i * kPieceBytes + 4;
                const uint32_t address = Load32(addressAt);
                if (address == 0)
                    continue;
                // Two kinds hold the number of something that must go, too: a block for the match, or what stands for the thing there
                if (Load32(stream + 16) != 4 && kind == kStreamBlock)
                    Call(ctx, base, simulation_queue_free_block, Load32(kSimulationWorld), Load32(address));
                else if (Load32(stream + 16) != 4 && kind == kStandIn)
                    Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kNetworkEntities), Load32(address));
                Call(ctx, base, network_memory_free, address);
                Store32(addressAt, 0);
            }
            break;
        }
        // Its line in the list of the news, with up to eight pieces of memory that belong to it
        const uint32_t entry = news + count * kNewsBytes;
        Store32(entry, kindOfNews);
        Store32(entry + 4, Load32(thingAt));
        Store32(entry + 8, Load32(isThereAt));
        Store32(entry + 12, Load32(thingAt));
        Store32(entry + 16, Load32(kindAt));
        Store32(entry + 20, Load32(changesAt));
        Store32(entry + 24, pieceCount);
        Call(ctx, base, memory_copy, entry + 28, pieces, kPiecesBytes);
        ++count;
    }
    Store32(countAt, count);
    return failure;
})

// Uses news about a shared thing: makes it, changes its values, or deletes it.
//   In:  r3 receiver: the shared things of one connection, +24 the list of things
//        r4 the news: +0 the kind, +4 the thing, +16 its kind, +24 the pieces of memory
// (name unconfirmed)
H3_REPLACE_INT(8241B448, thing_receiver_apply, {
    enum : uint32_t { kNew = 1, kDeleted = 2 };  // the kinds of news; 3: new values
    constexpr uint32_t kThingBytes = 40, kIsKnown = 3;
    const uint32_t news = ctx.r4.u32, receiver = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t kindOfNews = Load32(news), thing = Load32(news + 4);
    if (kindOfNews == kNew)
    {
        // It takes the place of an older one with the same number of the place, but not of one that is newer than itself
        if (!True(Call(ctx, base, thing_receiver_make_free, receiver, Load32(news + 12))))
            return receiver;
        // The place in the list of things: {1 = used, +1 how often it was used, +2 (16 bits) which consoles need the thing}
        const uint32_t list = Load32(receiver + 24), pieceCount = Load32(news + 24), thingKind = Load32(news + 16);
        const uint32_t place = list + ((thing & 0x3FF) + 17) * 4;
        Store8(place, 1);
        Store8(place + 1, thing >> 28);
        Store16(place + 2, 0);
        Call(ctx, base, shared_thing_take_new, Load32(list), thing, thingKind, 0u, pieceCount, news + 28);
        Call(ctx, base, thing_set_state, receiver, Load32(news + 12), kIsKnown);
    }
    else if (kindOfNews == kDeleted)
    {
        // Only if this console has it at all, and it is really this one
        const uint32_t known = receiver + (thing & 0x3FF) * 16;
        if (Load16(known + 42) == kIsKnown && Load32(known + 44) == thing)
            DeleteThing(ctx, base, receiver, thing, 0);
    }
    else
    {
        // New values: copy them into the thing (+48 how many bytes, +52 where they are), and let the match hear of them (the second piece)
        const uint32_t entry = Load32(Load32(receiver + 24)) + (thing & 0x3FF) * kThingBytes;
        Call(ctx, base, memory_copy, Load32(entry + 52), Load32(news + 32), Load32(entry + 48));
        Call(ctx, base, simulation_queue_add, Load32(kSimulationWorld), Load32(Load32(news + 40)));
        Call(ctx, base, network_memory_free, Load32(news + 40));
        Store32(news + 36, 0);
        Store32(news + 40, 0);
    }
    return receiver;
})

// Frees the entry for a shared thing, if an older one is in it.
//   In:  r3 receiver: the shared things of one connection, +24 the list of things
//        r4 thing: the new one
//   Out: r3 = 1 if it is free now
// (name unconfirmed)
H3_REPLACE_INT(8241B5F8, thing_receiver_make_free, {
    const uint32_t thing = ctx.r4.u32, receiver = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t known = receiver + (thing & 0x3FF) * 16;
    if (Load16(known + 42) == 0)
        return 1;
    // The highest 4 bits of its number count how often the place was used, and begin again at 0 after 15. The new one is taken if it comes 0 to 3
    // uses later, or 4 to 7 earlier (the original's rule). One that is 1 to 3 uses older is old news
    const uint32_t oldThing = Load32(known + 44), difference = (thing >> 28) - (oldThing >> 28);
    const int32_t steps = int32_t(difference + 16) > 8 ? int32_t(difference) : int32_t(difference + 16);
    if ((steps < 0 || steps >= 4) && steps > -4)
        return 0;
    DeleteThing(ctx, base, receiver, oldThing, 1);
    return 1;
})

// Tells whether there is a player's input or camera that must be sent.
//   In:  r3 sender: the sender of what the players do: +16 whose input is new, +2584 whose camera is, one bit for each
H3_REPLACE_INT(8241BC70, input_sender_has_something, {
    const uint32_t sender = ctx.r3.u32;
    return Load32(sender + 16) != 0 || Load32(sender + 2584) != 0 ? 1 : 0;
})

// Makes a list of the players whose input or camera could go into the next packet, with how important each is and how many bits it
// takes.
//   In:  r3 sender: the sender of what the players do: +12 the players, +16 whose input is new, +2456 when it was sent last, +2584 whose
//          camera is new
//        r4 view: what the other console sees
//        r5 room: how many entries the list has room for
//        r6 entries: the list, 16 bytes each: how important, how many bits, who
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(8241BC98, input_sender_collect, {
    const uint32_t sender = ctx.r3.u32, view = ctx.r4.u32, room = ctx.r5.u32, entries = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kPlayers = 32, kEntryBytes = 16, kOneInFixedPoint = 0x82058620;  // 65536.0
    uint32_t count = 0;
    for (uint32_t player = 0; player < kPlayers && int32_t(count) < int32_t(room); ++player)
    {
        // Is there anything new?
        const uint32_t bit = ShiftBit(player);
        const bool hasInput = (Load32(sender + 16) & bit) != 0, hasCamera = (Load32(sender + 2584) & bit) != 0;
        if (!hasInput && !hasCamera)
            continue;
        // {how important, +4 how many bits, +8 which player, +12 the number of the sender, +14 -1}
        const uint32_t entry = entries + count * kEntryBytes;
        Store16(entry + 12, Load32(sender + 4));
        double importance = Real(kViewImportance);
        if (hasInput)
        {
            // The longer ago it was sent, the more important: for a while slowly, then faster
            const uint32_t nearness = frame.Address(0), lateAfter = frame.Address(4);
            Call(ctx, base, input_get_nearness_number, Load32(sender + 12), player, view, nearness, lateAfter);
            const int32_t age = int32_t(Now(ctx, base) - Load32(sender + 2456 + player * 4));
            const bool isLate = age >= int32_t(Load32(lateAfter));
            if (age >= int32_t(Load32(kInputMilliseconds)))
                importance = Real(kInputImportance);
            else
                importance = Single(Real(isLate ? kLateInputFactor : kEarlyInputFactor) * Real(nearness)
                    + Real(isLate ? kLateInputBase : kEarlyInputBase));
        }
        Store32(entry, ToWhole(Single(importance * Real(kOneInFixedPoint))));
        Store32(entry + 4, (hasInput ? 60 : 7) + (hasCamera ? 136 : 1));
        Store32(entry + 8, player);
        Store16(entry + 14, kNone);
        ++count;
    }
    return count;
})

// Writes what a player does into a packet: the input, the camera, or both. If it doesn't fit, it is taken back.
//   In:  r3 sender: the sender of what the players do {.., +16 whose input is new, .., +24 the inputs, .., +2456 when each was sent, .., +2584 whose
//          camera is new, .., +2592 the cameras}
//        r4 player: which one
//        r8 stream: the packet
//        r9 bitsToKeep: how many bits the rest of the packet needs
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8241BE00, input_sender_write, {
    const uint32_t sender = ctx.r3.u32, player = ctx.r4.u32, stream = ctx.r8.u32, bitsToKeep = ctx.r9.u32;
    constexpr uint32_t kNewInputs = 16, kInputs = 24, kInputBytes = 76, kSentAt = 2456, kNewCameras = 2584, kCameras = 2592, kCameraBytes = 72;
    GuestFrame frame(ctx, base, 48);
    const uint32_t bit = ShiftBit(player);
    const auto IsNew = [&](uint32_t which) { return (Load32(sender + which) & bit) != 0; };
    // Remember this place in the packet (+24 of it), to be able to come back to it
    Call(ctx, base, message_types_add_current, stream);
    Call(ctx, base, bitstream_write_bool, stream, 1u);
    Call(ctx, base, bitstream_write_bits, stream, player, 5u);
    // The input and the camera, each with a bit in front that says whether it is there
    Call(ctx, base, bitstream_write_bool, stream, IsNew(kNewInputs) ? 1u : 0u);
    if (IsNew(kNewInputs))
        Call(ctx, base, player_input_write, stream, sender + kInputs + player * kInputBytes);
    Call(ctx, base, bitstream_write_bool, stream, IsNew(kNewCameras) ? 1u : 0u);
    if (IsNew(kNewCameras))
        Call(ctx, base, bitstream_write_launch, stream, sender + kCameras + player * kCameraBytes, 1u);
    // Does it fit? {.., +8 how many bytes, .., +24 the place, .., +52 how many places are remembered, +56 those, 24 bytes each}
    const uint32_t bitsLeft = Load32(stream + 8) * 8 - Load32(stream + 40) - Load32(stream + 24), remembered = Load32(stream + 52) - 1;
    Store32(stream + 52, remembered);
    if (int32_t(bitsLeft) < int32_t(bitsToKeep))
        return Call(ctx, base, memory_copy_fast, stream + 24, stream + 56 + remembered * 24, 24u);
    // It is in the packet: nothing of this player is new any more
    Store32(sender + kNewCameras, Load32(sender + kNewCameras) & ~bit);
    Store32(sender + kNewInputs, Load32(sender + kNewInputs) & ~bit);
    const uint32_t now = Now(ctx, base);
    Store32(sender + kSentAt + player * 4, now);
    return now;
})

// Keeps what a player at another console does, as it has come in.
//   In:  r3 receiver: what the players do: +20 whose input has come in, +24 the inputs, +2588 whose camera has come in, +2592 the
//        cameras
//        r4 news: +4 which player, +32 the input, +40 the camera; 0 for what isn't there
// (name unconfirmed)
H3_REPLACE_INT(8241C158, input_receiver_apply, {
    constexpr uint32_t kInputBytes = 76, kCameraBytes = 72;
    const uint32_t news = ctx.r4.u32, receiver = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t player = Load32(news + 4), input = Load32(news + 32), camera = Load32(news + 40);
    // Copy what is there, and note with a bit whose it is
    if (input != 0)
    {
        Call(ctx, base, memory_copy, receiver + 24 + player * kInputBytes, input, kInputBytes);
        Store32(receiver + 20, Load32(receiver + 20) | ShiftBit(player));
    }
    if (camera != 0)
    {
        Call(ctx, base, memory_copy, receiver + 2592 + player * kCameraBytes, camera, kCameraBytes);
        Store32(receiver + 2588, Load32(receiver + 2588) | ShiftBit(player));
    }
    return ctx.r3.u32;
})

// Reads the bytes of an event from a packet.
//   In:  r3 list: the list of events, +12 the kinds of events
//        r4 kind: the kind of the event
//        r7 pieceCountAt: how many pieces of memory there are; the new one is added
//        r8 pieces: the list of the pieces, 8 bytes each: size, kind, address
//        r9 stream: the packet
//   Out: r3 = 0 if it worked, 2 without memory, 3 if the packet is bad
// (name unconfirmed)
H3_REPLACE_INT(8241C1E8, event_read_bytes, {
    enum : uint32_t { kWorked = 0, kNoMemory = 2, kIsBad = 3 };
    const uint32_t stream = ctx.r9.u32, pieces = ctx.r8.u32, pieceCountAt = ctx.r7.u32, kind = ctx.r4.u32,
        list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    // Is there such a kind of event? And how many bytes does it have? (Function +8 says that)
    const uint32_t kinds = Load32(list + 12);
    if (int32_t(kind) < 0 || int32_t(kind) >= int32_t(Load32(kinds + 132)))
        return kIsBad;
    const uint32_t kindFunctions = Load32(((kind + 34) << 2) + kinds);
    const uint32_t size = CallMethod(ctx, base, kindFunctions, 8);
    if (int32_t(size) <= 0)
        return kWorked;  // there is nothing to read
    const uint32_t bytes = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), size);
    if (bytes == 0)
        return kNoMemory;
    // Function +44 reads them from the packet
    if (!True(CallMethod(ctx, base, kindFunctions, 44, size, bytes, stream, 1u)))
    {
        Call(ctx, base, network_memory_free, bytes);
        return kIsBad;
    }
    // Hand over the memory: one piece more in the list {size, kind (16: the bytes of an event), address}
    const uint32_t pieceCount = Load32(pieceCountAt), piece = pieces + pieceCount * 8;
    Store32(pieceCountAt, pieceCount + 1);
    Store16(piece, size);
    Store16(piece + 2, 16);
    Store32(piece + 4, bytes);
    return kWorked;
})

// Tells how important it is to tell a certain console about an event, and how many bits it takes.
//   In:  r3 list: the list of events, +12 the kinds of events
//        r4 the event: +4 its kind, +16 the things that it has to do with
//        r5 view: what the other console sees
//        r6 importanceAt: how important it is goes here
//   Out: r3 = how many bits, or -1 if it can't be sent now
// (name unconfirmed)
H3_REPLACE_INT(8241C300, event_get_importance, {
    const uint32_t list = ctx.r3.u32, event = ctx.r4.u32, view = ctx.r5.u32, importanceAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // The kind answers with one number: the highest 7 bits say how many things the event has, then come these two, then how many bits it takes
    constexpr uint32_t kMayGoAhead = 1 << 24, kMayBeSent = 1 << 23, kBits = kMayBeSent - 1;
    enum ThingMark : uint32_t { kGoesAway = 2, kIsForAll = 4 };
    const uint32_t kindFunctions = Load32(Load32(list + 12) + 136 + Load32(event + 4) * 4);
    const uint32_t answer = Load32(CallIndirect(ctx, base, Load32(Load32(kindFunctions) + 36), frame.Address(0), kindFunctions, event, view));
    const auto Refuse = [&]
    {
        StoreFloat(importanceAt, 0.0);
        return kNone;
    };
    if ((answer & kMayBeSent) == 0)
        return Refuse();
    // Does the other console know all of its things?
    for (uint32_t i = 0; i < answer >> 25; ++i)
    {
        const uint32_t thing = Load32(event + 16 + i * 4);
        if (thing == kNone || True(Call(ctx, base, console_knows_shared_thing, Load32(view), thing)))
            continue;
        // No: then only if the kind allows it, and if this very thing goes away anyway
        const uint32_t number = thing & 0x3FF, things = Load32(Load32(view) + 12);
        if ((answer & kMayGoAhead) == 0 || Load32(things + 92 + number * 16) != thing)
            return Refuse();
        const uint32_t marks = Load8(Load32(things + 72) + 68 + number * 4);
        if ((marks & kIsForAll) == 0 || (marks & kGoesAway) == 0)
            return Refuse();
    }
    // How much is it worth? That depends on the kind of the event
    Call(ctx, base, event_get_worth, kindFunctions, event);
    StoreFloat(importanceAt, ctx.f1.f64);
    return answer & kBits;
})

// An event is done: the shared things that it has to do with needn't be kept for it any more.
//   In:  r3 list: the list of events: +12 the kinds of events, +16 the shared things
//        r4 the event: +4 its kind, +16 two things
// (name unconfirmed)
H3_REPLACE_INT(8241C468, event_let_things_go, {
    const uint32_t event = ctx.r4.u32, list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Function +16 of its kind says whether an event of this kind keeps its things
    const uint32_t kindFunctions = Load32(((Load32(event + 4) + 34) << 2) + Load32(list + 12));
    if (!True(CallMethod(ctx, base, kindFunctions, 16)))
        return ctx.r3.u32;
    for (const uint32_t thingAt : {event + 16, event + 20})
    {
        const uint32_t thing = Load32(thingAt);
        if (thing == kNone)
            continue;
        // The entry of a thing has 40 bytes {its number, .., +9 (byte) how many use it}. Is it still the same thing? Then one user less
        const uint32_t entry = Load32(list + 16) + 16 + (thing & 0x3FF) * 40;
        if (Load32(entry) == thing)
            Store8(entry + 9, Load8(entry + 9) - 1);
    }
    return ctx.r3.u32;
})

// Makes an event for certain consoles, with a copy of its bytes, and puts it into the list.
//   In:  r3 list: the list of events: +4 the connections, +8 the events, +12 the kinds of events, +16 the shared things
//        r4 kind: the kind of the event
//        r5 thingCount: how many shared things it has to do with
//        r6 things: their numbers
//        r7 consoles: which consoles must hear of it, one bit for each
//        r8 size: how many bytes it has
//        r9 bytes: its bytes
//        r10 milliseconds: how long it may wait, or -1
// (name unconfirmed)
H3_REPLACE_INT(8241C560, event_make, {
    const uint32_t list = ctx.r3.u32, kind = ctx.r4.u32, thingCount = ctx.r5.u32, things = ctx.r6.u32, consoles = ctx.r7.u32, size = ctx.r8.u32;
    const uint32_t bytes = ctx.r9.u32, milliseconds = ctx.r10.u32;
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kEventBytes = 44, kConsoles = 16, kIsKept = 25;
    // Which of the connections lead to these consoles, and does the match run there?
    const uint32_t connections = Load32(list + 4), found = frame.Address(0), place = frame.Address(8);
    Store32(place + 4, 0);
    Store32(place, kNone);
    uint32_t receivers = 0, isThere = Call(ctx, base, masked_entry_next, connections, place, found);
    for (; True(isThere); isThere = Call(ctx, base, masked_entry_next, connections, place, found))
    {
        const uint32_t view = Load32(found), console = Load32(view + 32);
        if (Load32(view + 64) != 0 && Load8(view + 121) != 0 && console < kConsoles && (ShiftBit(console) & consoles) != 0)
            receivers |= ShiftBit(Load32(view + 20));
    }
    if (receivers == 0)
        return isThere;
    // An event {.., +4 its kind, +12 how long it may wait, +16 three things, +24 its bytes, +28 how many, .., +40 the next one}
    const uint32_t events = Load32(list + 8), event = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), kEventBytes);
    if (event == 0)
        return event;
    Store32(event, 0);
    Store32(event + 4, kNone);
    FillWords(event + 12, kNone, 3);
    FillWords(event + 24, 0, 4);
    // At the end of the list
    uint32_t link = events + 76;
    while (Load32(link) != 0)
        link = Load32(link) + 40;
    Store32(link, event);
    Store32(event + 40, 0);
    Store32(events + 72, Load32(events + 72) + 1);
    // The functions for its kind (the kinds of events begin at +136, see types/shared_things_names.h)
    const uint32_t kindFunctions = Load32(Load32(list + 12) + 136 + kind * 4);
    Store32(event + 4, kind);
    Store32(event + 12, milliseconds);
    for (uint32_t i = 0; int32_t(i) < int32_t(thingCount); ++i)
        if (const uint32_t thing = Load32(things + i * 4); thing != kNone)
            Store32(event + 16 + i * 4, thing);
    // A copy of its bytes
    if (int32_t(size) > 0)
    {
        const uint32_t ownBytes = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), size);
        if (ownBytes == 0)
            return Call(ctx, base, event_remove, Load32(list + 8), event);
        Store32(event + 28, size);
        Store32(event + 24, ownBytes);
        Call(ctx, base, memory_copy, ownBytes, bytes, size);
    }
    // The things must be kept until it has been sent
    if (True(CallMethod(ctx, base, kindFunctions, 16)))
        for (uint32_t i = 0; int32_t(i) < int32_t(thingCount); ++i)
            if (const uint32_t thing = Load32(things + i * 4); thing != kNone)
            {
                const uint32_t entry = Load32(list + 16) + (thing & 0x3FF) * 40;
                Store8(entry + kIsKept, Load8(entry + kIsKept) + 1);
            }
    return Call(ctx, base, event_add_for_consoles, Load32(list + 8), receivers, event);
})

// An event that all consoles must hear of has happened: does here what belongs to it, and puts it into the stream for the next moment of
// the match.
//   In:  r3 kind: the kind of the event
//        r4 thingCount: how many things it has to do with, at most two
//        r5 things: their numbers
//        r6 size: how many bytes it has
//        r7 bytes: its bytes
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8241C970, event_happened, {
    const uint32_t kind = ctx.r3.u32, thingCount = ctx.r4.u32, things = ctx.r5.u32, size = ctx.r6.u32, bytes = ctx.r7.u32;
    constexpr uint32_t kHappen = 48;       // a function of each kind of event
    constexpr uint32_t kEventKinds = 136;  // the first kind in the list of all kinds
    constexpr uint32_t kEvent = 1;         // a kind of block in the stream of the match
    GuestFrame frame(ctx, base, 1104);
    const uint32_t lengthAt = frame.Address(0), objects = frame.Address(8), packed = frame.Address(16);
    Store32(lengthAt, 0);
    CallMethod(ctx, base, Load32(Load32(kSimulationTypes) + kEventKinds + kind * 4), kHappen, size, bytes, size, bytes);
    // The things as objects of this console
    for (uint32_t i = 0; int32_t(i) < int32_t(thingCount); ++i)
        Store32(objects + i * 4, Call(ctx, base, shared_object_get_object, Load32(things + i * 4)));
    // Pack it, and hand it over
    if (const uint32_t isPacked = Call(ctx, base, event_pack, packed, 0u, lengthAt, kind, thingCount, objects, bytes, size); !True(isPacked))
        return isPacked;
    const uint32_t length = Load32(lengthAt), world = Load32(kSimulationWorld), blockAt = lengthAt;
    Store32(blockAt, 0);
    const uint32_t made = Call(ctx, base, simulation_queue_make_room, world, kEvent, length, blockAt);
    const uint32_t block = Load32(blockAt);
    if (block == 0)
        return made;
    Call(ctx, base, memory_copy, Load32(block + 12), packed, length);
    return Call(ctx, base, simulation_queue_add, world, block);
})

// Reads an event from the stream of the match: its kind, the objects, and its bytes.
//   In:  r3 the bytes
//        r4 size: how many
//        r5 event: 1044 bytes, filled in here: +0 the kind, +4 how many objects, +8 the objects, +16 its bytes, +1040 how many
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(8241CC28, event_block_read, {
    const uint32_t bytes = ctx.r3.u32, size = ctx.r4.u32, event = ctx.r5.u32;
    GuestFrame frame(ctx, base, 224);
    constexpr uint32_t kKinds = 34, kMostObjects = 2, kMostBytes = 1024, kGetSize = 8, kReadBytes = 44;
    // {the bytes, +4 their end, +8 how many, +12 .., +20 something went wrong, +24 how many bits are read, ..}
    const uint32_t stream = frame.Address(0);
    Store32(stream, bytes);
    Store32(stream + 8, size);
    Store32(stream + 12, 1);
    Store32(stream + 4, bytes + size);
    Call(ctx, base, bitstream_reset, stream, 0u);
    Call(ctx, base, bitstream_reset, stream, 3u);
    const uint32_t kind = Call(ctx, base, bitstream_read_bits, stream, 6u);
    Store32(event, kind);
    const uint32_t objectCount = Call(ctx, base, bitstream_read_bits, stream, 2u);
    Store32(event + 4, objectCount);
    if (kind >= kKinds || objectCount > kMostObjects)
        return 0;
    for (uint32_t i = 0; i < objectCount; ++i)
    {
        // The number of the object, if there is one: 16 and 11 bits
        uint32_t object = kNone;
        if (True(Call(ctx, base, bitstream_read_bool, stream)))
        {
            object = Call(ctx, base, bitstream_read_bits, stream, 16u) << 16;
            object |= Call(ctx, base, bitstream_read_bits, stream, 11u);
        }
        Store32(event + 8 + i * 4, object);
    }
    // How many bytes an event of this kind has
    const uint32_t functions = Load32(Load32(kSimulationTypes) + 136 + kind * 4);
    const uint32_t byteCount = CallMethod(ctx, base, functions, kGetSize);
    Store32(event + 1040, byteCount);
    if (byteCount > kMostBytes)
        return 0;
    if (byteCount != 0)
        CallMethod(ctx, base, functions, kReadBytes, byteCount, event + 16, stream, 0u);
    return IsBroken(stream) ? 0 : 1;
})

// Puts a new shared thing from another console into the row of what happens on all consoles, so that it is made at the same moment as everything
// else.
//   In:  r3 thing: what has come in {.., +4 the kind, +8 and +12 its description (size, address), +16 and +20 its state (size, address)}
//        r4 changes: which values are there
//        r5 blockAt: the block goes here
//        r6 partAt: what will stand for the thing goes here
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8241CDD8, thing_block_make_new, {
    const uint32_t thing = ctx.r3.u32, changes = ctx.r4.u32, blockAt = ctx.r5.u32, partAt = ctx.r6.u32;
    constexpr uint32_t kIsNew = 2, kTakeDescription = 92, kTakeState = 96;  // what happens; functions of the kind
    GuestFrame frame(ctx, base, 1120);
    const uint32_t found = frame.Address(0), sizeAt = frame.Address(4), packed = frame.Address(16);
    Store32(found, 0);
    // A place for what stands for the thing on this console
    const uint32_t part = Call(ctx, base, table384_new);
    const auto Pack = [&]() -> uint32_t {
        if (part == kNone)
            return 0;
        // The kind looks at the description and at the state first, and may change them
        const uint32_t kind = FunctionsOfKind(Load32(thing + 4)), descriptionSize = Load32(thing + 8), description = Load32(thing + 12);
        Store32(sizeAt, 0);
        CallMethod(ctx, base, kind, kTakeDescription, descriptionSize, description);
        CallMethod(ctx, base, kind, kTakeState, changes, Load32(thing + 16), Load32(thing + 20));
        if (!True(Call(ctx, base, thing_pack_new, packed, 0u, part, thing, changes, sizeAt)))
            return 0;
        return PutIntoRow(ctx, base, kIsNew, packed, Load32(sizeAt), found);
    };
    const uint32_t block = Pack();
    if (block == 0)
    {
        // It didn't work: nothing stands for it
        if (part != kNone)
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kNetworkEntities), part);
        return 0;
    }
    Store32(blockAt, block);
    Store32(partAt, part);
    return 1;
})

// Makes a new shared thing from the stream of the match, on a console that only follows or plays a film.
//   In:  r3 block: +8 how many bytes, +12 the bytes
// (name unconfirmed)
H3_REPLACE_INT(8241CF28, thing_block_apply_new, {
    const uint32_t block = ctx.r3.u32;
    GuestFrame frame(ctx, base, 2128);
    constexpr uint32_t kEntryBytes = 16, kMake = 100;
    // Only on a console that follows, or in a film of such a console
    if (Signed8(Load8(TlsSlot(ctx, kGame) + 20)) - 4 > 1)
        return block;
    // {its kind, +4 its number, +8 and +12 how it begins (the size and the bytes), +1036 and +1040 how it is now}
    const uint32_t thing = frame.Address(0);
    Call(ctx, base, memory_fill, thing, 0u, 2068u);
    const uint32_t isRead = Call(ctx, base, thing_block_read_new, Load32(block + 12), Load32(block + 8), thing);
    if (!True(isRead))
        return isRead;
    const uint32_t kind = Load32(Load32(kSimulationTypes) + (Load32(thing) + 1) * 4);
    // In a film, what stands for it must get the same number as then
    if (True(Call(ctx, base, game_is_playback)))
    {
        const uint32_t number = Load32(thing + 4);
        const auto Take = [&] { return Call(ctx, base, datum_new_at_index, TlsSlot(ctx, tls::kNetworkEntities), number); };
        uint32_t entity = Take();
        if (entity == kNone)
        {
            // The place is taken: free it first
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kNetworkEntities), number);
            entity = Take();
        }
        if (entity != kNone)
        {
            const uint32_t entry = TlsElement(ctx, tls::kNetworkEntities, entity, kEntryBytes);
            FillWords(entry + 4, kNone, 2);
            Store8(entry + 12, 0);
        }
        if (number != Load32(thing + 4) || number == kNone)
            return entity;
    }
    // The functions of its kind make the object
    return CallMethod(ctx, base, kind, kMake, Load32(thing + 4), Load32(thing + 1036), thing + 12, Load32(thing + 8), Load32(thing + 2064),
        thing + 1040);
})

// Puts new values of a shared thing from another console into the row of what happens on all consoles.
//   In:  r3 thing: what has come in {its number, +4 its kind, .., +16 and +20 its state (size, address)}
//        r4 part: what stands for the thing on this console
//        r5 changes: which values are there
//        r6 blockAt: the block goes here
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8241D080, thing_block_make_change, {
    const uint32_t thing = ctx.r3.u32, part = ctx.r4.u32, changes = ctx.r5.u32, blockAt = ctx.r6.u32;
    constexpr uint32_t kIsChange = 3, kTakeState = 96;  // what happens; a function of the kind
    GuestFrame frame(ctx, base, 1104);
    const uint32_t found = frame.Address(0), sizeAt = frame.Address(4), packed = frame.Address(16);
    const uint32_t number = Load32(thing);
    Store32(found, 0);
    if (number == kNone || part == kNone)
        return 0;
    // The kind looks at the state first, and may change it
    const uint32_t kind = FunctionsOfKind(Load32(thing + 4)), stateSize = Load32(thing + 16), state = Load32(thing + 20);
    Store32(sizeAt, 0);
    CallMethod(ctx, base, kind, kTakeState, changes, stateSize, state);
    if (!True(Call(ctx, base, thing_pack_change, packed, 0u, thing, part, changes, sizeAt)))
        return 0;
    const uint32_t block = PutIntoRow(ctx, base, kIsChange, packed, Load32(sizeAt), found);
    if (block == 0)
        return 0;
    Store32(blockAt, block);
    return 1;
})

// Deletes a shared thing as the row of what happens on all consoles says, on a console that only follows or plays a film.
//   In:  r3 block: +8 how many bytes, +12 the bytes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8241D308, thing_block_apply_deleted, {
    const uint32_t block = ctx.r3.u32;
    constexpr uint32_t kHasObject = 28, kPrepareDelete = 108;  // functions of the kind
    GuestFrame frame(ctx, base, 208);
    const uint32_t partAt = frame.Address(0), kindAt = frame.Address(4), stream = frame.Address(16);
    Store32(kindAt, kNone);
    Store32(partAt, kNone);
    // A stream of bits that reads the bytes of the block {the first, +4 the end, +8 how many, +12 1}
    const uint32_t size = Load32(block + 8), bytes = Load32(block + 12);
    Store32(stream, bytes);
    Store32(stream + 4, bytes + size);
    Store32(stream + 8, size);
    Store32(stream + 12, 1);
    Call(ctx, base, bitstream_reset, stream, 0u);
    Call(ctx, base, bitstream_reset, stream, 3u);
    const uint32_t isRead = Call(ctx, base, thing_block_read_head, stream, kindAt, partAt);
    if (!True(isRead))
        return isRead;
    // One more bit says whether its object goes, too
    const uint32_t kind = FunctionsOfKind(Load32(kindAt)), alsoObject = Call(ctx, base, bitstream_read_bool, stream), part = Load32(partAt);
    uint32_t object = kNone;
    if (True(alsoObject) && True(CallMethod(ctx, base, kind, kHasObject)) && part != kNone)
        object = Call(ctx, base, simulation_entity_get_object, part);
    CallMethod(ctx, base, kind, kPrepareDelete, part);
    if (object != kNone)
        Call(ctx, base, object_delete_at_once, object);
    // And what stood for the thing
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kNetworkEntities), part);
})

// A shared thing gets another owner, as the stream of the match says.
//   In:  r3 block: +8 how many bytes, +12 the bytes
// (name unconfirmed)
H3_REPLACE_INT(8241D588, thing_block_apply_owner, {
    const uint32_t block = ctx.r3.u32;
    constexpr uint32_t kForReading = 3, kFunctionsAt = 4, kApplyOwner = 112;
    GuestFrame frame(ctx, base, 192);
    // Only in a match, where the host decides and the others show it
    const uint32_t role = Load8(TlsSlot(ctx, kGame) + 20);
    if (role != h3::native::simulation::kClient && role != h3::native::simulation::kHost)
        return block;
    // A stream of bits that reads the bytes of the block {the first, +4 the end, +8 how many, +12 1}
    const uint32_t kind = frame.Address(0), thing = frame.Address(4), stream = frame.Address(16);
    const uint32_t size = Load32(block + 8), bytes = Load32(block + 12);
    Store32(kind, kNone);
    Store32(thing, kNone);
    Store32(stream, bytes);
    Store32(stream + 4, bytes + size);
    Store32(stream + 8, size);
    Store32(stream + 12, 1);
    Call(ctx, base, bitstream_reset, stream, 0u);
    Call(ctx, base, bitstream_reset, stream, kForReading);
    uint32_t answer = Call(ctx, base, thing_block_read_head, stream, kind, thing);
    if (!True(answer) || Load32(thing) == kNone)
        return answer;
    // Is there something that stands for it here? Then a function of its kind takes over the owner
    const uint32_t handle = Load32(thing);
    answer = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, tls::kNetworkEntities), handle);
    return answer != 0 ? CallMethod(ctx, base, Load32(Load32(kSimulationTypes) + kFunctionsAt + Load32(kind) * 4), kApplyOwner, handle) : 0;
})

// Reads the head of a block about a shared thing: its kind, and what stands for it.
//   In:  r3 stream: the block
//        r4 kindAt: the kind goes here
//        r5 partAt: what stands for it goes here
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(8241D6A0, thing_block_read_head, {
    const uint32_t stream = ctx.r3.u32, kindAt = ctx.r4.u32, partAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t kindRead = Call(ctx, base, bitstream_read_bits, stream, 5u);
    Store32(kindAt, kindRead);
    const uint32_t highBits = Call(ctx, base, bitstream_read_bits, stream, 16u);
    const uint32_t lowBits = Call(ctx, base, bitstream_read_bits, stream, 11u);
    const uint32_t high = highBits << 16;
    Store32(partAt, lowBits | high);
    const uint32_t kind = Load32(kindAt);
    // One of 22 kinds
    if (int32_t(kind) >= 0 && int32_t(kind) < 22 && (lowBits | high) != kNone && !IsBroken(stream))
        return 1;
    return 0;
})

// Reads a block about a new shared thing: its description, and the values it begins with.
//   In:  r3 the bytes
//        r4 size: how many
//        r5 thing: 2068 bytes, filled in here: +0 the kind, +4 what stands for it, +8 which values, +12 the description, +1036 its size,
//          +1040 the state, +2064 its size
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(8241D910, thing_block_read_new, {
    const uint32_t bytes = ctx.r3.u32, size = ctx.r4.u32, thing = ctx.r5.u32;
    GuestFrame frame(ctx, base, 224);
    constexpr uint32_t kMostBytes = 1024;
    constexpr uint32_t kStateBytes = 8, kDescriptionBytes = 12, kReadDescription = 56, kReadState = 64, kSetUsualState = 80;  // functions of a kind
    constexpr uint32_t kChanges = 8, kDescription = 12, kDescriptionSize = 1036, kState = 1040, kStateSize = 2064;            // in the thing
    // Read the bits of the block from its beginning. The stream: {where, +4 the end, +8 the size, +12 1, .., +20 it is broken, +24 bits read}
    const uint32_t stream = frame.Address(16), read = frame.Address(0), kinds = Load32(kSimulationTypes);
    Store32(stream, bytes);
    Store32(stream + 8, size);
    Store32(stream + 4, bytes + size);
    Store32(stream + 12, 1);
    Call(ctx, base, bitstream_reset, stream, 0u);
    Call(ctx, base, bitstream_reset, stream, 3u);
    // The head: which thing, and what kind. Then which of the values are there, one bit for each
    if (!True(Call(ctx, base, thing_block_read_head, stream, thing, thing + 4)))
        return 0;
    Store32(thing + kChanges, Call(ctx, base, bitstream_read_bits, stream, 32u));
    // How big the description and the state are, the functions of the kind know
    const uint32_t kind = Load32(kinds + 4 + Load32(thing) * 4);
    Store32(thing + kDescriptionSize, CallMethod(ctx, base, kind, kDescriptionBytes, 32u));
    Store32(thing + kStateSize, CallMethod(ctx, base, kind, kStateBytes));
    if (Load32(thing + kDescriptionSize) > kMostBytes || Load32(thing + kStateSize) > kMostBytes)
        return 0;
    const uint32_t isGood = CallMethod(ctx, base, kind, kReadDescription, Load32(thing + kDescriptionSize), thing + kDescription, stream, 0u);
    if (!True(isGood))
        return isGood;
    // First the usual values, then the ones that are in the block
    if (Load32(thing + kChanges) != 0)
    {
        Store32(read, 0);
        CallMethod(ctx, base, kind, kSetUsualState, Load32(thing + kDescriptionSize), thing + kDescription, Load32(thing + kStateSize),
            thing + kState);
        CallMethod(ctx, base, kind, kReadState, 1u, read, Load32(thing + kStateSize), thing + kState, stream, 0u);
    }
    // Good only if the bits were enough
    return !IsBroken(stream) && Load32(thing + 4) != kNone ? 1 : 0;
})

// Reads a block with new values of a shared thing.
//   In:  r3 the bytes
//        r4 size: how many
//        r5 thing: 1040 bytes, filled in here: +0 the kind, +4 what stands for it, +8 which values, +12 the state, +1036 its size
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(8241DC70, thing_block_read_change, {
    const uint32_t bytes = ctx.r3.u32, size = ctx.r4.u32, thing = ctx.r5.u32;
    GuestFrame frame(ctx, base, 1264);
    constexpr uint32_t kStateBytes = 8, kDescriptionBytes = 12, kReadState = 64, kMakeDescription = 76, kSetUsualState = 80;  // functions of a kind
    constexpr uint32_t kChanges = 8, kState = 12, kStateSize = 1036, kMostBytes = 1024;                                       // in the thing
    // Read the bits of the block from its beginning. The stream: {where, +4 the end, +8 the size, +12 1, .., +20 it is broken, +24 bits read}
    const uint32_t stream = frame.Address(16), read = frame.Address(0), description = frame.Address(176);
    Store32(stream, bytes);
    Store32(stream + 8, size);
    Store32(stream + 12, 1);
    Store32(stream + 4, bytes + size);
    Call(ctx, base, bitstream_reset, stream, 0u);
    Call(ctx, base, bitstream_reset, stream, 3u);
    if (!True(Call(ctx, base, thing_block_read_head, stream, thing, thing + 4)))
        return 0;
    // One of the 22 kinds. Which values are there, one bit for each
    const uint32_t kind = Load32(Load32(kSimulationTypes) + 4 + Load32(thing) * 4);
    Store8(description, 0);
    Call(ctx, base, memory_fill, description + 1, 0u, kMostBytes - 1);
    Store32(thing + kStateSize, CallMethod(ctx, base, kind, kStateBytes));
    Store32(thing + kChanges, Call(ctx, base, bitstream_read_bits, stream, 32u));
    if (CallMethod(ctx, base, kind, kDescriptionBytes, 32u) > kMostBytes)
        return 0;
    // The usual values first: they come from the description
    Store32(read, 0);
    const uint32_t descriptionSize = CallMethod(ctx, base, kind, kDescriptionBytes);
    CallMethod(ctx, base, kind, kMakeDescription, Load32(thing + 4), descriptionSize, description);
    const uint32_t stateSize = Load32(thing + kStateSize), sizeNow = CallMethod(ctx, base, kind, kDescriptionBytes);
    CallMethod(ctx, base, kind, kSetUsualState, sizeNow, description, stateSize, thing + kState);
    // Then the ones that are in the block
    const uint32_t isRead = CallMethod(ctx, base, kind, kReadState, 0u, read, Load32(thing + kStateSize), thing + kState, stream, 0u);
    if (!True(isRead))
        return isRead;
    return IsBroken(stream) ? 0 : 1;
})

// Starts the console's part for voices: for up to 4 users of this console who talk, and voices from 15 others.
//   Out: r3 = 0 if it worked, otherwise the number of the failure
// (name unconfirmed)
H3_REPLACE_INT(8241DE58, voice_engine_begin, {
    GuestFrame frame(ctx, base, 80);
    Store32(frame.Address(0), 0);
    Call(ctx, base, memory_fill, frame.Address(4), 0u, 44u);
    // What it is to be like: {how many others, +4 how many users here, +8 a list of ways to handle their voices,
    // +12 how long it is, +16 and +20 the same for the voices of others, .., +36 name of its thread, .., +44 heap}
    SetToZero(frame.Address(0), 48);
    Store32(frame.Address(4), 4);
    Store32(frame.Address(8), kVoiceWaysNear);
    Store32(frame.Address(12), 1);
    Store32(frame.Address(16), kVoiceWaysFar);
    Store32(frame.Address(20), 1);
    Store32(frame.Address(0), 15);
    Store32(frame.Address(28), 1);
    Store32(frame.Address(36), kVoiceTaskName);
    Store32(frame.Address(44), kVoiceTaskHeap);
    const uint32_t failure = Call(ctx, base, voice_engine_create, frame.Address(0), 0u, kVoiceEngine);
    // It didn't work
    if (failure != 0)
        return failure;
    Store8(kVoiceEngineIsReady, 1);
    return failure;
})

// Tells the console's part for voices how the voice of a user is to be handled.
//   In:  r4 user: which user
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8241DF30, voice_set_ways_for_user, {
    const uint32_t user = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kVoiceEngineIsReady) != 0)
    {
        const uint32_t engine = Load32(kVoiceEngine);
        // Ask the part for voices to do it; a negative answer is an error
        const uint32_t status = CallMethod(ctx, base, engine, 20, user, kVoiceWays, 1u);
        if (int32_t(status) >= 0)
            return 1;
    }
    return 0;
})
