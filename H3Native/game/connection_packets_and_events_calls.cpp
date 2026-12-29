// The connections between the consoles: which packets have arrived, messages that must not be lost, how a connection is opened and
// closed, and the events of the match that are told to the others.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(823B6E28, network_memory_free);
H3_GAME_FUNCTION(823DB9B0, channel_note_packet_result);
H3_GAME_FUNCTION(823EE730, message_types_add_current);
H3_GAME_FUNCTION(823EE8A8, view_add_message);
H3_GAME_FUNCTION(8240A2C8, shared_thing_end);
H3_GAME_FUNCTION(8240A448, shared_thing_free);
H3_GAME_FUNCTION(824153C0, kept_messages_reset);
H3_GAME_FUNCTION(82415D00, channel_answer_connect_establish);
H3_GAME_FUNCTION(82416338, kept_message_make);
H3_GAME_FUNCTION(82416990, event_remove);
H3_GAME_FUNCTION(82416C00, event_done_for_console);
H3_GAME_FUNCTION(82416C68, packets_reset);
H3_GAME_FUNCTION(82417468, packets_get_next_result);
H3_GAME_FUNCTION(82417568, packets_get_received_entry);
H3_GAME_FUNCTION(824175E0, packets_get_sent_entry);
H3_GAME_FUNCTION(82417A88, packets_get_result_in_turn);
H3_GAME_FUNCTION(82417C10, packets_forget_received);
H3_GAME_FUNCTION(82417D08, packets_forget_sent);
H3_GAME_FUNCTION(82418588, channel_close);
H3_GAME_FUNCTION(82419068, channel_ask_again);
H3_GAME_FUNCTION(824191C8, channel_next_part);
H3_GAME_FUNCTION(8241B9C0, thing_sender_tell_deleted);
H3_GAME_FUNCTION(8241C300, event_get_importance);
H3_GAME_FUNCTION(8241C468, event_let_things_go);
H3_GAME_FUNCTION(8257EAD8, heap_get_or_make_room);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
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

    // Places in the game's memory
    constexpr uint32_t kEventMilliseconds = 0x82809574;  // a setting, after how long an event is given up that can't be sent
    constexpr uint32_t kFirstPacketSpeed = 0x82809A28;  // a setting, for the number of the first packet
    constexpr uint32_t kOldestPacket = 0x82809A2C;  // a setting, how much older a packet may be than the last known one
    constexpr uint32_t kLostAfterPackets = 0x82809A30;  // a setting, after how many later packets one counts as lost
    constexpr uint32_t kForgetMilliseconds = 0x82809A34;  // a setting, how much longer a packet is kept

    // A window is a row of numbers that count up, such as the numbers of the packets that are under way: {+0 (byte) 1 if it has begun,
    // +4 how many places it has, +8 the last number, +12 the last one that is done, +16 how many places, +20 where the first open one is in
    // the ring of places, +24 how many are open}.
    enum : uint32_t { kPlaces = 4, kLast = 8, kDone = 12, kRingPlaces = 16, kRingBegin = 20, kOpen = 24 };

    // In which place of the ring stands what belongs to a number? kNone if the number is done already, or wasn't given so far.
    uint32_t PlaceInWindow(const uint8_t* base, uint32_t window, uint32_t number)
    {
        const uint32_t done = Load32(window + kDone);
        if (int32_t(number) <= int32_t(done) || int32_t(number) > int32_t(Load32(window + kLast)))
            return kNone;
        const uint32_t begin = Load32(window + kOpen) != 0 ? Load32(window + kRingBegin) : kNone;
        return Remainder(begin + (number - done - 1), Load32(window + kPlaces));
    }

    // All numbers up to this one are done: their places in the ring are free again.
    void MoveWindow(uint8_t* base, uint32_t window, uint32_t number)
    {
        const uint32_t steps = number - Load32(window + kDone);
        if (int32_t(steps) <= 0)
            return;
        const uint32_t open = Load32(window + kOpen);
        if (int32_t(open) >= int32_t(steps))
        {
            const uint32_t begin = Load32(window + kRingBegin), places = Load32(window + kRingPlaces);
            Store32(window + kOpen, open - steps);
            Store32(window + kRingBegin, Remainder(begin + steps, places));
        }
        Store32(window + kDone, number);
    }

    // Nothing is open any more, and the next number is the one after this.
    void EmptyWindow(uint8_t* base, uint32_t window, uint32_t number)
    {
        Store32(window + kLast, number);
        Store32(window + kDone, number);
        Store32(window + kRingBegin, 0);
        Store32(window + kOpen, 0);
        Store8(window, 1);
    }

    // Takes the first thing off a list {first, last}, in which each thing says at nextAt which one comes after it.
    uint32_t TakeFirst(uint8_t* base, uint32_t list, uint32_t nextAt)
    {
        const uint32_t first = Load32(list);
        if (first == Load32(list + 4))
        {
            Store32(list, 0);
            Store32(list + 4, 0);
        }
        else
            Store32(list, Load32(first + nextAt));
        return first;
    }

    // Gives memory back to the network's store {what gives the memory, how many pieces are in use}. Its first function hears of it before;
    // nobody reads the size that it tells.
    void GiveBackMemory(PPCContext& ctx, uint8_t* base, uint32_t memory, uint32_t sizeAt)
    {
        if (!True(CallMethod(ctx, base, Load32(Load32(kNetworkHeap)), 4, memory, sizeAt)))
            Store32(sizeAt, kNone);
        const uint32_t store = Load32(kNetworkHeap);
        CallMethod(ctx, base, Load32(store), 0, memory, kNone);
        if (memory != 0)
            Store32(store + 4, Load32(store + 4) - 1);
    }

    // What is noted for a packet that was sent, 16 bytes: {when it was sent, +4 how many bytes, +8 how long its answer took, +12 (16 bits) how
    // many were open before it, +14 (16 bits) what became of it, with these bits}
    enum PacketBits : uint32_t { kArrived = 1, kArrivalTold = 2, kDoneArrived = 4, kDoneLost = 8, kSettled = 16, kIsTimeRight = 32 };
    constexpr uint32_t kReceivedWindow = 12, kSentWindow = 40;  // where the two windows are in what is known about the packets

    // The entry of a packet that came in: 2 bytes, 1 if it has come in.
    uint32_t ReceivedEntry(const uint8_t* base, uint32_t packets, uint32_t packetNumber)
    {
        const uint32_t place = PlaceInWindow(base, packets + kReceivedWindow, packetNumber);
        return place != kNone ? packets + 76 + place * 2 : 0;
    }
}

// Empties the list of the messages that must not be lost: the ones that were sent and the ones that came in.
//   In:  r3 messages: the list: +4 in use, +28 the last number, +32 the last that has arrived, +48 the first message, +64, +68 and +84
//          the same for what came in
// (name unconfirmed)
H3_REPLACE_INT(824153C0, kept_messages_reset, {
    constexpr uint32_t kSent = 20, kReceived = 56, kMessageHead = 12, kPieceBytes = 40;  // the two windows of numbers, and sizes
    const uint32_t messages = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    if (Load8(messages + 4) != 0)
    {
        // The messages that were sent and haven't arrived yet {.., +1 (byte) how many bytes, .., +8 the next one}
        for (uint32_t number = Load32(messages + kSent + kDone) + 1; int32_t(number) <= int32_t(Load32(messages + kSent + kLast)); ++number)
        {
            const uint32_t message = TakeFirst(base, messages + 48, 8);
            Store32(messages + 92, Load32(messages + 92) - Load8(message + 1) - kMessageHead);
            Call(ctx, base, network_memory_free, message);
        }
        // The pieces that came in and weren't used yet {.., +4 the next one}
        for (uint32_t number = Load32(messages + kReceived + kDone) + 1; int32_t(number) <= int32_t(Load32(messages + kReceived + kLast));
             ++number)
        {
            const uint32_t piece = TakeFirst(base, messages + 84, 4);
            Store32(messages + 96, Load32(messages + 96) - kPieceBytes);
            GiveBackMemory(ctx, base, piece, frame.Address(0));
            MoveWindow(base, messages + kReceived, number);
        }
    }
    // All numbers begin again
    for (const uint32_t at : {5u, 6u, 7u, 8u})
        Store8(messages + at, 0);
    EmptyWindow(base, messages + kSent, 0);
    EmptyWindow(base, messages + kReceived, 0);
    Store32(messages + 92, 0);
    Store32(messages + 96, 0);
    return messages;
})

// Forgets the pieces of messages that have come in.
//   In:  r3 messages: the list: +64 the last number, +68 the last one that was taken, +84 the first piece
// (name unconfirmed)
H3_REPLACE_INT(824155C8, kept_messages_drop_received, {
    constexpr uint32_t kReceived = 56, kPieceBytes = 40;
    const uint32_t messages = ctx.r3.u32, window = messages + kReceived;
    GuestFrame frame(ctx, base, 48);
    for (uint32_t number = Load32(window + kDone) + 1; int32_t(number) <= int32_t(Load32(window + kLast)); ++number)
    {
        if (Load32(messages + 84) != 0)
        {
            const uint32_t piece = TakeFirst(base, messages + 84, 4);
            Store32(messages + 96, Load32(messages + 96) - kPieceBytes);
            Call(ctx, base, network_memory_free, piece);
        }
        MoveWindow(base, window, number);
    }
    // The next piece has number 1 again
    EmptyWindow(base, window, 0);
    return messages;
})

// Tells whether a message waits that must be sent (again).
//   In:  r3 messages: the list: +8 whether all may be sent at once, +28 the last number, +32 the last that has arrived, +48 the first
//          message
//        r4 isUrgentAt: 1 goes there if there is one
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(824156B8, kept_messages_must_be_sent, {
    const uint32_t messages = ctx.r3.u32, isUrgentAt = ctx.r4.u32;
    constexpr uint32_t kMustBeSent = 4;
    const uint32_t last = Load32(messages + 28);
    uint32_t message = Load32(messages + 48);
    for (uint32_t number = Load32(messages + 32) + 1; int32_t(number) <= int32_t(last); ++number, message = Load32(message + 8))
        // Either everything may go out now, or only the very first message counts
        if ((Load8(message) & kMustBeSent) != 0 && (Load8(messages + 8) != 0 || number == 1))
        {
            Store8(isUrgentAt, 1);
            return 1;
        }
    return 0;
})

// Writes the messages that must not be lost into a packet, as many as fit.
//   In:  r3 messages: the list: +8 whether all may be sent at once, +28 the last number, +32 the last that has arrived, +48 the first
//          message
//        r4 packetNumber: the number of the packet, noted in each message
//        r5 stream: the packet
//        r7 bitsToKeep: how many bits the rest of the packet needs
//   Out: r3 = 1 if not all have found room
// (name unconfirmed)
H3_REPLACE_INT(82415740, kept_messages_write, {
    const uint32_t messages = ctx.r3.u32, packetNumber = ctx.r4.u32, stream = ctx.r5.u32, bitsToKeep = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    enum Mark : uint32_t { kIsUnderWay = 2, kMustBeSent = 4, kHasLength = 8 };
    constexpr uint32_t kLargestStep = 16, kStateBytes = 24;
    if (packetNumber == kNone)
        return 0;
    const auto Flag = [&](bool is) { Call(ctx, base, bitstream_write_bool, stream, is ? 1u : 0u); };
    const auto Bits = [&](uint32_t number, uint32_t count) { Call(ctx, base, bitstream_write_bits, stream, number, count); };
    // A message {marks, +2 how many bytes, +4 the packet that has it, +8 the next message, +12 the bytes}
    uint32_t last = kNone, message = Load32(messages + 48), isLeft = 0;
    // Go through the messages that nobody has confirmed yet, from the oldest to the newest
    for (uint32_t number = Load32(messages + 32) + 1; int32_t(number) <= int32_t(Load32(messages + 28)); ++number, message = Load32(message + 8))
    {
        if (Load8(messages + 8) == 0 && number != 1)
            break;
        if ((Load8(message) & kMustBeSent) == 0)
            continue;
        Call(ctx, base, message_types_add_current, stream);
        // Its number: all of it, one more than the last, or the difference
        if (const uint32_t step = number - last; last == kNone || int32_t(step) > int32_t(kLargestStep))
        {
            Flag(false);
            Flag(true);
            Bits(number & 0x3FF, 10);
        }
        else
        {
            Flag(true);
            Flag(step == 1);
            if (step != 1)
                Bits(step - 1, 4);
        }
        // Its length, if it isn't the usual one
        const bool hasLength = (Load8(message) & kHasLength) != 0;
        Flag(hasLength);
        if (hasLength)
            Bits(uint32_t(Load16(message + 2)) - 1, 8);
        Call(ctx, base, bitstream_write_memory, stream, message + 12, uint32_t(Load16(message + 2)));
        // No room any more: take the last one back. The packet remembers how it was before
        const uint32_t saved = Load32(stream + 52) - 1, room = Load32(stream + 8) * 8 - Load32(stream + 40) - Load32(stream + 24);
        Store32(stream + 52, saved);
        if (int32_t(room) < int32_t(bitsToKeep + 2))
        {
            if (last == kNone)
                Store8(messages + 5, 1);
            Call(ctx, base, memory_copy_fast, stream + 24, stream + 56 + saved * kStateBytes, kStateBytes);
            isLeft = 1;
            break;
        }
        Store32(message + 4, packetNumber);
        Store8(message, (Load8(message) & ~uint32_t(kMustBeSent)) | kIsUnderWay);
        last = number;
    }
    Flag(false);
    Flag(false);
    return isLeft;
})

// A packet has arrived at the other console, or was lost: the messages in it are done, or must be sent again.
//   In:  r3 messages: the list: +28 the last number, +32 the last that has arrived, +48 the first message
//        r4 packetNumber: the number of the packet
//        r5 hasArrived: 1 if it has arrived
// (name unconfirmed)
H3_REPLACE_INT(82415B50, kept_messages_take_result, {
    // A message: {(byte) what became of it, +1 (byte) how many bytes, .., +4 in which packet it is, +8 the next one, +12 its bytes}
    enum : uint32_t { kHasArrived = 1, kMustGoAgain = 4 };
    constexpr uint32_t kSent = 20, kMessageHead = 12;
    const uint32_t hasArrived = ctx.r5.u32, packetNumber = ctx.r4.u32, messages = ctx.r3.u32, window = messages + kSent;
    GuestFrame frame(ctx, base, 80);
    // Note what became of all messages that were in this packet
    uint32_t message = Load32(messages + 48);
    for (uint32_t number = Load32(window + kDone) + 1; int32_t(number) <= int32_t(Load32(window + kLast)); ++number)
    {
        if (Load32(message + 4) == packetNumber)
        {
            Store32(message + 4, kNone);
            Store8(message, Load8(message) | (True(hasArrived) ? kHasArrived : kMustGoAgain));
        }
        message = Load32(message + 8);
    }
    // The messages stay in their order: only those at the front that have arrived can go
    while (Load32(window + kLast) != Load32(window + kDone) && (Load8(Load32(messages + 48)) & kHasArrived) != 0)
    {
        const uint32_t number = Load32(window + kDone) + 1, first = TakeFirst(base, messages + 48, 8);
        Store32(messages + 92, Load32(messages + 92) - Load8(first + 1) - kMessageHead);
        GiveBackMemory(ctx, base, first, frame.Address(0));
        MoveWindow(base, window, number);
    }
    return messages;
})

// Makes a new message and puts it at the end of the list.
//   In:  r3 messages: the list: +48 the first message, +52 the last one, +92 how much memory is used
//        r4 size: how many bytes the message has
//   Out: r3 = the message, or 0 without memory
// (name unconfirmed)
H3_REPLACE_INT(82416338, kept_message_make, {
    constexpr uint32_t kMessageHead = 12;
    const uint32_t size = ctx.r4.u32, messages = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // A message: a head of 12 bytes {what became of it, +1 size, +4 in which packet it is, +8 the next one}, then its bytes
    const uint32_t message = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkHeap), size + kMessageHead);
    if (message == 0)
        return 0;
    Store32(messages + 92, Load32(messages + 92) + size + kMessageHead);
    // It is the last one now: behind the last one so far, if there is one
    Store32(message + 8, 0);
    if (Load32(messages + 48) == 0)
        Store32(messages + 48, message);
    else
        Store32(Load32(messages + 52) + 8, message);
    Store32(messages + 52, message);
    return message;
})

// A thing in the game is gone: tells it to all other consoles, and frees its entry when nobody needs it any more.
//   In:  r3 list: the shared things that this console has made: +4 up to 15 consoles, +64 which are there, +68 flags for each thing
//        r4 thing: the number of the thing
// (name unconfirmed)
H3_REPLACE_INT(82416740, shared_thing_release_everywhere, {
    enum : uint32_t { kIsUsed = 1, kIsGone = 2 };
    constexpr uint32_t kMostConsoles = 15;
    const uint32_t thing = ctx.r4.u32, list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t entry = list + ((thing & 0x3FF) + 17) * 4;
    // From now on nobody tells others about it; its owner lets it go
    Store8(entry, Load8(entry) | kIsGone);
    Call(ctx, base, shared_thing_end, Load32(list), thing, 0u);
    // Each console must hear of it; the ones that know the thing are noted at +2 of the entry until they have
    for (uint32_t console = 0; console < kMostConsoles; ++console)
        if ((Load32(list + 64) & ShiftBit(console)) != 0)
            Call(ctx, base, thing_sender_tell_deleted, Load32(list + 4 + console * 4), thing);
    if (Load16(entry + 2) == 0)
    {
        Call(ctx, base, shared_thing_free, Load32(list), thing);
        Store8(entry, Load8(entry) & ~kIsUsed);
    }
    return ctx.r3.u32;
})

// Frees the entry of a shared thing if no console needs it any more.
//   In:  r3 list: the shared things that this console has made
//        r5 thing: the number of the thing
// (name unconfirmed)
H3_REPLACE_INT(824167F0, shared_thing_free_if_unused, {
    const uint32_t list = ctx.r3.u32, thing = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // Somebody still needs it
    if (Load16(((thing & 0x3FF) << 2) + list + 70) != 0)
        return list;
    const uint32_t freed = Call(ctx, base, shared_thing_free, Load32(list), thing);
    const uint32_t slotIndex = (thing & 0x3FF) + 17;
    const uint32_t offset = slotIndex << 2;
    // The place is free again
    Store8(offset + list, uint32_t(Load8(offset + list)) & ~1u);
    return freed;
})

// Takes an event off the list and frees it.
//   In:  r3 events: the list: +72 how many, +76 the first one
//        r4 the event: +24 its bytes, +40 the next one
// (name unconfirmed)
H3_REPLACE_INT(82416990, event_remove, {
    const uint32_t event = ctx.r4.u32, events = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Find what leads to it in the list, and let that lead to the next one
    for (uint32_t link = events + 76; Load32(link) != 0; link = Load32(link) + 40)
        if (Load32(link) == event)
        {
            Store32(link, Load32(event + 40));
            break;
        }
    Store32(events + 72, Load32(events + 72) - 1);
    // Free its bytes, and then the event itself
    if (event == 0)
        return events;
    if (const uint32_t bytes = Load32(event + 24); bytes != 0)
        Call(ctx, base, network_memory_free, bytes);
    return Call(ctx, base, network_memory_free, event);
})

// Notes for an event which consoles must hear of it. If nobody does, it is thrown away.
//   In:  r3 events: the list: +12 up to 15 consoles
//        r4 consoles: which ones, one bit for each
//        r5 the event: +8 when it has happened, +32 for which consoles
// (name unconfirmed)
H3_REPLACE_INT(82416A20, event_add_for_consoles, {
    constexpr uint32_t kMostConsoles = 15;
    const uint32_t event = ctx.r5.u32, consoles = ctx.r4.u32, events = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(event, 1);
    const uint32_t now = Now(ctx, base);
    Store32(event + 8, now);
    // Each console that shall hear of it, and to which there is a connection {.., +12 its number, .., +32 how many events wait for it}
    bool isForSomebody = false;
    for (uint32_t console = 0; console < kMostConsoles; ++console)
        if (const uint32_t view = Load32(events + 12 + console * 4); (consoles & ShiftBit(console)) != 0 && view != 0)
        {
            Store32(event + 32, Load32(event + 32) | ShiftBit(Load32(view + 12)));
            Store32(view + 32, Load32(view + 32) + 1);
            isForSomebody = true;
        }
    // Nobody needs it: what it points to is let go, and it leaves the list
    if (isForSomebody)
        return now;
    Call(ctx, base, event_let_things_go, Load32(events + 4), event);
    return Call(ctx, base, event_remove, events, event);
})

// A console has heard of an event, or needn't any more. If it was the last one, the event is thrown away.
//   In:  r3 events: the list
//        r4 console: which console
//        r5 the event, +32 which consoles still must hear of it
// (name unconfirmed)
H3_REPLACE_INT(82416C00, event_done_for_console, {
    const uint32_t events = ctx.r3.u32, console = ctx.r4.u32, event = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t consoles = Load32(event + 32);
    const uint32_t bit = ShiftBit(console);
    const uint32_t consolesLeft = consoles & ~bit;
    Store32(event + 32, consolesLeft);
    // Others still wait for it
    if (consolesLeft != 0)
        return events;
    // That was the last one
    Call(ctx, base, event_let_things_go, Load32(events + 4), event);
    return Call(ctx, base, event_remove, events, event);
})

// Forgets all packets of a connection. The number of the first packet depends on the time (probably so that packets of an older
// connection aren't taken for new ones).
//   In:  r3 packets: what is known about the packets that were sent and that came in
// (name unconfirmed)
H3_REPLACE_INT(82416C68, packets_reset, {
    constexpr uint32_t kReceived = 12, kSent = 40;  // the two windows of numbers
    const uint32_t packets = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store8(packets + 5, 0);
    // The first number: the time multiplied by a setting, divided by 1000, and of that the last 8 bits
    const uint32_t first = uint8_t(Load32(kFirstPacketSpeed) * Now(ctx, base) / 1000);
    EmptyWindow(base, packets + kSent, first);
    // Of the other console nothing is known yet: its window begins with its first packet
    EmptyWindow(base, packets + kReceived, 0);
    Store8(packets + kReceived, 0);
    // The last one that is settled, how many bytes are under way, and what the other one has said about our packets
    Store32(packets + 68, first);
    Store32(packets + 72, 0);
    Store32(packets + 2384, 0);
    Store32(packets + 2388, 0);
    Store32(packets + 2380, first - 1);
    Store8(packets + 2392, 0);
    Store8(packets + 2393, 1);
    return ctx.r3.u32;
})

// Tells whether the other console should hear soon which of its packets have arrived.
//   In:  r3 packets: what is known about the packets: +12 something came in, +20 the last number, +2384 the last one that we have told,
//          +2393 nothing else to tell
//   Out: r3 = 1 if it should
H3_REPLACE_INT(82416D38, packets_must_be_answered, {
    const uint32_t packets = ctx.r3.u32;
    uint32_t answer = 0;
    if (Load8(packets + 12) != 0)
    {
        // Something new has come since the last answer
        const uint32_t last = Load32(packets + 20);
        if (int32_t(Load32(packets + 2384)) < int32_t(last) || int32_t(Load32(packets + 2388)) < int32_t(last))
            answer = 1;
    }
    if (Load8(packets + 2393) != 0)
        return answer;
    return 1;
})

// Tells how many bits the head of the next packet takes.
//   In:  r3 packets: what is known about the packets: +20 the last number that came in, +24 the oldest one that is still open
//   Out: r3 = how many
H3_REPLACE_INT(82416D80, packets_get_head_bits, {
    const uint32_t packets = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, packets_forget_received, packets);
    if (Load8(packets + 12) != 0)
    {
        // The more packets must be answered, the longer the head
        if ((Load32(packets + 20) - Load32(packets + 24)) == 0)
            return 18;
        if (int32_t(Load32(packets + 20) - Load32(packets + 24)) <= 9)
            return 26;
        return Load32(packets + 20) - Load32(packets + 24) + 25;
    }
    return 19;
})

// Writes the head of a packet: its number, and which packets of the other console have arrived.
//   In:  r3 packets: what is known about the packets
//        r4 packetNumber: the number, or -1
//        r5 stream: the packet
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(82416E20, packets_write_head, {
    constexpr uint32_t kReceived = 12, kMostWithEightBits = 9;
    const uint32_t stream = ctx.r5.u32, packetNumber = ctx.r4.u32, packets = ctx.r3.u32, window = packets + kReceived;
    GuestFrame frame(ctx, base, 64);
    const auto WriteBool = [&](bool isSet) { Call(ctx, base, bitstream_write_bool, stream, isSet ? 1u : 0u); };
    const auto WriteBits = [&](uint32_t bits, uint32_t count) { Call(ctx, base, bitstream_write_bits, stream, bits, count); };

    // Whether this packet has a number of its own, the last 8 bits of the last number, and how many packets aren't settled
    const uint32_t lastSent = Load32(packets + 48), open = lastSent - Load32(packets + 68);
    WriteBool(packetNumber != kNone);
    WriteBits(uint8_t(lastSent), 8);
    WriteBits(open, 7);
    if (open == 0)
        Store8(packets + 2393, 1);
    Call(ctx, base, packets_forget_received, packets);
    if (Load8(window) == 0)
    {
        // 111: nothing has come in so far
        WriteBits(0, 8);
        WriteBool(true);
        WriteBool(true);
        WriteBool(true);
        return 0;
    }
    // The last packet that came in from the other console, and which ones before it are missing
    const uint32_t lastReceived = Load32(window + kLast);
    WriteBits(uint8_t(lastReceived), 8);
    Store32(packets + 2384, Load32(window + kLast));
    const auto IsMissing = [&](uint32_t number) {
        return (Load16(Call(ctx, base, packets_get_received_entry, packets, number)) & 1) == 0;
    };
    const uint32_t unsure = Load32(window + kLast) - Load32(window + kDone);
    if (unsure == 0)
    {
        // 00: all have arrived
        WriteBool(false);
        WriteBool(false);
        Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(packets + 2392)));
        return 0;
    }
    if (int32_t(unsure) > int32_t(kMostWithEightBits))
    {
        // 110: how many, and a bit for each
        WriteBool(true);
        WriteBool(true);
        WriteBool(false);
        WriteBits(Load32(window + kLast) - Load32(window + kDone) - 1, 7);
        for (uint32_t number = lastReceived - 1; int32_t(number) > int32_t(Load32(window + kDone)); --number)
            WriteBool(IsMissing(number));
        return 0;
    }
    // Up to 8 that aren't sure: go back from the last but one to the oldest
    const uint32_t done = Load32(window + kDone);
    uint32_t missing = 0, firstMissing = kNone, bit = 0;
    bool areSeveral = false;
    for (uint32_t number = lastReceived - 1; int32_t(number) > int32_t(done); --number, ++bit)
        if (IsMissing(number))
        {
            areSeveral = firstMissing != kNone;
            if (!areSeveral)
                firstMissing = bit;
            missing |= ShiftBit(bit);
        }
    if (!areSeveral)
    {
        // 01: only one is missing; which one has 3 bits
        WriteBool(false);
        WriteBool(true);
        WriteBits(firstMissing, 3);
        return 0;
    }
    // 10: eight bits, one for each
    WriteBool(true);
    WriteBool(false);
    for (uint32_t i = 0; i < 8; ++i)
        WriteBool((missing & ShiftBit(i)) != 0);
    return 0;
})

// Gives the next packet a number and notes that it is under way.
//   In:  r3 packets: what is known about the packets: +5 is broken, +40 the window of the numbers of sent packets
//        r4 now: the time
//   Out: r3 = the number, or -1 if too many are under way
// (name unconfirmed)
H3_REPLACE_INT(82417318, packets_begin_new, {
    constexpr uint32_t kMostOpen = 128;  // the head of a packet has 7 bits for that
    const uint32_t now = ctx.r4.u32, packets = ctx.r3.u32, window = packets + kSentWindow;
    GuestFrame frame(ctx, base, 64);
    // Function +4 says whether the connection is broken already
    if (True(CallMethod(ctx, base, packets, 4, 0u)))
        return kNone;
    const auto IsFull = [&] {
        return int32_t(Load32(window + kLast) - Load32(window + kDone)) >= int32_t(Load32(window + kPlaces));
    };
    // No room: forget the oldest one
    if (IsFull())
        Call(ctx, base, packets_forget_sent, packets, 1u, frame.Address(4), frame.Address(0));
    // Too many are without an answer (+2380 the last that has arrived, +68 the last that is settled): the connection is broken
    const uint32_t last = Load32(window + kLast), number = last + 1;
    if (int32_t(Load32(packets + 2380) - last + kMostOpen) <= 0 || IsFull() || int32_t(last - Load32(packets + 68) + 1) >= int32_t(kMostOpen))
    {
        Store8(packets + 5, 1);
        return kNone;
    }
    Store32(window + kOpen, Load32(window + kOpen) + 1);
    Store32(window + kLast, number);

    const uint32_t settled = Load32(packets + 68);
    Store8(packets + 2393, 0);
    const uint32_t entry = Call(ctx, base, packets_get_sent_entry, packets, number);
    for (uint32_t i = 0; i < 16; i += 4)
        Store32(entry + i, 0);
    Store32(entry, now);
    Store32(entry + 8, kNone);
    Store16(entry + 12, number - settled);
    return number;
})

// Tells about the next packet whether it has arrived or is lost.
//   In:  r3 packets: what is known about the packets
//        r4 numberAt: its number goes here
//        r5 sizeAt: its size goes here
//        r6 millisecondsAt: how long the answer took goes here, or -1
//   Out: r3 = 0 nothing new, 1 arrived, 2 known already, 3 lost, 4 arrived earlier than its turn, 5 the same, late
// (name unconfirmed)
H3_REPLACE_INT(82417468, packets_get_next_result, {
    enum : uint32_t { kNothing = 0, kHasArrived = 4, kHasArrivedLate = 5 };
    const uint32_t millisecondsAt = ctx.r6.u32, sizeAt = ctx.r5.u32, numberAt = ctx.r4.u32, packets = ctx.r3.u32, window = packets + kSentWindow;
    GuestFrame frame(ctx, base, 48);
    const uint32_t resultAt = frame.Address(0);
    Store32(resultAt, kNothing);
    if (True(Call(ctx, base, packets_get_result_in_turn, packets, resultAt, numberAt, sizeAt, millisecondsAt)))
        return Load32(resultAt);

    // Nothing is known about the one whose turn it is. Has a later one arrived, and has nobody been told so far?
    const uint32_t last = Load32(window + kLast);
    for (uint32_t number = Load32(window + kDone) + 1; int32_t(number) < int32_t(last); ++number)
    {
        const uint32_t entry = Call(ctx, base, packets_get_sent_entry, packets, number), state = Load16(entry + 14);
        if ((state & (kArrived | kArrivalTold)) != kArrived)
            continue;
        Store32(numberAt, number);
        Store32(sizeAt, Load32(entry + 4));
        Store32(millisecondsAt, (state & kIsTimeRight) != 0 ? Load32(entry + 8) : kNone);
        Store16(entry + 14, state | kArrivalTold);
        return (state & kDoneLost) != 0 ? kHasArrivedLate : kHasArrived;  // late: it had been taken for lost
    }
    return Load32(resultAt);
})

// Gives the entry for a packet that came in.
//   In:  r3 packets: what is known about the packets: +20 the last number, +24 the oldest one, a ring at +32
//        r4 packetNumber: the number
//   Out: r3 = the entry (2 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(82417568, packets_get_received_entry, {
    return ReceivedEntry(base, ctx.r3.u32, ctx.r4.u32);
})

// Gives the entry for a packet that was sent.
//   In:  r3 packets: what is known about the packets: +48 the last number, +52 the oldest one, a ring at +60
//        r4 packetNumber: the number
//   Out: r3 = the entry (16 bytes: when, how large, how long the answer took, and flags), or 0
// (name unconfirmed)
H3_REPLACE_INT(824175E0, packets_get_sent_entry, {
    const uint32_t packets = ctx.r3.u32, place = PlaceInWindow(base, packets + kSentWindow, ctx.r4.u32);
    return place != kNone ? packets + 332 + place * 16 : 0;
})

// A packet has come in: works out its full number, and forgets what the other console doesn't ask about any more.
//   In:  r3 packets: what is known about the packets
//        r4 hasNumber: 1 if it has a number of its own
//        r5 shortNumber: the lowest 8 bits of the number
//        r6 openCount: how many packets are still open for the other console
//        r7 numberAt: the full number goes here, or -1
//   Out: r3 = 2 if it is an old one, otherwise 0
// (name unconfirmed)
H3_REPLACE_INT(82417658, packets_note_received, {
    enum : uint32_t { kIsNew = 0, kIsOld = 2 };
    const uint32_t numberAt = ctx.r7.u32, openCount = ctx.r6.u32, shortNumber = ctx.r5.u32, hasNumber = ctx.r4.u32, packets = ctx.r3.u32;
    const uint32_t window = packets + kReceivedWindow;
    // The first one of all: the window begins with it
    if (Load8(window) == 0)
        EmptyWindow(base, window, shortNumber - 1);

    // Only the last 8 bits of the number come with the packet: take the nearest number that ends in them
    const uint32_t last = Load32(window + kLast), difference = shortNumber - uint8_t(last);
    const uint32_t number = last + (int32_t(difference) > 128 ? difference - 256 : int32_t(difference) <= -128 ? difference + 256 : difference);
    Store32(numberAt, True(hasNumber) ? number : kNone);
    Store8(packets + 2392, openCount == 0 ? 1 : 0);

    // The other console only asks about its open ones. Forget those before; if that is all there is, the window begins anew
    const uint32_t done = number - openCount, known = Load32(packets + 2388);
    Store32(packets + 2388, int32_t(done) > int32_t(known) ? done : known);
    if (int32_t(Load32(window + kLast)) <= int32_t(done))
        EmptyWindow(base, window, done);
    else
        while (int32_t(Load32(window + kDone)) < int32_t(done))
            MoveWindow(base, window, Load32(window + kDone) + 1);

    // A packet that came twice, or so late that nobody asks about it any more
    const uint32_t doneNow = Load32(window + kDone);
    return int32_t(number) < int32_t(doneNow) || (number == doneNow && True(hasNumber)) ? kIsOld : kIsNew;
})

// Marks a packet as received, after making entries for all numbers up to it.
//   In:  r3 packets: what is known about the packets
//        r4 packetNumber: the number, or -1
// (name unconfirmed)
H3_REPLACE_INT(824177B0, packets_mark_received, {
    const uint32_t packetNumber = ctx.r4.u32, packets = ctx.r3.u32, window = packets + kReceivedWindow;
    GuestFrame frame(ctx, base, 16);
    if (packetNumber == kNone)
        return packets;
    // The ones between the last one and this one haven't come in so far (0)
    while (int32_t(Load32(window + kLast)) < int32_t(packetNumber))
    {
        const uint32_t next = Load32(window + kLast) + 1;
        Store32(window + kOpen, Load32(window + kOpen) + 1);
        Store32(window + kLast, next);
        Store16(ReceivedEntry(base, packets, next), 0);
    }
    // This one has
    const uint32_t entry = Call(ctx, base, packets_get_received_entry, packets, packetNumber);
    if ((Load16(entry) & kArrived) == 0)
        Store16(entry, Load16(entry) | kArrived);
    return packets;
})

// The other console says which of our packets have arrived.
//   In:  r3 packets: what is known about the packets
//        r5 shortNumber: the lowest 8 bits of the last number that it has got
//        r6 bitCount: how many bits follow
//        r7 missing: one bit for each packet before it that is missing
//        r8 isIdle: 1 if the other one has nothing open
//   Out: r3 = 2 if the answer is much too old, otherwise 0
// (name unconfirmed)
H3_REPLACE_INT(824178A8, packets_take_answer, {
    enum : uint32_t { kIsGood = 0, kIsTooOld = 2 };
    const uint32_t isIdle = ctx.r8.u32, missing = ctx.r7.u32, bitCount = ctx.r6.u32, shortNumber = ctx.r5.u32, packets = ctx.r3.u32;
    const uint32_t window = packets + kSentWindow, settledAt = packets + 68;
    GuestFrame frame(ctx, base, 112);
    // Which packet does it tell about? The last one that ends in these 8 bits
    const uint32_t lastSent = Load32(window + kLast), difference = uint8_t(lastSent) - shortNumber;
    const uint32_t lastArrived = lastSent - (int32_t(difference) < 0 ? difference + 256 : difference);
    // When that one was sent, everything up to here was settled
    const uint32_t lastEntry = Call(ctx, base, packets_get_sent_entry, packets, lastArrived);
    const uint32_t settledThen = lastEntry != 0 ? lastArrived - Load16(lastEntry + 12) : Load32(settledAt);
    const uint32_t oldest = Load32(window + kDone);
    Store8(packets + 2393, 0);
    uint32_t answer = kIsGood;
    if (int32_t(lastArrived) <= int32_t(oldest))
        answer = int32_t(lastArrived) < int32_t(oldest - Load32(kOldestPacket)) ? kIsTooOld : kIsGood;
    else
    {
        // Go back from there. For the first ones before it there are bits; the others have arrived, except those that were lost before
        uint32_t bit = kNone;
        for (uint32_t number = lastArrived; int32_t(number) > int32_t(Load32(window + kDone)); --number, ++bit)
        {
            const uint32_t entry = Call(ctx, base, packets_get_sent_entry, packets, number), state = Load16(entry + 14);
            if ((state & kArrived) != 0)
                continue;
            const bool isLast = number == lastArrived;
            bool hasArrived = isLast;
            if (!isLast && int32_t(bit) < int32_t(bitCount))
                hasArrived = (Load32(missing + (bit >> 5) * 4) & ShiftBit(bit & 31)) == 0;
            else if (!isLast)
                hasArrived = int32_t(number) > int32_t(Load32(settledAt)) || int32_t(number) > int32_t(settledThen);
            if (!hasArrived)
                continue;
            // The time that the answer took is only right for the one that this answer is about
            Store16(entry + 14, isLast ? state | kArrived | kIsTimeRight : (state | kArrived) & ~kIsTimeRight);
            const uint32_t sentAt = Load32(entry);
            Store32(entry + 8, Now(ctx, base) - sentAt);
            if (const uint32_t newest = Load32(packets + 2380); int32_t(number) > int32_t(newest))
                Store32(packets + 2380, number);
        }
    }
    // Has everything arrived, here and there? Then the connection rests
    const uint32_t last = Load32(window + kLast);
    if (lastArrived == last && Load32(settledAt) == last && True(isIdle))
        Store8(packets + 2393, 1);
    return answer;
})

// Tells about the packet whose turn it is whether it has arrived or is lost.
//   In:  r3 packets: what is known about the packets: +68 the last one that is settled, +2396 after how long one counts as lost
//        r4 resultAt: 1 arrived, 2 arrived and told before, or 3 lost goes here
//        r5 numberAt: its number goes here
//        r6 sizeAt: its size goes here
//        r7 millisecondsAt: how long the answer took goes here, or -1
//   Out: r3 = 1 if it is settled now
// (name unconfirmed)
H3_REPLACE_INT(82417A88, packets_get_result_in_turn, {
    enum : uint32_t { kHasArrived = 1, kWasToldBefore = 2, kIsLost = 3 };
    const uint32_t millisecondsAt = ctx.r7.u32, sizeAt = ctx.r6.u32, numberAt = ctx.r5.u32, resultAt = ctx.r4.u32, packets = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t number = Load32(packets + 68) + 1, entry = Call(ctx, base, packets_get_sent_entry, packets, number);
    if (entry == 0)
        return 0;
    const uint32_t state = Load16(entry + 14);
    // It has arrived: tell it, and note that it was told
    if ((state & kArrived) != 0)
    {
        Store32(resultAt, (state & kArrivalTold) != 0 ? kWasToldBefore : kHasArrived);
        Store32(numberAt, number);
        Store32(sizeAt, Load32(entry + 4));
        Store32(millisecondsAt, (state & kIsTimeRight) != 0 ? Load32(entry + 8) : kNone);
        Store16(entry + 14, state | kArrivalTold | kDoneArrived);
    }
    else
    {
        // It is lost if it is on its way for too long, or if many later ones have arrived
        const uint32_t age = Now(ctx, base) - Load32(entry);
        if (int32_t(age) >= int32_t(Load32(packets + 2396)) || int32_t(Load32(packets + 2380) - number) >= int32_t(Load32(kLostAfterPackets)))
        {
            Store32(millisecondsAt, age);
            Store32(numberAt, number);
            Store32(entry + 8, age);
            Store32(resultAt, kIsLost);
            Store32(sizeAt, Load32(entry + 4));
            Store16(entry + 14, state | kDoneLost);
        }
    }
    const uint32_t stateNow = Load16(entry + 14);
    if ((stateNow & (kDoneArrived | kDoneLost)) == 0)
        return 0;
    // It is settled: its bytes aren't under way any more
    Store16(entry + 14, stateNow | kSettled);
    Store32(packets + 68, number);
    Store32(packets + 72, Load32(packets + 72) - Load32(entry + 4));
    return 1;
})

// Forgets the packets at the front of the ring that have all come in.
//   In:  r3 packets: what is known about the packets: +20 the last number, +24 the oldest one, a ring at +32
// (name unconfirmed)
H3_REPLACE_INT(82417C10, packets_forget_received, {
    const uint32_t packets = ctx.r3.u32, window = packets + kReceivedWindow;
    // Up to the first one that is missing
    if (Load8(window) != 0)
        while (Load32(window + kLast) != Load32(window + kDone))
        {
            const uint32_t next = Load32(window + kDone) + 1;
            if ((Load16(ReceivedEntry(base, packets, next)) & kArrived) == 0)
                break;
            MoveWindow(base, window, next);
        }
    return packets;
})

// Forgets the oldest packet that was sent, if it is settled or old enough.
//   In:  r3 packets: what is known about the packets
//        r4 always: 1 to forget it in any case
//        r5 resultAt: 6 goes here if one was forgotten, otherwise 0
//        r6 numberAt: its number goes here
//   Out: r3 = 1 if one was forgotten
// (name unconfirmed)
H3_REPLACE_INT(82417D08, packets_forget_sent, {
    enum : uint32_t { kNothing = 0, kIsForgotten = 6 };
    const uint32_t numberAt = ctx.r6.u32, resultAt = ctx.r5.u32, always = ctx.r4.u32, packets = ctx.r3.u32, window = packets + kSentWindow;
    GuestFrame frame(ctx, base, 64);
    const uint32_t isEmpty = Load32(window + kLast) == Load32(window + kDone) ? 1u : 0u;
    Store32(resultAt, kNothing);
    const uint32_t number = Load32(window + kDone) + 1;
    if (True(isEmpty) || int32_t(number) > int32_t(Load32(packets + 68)))
        return 0;
    // One that arrived can go at once. One that was lost stays for a while, because it may still turn out to have arrived
    const uint32_t entry = Call(ctx, base, packets_get_sent_entry, packets, number), state = Load16(entry + 14);
    if ((state & kDoneArrived) == 0 && !True(always) && (state & (kArrived | kArrivalTold)) != (kArrived | kArrivalTold))
    {
        const uint32_t sentAt = Load32(entry), age = Now(ctx, base) - sentAt;
        if (int32_t(age) < int32_t(Load32(packets + 2396) + Load32(kForgetMilliseconds)))
            return 0;
    }
    // Its place in the ring is free again
    Store32(numberAt, number);
    Store32(resultAt, kIsForgotten);
    MoveWindow(base, window, number);
    return 1;
})

// Prepares a connection to another console, without a partner so far. Up to six kinds of content can be in its packets.
//   In:  r3 channel: the connection: +20 its packets, +2420 the messages that must not be lost, +2528 the kinds of content, +2572 its
//          state
//        r6 numbers: gives the numbers of connections
//        r7 observer: who watches over the quality
//        r8 sender: who sends the messages
//        r9 settings
//        r10 messageSettings: settings for the messages
//        on the stack: (84) repeatSettings: settings for asking again
H3_REPLACE_INT(82417E48, channel_open, {
    const uint32_t repeatSettings = Load32(ctx.r1.u32 + 84), messageSettings = ctx.r10.u32, settings = ctx.r9.u32;
    const uint32_t sender = ctx.r8.u32, observer = ctx.r7.u32, numbers = ctx.r6.u32, channel = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    enum Content : uint32_t { kSwitch = 1, kMessages = 25, kPackets = 49 };
    constexpr uint32_t kIsClosed = 1, kHasSwitch = 8;
    // It isn't connected: no partner, and no numbers
    Store32(channel + 2572, kIsClosed);
    FillWords(channel + 2576, 0, 6);
    Store32(channel + 2560, kHasSwitch);
    FillWords(channel + 2564, kNone, 2);
    // Who looks after it, who sends for it, and its settings
    Store32(channel, numbers);
    Store32(channel + 4, observer);
    Store32(channel + 8, sender);
    Store32(channel + 12, settings);
    Store32(channel + 16, repeatSettings);
    FillWords(channel + 2528, 0, 8);
    // Six times, for when something happened last
    for (uint32_t i = 0; i < 6; ++i)
        Store32(channel + 2644 + i * 4, Now(ctx, base));
    const auto AddContent = [&](uint32_t kind, uint32_t content)
    {
        const uint32_t count = Load32(channel + 2528), entry = channel + 2532 + count * 8;
        Store32(entry, kind);
        Store32(entry + 4, content);
        Store32(channel + 2528, count + 1);
    };
    // The packets themselves
    const uint32_t packets = channel + 20, messages = channel + 2420;
    Store8(packets + 4, 1);
    Store32(packets + 8, 0);
    Call(ctx, base, packets_reset, packets);
    AddContent(kPackets, packets);
    // The messages that must not be lost
    const uint32_t emptied = Call(ctx, base, kept_messages_reset, messages);
    Store8(messages + 4, 1);
    Store32(messages + 12, 0);
    Store32(messages + 16, messageSettings);
    AddContent(kMessages, messages);
    // A yes or no that must be the same on both sides
    if ((Load32(channel + 2560) & kHasSwitch) != 0)
        AddContent(kSwitch, channel + 2520);
    return emptied;
})

// Begins to connect to another console: notes its address and a new number for the connection.
//   In:  r3 channel: the connection: +2564 its number here, +2568 its number there, +2572 its state, +2600 the address
//        r4 the address, 20 bytes
//        r5 asks: 1 if this console asks, 0 if it was asked
//        r6 number: the number to use, or -1 for the next free one
// (name unconfirmed)
H3_REPLACE_INT(82417FC0, channel_begin_connecting, {
    constexpr uint32_t kIsConnecting = 3, kEmptyMessage = 32;
    const uint32_t number = ctx.r6.u32, asks = ctx.r5.u32, address = ctx.r4.u32, channel = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Copy(channel + 2600, address, 20);
    Store8(channel + 2620, asks);
    Store32(channel + 2572, kIsConnecting);
    // The next free number is noted with all connections; it is never -1
    uint32_t numberHere = number;
    if (number == kNone)
    {
        const uint32_t numbers = Load32(channel);
        numberHere = Load32(numbers + 4);
        Store32(numbers + 4, numberHere + 1 == kNone ? numberHere + 2 : numberHere + 1);
    }
    Store32(channel + 2564, numberHere);
    Store32(channel + 2568, kNone);
    // Ask the other one for the first time: now, and then again and again
    if (Load8(channel + 2620) != 0)
    {
        Store32(channel + 2624, Now(ctx, base));
        Store32(channel + 2628, Now(ctx, base));
        Store32(channel + 2632, 0);
        Call(ctx, base, channel_ask_again, channel);
    }
    // The six times for when something happened last: now
    for (uint32_t i = 0; i < 6; ++i)
        Store32(channel + 2644 + i * 4, Now(ctx, base));
    // No packets and no messages so far, but an empty message at the beginning
    const uint32_t messages = channel + 2420, window = messages + 20;
    Call(ctx, base, packets_reset, channel + 20);
    Call(ctx, base, kept_messages_reset, messages);
    if (const uint32_t message = Call(ctx, base, kept_message_make, messages, kEmptyMessage); message != 0)
    {
        Store32(window + kOpen, Load32(window + kOpen) + 1);
        Store32(window + kLast, Load32(window + kLast) + 1);
        Store32(message, 0);
        Store32(message + 4, 0);
        Store32(message + 8, 0);
        Store8(message + 1, kEmptyMessage);
        Store8(messages + 6, 1);
    }
    return channel;
})

// The other console has answered: notes its number for the connection. State 4 now: waiting for the first packet.
//   In:  r3 channel: the connection: +2564 its number here, +2568 its number there, +2572 its state
//        r4 number: the number there
// (name unconfirmed)
H3_REPLACE_INT(82418148, channel_note_partner, {
    const uint32_t channel = ctx.r3.u32, number = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kHasAsked = 3, kIsAnswered = 4, kTimes = 6;
    const uint32_t numbers = frame.Address(0);
    // It wasn't asked, or has been answered already: nothing new
    const bool isNew = Load32(channel + 2572) == kHasAsked;
    if (isNew)
    {
        Store32(channel + 2572, kIsAnswered);
        Store32(channel + 2636, Now(ctx, base));
        Store32(channel + 2568, number);
        // The six times for when something happened last: now
        for (uint32_t i = 0; i < kTimes; ++i)
            Store32(channel + 2644 + i * 4, Now(ctx, base));
    }
    // A message with both numbers, its own one and that of the other console
    Store32(numbers + 4, Load32(channel + 2564));
    Store32(numbers, Load32(channel + 2568));
    return isNew ? Call(ctx, base, channel_answer_connect_establish, channel + 2420, 0u, 0u, numbers) : channel;
})

// Closes a connection. The other console is told, unless it was the one that did it.
//   In:  r3 channel: the connection: +2572 its state, 5 it works, +2576 why it was closed, +2580 the last address
//        r4 reason: why
// (name unconfirmed)
H3_REPLACE_INT(82418588, channel_close, {
    const uint32_t channel = ctx.r3.u32, reason = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t answer = channel;
    // Tell the other one
    if (Load32(channel + 2572) == 5 && reason != 6)
    {
        const uint32_t numberHere = Load32(channel + 2564);
        const uint32_t sender = Load32(channel + 8);
        Store32(frame.Address(8), reason);
        Store32(frame.Address(4), numberHere);
        Store32(frame.Address(0), Load32(channel + 2568));
        answer = Call(ctx, base, view_add_message, sender, channel + 2600, 7u, 12u, frame.Address(0));
    }
    const uint32_t listener = Load32(channel + 2556);
    // Tell who uses the connection
    if (listener != 0)
        answer = CallIndirect(ctx, base, Load32(listener + 8), Load32(listener + 4));
    Store32(channel + 2576, reason);
    Store32(channel + 2572, 2);
    // Keep the address for a while
    Copy(channel + 2580, channel + 2600, 20);
    Store32(channel + 2564, kNone);
    Store32(channel + 2568, kNone);
    return answer;
})

// Closes a connection if it is open, and gives back its memory.
//   In:  r3 channel: the connection: +24 and +2424 say what is in use
// (name unconfirmed)
H3_REPLACE_INT(82418658, channel_dispose, {
    enum : uint32_t { kIsClosed = 2, kDisposed = 3 };  // a state (up to this one it is closed), and the reason for closing it
    const uint32_t channel = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (int32_t(Load32(channel + 2572)) > int32_t(kIsClosed))
        Call(ctx, base, channel_close, channel, kDisposed);
    // The messages that must not be lost (from +2420 on), and what is known about the packets (from +20 on)
    if (Load8(channel + 2424) != 0)
    {
        Call(ctx, base, kept_messages_reset, channel + 2420);
        Store8(channel + 2424, 0);
        Store32(channel + 2432, 0);
    }
    if (Load8(channel + 24) != 0)
    {
        Store8(channel + 24, 0);
        Store32(channel + 28, 0);
    }
    Store32(channel + 2572, 0);
    return channel;
})

// Notes that something has just happened with a connection.
//   In:  r3 channel: the connection, +2644 six times
//        r4 event: what: 0 to 5
// (name unconfirmed)
H3_REPLACE_INT(82418E00, channel_note_time, {
    const uint32_t event = ctx.r4.u32, channel = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(channel + 2644 + event * 4, Now(ctx, base));
    return channel;
})

// Tells everybody who had something in the packets of a connection which of them have arrived and which are lost.
//   In:  r3 channel: the connection: +20 its packets, +2572 its state
// (name unconfirmed)
H3_REPLACE_INT(82418E60, channel_handle_packet_results, {
    enum : uint32_t { kNothing = 0, kArrived = 1, kKnownAlready = 2, kIsLost = 3, kArrivedEarly = 4 };  // what became of a packet
    enum : uint32_t { kIsAsking = 4, kIsWorking = 5 };                                                   // states of the connection
    const uint32_t channel = ctx.r3.u32, packets = channel + 20;
    GuestFrame frame(ctx, base, 160);
    const uint32_t millisecondsAt = frame.Address(0), sizeAt = frame.Address(4), numberAt = frame.Address(8);
    // Forget what is settled for a while already
    while (True(Call(ctx, base, packets_forget_sent, packets, 0u, frame.Address(4), numberAt)))
        ;
    // Who has something in the packets? A search goes through all parts of the connection that have this bit {the bit, +4 the place,
    // +8 its number, +12 the kind of the part, +16 the part that was found}
    const auto BeginSearch = [&](uint32_t search, uint32_t bit) {
        Store32(search, bit);
        Store32(search + 4, kNone);
        Store32(search + 8, kNone);
        Store32(search + 12, 0);
        Store32(search + 16, 0);
        return search;
    };
    while (true)
    {
        const uint32_t result = Call(ctx, base, packets_get_next_result, packets, numberAt, sizeAt, millisecondsAt);
        if (result == kNothing)
            return channel;
        if (result == kArrived || result == kArrivedEarly)
        {
            Store32(channel + 2660, Now(ctx, base));
            // The first one that arrives: from now on the connection works
            if (Load32(channel + 2572) == kIsAsking)
            {
                Store32(channel + 2572, kIsWorking);
                Store32(channel + 2640, Now(ctx, base));
            }
        }
        // For the quality of the line
        const uint32_t packetNumber = Load32(numberAt);
        Call(ctx, base, channel_note_packet_result, Load32(channel + 4), channel, result, 0u, Load32(sizeAt), Load32(millisecondsAt));
        if (result == kArrivedEarly)
        {
            // It has arrived, but the ones before it aren't settled: only some parts want to know that so early (their function +24)
            const uint32_t search = BeginSearch(frame.Address(16), 4);
            while (True(Call(ctx, base, channel_next_part, channel, search)))
                CallMethod(ctx, base, Load32(search + 16), 24, packetNumber);
        }
        else if (result == kArrived || result == kKnownAlready || result == kIsLost)
        {
            // Its turn has come: function +28 of each part hears whether it has arrived or is lost
            const uint32_t search = BeginSearch(frame.Address(48), 8);
            while (True(Call(ctx, base, channel_next_part, channel, search)))
                CallMethod(ctx, base, Load32(search + 16), 28, packetNumber, result != kIsLost ? 1u : 0u);
        }
    }
})

// Asks the other console once more to connect. Gives up after a while.
//   In:  r3 channel: the connection: +2624 when it began, +2628 when to ask again, +2632 how often it was asked, +16 the settings for it
// (name unconfirmed)
H3_REPLACE_INT(82419068, channel_ask_again, {
    enum : uint32_t { kPleaseConnect = 4, kNoAnswer = 4 };  // a kind of message, and the reason for closing the connection
    const uint32_t channel = ctx.r3.u32, settings = channel + 16;  // {how long to wait for an answer, +4 how many tries, +8 how long in all}
    GuestFrame frame(ctx, base, 48);
    const uint32_t beganAt = Load32(channel + 2624);
    if (int32_t(Now(ctx, base) - beganAt) >= int32_t(Load32(Load32(settings) + 8)))
        return Call(ctx, base, channel_close, channel, kNoAnswer);
    // Not yet time to ask again, or asked often enough (but the tries at +2632 are never counted here)
    const uint32_t nextTime = Load32(channel + 2628);
    if (int32_t(Now(ctx, base) - nextTime) < 0 || int32_t(Load32(channel + 2632)) >= int32_t(Load32(Load32(settings) + 4)))
        return channel;
    // The own number, and the one of the other console
    const uint32_t sender = Load32(channel + 8), numbers = frame.Address(0);
    Store32(numbers + 4, Load32(channel + 2560));
    Store32(numbers, Load32(channel + 2564));
    Call(ctx, base, view_add_message, sender, channel + 2600, kPleaseConnect, 8u, numbers);
    const uint32_t now = Now(ctx, base);
    Store32(channel + 2628, Load32(Load32(settings)) + now);
    return channel;
})

// Notes that a connection works now (state 5), and since when.
//   In:  r3 channel: the connection
// (name unconfirmed)
H3_REPLACE_INT(82419160, channel_mark_working, {
    constexpr uint32_t kIsWorking = 5;
    const uint32_t channel = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(channel + 2572, kIsWorking);
    Store32(channel + 2640, Now(ctx, base));
    return channel;
})

// Writes into a packet whether this console sees the match running.
//   In:  r3 content: this kind of content, +4 the yes or no
//        r5 stream: the packet
//   Out: r3 = always 0
// (name unconfirmed)
H3_REPLACE_INT(82419330, connection_flag_write, {
    const uint32_t content = ctx.r3.u32, stream = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(content + 4)));
    return 0;
})

// Reads from a packet whether the other console sees the match running. Both must agree.
//   In:  r3 content: this kind of content, +5 what is expected
//        r5 stream: the packet
//   Out: r3 = 1 if they don't agree
// (name unconfirmed)
H3_REPLACE_INT(82419360, connection_flag_read, {
    const uint32_t content = ctx.r3.u32, stream = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t flag = Call(ctx, base, bitstream_read_bool, stream);
    if (uint32_t(uint8_t(flag)) != uint32_t(Load8(content + 5)))
        return 1;
    return 0;
})

// Tells whether one of the three kinds of match content has something to send.
//   In:  r3 contents: the match content of a connection, +12 the three kinds
//        r4 isUrgentAt: 1 goes there if one has; it and the rest are also handed on
// (name unconfirmed)
H3_REPLACE_INT(824193B0, match_contents_must_be_sent, {
    constexpr uint32_t kKinds = 3;  // events, shared things, and what the players do
    const uint32_t isUrgentAt = ctx.r4.u32, contents = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Ask all three, each with its first function
    uint32_t mustBeSent = 0;
    for (uint32_t i = 0; i < kKinds; ++i)
        if (const uint32_t kind = Load32(contents + 12 + i * 4); kind != 0 && True(CallMethod(ctx, base, kind, 0, isUrgentAt)))
        {
            Store8(isUrgentAt, 1);
            mustBeSent = 1;
        }
    return mustBeSent;
})

// Adds a kind of match content to a connection.
//   In:  r3 contents: the match content of a connection: +12 the three kinds, +24 how many bits each needs at least, +36 all together
//        r4 index: its place, 0 to 2
//        r5 kind: the new one
// (name unconfirmed)
H3_REPLACE_INT(82419420, match_contents_add_kind, {
    const uint32_t contents = ctx.r3.u32, index = ctx.r4.u32, kind = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(((index + 3) << 2) + contents, kind);
    // The kind says how much room it needs
    const uint32_t fewestBits = CallMethod(ctx, base, kind, 8);
    Store32(((index + 6) << 2) + contents, fewestBits);
    Store32(contents + 36, Load32(contents + 36) + fewestBits);
    Store32(kind + 4, index);
    return fewestBits;
})

// Tells how many bits the match content of a packet needs at least.
//   In:  r3 contents: the match content of a connection
H3_REPLACE_INT(82419480, match_contents_get_fewest_bits, {
    const uint32_t contents = ctx.r3.u32;
    return Load32(contents + 36);
})

// A packet has arrived: tells it to the three kinds of match content.
//   In:  r3 contents: the match content of a connection, +12 the three kinds
//        r4 packetNumber: the number of the packet
// (name unconfirmed)
H3_REPLACE_INT(82419A80, match_contents_packet_arrived, {
    const uint32_t contents = ctx.r3.u32, packetNumber = ctx.r4.u32;
    constexpr uint32_t kKinds = 3, kFirstKind = 12, kPacketArrived = 28;
    GuestFrame frame(ctx, base, 32);
    // Things, events and input. One that isn't there is left out
    uint32_t answer = 0;
    for (uint32_t which = 0; which < kKinds; ++which)
    {
        const uint32_t kind = Load32(contents + kFirstKind + which * 4);
        answer = kind != 0 ? CallMethod(ctx, base, kind, kPacketArrived, packetNumber) : 0;
    }
    return answer;
})

// A packet is lost, or its result is known: tells it to the three kinds of match content.
//   In:  r3 contents: the match content of a connection, +12 the three kinds
//        r4 packetNumber: the number of the packet
//        r5 hasArrived: 1 if the other console has got it
// (name unconfirmed)
H3_REPLACE_INT(82419AD0, match_contents_packet_lost, {
    const uint32_t contents = ctx.r3.u32, packetNumber = ctx.r4.u32, hasArrived = ctx.r5.u32;
    constexpr uint32_t kKinds = 3, kFirstKind = 12, kPacketIsKnown = 32;
    GuestFrame frame(ctx, base, 48);
    // Things, events and input. One that isn't there is left out
    uint32_t answer = 0;
    for (uint32_t which = 0; which < kKinds; ++which)
    {
        const uint32_t kind = Load32(contents + kFirstKind + which * 4);
        answer = kind != 0 ? CallMethod(ctx, base, kind, kPacketIsKnown, packetNumber, hasArrived) : 0;
    }
    return answer;
})

// Forgets all events that one console still must hear of.
//   In:  r3 sender: the sender of events for one console: +12 its number, +16 the packets that are under way, +24 the list of events
// (name unconfirmed)
H3_REPLACE_INT(82419D68, event_sender_reset, {
    const uint32_t sender = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    // Gives a piece of memory back to the network's store
    const auto GiveBack = [&](uint32_t memory, uint32_t sizeAt)
    {
        if (!True(CallMethod(ctx, base, Load32(Load32(kNetworkHeap)), 4, memory, sizeAt)))
            Store32(sizeAt, kNone);
        const uint32_t store = Load32(kNetworkHeap);
        CallMethod(ctx, base, Load32(store), 0, memory, kNone);
        Store32(store + 4, Load32(store + 4) - 1);
    };
    // The packets that are under way, with their events: this console doesn't have to hear of them any more
    uint32_t packet = Load32(sender + 16);
    Store32(sender + 16, 0);
    while (packet != 0)
    {
        const uint32_t nextPacket = Load32(packet + 8);
        uint32_t entry = Load32(packet + 4);
        while (entry != 0)
        {
            const uint32_t event = Load32(entry), nextEntry = Load32(entry + 4);
            Store32(event + 36, Load32(event + 36) & ~ShiftBit(Load32(sender + 12)));
            GiveBack(entry, frame.Address(0));
            entry = nextEntry;
        }
        GiveBack(packet, frame.Address(4));
        packet = nextPacket;
    }
    // The events that wait
    uint32_t event = Load32(Load32(sender + 24) + 76);
    while (event != 0)
    {
        const uint32_t console = ShiftBit(Load32(sender + 12)), consoles = Load32(event + 32), nextEvent = Load32(event + 40);
        if ((consoles & console) != 0)
        {
            const uint32_t events = Load32(sender + 24);
            Store32(event + 32, consoles & ~console);
            if (consoles == console)
            {
                // Nobody else must hear of it: throw it away
                Call(ctx, base, event_let_things_go, Load32(events + 4), event);
                Call(ctx, base, event_remove, events, event);
            }
        }
        event = nextEvent;
    }
    Store32(sender + 32, 0);
    Store32(sender + 28, 0);
    Store32(sender + 36, 0);
    return ctx.r3.u32;
})

// Tells whether there are events that the other console must hear of.
//   In:  r3 sender: the sender of events for one console, +32 how many wait
H3_REPLACE_INT(82419F10, event_sender_has_events, {
    const uint32_t sender = ctx.r3.u32;
    return int32_t(Load32(sender + 32)) <= 0 ? 0 : 1;
})

// Makes a list of the events that could go into the next packet, with how important each is and how many bits it takes.
//   In:  r3 sender: the sender of events for one console: +12 its number, +24 the list of events
//        r4 view: what the other console sees
//        r5 room: how many entries the list has room for
//        r6 entries: the list, 16 bytes each: how important, how many bits, the event
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82419F30, event_sender_collect, {
    constexpr uint32_t kEntryBytes = 16, k65536 = 0x82058620;
    // How many bits the head of an event takes, without and with a shared thing in it: one bit says whether there is one, 14 are its number
    constexpr uint32_t kHeadBits = 8, kThingBits = 14;
    const uint32_t entries = ctx.r6.u32, room = ctx.r5.u32, view = ctx.r4.u32, sender = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t console = Load32(sender + 12), importanceAt = frame.Address(0);
    const double scale = Real(k65536);
    uint32_t count = 0;
    for (uint32_t event = Load32(Load32(sender + 24) + 76), nextEvent = 0; event != 0 && int32_t(count) < int32_t(room); event = nextEvent)
    {
        // The next one now, because this one may be thrown away below
        nextEvent = Load32(event + 40);
        const uint32_t bit = ShiftBit(console), waitsFor = Load32(event + 32), isUnderWayTo = Load32(event + 36);
        if ((waitsFor & bit) == 0 || (isUnderWayTo & bit) != 0)
            continue;
        const auto Age = [&] {
            const uint32_t happenedAt = Load32(event + 8);
            return int32_t(Now(ctx, base) - happenedAt);
        };
        // It may be too old by now: then this console needn't hear of it any more
        if (Load32(event + 12) != kNone && Age() >= int32_t(Load32(event + 12)))
        {
            const uint32_t consoleNow = Load32(sender + 12), events = Load32(sender + 24);
            Store32(sender + 32, Load32(sender + 32) - 1);
            Call(ctx, base, event_done_for_console, events, consoleNow, event);
            continue;
        }
        // How important is it, and how many bits does it take?
        const uint32_t bits = Call(ctx, base, event_get_importance, Load32(Load32(sender + 24) + 4), event, view, importanceAt);
        if (bits == kNone)
        {
            // It can't be sent now. If it happened long ago and has no time of its own, it is given up the next time
            if (Age() >= int32_t(Load32(kEventMilliseconds)) && Load32(event + 12) == kNone)
                Store32(event + 12, 0);
            continue;
        }
        const uint32_t firstBits = Load32(event + 16) != kNone ? kThingBits : 0, secondBits = Load32(event + 20) != kNone ? kThingBits : 0;
        const uint32_t entry = entries + count * kEntryBytes;
        Store32(entry + 8, event);
        Store16(entry + 14, kNone);
        Store32(entry + 4, bits + kHeadBits + firstBits + 1 + secondBits);
        Store16(entry + 12, Load32(sender + 4));
        Store32(entry, ToWhole(Single(Real(importanceAt) * scale)));
        ++count;
    }
    return count;
})
