// Different functions that run in each tick: is anybody doing something? How loud is a sound for each player? What did a
// player press last?
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/guest_memcpy.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82129E48);  // sound_doppler_pitch: the gain for a controller and point
PPC_EXTERN_FUNC(sub_820FC278);  // user_next_with_player: the next controller in use
PPC_EXTERN_FUNC(sub_820AF9F0);  // prop_reference_position
PPC_EXTERN_FUNC(sub_820C8F30);  // actor_get_retreat_properties
PPC_EXTERN_FUNC(sub_820F8B88);  // sound_get_maximum_distance
PPC_EXTERN_FUNC(sub_820F8C08);  // sound_get_dont_play_distance
PPC_EXTERN_FUNC(sub_820F8C88);  // sound_find_nearest_listener

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using cseries::PushFrame;
    using cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kDataOffset = 68;  // data array: the elements

    constexpr uint32_t kInputGlobals = 0x828087A8;  // the network connections
    constexpr uint32_t kIdleGlobals = 0x82809E78;  // the players of a network game, 36 bytes each from +192
    constexpr uint32_t kSoundArray = 0x827E3650;  // the sounds that play, 292 bytes each
    constexpr uint32_t kCountedArray = 0x827E364C;  // an array of what is counted, 28 bytes each
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealFourFifths = 0x82022510;  // 0.8
    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kLeastChannel = 0x82000AEC;  // 0.68
    constexpr uint32_t kBehaviorRecord = 0x8272D730;  // where the description of one of the behaviors is (entry 82 of the table)
    constexpr uint32_t kNoBehavior = 0x8272DFB4;  // "no behavior"
    constexpr uint32_t kBehaviorMask = 0x82897E68;  // which behaviors are allowed: a bit for each
    constexpr uint32_t kBehaviorFlags = 0x8315FBB4;  // which behaviors are switched on: 32 in each word

    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + kDataOffset) + ((object << 4) & 0x000FFFF0) + 12);
    }
}

// Notes whether any player or their microphone does something now, so that the console doesn't dim the screen.
//   In:  r3 32 records (4328 bytes each)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82126758, players_activity_flag_update, {
    bool first = false, second = false;
    for (uint32_t i = 0; i < 32; i++)
    {
        uint32_t record = ctx.r3.u32 + i * 4328;
        // This place isn't used
        if (objects::Load32(record + 2728) == 0 || objects::Load8(record + 4132) == 0 || objects::Load8(record + 4134) == 0)
            continue;
        first |= objects::Load8(record + 4135) != 0;
        second |= objects::Load8(record + 4244) != 0;
    }
    // Only if somebody wants to know
    if (objects::Load8(kIdleGlobals + 953) != 0)
        stores.Store32(kIdleGlobals + 4, first || (second && objects::Load8(kInputGlobals + 4860) != 0) ? 1 : 0);
    return ctx.r3.u32;
})

// Sets a color that mustn't be completely dark, and keeps each part between 0 and 1.
//   In:  r3 record {+28 color}; r4 color {how solid, red, green, blue}; r5 1 leave it as it is
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822902F8, color_argb_set_clamped, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t local = ctx.r1.u32 - 16, to = ctx.r3.u32 + 28;
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    for (uint32_t i = 0; i < 16; i += 4)
        // The original works on a copy on its stack; we leave the same there
        memory.Store32(local + i, memory.Load32(ctx.r4.u32 + i));
    double channels[4];
    for (uint32_t i = 0; i < 4; i++)
        if (std::isnan(channels[i] = real(local + i * 4)))
            return std::nullopt;
    double least = real(kLeastChannel), zero = real(kRealZero), one = real(kRealOne);
    // All parts are larger than they need be: make them smaller, so that the smallest is just that
    if (channels[1] > least && channels[2] > least && channels[3] > least && (ctx.r5.u32 & 0xFF) == 0)
    {
        double smallest = std::min({ channels[1], channels[2], channels[3] });
        double scale = Single(least / (smallest < one ? smallest : one));
        for (uint32_t i = 1; i < 4; i++)
        {
            channels[i] = Single(scale * channels[i]);
            memory.Store32(local + i * 4, SingleBits(channels[i]));
        }
    }
    // Is each part between 0 and 1? Else put it right
    bool inside = std::all_of(std::begin(channels), std::end(channels), [&](double v) { return v >= zero && v <= one; });
    for (uint32_t i = 0; i < 4 && !inside; i++)
        if (!(channels[i] > zero) || channels[i] >= one)
            memory.Store32(local + i * 4, SingleBits(channels[i] > zero ? one : zero));
    for (uint32_t i = 0; i < 16; i += 4)
        memory.Store32(to + i, memory.Load32(local + i));
    return ctx.r3.u32;
})

// Turns on or off for a sound that its pitch changes with how fast it comes nearer (like the siren of a passing
// ambulance: the Doppler effect).
//   In:  r3 state {+2 flags, +4 sound, +12 the pitch for each player}; r4 source; r5 1 on, 0 off
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82129D58, sound_set_doppler, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, source = ctx.r4.u32, on = ctx.r5.u32 & 0xFF, result = state;
    PushFrame(memory, ctx, 28, 128);
    // There is no sound, or it is set like this already
    if (memory.Load32(state + 4) == kNone || ((memory.Load8(state + 2) >> 1) & 1u) == on)
        return state;
    // It doesn't come from a place in the world: no change
    if ((memory.Load8(source + 3) & 0xF0) != 16)
        for (uint32_t i = 12; i < 28; i += 4)
            memory.Store32(state + i, 0);
    else
    {
        // For each player at this console. Which of the four controllers has a player? Begin with the first
        uint32_t mapping = objects::TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184, controller = 0;
        while (controller < 4 && memory.Load32(mapping + controller * 4) == kNone)
            controller++;
        for (uint32_t steps = 0; controller < 4; steps++)
        {
            if (steps == 4)
                return std::nullopt;
            // Work out the number for this controller, and go on to the next one
            Call(ctx, base, sub_82129E48, controller, source + 12);
            memory.Store32(state + 12 + controller * 4, SingleBits(ctx.f1.f64));
            controller = Call(ctx, base, sub_820FC278, controller);
            result = controller;
        }
    }
    memory.Store8(state + 2, uint8_t((memory.Load8(state + 2) & ~2) | ((on << 1) & 2)));
    return result;
})

// Whether an actor runs away because its target is frightening.
//   In:  r3 actor; r4 the state of the retreat behavior {+36 begun by an impulse, +40 from whom, +44 the reason}
//   Out: r3 = 82 (retreat), or NONE
// (name from the game's own list of behaviors: "scary_target_retreat")
H3_REPLACE_STORES(820C9010, impulse_scary_target_retreat, {
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, out = ctx.r4.u32;
    PushFrame(memory, ctx, 26, 144);
    uint32_t actor = memory.Load32(objects::TlsSlot(ctx, tls::kActors) + kDataOffset) + (index & 0xFFFF) * 2700;
    // Does it have a target?
    uint32_t handle = memory.Load32(actor + 1196);
    if (handle == kNone)
        return kNone;
    uint32_t reference = memory.Load32(objects::TlsSlot(ctx, tls::kPropReferences) + kDataOffset) + (handle & 0xFFFF) * 60;
    uint32_t target = Call(ctx, base, sub_820AF9F0, reference), entry = memory.Load32(reference + 20);
    if (entry == kNone)
        return kNone;
    // And does it follow it closely?
    uint32_t element = memory.Load32(objects::TlsSlot(ctx, 360) + kDataOffset) + ((entry << 8) & 0x00FFFF00);
    if (element == 0 || element + 116 == 0)
        return kNone;
    // Not every character does that. The definition says from when on
    uint32_t properties = Call(ctx, base, sub_820C8F30, index);
    if (properties == 0)
        return kNone;
    double least = real(properties + 8);
    // How dangerous does the target look? Two numbers have to be high enough
    if (!(least > real(kRealZero)) || real(element + 184) < least || real(element + 180) < real(kRealFourFifths))
        return kNone;
    // Is this behavior allowed now? Scripts and the difficulty can forbid it
    uint32_t record = memory.Load32(kBehaviorRecord), mask = memory.Load32(kBehaviorMask);
    if (memory.Load32(record + 8) == memory.Load32(kNoBehavior) || (memory.Load32(record + 4) & mask) != mask ||
        ((memory.Load32(kBehaviorFlags + 8) >> 18) & 1) == 0)
        return kNone;
    // Is the target near enough?
    if (memory.Load32(target + 68) != kNone && !(real(reference + 52) < real(kRealTen)))
        return kNone;
    memory.Store32(out + 40, handle);
    memory.Store16(out + 44, 36);
    memory.Store8(out + 36, 1);
    return behaviors::kRetreat;
})

// Gives where a sound that plays comes from, if it is still to be heard.
//   In:  r3 sound; r4 definition; r6 where to put it (76 bytes)
//   Out: r3 = 1, or 0 when it has to stop
// (name unconfirmed)
H3_REPLACE_STORES(821F8E30, sound_playing_source_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t tag = ctx.r4.u32, out = ctx.r6.u32, frame = PushFrame(memory, ctx, 28, 128);
    uint64_t outRegister = ctx.r6.u64;
    uint32_t sound = cseries::DatumTryAndGet(memory.Load32(kSoundArray), ctx.r3.u32);
    if (sound == 0)
        return 0;
    // Marked as too far away
    uint8_t held = memory.Load8(sound + 92);
    if ((held & 0x10) != 0)
    {
        memory.Store8(sound + 92, held & 0xEF);
        return 0;
    }
    // A looping sound that nobody uses any more
    uint32_t counted = memory.Load32(sound + 96);
    if (counted != kNone)
    {
        uint8_t flags = memory.Load8(memory.Load32(memory.Load32(kCountedArray) + kDataOffset) + (counted & 0xFFFF) * 28 + 3);
        if ((flags & 3) == 2)
            return 0;
    }
    uint32_t source = sound + 16;
    // From how far away can it be heard?
    double greatest;
    if (((memory.Load16(source) >> 3) & 1) != 0)
        greatest = double(memory.LoadFloat(source + 64));
    else
    {
        Call(ctx, base, sub_820F8B88, tag);
        greatest = ctx.f1.f64;
    }
    Call(ctx, base, sub_820F8C08, tag);
    ctx.f2.f64 = greatest;
    ctx.r6.u64 = 0;
    // Is there anybody that near?
    if (Call(ctx, base, sub_820F8C88, source) == kNone)
        return 0;
    if ((out & 3) != 0 || !cseries::Memcpy(memory, frame, outRegister, source, 76))
        return std::nullopt;
    // 0x6000: only to be heard as if inside the head
    if (memory.Load32(sound + 8) == (memory.Load32(sound + 4) | 0x6000))
        memory.Store32(out, memory.Load32(out) & 0xFFFFFF0F);  // byte +3 &= 0x0F
    return 1;
})

// Notes what a player pressed in this tick, for the hints that teach how to play ("hold X to...").
//   In:  r3 player; r4 what was pressed (116 bytes)
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820A8508, player_control_record_push, {
    StoreOverlay memory(stores);
    uint32_t control = ctx.r4.u32, player = ctx.r3.u32 & 0xFFFF, frame = PushFrame(memory, ctx, 27, 128);
    // Is it a player at this console?
    uint32_t index = memory.Load32(objects::TlsSlot(ctx, tls::kPlayerMappingGlobals) + (player + 29) * 4);
    if (index == kNone)
        return ctx.r3.u32;
    uint32_t record = objects::TlsSlot(ctx, 212) + index * 532;
    // The last one becomes the one before
    if (!cseries::Memcpy(memory, frame, uint64_t(record) + 280, record + 164, 116) ||
        !cseries::Memcpy(memory, frame, uint64_t(record) + 164, control, 116))
        return std::nullopt;
    // Did they change grenades or weapons? Then count it, and show it for two seconds
    uint32_t unit = memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kPlayers) + kDataOffset) + player * 880 + 40);
    if (unit != kNone)
    {
        uint32_t data = ObjectData(memory, ctx, unit);
        int8_t wanted = int8_t(memory.Load8(control + 56));
        if (memory.Load16(data + 582) == 0xFFFF && wanted != -1 && wanted != int8_t(memory.Load8(data + 606)))
        {
            memory.Store8(record + 479, uint8_t(memory.Load8(record + 479) + 1));
            memory.Store8(record + 478, uint8_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4) * 2));
        }
    }
    // Is there another thing they could do now (get in, pick up...)? Then begin to count anew
    uint16_t kind = memory.Load16(control + 64);
    if (kind != memory.Load16(record + 396) || memory.Load32(control + 68) != memory.Load32(record + 400))
    {
        memory.Store16(record + 396, kind);
        memory.Store32(record + 400, memory.Load32(control + 68));
        memory.Store16(record + 404, 0);
        memory.Store16(record + 406, 0);
        memory.Store16(record + 408, memory.Load8(control + 66));
    }
    // How many ticks have they held the button?
    kind = memory.Load16(record + 396);
    uint16_t flags = memory.Load16(control + 52);
    if ((kind == 1 || kind == 3 || kind == 4 || kind == 5 || kind == 8) && (flags & 8) != 0)
        memory.Store16(record + 404, uint16_t(memory.Load16(record + 404) + 1));
    if (kind == 1 && (flags & 0x80) != 0)
        memory.Store16(record + 406, uint16_t(memory.Load16(record + 406) + 1));
    return record + 164;
})
