// Conditions of objects and sound sources (docs/ROADMAP.md 6.3 readers;
// address 820A): a special animation playing, whether a unit can be boarded,
// a script's name by the engine's state, whether a sound source's and a
// location's values make sense, the angle between two directions. Decompiled
// with H3_REPLACE_INT / _FLOAT (replace.h); they store nothing. Names are
// guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209B148);  // arc cosine
PPC_EXTERN_FUNC(sub_820A05D8);

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    uint32_t ObjectData(const PPCContext& ctx, uint32_t object)
    {
        return Load32(Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }

    // Whether one of the object's four animation channels (28 bytes at s16
    // +354: tag +0, name +4, graph +8, byte +26 active) plays the name.
    bool ChannelPlays(const PPCContext& ctx, uint32_t object, uint32_t name)
    {
        uint32_t data = ObjectData(ctx, object), channel = data + uint32_t(Short(data + 354));
        for (uint32_t i = 0; i < 4; i++, channel += 28)
            if (channel != 0 && Load32(channel) != kNone && Load32(channel + 8) != kNone && Load8(channel + 26) != 0
                && Load32(channel + 4) == name)
                return true;
        return false;
    }

    // Neither infinite nor NaN.
    bool Finite(uint32_t address) { return (Load32(address) & 0x7F800000) != 0x7F800000; }
    // As the originals test it: a NaN passes.
    bool Within(double value, double least, double most) { return !(value < least) && !(value > most); }
    bool PlayerOrNone(int32_t index) { return index >= -1 && index < 4; }

    // 820A3830.
    bool SoundScalesValid(uint32_t scales)
    {
        uint32_t flags = Load32(scales + 32);
        double low = Real(scales + 12), high = Real(scales + 16);
        bool valid = !((flags & 1) != 0 && (low > 0.0 || high > 0.0)) && Within(low, 0.0, 1.0) && Within(high, 0.0, 1.0);
        if (low == 0.0 && high == 0.0 && (flags & 2) == 0)
            return valid;
        return valid && Load32(scales + 4) != kNone;
    }
}

// vector3d_angle_between(r3, r4 unit vectors) -> their angle, 0.0 for the
// same words.
H3_REPLACE_FLOAT(820A00B0, vector3d_angle_between, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    if (Load32(a) == Load32(b) && Load32(a + 4) == Load32(b + 4) && Load32(a + 8) == Load32(b + 8))
        return 0.0f;
    ppc::FlushModeOff flushModeOff(ctx);
    double dot = Single(Real(a) * Real(b) + Single(Real(a + 8) * Real(b + 8) + Single(Real(a + 4) * Real(b + 4))));
    ctx.f1.f64 = !(dot > -1.0) ? -1.0 : dot < 1.0 ? dot : std::isnan(dot) ? dot : 1.0;
    Call(ctx, base, sub_8209B148, a);
    return float(ctx.f1.f64);
})

// object_channel_plays(r3 object, r4 name).
H3_REPLACE_INT(820A0538, object_channel_plays, { return ChannelPlays(ctx, ctx.r3.u32, ctx.r4.u32) ? 1u : 0u; })

// unit_can_be_boarded(r3 unit) -> bool: it has a seat label (+380); in a
// vehicle (+16, seat s16 +582) the seat's (228 bytes, at the definition's
// +676) flag 8; on foot none of ten animations that forbid it; and neither
// of its weapons (bytes +602 / +603 into the handles at +608) does
// (sub_820A05D8).
H3_REPLACE_INT(820A0328, unit_can_be_boarded, {
    uint32_t unit = ctx.r3.u32, data = ObjectData(ctx, unit);
    if (Load32(data + 380) == kNone)
        return 0;
    uint32_t vehicle = Load32(data + 16);
    int32_t seat = Short(data + 582);
    if (vehicle != kNone && seat != -1)
    {
        uint32_t seats = Load32(objects::RawTagAddress(Load32(ObjectData(ctx, vehicle))) + 676);
        if ((Load32(seats + uint32_t(seat * 228)) & 8) == 0)
            return 0;
    }
    else
        for (uint32_t name : { 43u, 60u, 56u, 57u, 54u, 55u, 61u, 62u, 63u, 64u })
            if (ChannelPlays(ctx, unit, name))
                return 0;
    for (uint32_t i = 0; i < 2; i++)
    {
        int32_t slot = Byte(data + 602 + i);
        uint32_t weapon = slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
        if (weapon != kNone && (Call(ctx, base, sub_820A05D8, weapon, kNone, 0u) & 0xFF) != 0)
            return 0;
    }
    return 1;
})

// engine_state_name_get() -> the string for the game engine's (TLS 100)
// state (+81228, 1 to 10), else 0.
H3_REPLACE_INT(820A0A10, engine_state_name_get, {
    constexpr uint32_t kNames = 0x827C5F00;  // lis -32132 + 24320
    int32_t state = int32_t(Load32(objects::TlsSlot(ctx, 100) + 81228));
    return state >= 1 && state <= 10 ? Load32(kNames + uint32_t(state) * 4) : 0u;
})

// sound_scales_valid(r3 scales) -> bool: both (+12 / +16) in [0, 1], 0.0
// with flag 1 (+32), and a sound (+4) unless both are 0.0 without flag 2.
H3_REPLACE_INT(820A3830, sound_scales_valid, { return SoundScalesValid(ctx.r3.u32) ? 1u : 0u; })

// sound_source_valid(r3 source) -> bool: a known kind (0: player 255, 1: up
// to 15), finite and bounded values, players -1 to 3 (not the same two), no
// unknown flags, its scales (+76) and event (+64) valid.
H3_REPLACE_INT(820A33D8, sound_source_valid, {
    uint32_t source = ctx.r3.u32;
    if (source == 0)
        return std::nullopt;  // the original reads through null
    int32_t kind = int32_t(Load32(source));
    uint32_t player = Load8(source + 4), event = Load16(source + 64);
    if ((kind != 0 && kind != 1) || (kind == 1 ? player >= 16 : player != 255))
        return 0;
    for (uint32_t offset : { 16u, 12u, 44u, 48u, 20u, 24u })
        if (!Finite(source + offset))
            return 0;
    if (!Within(Real(source + 44), 0.0, 1.0) || !Within(Real(source + 20), -1.0, 1.0) || !Within(Real(source + 24), -1.0, 1.0))
        return 0;
    int32_t first = Byte(source + 56), second = Byte(source + 57);
    if (!PlayerOrNone(first) || !PlayerOrNone(second) || (first != -1 && first == second))
        return 0;
    if (!PlayerOrNone(Short(source + 58)) || !PlayerOrNone(Short(source + 60)) || (Load16(source + 52) & 0xC000) != 0)
        return 0;
    if (!SoundScalesValid(source + 76))
        return 0;
    return event < 11 && (event == 0 || Load32(source + 68) != kNone) ? 1u : 0u;
})
