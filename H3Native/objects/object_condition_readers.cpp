// Questions about units, their animations and the sounds of the game. Nothing in the game changes here.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209B148);  // acos: arc cosine
PPC_EXTERN_FUNC(sub_820A05D8);  // object_find_active_slot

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

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // Reads an 8-bit number that can be below 0
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    uint32_t ObjectData(const PPCContext& ctx, uint32_t object)
    {
        return Load32(Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }

    // Whether one of the object's four animation channels (28 bytes at s16
    // +354: tag +0, name +4, graph +8, byte +26 active) plays the name.
    bool ChannelPlays(const PPCContext& ctx, uint32_t object, uint32_t name)
    {
        // A unit has four extra animations beside the main one. A channel plays when it has a graph and an animation
        uint32_t data = ObjectData(ctx, object), channel = data + uint32_t(Short(data + 354));
        for (uint32_t i = 0; i < 4; i++, channel += 28)
            if (channel != 0 && Load32(channel) != kNone && Load32(channel + 8) != kNone && Load8(channel + 26) != 0
                && Load32(channel + 4) == name)
                return true;
        return false;
    }

    // Whether a number is an ordinary one. When all 8 bits of its exponent are set, it is infinite or "not a
    // number" (NaN)
    bool Finite(uint32_t address) { return (Load32(address) & 0x7F800000) != 0x7F800000; }
    // Whether a number is between two others. As in the original, "not a number" (NaN) counts as yes
    bool Within(double value, double least, double most) { return !(value < least) && !(value > most); }
    bool PlayerOrNone(int32_t index) { return index >= -1 && index < 4; }

    // Whether these factors can be right
    bool SoundScalesValid(uint32_t scales)
    {
        uint32_t flags = Load32(scales + 32);
        double low = Real(scales + 12), high = Real(scales + 16);
        // Both between 0 and 1; with flag 1 they have to be 0
        bool valid = !((flags & 1) != 0 && (low > 0.0 || high > 0.0)) && Within(low, 0.0, 1.0) && Within(high, 0.0, 1.0);
        // Something that isn't silent needs a sound
        if (low == 0.0 && high == 0.0 && (flags & 2) == 0)
            return valid;
        return valid && Load32(scales + 4) != kNone;
    }
}

// Gives the angle between two directions.
//   In:  r3 and r4 the directions (one long)
//   Out: f1 = the angle in radians, 0 to pi
// (name unconfirmed)
H3_REPLACE_FLOAT(820A00B0, vector3d_angle_between, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // Exactly the same
    if (Load32(a) == Load32(b) && Load32(a + 4) == Load32(b + 4) && Load32(a + 8) == Load32(b + 8))
        return 0.0f;
    ppc::FlushModeOff flushModeOff(ctx);
    // The dot product is the cosine of the angle. Rounding can take it a little past 1, so limit it
    double dot = Single(Real(a) * Real(b) + Single(Real(a + 8) * Real(b + 8) + Single(Real(a + 4) * Real(b + 4))));
    ctx.f1.f64 = !(dot > -1.0) ? -1.0 : dot < 1.0 ? dot : std::isnan(dot) ? dot : 1.0;
    Call(ctx, base, sub_8209B148, a);
    return float(ctx.f1.f64);
})

// Whether one of an object's four extra animations has a certain name. See ChannelPlays above.
//   In:  r3 object; r4 the name (a string id)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A0538, object_channel_plays, { return ChannelPlays(ctx, ctx.r3.u32, ctx.r4.u32) ? 1u : 0u; })

// Whether a player's unit can use something now (a weapon, a vehicle), going by what it is doing.
//   In:  r3 unit
//   Out: r3 = 1 or 0
// (name unconfirmed: +380 is the player, so it is about what the player may do)
H3_REPLACE_INT(820A0328, unit_can_be_boarded, {
    uint32_t unit = ctx.r3.u32, data = ObjectData(ctx, unit);
    // No player controls it
    if (Load32(data + 380) == kNone)
        return 0;
    uint32_t vehicle = Load32(data + 16);
    int32_t seat = Short(data + 582);
    // In a vehicle: the seat's definition has to allow it (228 bytes for each seat)
    if (vehicle != kNone && seat != -1)
    {
        uint32_t seats = Load32(objects::RawTagAddress(Load32(ObjectData(ctx, vehicle))) + 676);
        if ((Load32(seats + uint32_t(seat * 228)) & 8) == 0)
            return 0;
    }
    else
        // On foot: not during ten special animations (being thrown off, for example)
        for (uint32_t name : { 43u, 60u, 56u, 57u, 54u, 55u, 61u, 62u, 63u, 64u })
            if (ChannelPlays(ctx, unit, name))
                return 0;
    // And not while a weapon in the right or left hand is busy
    for (uint32_t i = 0; i < 2; i++)
    {
        int32_t slot = Byte(data + 602 + i);
        uint32_t weapon = slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
        if (weapon != kNone && (Call(ctx, base, sub_820A05D8, weapon, kNone, 0u) & 0xFF) != 0)
            return 0;
    }
    return 1;
})

// Gives the present multiplayer engine (slayer, king of the hill...).
//   In:  nothing
//   Out: r3 = the address of its table of functions, or 0 outside multiplayer
// (name unconfirmed)
H3_REPLACE_INT(820A0A10, multiplayer_engine_get, {
    constexpr uint32_t kNames = 0x827C5F00;  // the kinds of multiplayer games: for each, where its functions are
    int32_t state = int32_t(Load32(objects::TlsSlot(ctx, 100) + 81228));
    return state >= 1 && state <= 10 ? Load32(kNames + uint32_t(state) * 4) : 0u;
})

// Whether a sound's volumes make sense. See SoundScalesValid above.
//   In:  r3 {+4 sound, +12 and +16 volumes, +32 flags}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A3830, sound_scales_valid, { return SoundScalesValid(ctx.r3.u32) ? 1u : 0u; })

// Whether a request to shake a controller, or to play a sound for a player, makes sense: every field has to be in its
// range.
//   In:  r3 request
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A33D8, sound_source_valid, {
    uint32_t source = ctx.r3.u32;
    // The original would read from address 0 here: let it
    if (source == 0)
        return std::nullopt;  // the original reads through null
    int32_t kind = int32_t(Load32(source));
    uint32_t player = Load8(source + 4), event = Load16(source + 64);
    // Kind 1 is for one of the 16 players, kind 0 for nobody (255)
    if ((kind != 0 && kind != 1) || (kind == 1 ? player >= 16 : player != 255))
        return 0;
    // Six numbers have to be real numbers
    for (uint32_t offset : { 16u, 12u, 44u, 48u, 20u, 24u })
        if (!Finite(source + offset))
            return 0;
    if (!Within(Real(source + 44), 0.0, 1.0) || !Within(Real(source + 20), -1.0, 1.0) || !Within(Real(source + 24), -1.0, 1.0))
        return 0;
    // Players at this console are 0 to 3, or -1. The two can't be the same
    int32_t first = Byte(source + 56), second = Byte(source + 57);
    if (!PlayerOrNone(first) || !PlayerOrNone(second) || (first != -1 && first == second))
        return 0;
    if (!PlayerOrNone(Short(source + 58)) || !PlayerOrNone(Short(source + 60)) || (Load16(source + 52) & 0xC000) != 0)
        return 0;
    if (!SoundScalesValid(source + 76))
        return 0;
    // 11 kinds of event, and any but the first needs something to go with it
    return event < 11 && (event == 0 || Load32(source + 68) != kNone) ? 1u : 0u;
})
