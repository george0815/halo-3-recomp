// Different functions that run in each tick: is anybody doing something? How loud is a sound for each player? What did a
// player press last?
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_questions.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/variables_ai.h"
#include "types/variables_network.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820C8F30, actor_get_retreat_properties);
H3_GAME_FUNCTION(820F8B88, sound_get_maximum_distance);
H3_GAME_FUNCTION(820F8C08, sound_get_dont_play_distance);
H3_GAME_FUNCTION(820F8C88, sound_find_nearest_listener);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(82129E48, sound_doppler_pitch);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::ai::questions;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealFourFifths = 0x82022510;  // 0.8
    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kLeastChannel = 0x82000AEC;  // 0.68
}

// Notes whether any player or their microphone does something now, so that the console doesn't dim the screen.
//   In:  r3 32 players (4328 bytes each) {+2728, +4132 and +4134 this place is used, +4135 they do something, +4244 they speak}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82126758, players_activity_flag_update, {
    const uint32_t players = ctx.r3.u32;
    constexpr uint32_t kPlayers = 32, kPlayerBytes = 4328;
    bool isActive = false, isSpeaking = false;
    for (uint32_t i = 0; i < kPlayers; i++)
    {
        const uint32_t player = players + i * kPlayerBytes;
        // Nobody is in this place
        if (Load32(player + 2728) == 0 || Load8(player + 4132) == 0 || Load8(player + 4134) == 0)
            continue;
        isActive |= Load8(player + 4135) != 0;
        isSpeaking |= Load8(player + 4244) != 0;
    }
    // Only if somebody wants to know. The settings say whether speaking counts
    if (Load8(kVoices + 953) != 0)
        Store32(kVoices + 4, isActive || (isSpeaking && Load8(kNetworkSettings + 4860) != 0));
    return players;
})

// Sets a color that mustn't be too bright, and keeps each part between 0 and 1.
//   In:  r3 record {+28 color}; r4 color {how solid, red, green, blue}; r5 1 leave it as it is
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822902F8, color_argb_set_clamped, {
    const uint32_t record = ctx.r3.u32, color = ctx.r4.u32, keepsIt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The original works on a copy on its stack; so do we
    const uint32_t copy = ctx.r1.u32 - 16;
    Copy(copy, color, 16);
    // All three are larger than they need be: make them smaller, so that the smallest is just that
    const double most = Real(kLeastChannel), smallest = std::min(std::min(Real(copy + 4), Real(copy + 8)), Real(copy + 12));
    if (Real(copy + 4) > most && Real(copy + 8) > most && Real(copy + 12) > most && !True(keepsIt))
    {
        const double scale = Single(most / std::min(smallest, Real(kOne)));
        for (uint32_t i = 4; i < 16; i += 4)
            StoreFloat(copy + i, Single(scale * Real(copy + i)));
    }
    // Is each part between 0 and 1? Else put all right
    bool isInside = true;
    for (uint32_t i = 0; i < 16; i += 4)
        isInside &= !(Real(copy + i) < Real(kZero)) && !(Real(copy + i) > Real(kOne));
    if (!isInside)
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(copy + i, ClampToUnit(Real(copy + i)));
    Copy(record + 28, copy, 16);
    return record;
})

// Turns on or off for a sound that its pitch changes with how fast it comes nearer (like the siren of a passing ambulance: the Doppler
// effect).
//   In:  r3 state {+2 flags: 2 it is on, +4 sound, +12 the pitch for each user}; r4 source {+3 its upper four bits: what kind of place, +12
//          place}; r5 1 on, 0 off
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82129D58, sound_set_doppler, {
    const uint32_t state = ctx.r3.u32, source = ctx.r4.u32, isOn = ctx.r5.u32;
    constexpr uint32_t kUsers = 4, kPlaceKind = 0xF0, kIsInWorld = 0x10, kIsOn = 2;
    GuestFrame frame(ctx, base, 48);
    // There is no sound, or it is set like this already
    if (Load32(state + 4) == kNone || (Load8(state + 2) >> 1 & 1) == (isOn & 0xFF))
        return state;
    if ((Load8(source + 3) & kPlaceKind) != kIsInWorld)
        FillWords(state + 12, 0, kUsers);
    else
    {
        // For each user at this console who plays: how fast does it come nearer?
        const uint32_t players = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184;
        uint32_t user = 0;
        while (user < kUsers && Load32(players + user * 4) == kNone)
            user++;
        for (user = user < kUsers ? user : kNone; user != kNone; user = Call(ctx, base, user_next_with_player, user))
        {
            Call(ctx, base, sound_doppler_pitch, user, source + 12);
            StoreFloat(state + 12 + user * 4, ctx.f1.f64);
        }
    }
    Store8(state + 2, (Load8(state + 2) & ~kIsOn) | (isOn << 1 & kIsOn));
    return ctx.r3.u32;
})

// Whether an actor runs away because its target is frightening.
//   In:  r3 actor {+1196 its target}; r4 the state of the retreat behavior {+36 begun by an impulse, +40 from whom, +44 the reason}
//   Out: r3 = 82 (retreat), or NONE
// (name from the game's own list of behaviors: "scary_target_retreat")
H3_REPLACE_INT(820C9010, impulse_scary_target_retreat, {
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kReferenceBytes = 60, kTrackingBytes = 256, kScaryTarget = 36;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t targetId = Load32(Actor(ctx, actorId) + 1196);
    if (targetId == kNone)
        return kNone;
    // Does it follow the target closely? {+20 where that is noted, +52 how far away}
    const uint32_t reference = TlsElement(ctx, tls::kPropReferences, targetId, kReferenceBytes),
                   target = Call(ctx, base, prop_reference_position, reference);
    const uint32_t trackingId = Load32(reference + 20);
    if (trackingId == kNone)
        return kNone;
    const uint32_t tracking = TlsElement(ctx, tls::kTrackings, trackingId, kTrackingBytes);
    if (tracking == 0)
        return kNone;
    // Not every character does that. The definition says from when on
    const uint32_t properties = Call(ctx, base, actor_get_retreat_properties, actorId);
    if (properties == 0)
        return kNone;
    // How dangerous does the target look? Two numbers have to be high enough
    const double least = Real(properties + 8);
    if (!(least > Real(kZero)) || Real(tracking + 184) < least || Real(tracking + 180) < Real(kRealFourFifths))
        return kNone;
    if (WasTriedInThisRound(behaviors::kRetreat) || !IsBehaviorAllowed(behaviors::kRetreat))
        return kNone;
    // Is the target near enough? What the word at +68 says isn't known; without it, the distance doesn't count
    if (Load32(target + 68) != kNone && !(Real(reference + 52) < Real(kRealTen)))
        return kNone;
    Store32(state + 40, targetId);
    Store16(state + 44, kScaryTarget);
    Store8(state + 36, 1);
    return behaviors::kRetreat;
})

// Gives where a sound that plays comes from, if it is still to be heard.
//   In:  r3 sound {+4 and +8 two words, +16 its source {flags: 8 it says itself how far it reaches, +64 that}, +92 flags: 16 it is too far
//          away, +96 its part of a looping sound}; r4 definition; r6 where to put the source (76 bytes)
//   Out: r3 = 1, or 0 when it has to stop
// (name unconfirmed)
H3_REPLACE_INT(821F8E30, sound_playing_source_get, {
    const uint32_t soundId = ctx.r3.u32, definition = ctx.r4.u32, out = ctx.r6.u32;
    constexpr uint32_t kIsTooFar = 0x10, kHasOwnReach = 8, kPartBytes = 28, kSourceBytes = 76, kPlaceKind = 0xF0, kInsideHead = 0x6000;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t sound = cseries::DatumTryAndGet(Load32(kLoopingSoundTable), soundId);
    if (sound == 0)
        return 0;
    if ((Load8(sound + 92) & kIsTooFar) != 0)
    {
        Store8(sound + 92, Load8(sound + 92) & ~kIsTooFar);
        return 0;
    }
    // A looping sound that nobody uses any more {+3 flags: 1 it is used, 2 it is over}
    const uint32_t part = Load32(sound + 96);
    if (part != kNone && (Load8(Element(Load32(kSoundImpulses), part, kPartBytes) + 3) & 3) == 2)
        return 0;
    // Is there anybody who can hear it? From where on can they, and up to where?
    const uint32_t source = sound + 16;
    double reach = Real(source + 64);
    if ((Load16(source) & kHasOwnReach) == 0)
    {
        Call(ctx, base, sound_get_maximum_distance, definition);
        reach = ctx.f1.f64;
    }
    Call(ctx, base, sound_get_dont_play_distance, definition);
    ctx.f2.f64 = reach;
    ctx.r6.u64 = 0;
    if (Call(ctx, base, sound_find_nearest_listener, source) == kNone)
        return 0;
    Call(ctx, base, memory_copy, out, source, kSourceBytes);
    // Only to be heard as if inside the head: then it comes from no place
    if (Load32(sound + 8) == (Load32(sound + 4) | kInsideHead))
        Store8(out + 3, Load8(out + 3) & ~kPlaceKind);
    return 1;
})

// Notes what a player pressed in this tick, for the hints that teach how to play ("hold X to...").
//   In:  r3 player; r4 what was pressed (116 bytes) {+52 buttons, +56 which grenades or weapon they want, +64 what they could do now, +66 a
//          byte, +68 with what}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820A8508, player_control_record_push, {
    const uint32_t playerId = ctx.r3.u32, input = ctx.r4.u32;
    constexpr uint32_t kPlayerBytes = 880, kTrainingBytes = 532, kInputBytes = 116, kActionButton = 8, kSecondButton = 0x80;
    GuestFrame frame(ctx, base, 48);
    // Is it a player at this console?
    const uint32_t user = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 116 + (playerId & 0xFFFF) * 4);
    if (user == kNone)
        return playerId;
    // {+164 what was pressed now, +280 and in the tick before, +396 what they could do, +400 with what, +404 and +406 for how many ticks they held
    // the two buttons, +408 a byte, +478 how long a hint is shown, +479 how often they changed}
    const uint32_t training = TlsSlot(ctx, tls::kPlayerTraining) + user * kTrainingBytes;
    Call(ctx, base, memory_copy, training + 280, training + 164, kInputBytes);
    Call(ctx, base, memory_copy, training + 164, input, kInputBytes);
    // Did they change grenades or weapons? Then count it, and show it for two seconds
    const uint32_t unitId = Load32(TlsElement(ctx, tls::kPlayers, playerId, kPlayerBytes) + 40);
    if (unitId != kNone)
    {
        const uint32_t unit = Data(ctx, unitId), wanted = Signed8(Load8(input + 56));
        if (SignedShort(unit + 582) == kNone && wanted != kNone && wanted != Signed8(Load8(unit + 606)))
        {
            Store8(training + 479, Load8(training + 479) + 1);
            Store8(training + 478, SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4) * 2);
        }
    }
    // Is there another thing that they could do now (get in, pick up...)? Then begin to count anew
    if (Load16(input + 64) != Load16(training + 396) || Load32(input + 68) != Load32(training + 400))
    {
        Store16(training + 396, Load16(input + 64));
        Store32(training + 400, Load32(input + 68));
        Store16(training + 404, 0);
        Store16(training + 406, 0);
        Store16(training + 408, Load8(input + 66));
    }
    // How many ticks have they held the button?
    const uint32_t action = Load16(training + 396), buttons = Load16(input + 52);
    const bool needsButton = action == 1 || action == 3 || action == 4 || action == 5 || action == 8;
    if (needsButton && (buttons & kActionButton) != 0)
        Store16(training + 404, Load16(training + 404) + 1);
    if (action == 1 && (buttons & kSecondButton) != 0)
        Store16(training + 406, Load16(training + 406) + 1);
    return ctx.r3.u32;
})
