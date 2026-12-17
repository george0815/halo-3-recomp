// Writers whose callees only read (docs/ROADMAP.md 6.4 simulation;
// addresses 8208-8256): sound gains, packed sizes, missing-piece
// bits, AI timers and distances, a unit's seat match, small iterators,
// decompiled as H3_REPLACE_STORES (replace.h). The callees (recompiled or
// native) store nothing but their own stack, so they are called
// (guest_call.h), and none reads what its caller has stored by then.
// Frames are recorded (cseries/call_frame.h). Float natives decline when
// the host is in flush mode and on NaN inputs. Reads that follow a store
// go through a StoreOverlay. Names are guesses ("name unconfirmed").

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

PPC_EXTERN_FUNC(sub_820F9528);
PPC_EXTERN_FUNC(sub_820F9390);
PPC_EXTERN_FUNC(sub_82087890);
PPC_EXTERN_FUNC(sub_8233C698);
PPC_EXTERN_FUNC(sub_820B3838);
PPC_EXTERN_FUNC(sub_8231C7E0);
PPC_EXTERN_FUNC(sub_8253C398);
PPC_EXTERN_FUNC(sub_820D5C20);
PPC_EXTERN_FUNC(sub_821F7968);
PPC_EXTERN_FUNC(sub_820AFB40);  // actor_get_current_weapon_properties
PPC_EXTERN_FUNC(sub_820B6668);  // actor_get_vehicle_properties
PPC_EXTERN_FUNC(sub_8252FD48);
PPC_EXTERN_FUNC(sub_820AE250);
PPC_EXTERN_FUNC(sub_820AF9F0);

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

    // lis -32130 (0x827E0000) + 13904 / + 13900: the sound arrays; lis
    // -32131 (0x827D0000) + 7952: three "ready" bytes at +152.
    constexpr uint32_t kSoundArray = 0x827E3650;
    constexpr uint32_t kCountedArray = 0x827E364C;
    constexpr uint32_t kSoundManager = 0x827D1F10;
    // lis -32254 (0x82020000) + 9500 0.0, + 8700 1.0, + 11712 0.5, + 14020
    // more 1.5; lis -32253 - 24156 4.0; lis -32254 + 14816 + 16: a byte
    // table (20-byte entries) by AI prop state.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealThreeHalves = 0x82026484;
    constexpr uint32_t kRealFour = 0x8202A1A4;
    constexpr uint32_t kPropStates = 0x820239F0;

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
        return double(value);
    }
    // The high 20 bits of a packed word plus an amount, its low 12 kept.
    uint32_t AddHigh20(uint32_t word, uint32_t amount) { return (((word & 0xFFFFF000) + amount) & 0xFFFFF000) | (word & 0xFFF); }
}

// sound_channel_gains_set(r3 sound, r4 tag, r5 source (s8 +4 channel), r6
// out) -> bool: for a live sound (0x827E3650, 292 bytes) whose +8 is its
// +4 | 0x6000: out +44..+56 = four gains, sub_820F9390(tag,
// sub_820F9528(the channel's 36-byte record +168 real), the sound's +20) +
// its +24; out +0 |= 16 (name unconfirmed).
H3_REPLACE_STORES(821F80E0, sound_channel_gains_set, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 26, 144), out = ctx.r6.u32, source = ctx.r5.u32, tagIndex = ctx.r4.u32;
    uint32_t sound = cseries::DatumTryAndGet(memory.Load32(kSoundArray), ctx.r3.u32);
    if (sound == 0 || memory.Load32(sound + 8) != (memory.Load32(sound + 4) | 0x6000))
        return 0;
    uint32_t record = sound + uint32_t(int32_t(int8_t(memory.Load8(source + 4))) * 36) + 168;
    uint32_t tag = objects::RawTagAddress(tagIndex);
    for (uint32_t i = 0; i < 4; i++)
    {
        ctx.f1.f64 = double(memory.LoadFloat(record + i * 4));
        uint32_t curve = Call(ctx, base, sub_820F9528);
        ctx.f1.f64 = double(memory.LoadFloat(sound + 20));
        uint32_t gain = Call(ctx, base, sub_820F9390, tag, curve);
        uint32_t offset = memory.Load32(sound + 24);
        memory.Store32(frame + 80, gain);
        memory.Store32(frame + 84, offset);
        double sum = Single(FloatOf(gain) + FloatOf(offset));
        if (std::isnan(sum))
            return std::nullopt;
        memory.Store32(out + 44 + i * 4, SingleBits(sum));
    }
    memory.Store32(out, memory.Load32(out) | 16);
    return 1;
})

// packed_sizes_add(r3 record, r4, r5) -> sub_82087890's count (bits 6-9 of
// +44, plus 1): the high 20 bits of +32 go up by r4 and, for a count above
// 1, those of +48 by r5 (name unconfirmed).
H3_REPLACE_STORES(82087828, packed_sizes_add, {
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    PushFrame(memory, ctx, 30, 112);
    memory.Store32(record + 32, AddHigh20(memory.Load32(record + 32), first));
    uint32_t count = Call(ctx, base, sub_82087890, record);
    if (count > 1)
        memory.Store32(record + 48, AddHigh20(memory.Load32(record + 48), second));
    return count;
})

// missing_piece_bits_update(r3 owner, r4 set, r5 bits) -> the last piece
// test's result (r3 as it came without one): for each 28-byte entry of the
// definition (+72 of the set: count +76, entries +80): its bit clears, and
// is set again when it has no pieces (+8) or one (36 bytes, +4 bit 0) that
// sub_8233C698(owner +8, s16 +0, s16 +2) rejects (name unconfirmed).
H3_REPLACE_STORES(822575A8, missing_piece_bits_update, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 22, 176);
    uint32_t owner = ctx.r3.u32, set = ctx.r4.u32, bits = ctx.r5.u32, result = owner;
    for (uint32_t i = 0; int32_t(i) < int32_t(memory.Load32(memory.Load32(set + 72) + 76)); i++)
    {
        if (i == kMaximumSteps)
            return std::nullopt;
        uint32_t entry = memory.Load32(memory.Load32(set + 72) + 80) + i * 28, word = bits + (i >> 5) * 4, bit = 1u << (i & 31);
        memory.Store32(word, memory.Load32(word) & ~bit);
        int32_t pieces = int32_t(memory.Load32(entry + 8));
        bool missing = pieces == 0;
        for (int32_t j = 0; j < pieces && !missing; j++)
        {
            uint32_t piece = memory.Load32(entry + 12) + uint32_t(j) * 36;
            if ((memory.Load32(piece + 4) & 1) == 0)
                continue;
            result = Call(ctx, base, sub_8233C698, memory.Load32(owner + 8), uint32_t(int32_t(int16_t(memory.Load16(piece)))),
                uint32_t(int32_t(int16_t(memory.Load16(piece + 2)))));
            missing = (result & 0xFF) == 0;
        }
        if (missing)
            memory.Store32(word, memory.Load32(word) | bit);
    }
    return result;
})

// actor_idle_long_enough(r3 actor) -> bool: 0 until 1.5 seconds after the
// actor's +68 time; then whether its prop state (sub_820B3838) is 0 or has
// a 0 in the state table. Only its stack is stored (frame +80) (name
// unconfirmed).
H3_REPLACE_STORES(8254FD10, actor_idle_long_enough, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t frame = PushFrame(memory, ctx, 32, 96), time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    uint32_t index = ctx.r3.u32, actor = Element(memory, ctx, tls::kActors, index, 2700);
    int32_t rate = int16_t(memory.Load16(time + 4));
    int32_t age = int32_t(memory.Load32(time + 12) - memory.Load32(actor + 68));
    Store64(memory, frame + 80, uint64_t(int64_t(rate)));
    int32_t wait = objects::TruncateToInt32(
        Single(Single(double(rate)) * double(memory.LoadFloat(kRealThreeHalves)) + double(memory.LoadFloat(kRealHalf))));
    memory.Store32(frame + 80, uint32_t(wait));
    if (age < wait)
        return 0;
    int32_t state = int32_t(Call(ctx, base, sub_820B3838, index));
    if (state <= 0)
        return 1;
    return memory.Load8(kPropStates + uint32_t(state) * 20) == 0 ? 1 : 0;
})

// unit_seat_entry_match(r3 object, r4 out object, r5 out byte) -> bool: the
// object at data +536 (with +544 not below 1.0) is live and its +540 is an
// entry (32 bytes) with bit 0 of +24 in its definition's +64 tag (+148 /
// +152): out = the object and the entry; else NONE and 0xFF (name
// unconfirmed).
H3_REPLACE_STORES(82351028, unit_seat_entry_match, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 29, 112);
    uint32_t out = ctx.r4.u32, outEntry = ctx.r5.u32, data = ObjectData(memory, ctx, ctx.r3.u32);
    memory.Store8(outEntry, 0xFF);
    memory.Store32(out, kNone);
    uint32_t other = memory.Load32(data + 536);
    if (other == kNone || double(memory.LoadFloat(data + 544)) < double(memory.LoadFloat(kRealOne)))
        return 0;
    uint32_t otherData = Call(ctx, base, sub_8231C7E0, other, kNone);
    if (otherData == 0)
        return 0;
    int32_t entry = int32_t(memory.Load32(data + 540));
    uint32_t index = memory.Load32(objects::RawTagAddress(memory.Load32(otherData)) + 64);
    if (entry < 0 || index == kNone)
        return 0;
    uint32_t tag = objects::RawTagAddress(index);
    if (entry >= int32_t(memory.Load32(tag + 148)) || (memory.Load32(memory.Load32(tag + 152) + uint32_t(entry) * 32 + 24) & 1) == 0)
        return 0;
    memory.Store32(out, other);
    memory.Store8(outEntry, uint8_t(entry));
    return 1;
})

// actors_near_and_recent(r3 actor, r4 other, r5 optional out distance, r6
// optional out ticks) -> bool: the actors' heads (+856) are within 4.0 of
// each other and the other's sub_8253C398 ticks are under 4 seconds
// (0x7FFF when too far to ask) (name unconfirmed).
H3_REPLACE_STORES(82542BB8, actors_near_and_recent, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t frame = PushFrame(memory, ctx, 28, 128), outDistance = ctx.r5.u32, outTicks = ctx.r6.u32, other = ctx.r4.u32;
    uint32_t a = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700), b = Element(memory, ctx, tls::kActors, other, 2700);
    double dx = Single(real(b + 856) - real(a + 856));
    double dz = Single(real(b + 864) - real(a + 864));
    double dy = Single(real(b + 860) - real(a + 860));
    double squared = Single(dz * dz);
    squared = Single(dx * dx + squared);
    squared = Single(dy * dy + squared);
    double distance = Single(std::sqrt(squared)), four = real(kRealFour);
    if (std::isnan(distance))
        return std::nullopt;
    uint32_t ticks = 32767, near = 0;
    if (distance < four)
    {
        ticks = Call(ctx, base, sub_8253C398, other);
        int32_t whole = int16_t(uint16_t(ticks));
        Store64(memory, frame + 80, uint64_t(int64_t(whole)));
        double seconds = Single(real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * Single(double(whole)));
        near = seconds < four ? 1 : 0;
    }
    if (outDistance != 0)
        memory.Store32(outDistance, SingleBits(distance));
    if (outTicks != 0)
        memory.Store16(outTicks, uint16_t(ticks));
    return near;
})

// player_controller_iterator_next(r3 {player, controller}) -> whether a
// controller was found: with a player, +4 = sub_820D5C20(player, +4) (the
// next one in the player mapping's mask) (name unconfirmed).
H3_REPLACE_STORES(821F7700, player_controller_iterator_next, {
    StoreOverlay memory(stores);
    uint32_t iterator = ctx.r3.u32;
    PushFrame(memory, ctx, 32, 96);
    uint32_t player = memory.Load32(iterator);
    if (player != kNone)
        memory.Store32(iterator + 4, Call(ctx, base, sub_820D5C20, player, memory.Load32(iterator + 4)));
    return memory.Load32(iterator + 4) != kNone ? 1 : 0;
})

// counted_sound_use_add(r3 sound) -> the counted element's handle or NONE:
// with the sound manager ready (bytes +152..+154), the element of
// 0x827E364C (28 bytes) that sub_821F7968 finds for the sound gets one
// more use (byte +2 bits 2-7) (name unconfirmed).
H3_REPLACE_STORES(821F7A30, counted_sound_use_add, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 32, 96);
    uint32_t manager = memory.Load32(kSoundManager), sound = ctx.r3.u32;
    if (memory.Load8(manager + 152) == 0 || memory.Load8(manager + 153) == 0 || memory.Load8(manager + 154) == 0 || sound == kNone)
        return kNone;
    uint32_t handle = Call(ctx, base, sub_821F7968, sound);
    if (handle == kNone)
        return kNone;
    uint32_t uses = memory.Load32(memory.Load32(kCountedArray) + kDataOffset) + (handle & 0xFFFF) * 28 + 2;
    memory.Store8(uses, uint8_t(memory.Load8(uses) + 4));
    return handle;
})

// actor_reaction_time_set(r3 actor, r4 state) -> bool: a weapon of kind 3
// counts the actor's s16 +2326 down to 0. With a prop reference (+1196):
// state +36 = the larger of sub_8252FD48(actor) and the vehicle
// properties' +156, plus their +160 - +156 (at least 1.0) (name
// unconfirmed).
H3_REPLACE_STORES(82530010, actor_reaction_time_set, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, state = ctx.r4.u32, actor = Element(memory, ctx, tls::kActors, index, 2700);
    PushFrame(memory, ctx, 27, 128);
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
    uint32_t vehicle = Call(ctx, base, sub_820B6668, index, definition);
    if (vehicle == 0)
        return std::nullopt;  // the original reads through null
    Call(ctx, base, sub_8252FD48, index);
    double time = ctx.f1.f64, least = real(vehicle + 156), spread = Single(real(vehicle + 160) - least), one = real(kRealOne);
    if (std::isnan(time) || std::isnan(least) || std::isnan(spread))
        return std::nullopt;
    time = least > time ? least : time;
    spread = spread < one ? one : spread;
    memory.Store32(state + 36, SingleBits(Single(spread + time)));
    return 1;
})

// actor_target_height_difference(r3 actor, r4 reference, r5 state, r6 out)
// -> the prop's +84 block, or r3 as it came: out +68 = how far the target
// (state +36's actor's +1000, else sub_820AE250 of the reference's +16) is
// above the actor's +1000, at least 0.0; 0.0 for a prop without byte +43
// or whose block has byte +100 (name unconfirmed).
H3_REPLACE_STORES(825641C8, actor_target_height_difference, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t index = ctx.r3.u32, reference = ctx.r4.u32, state = ctx.r5.u32, out = ctx.r6.u32, result = index;
    PushFrame(memory, ctx, 30, 112);
    double zero = double(memory.LoadFloat(kRealZero)), height = zero;
    if (memory.Load8(Element(memory, ctx, tls::kProps, memory.Load32(reference + 12), 196) + 43) != 0)
    {
        result = Call(ctx, base, sub_820AF9F0, reference);
        if (memory.Load8(result + 100) == 0)
        {
            uint32_t other = memory.Load32(state + 36);
            if (other != kNone)
                ctx.f1.f64 = double(memory.LoadFloat(Element(memory, ctx, tls::kActors, other, 2700) + 1000));
            else
                result = Call(ctx, base, sub_820AE250, memory.Load32(reference + 16));
            double own = double(memory.LoadFloat(Element(memory, ctx, tls::kActors, index, 2700) + 1000));
            height = Single(ctx.f1.f64 - own);
            if (std::isnan(height))
                return std::nullopt;
            height = height < zero ? zero : height;
        }
    }
    memory.Store32(out + 68, SingleBits(height));
    return result;
})
