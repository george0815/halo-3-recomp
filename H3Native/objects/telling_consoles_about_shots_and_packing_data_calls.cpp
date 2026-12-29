// Telling the other consoles that a weapon was fired, and the main step of packing data (zlib).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"
#include "types/shared_things_names.h"
#include "types/simulation_kinds.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820A7940, game_is_not_kind_four);
H3_GAME_FUNCTION(82101498, weapon_get_slot_of_owner);
H3_GAME_FUNCTION(82354898, object_get_outermost_vehicle);
H3_GAME_FUNCTION(82397AD8, deflate_flush_pending);
H3_GAME_FUNCTION(8239A8E8, deflate_write_stored_block);
H3_GAME_FUNCTION(8239AA40, deflate_write_empty_block);
H3_GAME_FUNCTION(823A9638, object_get_consoles_to_tell);
H3_GAME_FUNCTION(823D4490, target_pack);
H3_GAME_FUNCTION(8240A4D8, simulation_event_send);
H3_GAME_FUNCTION(8240A638, network_event_send_to_all);
H3_GAME_FUNCTION(8240AAC0, object_get_own_shared_thing);
H3_GAME_FUNCTION(8240ABB8, object_get_foreign_shared_thing);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;

    using namespace h3::native::vars;
    namespace shared_events = h3::native::shared_events;

    // ---- telling about shots ----

    constexpr uint32_t kVehicle = 1, kHolder = 668, kDriver = 380;

    // Who holds the weapon, for the message: the one whose movement counts (a weapon in a vehicle moves with the vehicle)
    struct Holder
    {
        uint32_t object;   // the consoles that see this one are told
        uint32_t moving;   // whose place and movement are sent, or kNone
    };
    Holder FindHolder(const PPCContext& ctx, uint32_t weapon, uint32_t owner, uint32_t slot)
    {
        if (owner == kNone)
            return {slot == kNone ? weapon : kNone, kNone};
        if (slot > 3)
            return {kNone, kNone};
        const uint32_t vehicle = Load32(Data(ctx, owner) + kHolder);
        return {owner, vehicle != kNone ? vehicle : owner};
    }

    // ---- packing (zlib) ----

    enum { kOk = 0, kStreamEnd = 1, kStreamError = -2, kBufferError = -5 };
    constexpr uint32_t kMessages = 0x8273BB00;  // what each of these answers means: 2 comes first, then 1, and so on

    // Gives an error, with its text
    uint32_t PackingError(uint8_t* base, uint32_t stream, int32_t error)
    {
        Store32(stream + 24, Load32(kMessages + uint32_t(2 - error) * 4));
        return uint32_t(error);
    }

    // Two bytes to the packed data that waits, the upper one first
    void PutTwoBytes(uint8_t* base, uint32_t state, uint32_t number)
    {
        for (uint32_t shift : { 8, 0 })
        {
            const uint32_t at = Load32(state + 20);
            Store8(Load32(state + 8) + at, number >> shift);
            Store32(state + 20, at + 1);
        }
    }

    // Writes what waits. If the room is used up, the next call goes on from here, whatever it asks for. Gives whether there is still room
    bool WritePending(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t state)
    {
        Call(ctx, base, deflate_flush_pending, stream);
        if (Load32(stream + 16) != 0)
            return true;
        Store32(state + 32, kNone);
        return false;
    }
}

// Tells the other consoles that a weapon was fired: which barrel, from where, how fast its owner moves, and what became of each shot.
//   In:  r3 weapon
//        r4 barrelIndex
//        r5 stops: (byte) 1 if that was the last shot for now
//        r6 shots: what became of the shots, 32 bytes each {+0 a number of the shot, +4 (byte) it hit an object, +8 the object, +12
//          which part of it, +16 the place there, +28 (byte) it had a start for its random numbers, +30 (2 bytes) that start}
//        r7 shotCount
//        r8 toAll: (byte) 1 = all consoles get it, 0 = not the one of the player who fired
//   Out: r3 is a leftover
H3_REPLACE_INT(823AAA10, weapon_tell_fired, {
    enum { kOtherDecides = 4, kDecides = 5 };                          // who decides what happens in a game of several consoles
    enum { kNobodyIsTold = 1 };                                       // barrel +52
    constexpr uint32_t kSize = 828, kMessageShots = 216, kMessageObjects = 16, kShotSize = 32, kLastHit = 808, kBarrelSize = 308;
    constexpr uint32_t kForward = 0x8203AACC;
    const uint32_t weapon = ctx.r3.u32, barrelIndex = ctx.r4.u32, stops = ctx.r5.u32, shots = ctx.r6.u32, shotCount = ctx.r7.u32,
        toAll = ctx.r8.u32;
    const uint32_t game = TlsSlot(ctx, kGame);
    if (const uint32_t part = Load8(game + 20); part != kOtherDecides && part != kDecides)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1056 - 80);
    if (True(Call(ctx, base, game_is_playback)))
        return ctx.r3.u32;
    const uint32_t weaponData = Data(ctx, weapon), definition = Load32(weaponData);
    const uint32_t barrel = Load32(TagData(definition) + 1120) + barrelIndex * kBarrelSize;
    if (Load16(barrel + 52) == kNobodyIsTold)
        return ctx.r3.u32;

    // Which consoles have to know it
    const uint32_t holderAt = frame.Address(0), consolesAt = frame.Address(4), message = frame.Address(16);
    const uint32_t owner = Load8(weaponData + 353) != 0 ? Load32(weaponData + 364) : kNone;
    const uint32_t slot = Call(ctx, base, weapon_get_slot_of_owner, weapon);
    Store32(consolesAt, kNone);
    const Holder holder = FindHolder(ctx, weapon, owner, slot);
    Store32(holderAt, holder.object);
    uint32_t seen = holder.object;
    if (const uint32_t entry = ObjectEntry(ctx, seen); Load8(entry + 3) == kVehicle)
    {
        // A vehicle without a driver counts as part of the one that carries it
        const uint32_t inside = Load32(Load32(entry + 12) + kHolder);
        if (inside == kNone || Load32(Data(ctx, inside) + kDriver) == kNone)
            seen = Call(ctx, base, object_get_outermost_vehicle, seen);
    }
    if (seen == kNone)
        return seen;
    if (!True(Call(ctx, base, object_get_consoles_to_tell, seen, 1u, consolesAt)))
        return ctx.r3.u32;

    // {which of the owner's weapons, +4 the definition, +8 the barrel, +12 (byte) the last shot, +16 how many objects were hit, +20 those,
    //  12 bytes each {(bool) it is a character, its number for all consoles, ..}, .., +212 how many shots, +216 those, 32 bytes each, ..,
    //  +728 the direction, +740 the speed, 8 bytes packed, +748, +752, .., +808 the weapon that is hit last, 16 bytes, +824 (byte) for all}
    Call(ctx, base, memory_fill, message, 0u, kSize);
    Store32(message, slot);
    Store32(message + 4, definition);
    Store32(message + 8, barrelIndex);
    Store8(message + 12, stops);
    Store32(message + 748, kNone);
    Store32(message + 752, kNone);
    StoreFloat(message + 740, Real(kZero));
    StoreFloat(message + 744, Real(kZero));
    Copy(message + 728, kForward, 12);
    if (holder.moving != kNone)
    {
        Call(ctx, base, target_pack, Data(ctx, holder.moving) + 532, message + 740);
        Copy(message + 728, Data(ctx, holder.moving) + 424, 12);
    }
    Store32(message + 212, 0);
    Store32(message + kMessageObjects, 0);

    // An object's number that all consoles know it by. Who gives it depends on which console decides
    const auto SharedNumber = [&](uint32_t object, bool isOwn) {
        return isOwn ? Call(ctx, base, object_get_own_shared_thing, object, 0u)
            : Call(ctx, base, object_get_foreign_shared_thing, object, 0u);
    };
    // Where an object stands in the message's list. Adds it if it isn't there yet
    const auto ObjectInMessage = [&](uint32_t object, uint32_t number) {
        const uint32_t count = Load32(message + kMessageObjects);
        const auto Entry = [&](uint32_t which) { return message + kMessageObjects + 4 + which * 12; };
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
            if (Load32(Entry(i) + 4) == number)
                return i;
        Store32(Entry(count) + 4, number);
        Store32(Entry(count), Load8(ObjectEntry(ctx, object) + 3) == 0 ? 1 : 0);
        Store32(message + kMessageObjects, count + 1);
        return count;
    };
    for (uint32_t i = 0; int32_t(i) < int32_t(shotCount); ++i)
    {
        // The same as a shot in the list, but with +24 which object of the message's list
        const uint32_t shot = shots + i * kShotSize, to = message + kMessageShots + Load32(message + 212) * kShotSize;
        if (Load8(shot + 4) != 0)
        {
            const bool decidesHere = True(Call(ctx, base, game_is_not_kind_four));
            const uint32_t object = Load32(shot + 8), number = SharedNumber(object, decidesHere);
            if (number != kNone)
            {
                const uint32_t which = ObjectInMessage(object, number);
                Store8(to + 4, 1);
                Store32(to + 24, which);
                Store32(to + 20, Load32(shot + 12));
                Copy(to + 8, shot + 16, 12);
            }
        }
        if (Load8(shot + 28) != 0)
        {
            Store8(to + 28, 1);
            Store16(to + 30, Load16(shot + 30));
        }
        // Nothing to tell about it
        if (Load8(to + 28) == 0 && Load8(to + 4) == 0)
            continue;
        Store32(to, Load32(shot));
        Store32(message + 212, Load32(message + 212) + 1);
    }

    // A weapon that follows its target, for the shots that do, too
    constexpr uint32_t kShotsFollow = 1 << 13;
    if ((Load32(barrel) & kShotsFollow) != 0)
        if (const uint32_t target = Load32(weaponData + 420); target != kNone)
        {
            const uint32_t number = SharedNumber(target, Load8(game + 20) != simulation::kClient);
            if (number != kNone)
            {
                Store32(message + kLastHit + 4, number);
                Store8(message + kLastHit, 1);
                Store32(message + kLastHit + 12, uint32_t(Signed8(weaponData + 382)));
            }
        }
    Store8(message + 824, toAll);
    if ((toAll & 0xFF) != 0)
        return Call(ctx, base, network_event_send_to_all, uint32_t(shared_events::kWeaponFire), 1u, holderAt, kSize, message);
    constexpr uint32_t kHowSoon = kNetworkSettings + 1404;
    return Call(ctx, base, simulation_event_send, uint32_t(shared_events::kWeaponFire), 1u, holderAt, Load32(consolesAt), kSize, message,
        Load32(kHowSoon));
})

// Packs data, as much as there is and as there is room for (zlib).
//   In:  r3 stream: {+0 the data, +4 how many bytes, .., +12 where the packed data goes, +16 how much room is there, .., +24 a message,
//          +28 the state of packing, .., +48 the check sum}
//        r4 flush: how much has to be written now: 0 whatever fits, 1 to 3 everything, 4 this is the end of the data
//   Out: r3 = 0 = all is well, 1 = the end was written, -2 = wrong use, -5 = there is nothing to do or no room
H3_REPLACE_INT(82397B98, deflate, {
    enum { kNoFlush = 0, kPartialFlush = 1, kFullFlush = 3, kFinish = 4 };
    enum { kAtBegin = 42, kBusy = 113, kFinished = 666 };                        // state +4
    enum { kNeedMore = 0, kBlockIsDone = 1, kFinishStarted = 2, kFinishDone = 3 };  // what a step of packing answers
    constexpr uint32_t kLevels = 0x82028480;                                       // for each level, 12 bytes: {the function, ..}
    const uint32_t stream = ctx.r3.u32, flush = ctx.r4.u32;
    if (stream == 0)
        return uint32_t(kStreamError);
    // {the stream, +4 how far it is, +8 the packed data that waits, .., +20 how many bytes, +24 no head and no end, .., +32 what was asked
    //  for last, .., +40 how many bits a place in the data has, .., +60 the places by their hash, .., +68 how many, .., +100 where in the
    //  data, .., +108 how many bytes it has seen in advance, .., +124 the level}
    const uint32_t state = Load32(stream + 28);
    if (state == 0 || flush > kFinish)
        return uint32_t(kStreamError);
    if (Load32(stream + 12) == 0 || (Load32(stream) == 0 && Load32(stream + 4) != 0)
        || (Load32(state + 4) == kFinished && flush != kFinish))
        return PackingError(base, stream, kStreamError);
    if (Load32(stream + 16) == 0)
        return PackingError(base, stream, kBufferError);
    GuestFrame frame(ctx, base, 112 - 80);
    const uint32_t flushBefore = Load32(state + 32);
    Store32(state, stream);
    Store32(state + 32, flush);

    // The head: how it is packed, and how well
    if (Load32(state + 4) == kAtBegin)
    {
        constexpr uint32_t kDeflated = 8, kHasDictionary = 0x20;
        const uint32_t level = std::min(uint32_t(int32_t(Load32(state + 124) - 1) >> 1), 3u);
        uint32_t head = (kDeflated + ((Load32(state + 40) - 8) << 4)) << 8 | level << 6;
        if (Load32(state + 100) != 0)
            head |= kHasDictionary;
        // It has to be a multiple of 31
        head += 31 - head % 31;
        Store32(state + 4, kBusy);
        PutTwoBytes(base, state, head);
        if (Load32(state + 100) != 0)
        {
            PutTwoBytes(base, state, Load16(stream + 48));
            PutTwoBytes(base, state, Load16(stream + 50));
        }
        Store32(stream + 48, 1);
    }

    if (Load32(state + 20) != 0)
    {
        if (!WritePending(ctx, base, stream, state))
            return kOk;
    }
    else if (Load32(stream + 4) == 0 && int32_t(flush) <= int32_t(flushBefore) && flush != kFinish)
    {
        // Asked twice for the same, and there is nothing new
        return PackingError(base, stream, kBufferError);
    }
    // After the end no more data may come
    if (Load32(state + 4) == kFinished && Load32(stream + 4) != 0)
        return PackingError(base, stream, kBufferError);

    if (Load32(stream + 4) != 0 || Load32(state + 108) != 0 || (flush != kNoFlush && Load32(state + 4) != kFinished))
    {
        const uint32_t answer = CallIndirect(ctx, base, Load32(kLevels + Load32(state + 124) * 12), state, flush);
        if (answer == kFinishStarted || answer == kFinishDone)
            Store32(state + 4, kFinished);
        if (answer == kNeedMore || answer == kFinishStarted)
        {
            if (Load32(stream + 16) == 0)
                Store32(state + 32, kNone);
            return kOk;
        }
        if (answer == kBlockIsDone)
        {
            if (flush == kPartialFlush)
            {
                Call(ctx, base, deflate_write_empty_block, state);
            }
            else
            {
                Call(ctx, base, deflate_write_stored_block, state, 0u, 0u, 0u);
                if (flush == kFullFlush)
                {
                    // Forget what was seen, so that somebody can begin to read here
                    Store16(Load32(state + 60) + Load32(state + 68) * 2 - 2, 0);
                    Call(ctx, base, memory_fill, Load32(state + 60), 0u, (Load32(state + 68) - 1) * 2);
                }
            }
            if (!WritePending(ctx, base, stream, state))
                return kOk;
        }
    }
    if (flush != kFinish)
        return kOk;
    if (Load32(state + 24) != 0)
        return kStreamEnd;
    // The end: the check sum
    PutTwoBytes(base, state, Load16(stream + 48));
    PutTwoBytes(base, state, Load16(stream + 50));
    Call(ctx, base, deflate_flush_pending, stream);
    Store32(state + 24, kNone);
    return Load32(state + 20) != 0 ? kOk : kStreamEnd;
})
