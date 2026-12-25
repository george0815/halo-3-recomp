// Different small functions, about sounds, the AI, seats and controllers. What they have in common: they ask other
// functions, and write down the answer.
//
// Actors are the AI's soldiers (2700 bytes each); a prop reference is what an actor knows about somebody.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_820F9528);  // gain_to_decibels
PPC_EXTERN_FUNC(sub_820F9390);  // sound_get_gain
PPC_EXTERN_FUNC(sub_82087890);
PPC_EXTERN_FUNC(sub_8233C698);  // object_region_is_destroyed
PPC_EXTERN_FUNC(sub_820B3838);  // actor_weapon_class_get
PPC_EXTERN_FUNC(sub_8231C7E0);  // object_try_and_get_2
PPC_EXTERN_FUNC(sub_8253C398);
PPC_EXTERN_FUNC(sub_820D5C20);  // user_next_controller_get
PPC_EXTERN_FUNC(sub_821F7968);  // looping_sound_find
PPC_EXTERN_FUNC(sub_820AFB40);  // actor_get_current_weapon_properties
PPC_EXTERN_FUNC(sub_820B6668);  // actor_get_vehicle_properties
PPC_EXTERN_FUNC(sub_8252FD48);  // actor_vehicle_range_get
PPC_EXTERN_FUNC(sub_820AE250);  // object_get_scariness
PPC_EXTERN_FUNC(sub_820AF9F0);  // prop_reference_position

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kMaximumSteps = 1u << 16;

    constexpr uint32_t kSoundArray = 0x827E3650;  // the sounds that play, 292 bytes each
    constexpr uint32_t kCountedArray = 0x827E364C;  // an array of what is counted, 28 bytes each
    constexpr uint32_t kSoundManager = 0x827D1F10;  // the sound system: the listeners (80 bytes each) and its time
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealThreeHalves = 0x82026484;  // 1.5
    constexpr uint32_t kRealFour = 0x8202A1A4;  // 4.0
    constexpr uint32_t kPropStates = 0x820239F0;  // a byte in that table (20 bytes for each entry), by how well it is known

    uint32_t Element(const StoreOverlay& memory, const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return memory.Load32(objects::TlsSlot(ctx, slot) + kDataOffset) + (index & 0xFFFF) * bytes;
    }
    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((object << 4) & 0x000FFFF0) + 12);
    }
    double FloatOf(uint32_t bits)
    {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        // The same bits, read as a number with a decimal point
        return double(value);
    }
    // The high 20 bits of a packed word plus an amount, its low 12 kept.
    // 0xFFFFF000 keeps the upper 20 bits, 0xFFF the lower 12
    uint32_t AddHigh20(uint32_t word, uint32_t amount) { return (((word & 0xFFFFF000) + amount) & 0xFFFFF000) | (word & 0xFFF); }
}

// Sets how loud a sound is on each of four loudspeakers.
//   In:  r3 sound; r4 definition; r5 source; r6 where to put it {+0 flags, +44 four times decibels}
//   Out: r3 = 1, or 0 when the sound isn't there any more
// (name unconfirmed)
H3_REPLACE_STORES(821F80E0, sound_channel_gains_set, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 26, 144), out = ctx.r6.u32, source = ctx.r5.u32, tagIndex = ctx.r4.u32;
    uint32_t sound = cseries::DatumTryAndGet(memory.Load32(kSoundArray), ctx.r3.u32);
    // It has to be the same one still
    if (sound == 0 || memory.Load32(sound + 8) != (memory.Load32(sound + 4) | 0x6000))
        return 0;
    uint32_t record = sound + uint32_t(int32_t(int8_t(memory.Load8(source + 4))) * 36) + 168;
    uint32_t tag = objects::RawTagAddress(tagIndex);
    for (uint32_t i = 0; i < 4; i++)
    {
        // From "0 to 1" to decibels
        ctx.f1.f64 = double(memory.LoadFloat(record + i * 4));
        uint32_t curve = Call(ctx, base, sub_820F9528);
        ctx.f1.f64 = double(memory.LoadFloat(sound + 20));
        uint32_t gain = Call(ctx, base, sub_820F9390, tag, curve);
        uint32_t offset = memory.Load32(sound + 24);
        memory.Store32(frame + 80, gain);
        memory.Store32(frame + 84, offset);
        // And the sound's own volume
        double sum = Single(FloatOf(gain) + FloatOf(offset));
        if (std::isnan(sum))
            return std::nullopt;
        memory.Store32(out + 44 + i * 4, SingleBits(sum));
    }
    // 16: these four numbers are there
    memory.Store32(out, memory.Load32(out) | 16);
    return 1;
})

// Moves the address of a texture that was loaded elsewhere. The address shares its word with other things.
//   In:  r3 texture {+32 address, +48 address of the smaller versions}; r4 and r5 how far
//   Out: r3 = how many sizes there are
// (name unconfirmed)
H3_REPLACE_STORES(82087828, packed_sizes_add, {
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    PushFrame(memory, ctx, 30, 112);
    memory.Store32(record + 32, AddHigh20(memory.Load32(record + 32), first));
    uint32_t count = Call(ctx, base, sub_82087890, record);
    // Are there smaller versions?
    if (count > 1)
        memory.Store32(record + 48, AddHigh20(memory.Load32(record + 48), second));
    return count;
})

// Notes which things on an object are gone since the piece they were on is broken.
//   In:  r3 owner {+8 object}; r4 things (28 bytes each); r5 where to put it, one bit each
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(822575A8, missing_piece_bits_update, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 22, 176);
    uint32_t owner = ctx.r3.u32, set = ctx.r4.u32, bits = ctx.r5.u32, result = owner;
    for (uint32_t i = 0; int32_t(i) < int32_t(memory.Load32(memory.Load32(set + 72) + 76)); i++)
    {
        if (i == kMaximumSteps)
            return std::nullopt;
        // ">> 5" picks the word (32 bits in each), & 31 the bit
        uint32_t entry = memory.Load32(memory.Load32(set + 72) + 80) + i * 28, word = bits + (i >> 5) * 4, bit = 1u << (i & 31);
        memory.Store32(word, memory.Load32(word) & ~bit);
        int32_t pieces = int32_t(memory.Load32(entry + 8));
        // On no piece at all: gone, too
        bool missing = pieces == 0;
        // Is any of its pieces broken?
        for (int32_t j = 0; j < pieces && !missing; j++)
        {
            // A piece has 36 bytes. Without flag 1 it can't break
            uint32_t piece = memory.Load32(entry + 12) + uint32_t(j) * 36;
            if ((memory.Load32(piece + 4) & 1) == 0)
                continue;
            result = Call(ctx, base, sub_8233C698, memory.Load32(owner + 8), uint32_t(int32_t(int16_t(memory.Load16(piece)))),
                uint32_t(int32_t(int16_t(memory.Load16(piece + 2)))));
            missing = (result & 0xFF) == 0;
        }
        // Note it with this one's bit
        if (missing)
            memory.Store32(word, memory.Load32(word) | bit);
    }
    return result;
})

// Whether an actor has existed for at least 1.5 seconds and has a weapon for it to do something.
//   In:  r3 actor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(8254FD10, actor_idle_long_enough, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 32, 96), time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    uint32_t index = ctx.r3.u32, actor = Element(memory, ctx, tls::kActors, index, 2700);
    int32_t rate = int16_t(memory.Load16(time + 4));
    int32_t age = int32_t(memory.Load32(time + 12) - memory.Load32(actor + 68));
    // The original leaves its numbers on the stack; so do we
    Store64(memory, frame + 80, uint64_t(int64_t(rate)));
    // Seconds times ticks per second, plus a half to round to the nearest
    int32_t wait = objects::TruncateToInt32(
        Single(Single(double(rate)) * double(memory.LoadFloat(kRealThreeHalves)) + double(memory.LoadFloat(kRealHalf))));
    memory.Store32(frame + 80, uint32_t(wait));
    if (age < wait)
        return 0;
    // Some kinds of weapon don't allow it
    int32_t state = int32_t(Call(ctx, base, sub_820B3838, index));
    if (state <= 0)
        return 1;
    return memory.Load8(kPropStates + uint32_t(state) * 20) == 0 ? 1 : 0;
})

// Tells which object a unit has just been hit by or has touched, if that part of it is a special one.
//   In:  r3 unit; r4 where to put the object, or NONE; r5 where to put which part
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(82351028, unit_seat_entry_match, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 29, 112);
    uint32_t out = ctx.r4.u32, outEntry = ctx.r5.u32, data = ObjectData(memory, ctx, ctx.r3.u32);
    // Unless one is found
    memory.Store8(outEntry, 0xFF);
    memory.Store32(out, kNone);
    // The object, its part, and how sure it is
    uint32_t other = memory.Load32(data + 536);
    if (other == kNone || double(memory.LoadFloat(data + 544)) < double(memory.LoadFloat(kRealOne)))
        return 0;
    // Is it still there?
    uint32_t otherData = Call(ctx, base, sub_8231C7E0, other, kNone);
    if (otherData == 0)
        return 0;
    int32_t entry = int32_t(memory.Load32(data + 540));
    uint32_t index = memory.Load32(objects::RawTagAddress(memory.Load32(otherData)) + 64);
    if (entry < 0 || index == kNone)
        return 0;
    // Does this part have the flag in the model?
    uint32_t tag = objects::RawTagAddress(index);
    if (entry >= int32_t(memory.Load32(tag + 148)) || (memory.Load32(memory.Load32(tag + 152) + uint32_t(entry) * 32 + 24) & 1) == 0)
        return 0;
    memory.Store32(out, other);
    memory.Store8(outEntry, uint8_t(entry));
    return 1;
})

// Whether two actors are within 4 units of each other, and the other one has done something in the last 4 seconds.
//   In:  r3 and r4 actors; r5 where to put how far, or 0; r6 where to put how long ago, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(82542BB8, actors_near_and_recent, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t frame = PushFrame(memory, ctx, 28, 128), outDistance = ctx.r5.u32, outTicks = ctx.r6.u32, other = ctx.r4.u32;
    uint32_t a = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700), b = Element(memory, ctx, tls::kActors, other, 2700);
    // By Pythagoras
    // +856 is where each of them is (x, y, z)
    double dx = Single(real(b + 856) - real(a + 856));
    double dz = Single(real(b + 864) - real(a + 864));
    double dy = Single(real(b + 860) - real(a + 860));
    double squared = Single(dz * dz);
    squared = Single(dx * dx + squared);
    squared = Single(dy * dy + squared);
    double distance = Single(std::sqrt(squared)), four = real(kRealFour);
    if (std::isnan(distance))
        return std::nullopt;
    // 32767 is the largest number: "not for a long time". It stays that when they are 4 units apart or more
    uint32_t ticks = 32767, near = 0;
    if (distance < four)
    {
        // Only ask for the time when they are near
        ticks = Call(ctx, base, sub_8253C398, other);
        int32_t whole = int16_t(uint16_t(ticks));
        Store64(memory, frame + 80, uint64_t(int64_t(whole)));
        // Ticks times seconds per tick
        double seconds = Single(real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * Single(double(whole)));
        near = seconds < four ? 1 : 0;
    }
    if (outDistance != 0)
        memory.Store32(outDistance, SingleBits(distance));
    if (outTicks != 0)
        memory.Store16(outTicks, uint16_t(ticks));
    return near;
})

// Goes on to the next controller that belongs to a player.
//   In:  r3 cursor {player, controller}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(821F7700, player_controller_iterator_next, {
    StoreOverlay memory(stores);
    uint32_t iterator = ctx.r3.u32;
    // What the original leaves on the stack
    PushFrame(memory, ctx, 32, 96);
    uint32_t player = memory.Load32(iterator);
    // Look for the next controller after the one that the cursor is at (sub_820D5C20)
    if (player != kNone)
        memory.Store32(iterator + 4, Call(ctx, base, sub_820D5C20, player, memory.Load32(iterator + 4)));
    return memory.Load32(iterator + 4) != kNone ? 1 : 0;
})

// Notes that a looping sound is used once more; it goes on until nobody uses it.
//   In:  r3 sound
//   Out: r3 = its entry, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(821F7A30, counted_sound_use_add, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 32, 96);
    uint32_t manager = memory.Load32(kSoundManager), sound = ctx.r3.u32;
    // The sound system isn't ready
    if (memory.Load8(manager + 152) == 0 || memory.Load8(manager + 153) == 0 || memory.Load8(manager + 154) == 0 || sound == kNone)
        return kNone;
    uint32_t handle = Call(ctx, base, sub_821F7968, sound);
    if (handle == kNone)
        return kNone;
    uint32_t uses = memory.Load32(memory.Load32(kCountedArray) + kDataOffset) + (handle & 0xFFFF) * 28 + 2;
    // The lower two bits of the byte are something else, so one more use is 4
    memory.Store8(uses, uint8_t(memory.Load8(uses) + 4));
    return handle;
})

// Begins a charge with a vehicle: works out how close the actor has to come to its target before it rams it.
//   In:  r3 actor; r4 the behavior's state {+36 the distance}
//   Out: r3 = 1, or 0 without a target
// (name from the game's own list of behaviors: "vehicle_charge")
H3_REPLACE_STORES(82530010, behavior_vehicle_charge_begin, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, state = ctx.r4.u32, actor = Element(memory, ctx, tls::kActors, index, 2700);
    PushFrame(memory, ctx, 27, 128);
    // With some weapons, count down until it may shoot again
    uint32_t weapon = Call(ctx, base, sub_820AFB40, index);
    if (weapon != 0 && memory.Load16(weapon + 130) == 3)
    {
        int32_t left = int16_t(memory.Load16(actor + 2326));
        if (left > 0)
            memory.Store16(actor + 2326, uint16_t(left - 1));
    }
    if (memory.Load32(actor + 1196) == kNone)
        return 0;
    uint32_t definition = memory.Load32(ObjectData(memory, ctx, memory.Load32(actor + 904)));
    // The character's definition has numbers for each vehicle
    uint32_t vehicle = Call(ctx, base, sub_820B6668, index, definition);
    if (vehicle == 0)
        return std::nullopt;  // the original reads through null
    Call(ctx, base, sub_8252FD48, index);
    double time = ctx.f1.f64, least = real(vehicle + 156), spread = Single(real(vehicle + 160) - least), one = real(kRealOne);
    if (std::isnan(time) || std::isnan(least) || std::isnan(spread))
        return std::nullopt;
    // At least the smallest distance; plus the span between both
    time = least > time ? least : time;
    spread = spread < one ? one : spread;
    memory.Store32(state + 36, SingleBits(Single(spread + time)));
    return 1;
})

// Gives how much more frightening an actor's target is than the actor itself.
//   In:  r3 actor; r4 prop reference: the target; r5 state {+36 another actor, or NONE}; r6 where to put it {+68}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(825641C8, actor_target_fright_difference, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t index = ctx.r3.u32, reference = ctx.r4.u32, state = ctx.r5.u32, out = ctx.r6.u32, result = index;
    PushFrame(memory, ctx, 30, 112);
    double zero = double(memory.LoadFloat(kRealZero)), height = zero;
    // Only if it is an enemy who is still a danger
    if (memory.Load8(Element(memory, ctx, tls::kProps, memory.Load32(reference + 12), 196) + 43) != 0)
    {
        result = Call(ctx, base, sub_820AF9F0, reference);
        if (memory.Load8(result + 100) == 0)
        {
            // An actor knows how frightening it is; for others work it out
            uint32_t other = memory.Load32(state + 36);
            if (other != kNone)
                ctx.f1.f64 = double(memory.LoadFloat(Element(memory, ctx, tls::kActors, other, 2700) + 1000));
            else
                result = Call(ctx, base, sub_820AE250, memory.Load32(reference + 16));
            double own = double(memory.LoadFloat(Element(memory, ctx, tls::kActors, index, 2700) + 1000));
            height = Single(ctx.f1.f64 - own);
            if (std::isnan(height))
                return std::nullopt;
            // Not less than 0
            height = height < zero ? zero : height;
        }
    }
    memory.Store32(out + 68, SingleBits(height));
    return result;
})
