// Small actor state setters (docs/ROADMAP.md 6.4 simulation, AI;
// addresses 8250-8255): time stamps, behavior resets, a two-way attempt
// countdown, a target release, a rolled squad chance, firing position
// score changes and a clamped point on a segment, decompiled as
// H3_REPLACE_STORES (replace.h). Actors are TLS 92 (2700 bytes), prop
// references TLS 104 (60 bytes), squads TLS 132 (176 bytes). None calls
// anything or has a frame; 8254D328 converts through the red zone (-16)
// and 8255FCB0 saves r31 (-8), both recorded. Float natives decline when
// the host is in flush mode, and on NaN inputs (two NaN operands: host
// order). Reads that follow a store go through a StoreOverlay. Names are
// guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Load16;
    using objects::Load32;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements
    constexpr uint32_t kActorBytes = 2700;
    constexpr uint32_t kPropReferenceBytes = 60;
    constexpr uint32_t kSquadBytes = 176;
    constexpr uint32_t kRandomSeedSlot = 700;  // TLS: pointer to the game's random seed

    // lis -32254 (0x82020000) + 10320 = 0x82022850 (10.0); from it - 820:
    // 0.0, - 832: 0.8, - 1620: 1.0, - 4540; + 17112: 2.0. lis -32256
    // (0x82000000) + 2868 (1 / 65535 scale) / + 8136. lis -32250
    // (0x82060000) - 30912. lis -32141 (0x82730000) - 11656.
    constexpr uint32_t kRealTen = 0x82022850;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealFourFifths = 0x82022510;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kScoreDistanceLimit = 0x82021694;
    constexpr uint32_t kScoreScale = 0x82001FC8;
    constexpr uint32_t kRandomScale = 0x82000B34;
    constexpr uint32_t kChanceScale = 0x82058740;
    constexpr uint32_t kSkippedPosition = 0x8272D278;

    uint32_t Actor(const PPCContext& ctx, uint32_t actor)
    {
        return Load32(objects::TlsSlot(ctx, tls::kActors) + kDataOffset) + (actor & 0xFFFF) * kActorBytes;
    }
}

// actor_word_1572_set_136(r3 actor) -> r3 as it came (name unconfirmed).
H3_REPLACE_STORES(825482B0, actor_word_1572_set_136, {
    stores.Store32(Actor(ctx, ctx.r3.u32) + 1572, 136);
    return ctx.r3.u32;
})

// actor_stamp_time_724 / _720(r3 actor) -> r3 as it came: the actor's
// word = the game time (TLS 188 +12) (names unconfirmed).
H3_REPLACE_STORES(8252E270, actor_stamp_time_724, {
    stores.Store32(Actor(ctx, ctx.r3.u32) + 724, Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    return ctx.r3.u32;
})
H3_REPLACE_STORES(8252D500, actor_stamp_time_720, {
    stores.Store32(Actor(ctx, ctx.r3.u32) + 720, Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    return ctx.r3.u32;
})

// actor_attempts_count_down(r3 actor, r4 state) -> -1 once a counter runs
// out, else -2: with state +36 set, s16 +40 (actor u16 +1828 == 2) or
// +42 goes down by one; at 0 or below -> -1 (name unconfirmed).
H3_REPLACE_STORES(825386D8, actor_attempts_count_down, {
    uint32_t state = ctx.r4.u32;
    if (Load32(state + 36) == kNone)
        return uint32_t(-2);
    uint32_t counter = state + (Load16(Actor(ctx, ctx.r3.u32) + 1828) == 2 ? 40 : 42);
    int16_t left = int16_t(Load16(counter) - 1);
    stores.Store16(counter, uint16_t(left));
    return uint32_t(left > 0 ? -2 : -1);
})

// actor_target_release(r3 actor, r5 state) -> r3 as it came: the actor's
// prop reference (+1196), its word +20, that TLS 360 element (256 bytes)
// -> u16 +116 gets 0x8. Then a state +152 reference whose +8 is this
// actor becomes NONE (name unconfirmed).
H3_REPLACE_STORES(8253A2B8, actor_target_release, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r5.u32;
    uint32_t references = Load32(objects::TlsSlot(ctx, tls::kPropReferences) + kDataOffset);
    uint32_t reference = Load32(Actor(ctx, ctx.r3.u32) + 1196);
    if (reference != kNone)
    {
        uint32_t entry = Load32(references + (reference & 0xFFFF) * kPropReferenceBytes + 20);
        if (entry != kNone)
        {
            uint32_t element = Load32(objects::TlsSlot(ctx, 360) + kDataOffset) + ((entry << 8) & 0x00FFFF00);
            if (element != 0 && element + 116 != 0)
                memory.Store16(element + 116, uint16_t(memory.Load16(element + 116) | 8));
        }
    }
    uint32_t held = memory.Load32(state + 152);
    if (held == kNone)
        return ctx.r3.u32;
    if (memory.Load32(references + (held & 0xFFFF) * kPropReferenceBytes + 8) == ctx.r3.u32)
        memory.Store32(state + 152, kNone);
    return ctx.r3.u32;
})

// actor_bytes_831_820_clear(r3 actor) -> r3 as it came (name unconfirmed).
H3_REPLACE_STORES(8253B338, actor_bytes_831_820_clear, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    stores.Store8(actor + 831, 0);
    stores.Store8(actor + 820, 0);
    return ctx.r3.u32;
})

// actor_flag_835_set(r3 actor, r4 bool) -> r3 as it came: u16 +842 =
// 0xFFFF; byte +835 bit 0 = the bool, bit 1 cleared (stored twice, as the
// original does) (name unconfirmed).
H3_REPLACE_STORES(82505198, actor_flag_835_set, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    uint8_t flags = objects::Load8(actor + 835);
    stores.Store16(actor + 842, 0xFFFF);
    flags = (ctx.r4.u32 & 0xFF) != 0 ? uint8_t(flags | 1) : uint8_t(flags & ~1);
    stores.Store8(actor + 835, flags);
    stores.Store8(actor + 835, uint8_t(flags & ~2));
    return ctx.r3.u32;
})

// actor_firing_mode_4_start(r3 actor, r4 state) -> r3 as it came: state
// +52 down by one; actor u16 +1512 = 4, +1516 = 2, bytes +1628 / +1629 =
// 1 (name unconfirmed).
H3_REPLACE_STORES(8253D888, actor_firing_mode_4_start, {
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    stores.Store32(ctx.r4.u32 + 52, Load32(ctx.r4.u32 + 52) - 1);
    stores.Store16(actor + 1512, 4);
    stores.Store32(actor + 1516, 2);
    stores.Store8(actor + 1628, 1);
    stores.Store8(actor + 1629, 1);
    return ctx.r3.u32;
})

// behavior_state_36_reset(r4 state) -> 1: +40 = 0.0, +36 = 0, u16 +44 = 0
// (name unconfirmed).
H3_REPLACE_STORES(82547430, behavior_state_36_reset, {
    stores.Store32(ctx.r4.u32 + 40, FloatRegisterBits(Load32(kRealZero)));
    stores.Store32(ctx.r4.u32 + 36, 0);
    stores.Store16(ctx.r4.u32 + 44, 0);
    return 1;
})

// behavior_state_short_36_clear(r4 state) -> 1 (name unconfirmed).
H3_REPLACE_STORES(8252BBF8, behavior_state_short_36_clear, {
    stores.Store16(ctx.r4.u32 + 36, 0);
    return 1;
})

// tls180_owner_release(r4 state, r5 owner) -> r3 as it came: the TLS 180
// element (204 bytes) of state +36: +144 == the owner -> NONE (name
// unconfirmed).
H3_REPLACE_STORES(82541F98, tls180_owner_release, {
    uint32_t element = Load32(objects::TlsSlot(ctx, 180) + kDataOffset) + (Load32(ctx.r4.u32 + 36) & 0xFFFF) * 204;
    if (Load32(element + 144) == ctx.r5.u32)
        stores.Store32(element + 144, kNone);
    return ctx.r3.u32;
})

// squad_chance_roll(r3 squad, f1 chance) -> bool: a running correction
// keeps the rolls near the chance. c = single(AI globals +28 x
// [0x82058740]), or -(squad +4) unless |c| is larger; the roll (seed x
// 0x19660D + 0x3C6EF35F, high half x 1 / 65535) below single(c + chance)
// -> 1. Then squad +4 and globals +28 += single(result - chance) (name
// unconfirmed).
H3_REPLACE_STORES(8254D328, squad_chance_roll, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t squad = Load32(objects::TlsSlot(ctx, tls::kSquads) + kDataOffset) + (ctx.r3.u32 & 0xFFFF) * kSquadBytes;
    uint32_t globals = objects::TlsSlot(ctx, tls::kAiGlobals);
    uint32_t seedAddress = objects::TlsSlot(ctx, kRandomSeedSlot);
    double chance = ctx.f1.f64;
    if (std::isnan(chance) || std::isnan(real(globals + 28)) || std::isnan(real(squad + 4)))
        return std::nullopt;
    double correction = Single(real(globals + 28) * real(kChanceScale));
    double own = -real(squad + 4);
    if (!(ppc::Abs(correction) > ppc::Abs(own)))
        correction = own;
    double limit = Single(correction + chance);
    uint32_t seed = memory.Load32(seedAddress) * 0x0019660Du + 0x3C6EF35Fu;
    memory.Store32(seedAddress, seed);
    uint32_t sp = ctx.r1.u32;
    memory.Store32(sp - 16, 0);
    memory.Store32(sp - 12, seed >> 16);
    double roll = Single(Single(double(seed >> 16)) * real(kRandomScale));
    if (std::isnan(limit))
        return std::nullopt;
    uint32_t hit = roll < limit ? 1 : 0;
    double before = real(squad + 4);
    memory.Store32(sp - 16, 0);
    memory.Store32(sp - 12, hit);
    double change = Single(double(hit) - chance);
    memory.Store32(squad + 4, SingleBits(Single(before + change)));
    memory.Store32(globals + 28, SingleBits(Single(real(globals + 28) + change)));
    return hit;
})

// firing_positions_score_adjust(r3 actor, r4 state, s16 r5 count, r6
// positions (136 bytes)) -> the actor's data: with state byte +1816 and
// real +1820 above 0.0, each position with byte +76: its real +92 +=
// clamp(1.0 - distance +44 / (+1820 x 0.8), 0, 1) x [0x82001FC8] (0.0
// when the distance isn't below [0x82021694]). With actor +1456 an object
// of type 3: each position with byte +76 and word +4 (bit 15 set, not
// [0x8272D278]): real +88 += 10.0. std r31 -8 (name unconfirmed).
H3_REPLACE_STORES(8255FCB0, firing_positions_score_adjust, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t state = ctx.r4.u32, positions = ctx.r6.u32, sp = ctx.r1.u32;
    int32_t count = int16_t(ctx.r5.u32);
    memory.Store32(sp - 8, uint32_t(ctx.r31.u64 >> 32));
    memory.Store32(sp - 4, uint32_t(ctx.r31.u64));
    uint32_t actor = Actor(ctx, ctx.r3.u32);
    double zero = real(kRealZero), one = real(kRealOne);
    if (memory.Load8(state + 1816) != 0 && real(state + 1820) > zero)
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t position = positions + uint32_t(i) * 136;
            if (memory.Load8(position + 76) == 0)
                continue;
            double distance = real(position + 44), score = zero;
            if (std::isnan(distance) || std::isnan(real(position + 92)))
                return std::nullopt;
            if (distance < real(kScoreDistanceLimit))
            {
                double range = Single(real(state + 1820) * real(kRealFourFifths));
                double part = Single(one - Single(distance / range));
                if (std::isnan(part))
                    return std::nullopt;
                part = part > zero ? (part < one ? part : one) : zero;
                score = Single(part * real(kScoreScale));
            }
            memory.Store32(position + 92, SingleBits(Single(score + real(position + 92))));
        }
    uint32_t object = memory.Load32(actor + 1456);
    if (object == kNone)
        return actor;
    uint32_t header = Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((object << 4) & 0x000FFFF0);
    if (memory.Load8(header + 3) != 3)
        return actor;
    double ten = real(kRealTen);
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t position = positions + uint32_t(i) * 136;
        if (memory.Load8(position + 76) == 0 || (memory.Load16(position + 6) & 0x8000) == 0 ||
            memory.Load32(position + 4) == memory.Load32(kSkippedPosition))
            continue;
        double score = real(position + 88);
        if (std::isnan(score))
            return std::nullopt;
        memory.Store32(position + 88, SingleBits(Single(score + ten)));
    }
    return actor;
})

// segment_point_nearest_inset(r3 record, r4 point, r6 out, f1 inset) ->
// 1: the record's segment starts at +96 along +84 for length +108. Out =
// the point on it nearest to r4, kept the inset away from both ends when
// the length is above twice the inset, else on the segment; a length not
// above 0.0 -> the start (name unconfirmed).
H3_REPLACE_STORES(82529F10, segment_point_nearest_inset, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t record = ctx.r3.u32, point = ctx.r4.u32, out = ctx.r6.u32;
    double zero = real(kRealZero), length = real(record + 108), inset = ctx.f1.f64;
    if (!(length > zero))
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(out + i, memory.Load32(record + 96 + i));
        return 1;
    }
    for (uint32_t i = 0; i < 24; i += 4)
        if (std::isnan(real(record + 84 + i)))
            return std::nullopt;
    for (uint32_t i = 0; i < 12; i += 4)
        if (std::isnan(real(point + i)))
            return std::nullopt;
    if (std::isnan(inset))
        return std::nullopt;
    double dy = Single(real(point + 4) - real(record + 100));
    double dx = Single(real(point + 0) - real(record + 96));
    double dz = Single(real(point + 8) - real(record + 104));
    double t = Single(real(record + 88) * dy);
    t = Single(real(record + 92) * dz + t);
    t = Single(real(record + 84) * dx + t);
    if (std::isnan(t))
        return std::nullopt;
    // Each clamp as the original: max(t, low) against the high end first.
    auto clamp = [&](double low, double high) {
        double raised = t > low ? t : low;
        if (!(raised < high))
            t = high;
        else if (!(t > low))
            t = low;
    };
    clamp(zero, length);
    if (length > Single(inset * real(kRealTwo)))
        clamp(inset, Single(length - inset));
    else
        clamp(zero, length);
    memory.Store32(out + 0, SingleBits(Single(real(record + 84) * t + real(record + 96))));
    memory.Store32(out + 4, SingleBits(Single(real(record + 88) * t + real(record + 100))));
    memory.Store32(out + 8, SingleBits(Single(real(record + 92) * t + real(record + 104))));
    return 1;
})
