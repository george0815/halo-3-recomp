// Functions that value places for actors, that begin, go on with and end single orders of actors' scripts, and a few for the display and
// the cameras.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820B71F8, cs_approach_stop);
H3_GAME_FUNCTION(820B8188, point_to_marker_point_vector);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820BEFB0, actor_get_current_grenade_properties);
H3_GAME_FUNCTION(820D9308, seat_has_boarding_animation);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820F8248, node_rotation_from_direction);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(82128430, sound_source_get);
H3_GAME_FUNCTION(82129858, sound_get_envelope);
H3_GAME_FUNCTION(8219A540, csstricmp);
H3_GAME_FUNCTION(8219D3E0, vector_from_angle);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821F66E0, sound_permutation_envelope_get);
H3_GAME_FUNCTION(821F9C00, playing_sound_find);
H3_GAME_FUNCTION(821FD770, sound_impulse_start_at_place);
H3_GAME_FUNCTION(82202C80, shared_entries_clear);
H3_GAME_FUNCTION(822032F0, camera_prepare);
H3_GAME_FUNCTION(82241CA0, recorded_animation_play);
H3_GAME_FUNCTION(82241E68, recorded_animation_is_playing);
H3_GAME_FUNCTION(82352658, unit_play_described_animation);
H3_GAME_FUNCTION(8235A5E8, equipment_use);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);
H3_GAME_FUNCTION(8251A178, actor_set_vehicle_seat);
H3_GAME_FUNCTION(82567CC0, scenario_table_entry_find);
H3_GAME_FUNCTION(82577D68, unit_find_near_seats);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using h3::native::ai::wishes::ForgetDestination;
    using namespace h3::native::cseries::vectors;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kInnerPart = 0x820226CC;  // 0.7: how long a direction is that isn't straight ahead
    constexpr uint32_t kSpreads = 0x820226D0;  // nine numbers: how far each direction goes aside
    constexpr uint32_t kTilts = 0x820226F4;  // nine numbers: how much each direction goes up or down
    constexpr uint32_t kTurns = 0x82022718;  // nine numbers: how much each direction is turned
    constexpr uint32_t kRingTurns = 0x82022740;  // eight directions around
    constexpr uint32_t kRingWidths = 0x82022760;  // how wide the two rings are
    constexpr uint32_t kDotFactor = 0x82022838;  // 0.05: makes a match of directions a value
    constexpr uint32_t kMostWorth = 0x82022850;  // 10.0: what the best place gets
    constexpr uint32_t kFollowDistanceSquared = 0x82022BA0;  // 16.0: the usual square of how near an actor follows
    constexpr uint32_t kKeepWorth = 0x82022BBC;  // 15.0: what the place gets that the actor has
    constexpr uint32_t kFive = 0x82024264;  // 5.0: what a fitting place gets
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kDegreesToTurn = 0x82024FD4;  // 0.017453292: makes an angle of a script the one that is used
    constexpr uint32_t kEight = 0x82026480;  // 8.0: what a good place gets
    constexpr uint32_t kSoundScale = 0x8202AF7C;  // 30.0: makes a part of 1 a whole number
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0: turns a direction around
    constexpr uint32_t kStillHere = 0x820397E4;  // 6.0: nearer than this the actor counts as there
    constexpr uint32_t kZeroVectorY = 0x8203AA94;  // the second number of the vector 0, 0, 0
    constexpr uint32_t kZeroVectorZ = 0x8203AA98;  // the third one
    constexpr uint32_t kForwardX = 0x8203AACC;  // the usual direction forward: its first number
    constexpr uint32_t kTiltFactor = 0x827C5464;  // by what the tilts are multiplied
    constexpr uint32_t kRingTilts = 0x827C5F84;  // how much the two rings are tilted
    constexpr uint32_t kNextState = 0x828974CC;  // the state for the behavior that the order begins
    constexpr uint32_t kNextOrder = 0x8289785C;  // where the kind of the order that follows is written
    constexpr uint32_t kRings = 0x828A1B68;  // sixteen directions in two rings, 28 bytes each: {length, start, direction}
    constexpr uint32_t kAroundX = 0x828A1D28;  // eight directions around, 12 bytes each
    constexpr uint32_t kAhead = 0x828A1D88;  // nine directions ahead, 28 bytes each: {length, start, direction}
}

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82130370, do_nothing_0370, {
    return ctx.r3.u32;
})

// Gives back the piece of the game's state in the thread's slot 308.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(8255E398, slot_308_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kFlocks + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82563804, do_nothing_3804, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82564E58, do_nothing_4e58, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(825664F0, do_nothing_64f0, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82567660, do_nothing_7660, {
    return ctx.r3.u32;
})

// Works out once the directions in which animals of a flock look for something in their way: nine ahead, and two rings of eight around that.
//   In:  r3 first: handed back
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8255AC80, flock_directions_initialize, {
    const uint32_t first = ctx.r3.u32;
    constexpr uint32_t kDirectionSize = 28;  // {how much it counts, +4 where it begins, +16 where it points}
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const double zero = Real(kZero);
    const auto Sine = [&](double angle) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    };
    const auto Cosine = [&](double angle) {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    };
    // Ahead: tilted away from the axis (x), and then turned around it. It begins a bit beside the middle, on the side to which it points
    for (uint32_t i = 0; i < 9; ++i)
    {
        const double turn = Real(kTurns + i * 4), turnSine = Sine(turn), turnCosine = Cosine(turn);
        const double tilt = Single(Real(kTilts + i * 4) * Real(kTiltFactor)), tiltSine = Sine(tilt), tiltCosine = Cosine(tilt);
        const double spread = Real(kSpreads + i * 4), innerPart = Real(kInnerPart);
        const uint32_t entry = kAhead + i * kDirectionSize;
        StoreFloat(entry, Real(kOne));
        WriteVector(entry + 4, { zero, Single(Single(spread * turnCosine) * innerPart), Single(Single(spread * turnSine) * innerPart) });
        WriteVector(entry + 16, { tiltCosine, Single(tiltSine * turnCosine), Single(tiltSine * turnSine) });
    }
    // Two rings of directions, the second one tilted more. In the list they take turns: 0 and 1 are the first direction of each
    for (uint32_t ring = 0; ring < 2; ++ring)
    {
        const double ringTilt = Real(kRingTilts + ring * 4), ringSine = Sine(ringTilt), ringCosine = Cosine(ringTilt);
        for (uint32_t i = 0; i < 8; ++i)
        {
            const double turn = Real(kRingTurns + i * 4), aroundSine = Sine(turn), aroundCosine = Cosine(turn);
            const double width = Real(kRingWidths + ring * 4);
            const uint32_t entry = kRings + (i * 2 + ring) * kDirectionSize;
            StoreFloat(entry, Real(kInnerPart));
            // The directions around the axis, without the tilt, are kept as well
            WriteVector(kAroundX + i * 12, { zero, aroundCosine, aroundSine });
            WriteVector(entry + 4, { Single(zero * width), Single(aroundCosine * width), Single(aroundSine * width) });
            WriteVector(entry + 16, { ringCosine, Single(aroundCosine * ringSine), Single(aroundSine * ringSine) });
        }
    }
    return first;
})

// Makes room in the shared memory for the table with the flocks.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8255E2F8, flocks_share, {
    constexpr uint32_t kFlocksConnect = 0x8255AEA8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kFlocks, kFlocksConnect);
})

// Values places for an actor by how far they are: best at twice the wished distance.
//   In:  r4 wish: what kind of place is looked for: {.., +8 wished distance, +12, +16 another range, .., +24 farthest, .., +1816, ..,
//          +2012}
//        r5 count: how many places
//        r6 the places, 136 bytes each: {.., +24 distance, .., +48 distance to the enemy, squared, .., +76 1 = possible, .., +88 value,
//          .., +100 a mark}
// (name unconfirmed)
H3_REPLACE_INT(8255F7E0, places_value_distance, {
    const uint32_t wish = ctx.r4.u32, places = ctx.r6.u32;
    const int32_t count = int16_t(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), usualWorth = Real(kEight), mostWorth = Real(kMostWorth);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t place = places + uint32_t(i) * 136, value = place + 88;
        if (Load8(place + 76) == 0)
            continue;
        // The worth grows from the wished distance to twice as far, and falls from there to the farthest one
        const double distance = Real(place + 24), wished = Real(wish + 8), twice = Single(wished * Real(kTwo)), farthest = Real(wish + 24);
        double worth = zero;
        if (distance < wished)
            worth = zero;
        else if (distance < twice)
            worth = Single(Single(Single(distance - wished) / wished) * usualWorth);
        else if (distance < farthest)
            worth = Single(Single(Single(farthest - distance) * usualWorth) / Single(farthest - twice));
        StoreFloat(value, Single(Real(value) + worth));
        // In one mode every marked place gets some points more
        if (Load8(place + 100) != 0 && Load16(wish + 2012) == 1)
            StoreFloat(value, Single(Real(value) + usualWorth));
        if (Load8(wish + 1816) == 0)
            continue;
        // Points for places far from the enemy: none nearer than +12, all of them farther than +16, a part between
        const double nearLimit = Real(wish + 12), farLimit = Real(wish + 16), squared = Real(place + 48);
        double more = mostWorth;
        if (squared < Single(nearLimit * nearLimit))
            more = zero;
        else if (squared < Single(farLimit * farLimit))
            more = Single(Single(Single(Single(std::sqrt(squared)) - nearLimit) * mostWorth) / Single(farLimit - nearLimit));
        StoreFloat(value, Single(Real(value) + more));
    }
    return ctx.r3.u32;
})

// Values places for an actor by whether they lie away from a direction.
//   In:  r5 count: how many places
//        r6 the places, 136 bytes each: {.., +40 how well the direction fits, .., +76 1 = possible, .., +88 value}
// (name unconfirmed)
H3_REPLACE_INT(8255FC38, places_value_direction, {
    const uint32_t count = ctx.r5.u32, places = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (int16_t(count) <= 0)
        return ctx.r3.u32;
    // Take one place after the other (136 bytes each)
    const double factor = Real(kDotFactor);
    const double one = Real(kOne);
    const double worth = Real(kEight);
    const double nothing = Real(kZero);
    for (uint32_t index = 0; int32_t(index) < int16_t(count); ++index)
    {
        const uint32_t valueAt = places + 88 + index * 136;
        // Only places that are possible
        if (Load8(valueAt - 12) == 0)
            continue;
        const double match = Real(valueAt - 48);
        // 1 - 2 * match or so: the less the place fits the direction, the more points
        const double product = match * factor;
        const double difference = Single(product - one);
        const double turned = -difference;
        const double value = Single(turned * worth);
        double worthHere = value;
        if (!(value > nothing))
            worthHere = nothing;
        StoreFloat(valueAt, Single(Real(valueAt) + worthHere));
    }
    return ctx.r3.u32;
})

// Values a place for an actor by whether it is the one that it has, or how long ago it was there.
//   In:  r4 wish: what kind of place is looked for: {.., +16, +17, .., +20}
//        r5 the place: {.., +8 how it is known, .., +24 distance, .., +76 1 = possible, +77, .., +88 value}, or 0
//   Out: r3 = 1 if it is possible
// (name unconfirmed)
H3_REPLACE_INT(82560FD0, place_value_staying, {
    const uint32_t wish = ctx.r4.u32, place = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (place == 0)
        return 0;
    const uint32_t valueAt = place + 88;
    const auto AddValue = [&](double worth) { StoreFloat(valueAt, Single(Real(valueAt) + worth)); };
    if (Load8(wish + 17) != 0)
    {
        // Only how the place is known counts: 0 the best, 1, or anything else
        const int32_t known = Short(place + 8);
        AddValue(Real(known == 0 ? kMostWorth : known == 1 ? kFive : kZero));
        return Load8(place + 76);
    }
    // The actor shall stay where it is. Is that the place (known in the way "0", and as good as reached)?
    const bool isHere = Load16(place + 8) == 0 && Real(place + 24) < Real(kStillHere);
    if (Load8(wish + 16) != 0)
        AddValue(isHere ? Real(kZero) : Real(kKeepWorth));
    else if (isHere)
    {
        // The place where it is now doesn't count, unless it may stay (+20)
        Store8(place + 77, 1);
        if (Load8(wish + 20) == 0)
            Store8(place + 76, 0);
    }
    if (Load8(place + 76) == 0)
        return 0;
    // How many seconds ago was the actor there? One point for each, 10 at most
    const uint32_t time = TlsSlot(ctx, kGameTime), now = Load32(time + 12);
    const auto SecondsSince = [&](uint32_t then) {
        const double most = Real(kMostWorth);
        const uint32_t mostTicks = ToWhole(Single(ToReal(SignedShort(time + 4)) * most + Real(kHalf)));
        if (then == kNone || int32_t(mostTicks + then) < int32_t(now))
            return most;
        return int32_t(then) < int32_t(now) ? Single(ToReal(now - then) * Real(time + 8)) : Real(kZero);
    };
    AddValue(SecondsSince(isHere ? now : kNone));
    // Another place gets 4 times 5 points on top
    AddValue(isHere ? Real(kZero) : Single(ToReal(4) * Real(kFive)));
    return Load8(place + 76);
})

// Values a place for an actor by how it is known to it.
//   In:  r4 wish: what kind of place is looked for: {.., +1816 1 = this counts, .., +1920 the value of staying}
//        r5 the place: {.., +8 how it is known, .., +76 1 = possible, .., +88 value}, or 0
//   Out: r3 = 1 if it is possible
// (name unconfirmed)
H3_REPLACE_INT(825613E8, place_value_known, {
    const uint32_t wish = ctx.r4.u32, place = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Only if this counts for the search
    if (Load8(wish + 1816) != 0)
    {
        // No place at all: the points go to "stay here"
        if (place == 0)
        {
            StoreFloat(wish + 1920, Single(Real(wish + 1920) + Real(kMostWorth)));
            return 1;
        }
        // The places that the actor holds itself (0) get the most, those of kinds 1 and 4 a few
        const uint32_t known = SignedShort(place + 8);
        const double nothing = Real(kZero);
        double worth = 0;
        switch (known)
        {
        case 0:
            worth = Real(kMostWorth);
            break;
        case 1:
        case 2:
        case 3:
        case 4:
            worth = nothing;
            if (known == 1 || known == 4)
                worth = Real(kTwo);
            break;
        default:
            worth = nothing;
            break;
        }
        StoreFloat(place + 88, Single(Real(place + 88) + worth));
    }
    if (place != 0)
        return uint32_t(Load8(place + 76));
    return 1;
})

// Gives how loud the sound is that plays at something.
//   In:  r3 source: its number
//   Out: f1 = how loud
// (name unconfirmed)
H3_REPLACE_DOUBLE(82128328, sound_source_get_loudness, {
    const uint32_t source = ctx.r3.u32, entry = TlsElement(ctx, tls::kLoopingSounds, source, 28);
    constexpr uint32_t kIsShared = 0x8000, kIsOfEffect = 0xA000;  // marks in the upper bits of a key
    GuestFrame frame(ctx, base, 144);
    const uint32_t state = frame.Address(0);
    Store16(state, 0);
    Call(ctx, base, sound_source_get, source, state);
    // The key under which the sound plays: for some kinds of sources it is made from the thing to which the sound belongs
    const uint32_t kind = Load8(entry + 3);
    uint32_t key = source;
    if (kind == 0 && Load8(entry + 26) != 255)
        key = Load32(entry + 12) | kIsShared;
    else if (kind == 4)
        key = Load32(entry + 24) | kIsOfEffect;
    // How loud is it now? (the answer is in f1)
    Call(ctx, base, sound_get_envelope, Load32(entry + 12), key, 0u, state);
    return ctx.f1.f64;
})

// Reads how loud a sound is at the place where it plays now.
//   In:  r3 sound: the sound's tag
//        r4 key: what it belongs to
//        r6 where: where it comes from {.., +3 (byte) with bits that say whether it can be shared}
//   Out: f1 = how loud, 0 if it doesn't play; r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82129858, sound_get_envelope, {
    const uint32_t sound = ctx.r3.u32, key = ctx.r4.u32, where = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    ctx.f1.f64 = Real(kZero);
    // Sounds have to be loaded and running (three marks)
    const uint32_t system = Load32(kSoundSystem);
    if (Load8(system + 152) == 0 || Load8(system + 153) == 0 || Load8(system + 154) == 0)
        return sound;
    // Some sounds are played once for all who ask for them; they have a key of their own
    const uint32_t definition = TagData(sound);
    const bool isShared = (Load8(where + 3) & 0xF0) != 0 && (Load32(definition) & 0x80) != 0;
    const uint32_t playing = Call(ctx, base, playing_sound_find, sound, isShared ? sound | 0x6000 : key);
    if (playing == kNone)
        return playing;
    // Its first channel that is in use says where in the sound it is
    const uint32_t playingEntry = Load32(Load32(kLoopingSoundTable) + 68) + (playing & 0xFFFF) * 292;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 40)); ++i)
    {
        const uint32_t source = Load32(playingEntry + 148 + i * 36);
        if (source == kNone)
            continue;
        // {.., +12 the sound's tag, .., +164 (byte) which pitch, +165 (byte) which recording, .., +176 (2 bytes) the channel}
        const uint32_t sourceEntry = Load32(Load32(kPlayedSounds) + 68) + (source & 0xFFFF) * 192, channel = SignedShort(sourceEntry + 176);
        if (channel == kNone)
            break;
        // Turn the time into the number of the step in the recording's list of loudness
        const uint32_t step = frame.Address(0), channelEntry = Load32(kSoundChannels) + channel * 36;
        Store32(step, ToWhole(Single(Real(channelEntry + 16) * Real(kSoundScale) + Real(kHalf))));
        return Call(ctx, base, sound_permutation_envelope_get, Load32(sourceEntry + 12), uint32_t(Byte(sourceEntry + 164)),
            uint32_t(Byte(sourceEntry + 165)), Signed16(Load32(step)));
    }
    return playing;
})

// Prepares the cameras of the four users for a new map.
//   Out: r3 = a leftover
H3_REPLACE_INT(8212BE58, observer_initialize_for_new_map, {
    constexpr uint32_t kUsers = 4, kCameraBytes = 968;
    GuestFrame frame(ctx, base, 32);
    // The cameras are in use from now on (+3876)
    const auto Cameras = [&] { return TlsSlot(ctx, tls::kObservers); };
    Store8(Cameras() + 3876, 1);
    for (uint32_t user = 0; user < kUsers; ++user)
        Call(ctx, base, camera_prepare, Cameras() + 4 + user * kCameraBytes);
    const uint32_t cleared = Call(ctx, base, shared_entries_clear);
    // Nobody follows anything yet
    const uint32_t state = TlsSlot(ctx, tls::kObserverGameState);
    Store32(state, 0);
    for (uint32_t user = 0; user < kUsers; ++user)
        Store16(state + 4 + user * 2, kNone);
    return cleared;
})

// Tells whether a charged shot of the plasma pistol follows a target. Mostly only while the target has a shield, which the shot takes away.
//   In:  r3 shown: what is aimed at: {.., +4 the object, +8 which of the targets on its model, or -1}
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(821301A8, target_takes_plasma_tracking, {
    const uint32_t shown = ctx.r3.u32;
    // Bits in the tag of a character, and of a target on a model (such as a part of a vehicle): while it has a shield, or always
    constexpr uint32_t kCharacterShielded = 2, kCharacterAlways = 4, kPartShielded = 2, kPartAlways = 0x10;
    constexpr uint32_t kBipeds = 1;  // a kind of object, as a bit
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Load32(shown + 4);
    const uint32_t data = object != kNone ? Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) : 0;
    if (data == 0)
        return 0;
    // Is there something left of its shield?
    const double zero = Real(kZero);
    const bool hasShield = Real(data + 252) > zero && Real(data + 244) > zero;
    const uint32_t definition = TagData(Load32(data));
    if ((ShiftBit(Load8(data + 154)) & kBipeds) != 0)
    {
        const uint32_t bits = Load32(definition + 864);
        if (((bits & kCharacterShielded) != 0 && hasShield) || (bits & kCharacterAlways) != 0)
            return 1;
    }
    // Is one of the targets on its model aimed at? {.., +148 how many, +152 the targets, 32 bytes each}
    const uint32_t modelTag = Load32(definition + 64), part = Load32(shown + 8);
    if (modelTag == kNone || part == kNone)
        return 0;
    const uint32_t model = TagData(modelTag);
    if (int32_t(part) >= int32_t(Load32(model + 148)))
        return 0;
    const uint32_t bits = Load32(Load32(model + 152) + part * 32 + 24);
    return ((bits & kPartShielded) != 0 && hasShield) || (bits & kPartAlways) != 0;
})

// Begins the order to go a way in a direction.
//   In:  r3 actorHandle: the actor
//        r4 unit: its body
//        r5 the order: {.., +2 how it moves its legs, +4 distance, +8 angle}
//        r6 orderState: its state: {.., +6 bits, +8 which way it moves, .., +12 the direction, +24 where it began}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(825659B0, order_move_in_direction_begin, {
    const uint32_t actorHandle = ctx.r3.u32, unit = ctx.r4.u32, order = ctx.r5.u32, orderState = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Note where it begins, so that the way can be measured later
    Call(ctx, base, object_get_origin, unit, orderState + 24);
    ctx.f1.f64 = Single(Real(order + 8) * Real(kDegreesToTurn));
    // Turn the angle into a direction.
    Call(ctx, base, vector_from_angle, orderState + 12);
    const uint32_t bits = Load16(orderState + 6);
    Store16(orderState + 8, kNone);
    Store16(orderState + 6, bits | 4);
    const uint32_t way = SignedShort(order + 2);
    // Forwards, to a side or backwards.
    if (int32_t(way) >= 0 && int32_t(way) <= 3 && way <= 3)
    {
        switch (way)
        {
        case 0:
            Store16(orderState + 8, 0);
            break;
        case 1:
            Store16(orderState + 8, 2);
            break;
        case 2:
            Store16(orderState + 8, 3);
            break;
        default:
            Store16(orderState + 8, 1);
            break;
        }
    }
    // The order is for the actor's own body: throw away what it wanted to do before
    if (Load32(Actor(ctx, actorHandle) + 20) == unit)
    {
        const uint32_t actor = Actor(ctx, actorHandle);
        Store8(actor + 1836, 0);
        Store32(actor + 1892, kNone);
        Store16(actor + 1896, 0);
        Store16(actor + 2012, 0);
        Store16(actor + 2014, 0);
        Store16(actor + 1828, 0);
        // The order counts, not the old goal.
        Call(ctx, base, destination_initialize, actor + 1724);
    }
    Store16(orderState + 6, (SignedShort(orderState + 6) & 0xFFFFFFF3) | 4);
    return 1;
})

// Works out the direction for an order to move: ahead, back, or to a side of the body.
//   In:  r3 actorHandle: the actor
//        r4 unit: its body
//        r5 where: {.., +8 0 ahead, 1 back, 2 to the one side, 3 to the other one, .., +12 where to put the direction}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82565AE8, order_move_get_direction, {
    const uint32_t actorHandle = ctx.r3.u32, unit = ctx.r4.u32, where = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    enum : uint32_t { kAhead = 0, kBack = 1, kToSide = 2, kToOtherSide = 3 };
    const uint32_t direction = frame.Address(0), actor = Actor(ctx, actorHandle), way = SignedShort(where + 8);
    const double nothing = Real(kZero);
    uint32_t answer = unit;
    // The actor's own body: where the actor looks. Another one: where it looks itself
    if (unit == Load32(actor + 20))
    {
        Copy(direction, actor + 940, 12);
        answer = actorHandle;
    }
    else
        Call(ctx, base, object_get_orientation, unit, direction, 0u);
    if (way > kToOtherSide)
        return answer;
    if (way == kToSide || way == kToOtherSide)
    {
        // At a right angle to the direction and to "up" (0, 0, 1)
        const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
        StoreFloat(direction, Single(Single(z * nothing) - y));
        StoreFloat(direction + 4, Single(x - Single(z * nothing)));
        StoreFloat(direction + 8, Single(y * nothing - Single(x * nothing)));
        Call(ctx, base, vector3d_normalize, direction);
        answer = direction;
        if (ctx.f1.f64 == nothing)
        {
            // It looks straight up or down: take the side of the body, from where its own "up" (+108) is
            const uint32_t up = Data(ctx, unit) + 108;
            const double upX = Real(up), upY = Real(up + 4), upZ = Real(up + 8);
            StoreFloat(direction, Single(upY * z - Single(upZ * y)));
            StoreFloat(direction + 4, Single(upZ * x - Single(upX * z)));
            StoreFloat(direction + 8, Single(upX * y - Single(upY * x)));
            Call(ctx, base, vector3d_normalize, direction);
            // Still nothing: use the usual direction of the level
            if (ctx.f1.f64 == nothing)
                Copy(direction, kForwardX, 12);
        }
    }
    // Backwards or to the other side: the opposite
    if (way == kAhead || way == kToSide)
        Copy(where + 12, direction, 12);
    else
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(where + 12 + i, -Real(direction + i));
    return answer;
})

// Begins the order to look at an object.
//   In:  r5 the order: {.., +36 the object}
//        r6 orderState: its state: {.., +6 bits, +8 the object}
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82565F50, order_look_at_object_begin, {
    const uint32_t order = ctx.r5.u32, orderState = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Load32(order + 36);
    uint32_t answer = 0;
    if (object != kNone)
    {
        // Is the object still there?
        const uint32_t result = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
        if (result != 0)
        {
            Store32(orderState + 8, object);
            answer = 1;
        }
    }
    // (16: the order needs the head)
    Store16(orderState + 6, uint32_t(Load16(orderState + 6)) | 16);
    return answer;
})

// Begins the order to throw a grenade at a point; the actor gets one for it.
//   In:  r3 actorHandle: the actor
//        r5 the order: {.., +2 how, .., +36 the point}
//        r6 orderState: its state: {.., +2 time left}
//        r7 scriptHandle: the script
//   Out: r3 = 1 if there is a point
// (name unconfirmed)
H3_REPLACE_INT(825661E0, order_throw_grenade_begin, {
    const uint32_t actorHandle = ctx.r3.u32, order = ctx.r5.u32, orderState = ctx.r6.u32, scriptHandle = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Which kind of grenade does this actor throw?
    const uint32_t currentGrenadeProperties = Call(ctx, base, actor_get_current_grenade_properties, actorHandle);
    if (currentGrenadeProperties == 0)
        return 0;
    const uint32_t isValid = Call(ctx, base, cs_point_reference_valid, Load32(order + 36));
    // The place to throw at.
    if (!True(isValid))
        return 0;
    const uint32_t grenadeKind = Load16(currentGrenadeProperties + 4);
    const uint32_t kindOffset = SignedShort(currentGrenadeProperties + 4);
    const uint32_t point = Load32(order + 36);
    const uint32_t scenario = Load32(kScenario);
    const uint32_t sets = Load32(scenario + 1064);
    const uint32_t setList = Load32(sets + 4);
    const uint32_t unit = Load32(Actor(ctx, actorHandle) + 20);
    const uint32_t unitData = Data(ctx, unit);
    // A point of a script is "set, point": 52 bytes for each set, 60 for each point (its place at +32)
    const uint32_t points = Load32(uint32_t(uint16_t(uint32_t(int32_t(point) >> 16))) * 52 + setList + 36);
    const uint32_t countAt = kindOffset + unitData;
    // Give the actor one more grenade of the kind, and let it be the one in use
    Store8(countAt + 652, uint32_t(Load8(countAt + 652)) + 1);
    const uint32_t data2 = Data(ctx, unit);
    Store8(data2 + 651, Signed8(grenadeKind));
    Store8(data2 + 650, Signed8(grenadeKind));
    // Tell the script's entry where to throw
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    Store8(script + 353, 0);
    const uint32_t offset = uint32_t(uint16_t(point)) * 60;
    const uint32_t pointEntry = points + offset;
    Store32(script + 356, Load32(pointEntry + 32));
    Store32(script + 360, Load32(pointEntry + 36));
    Store32(script + 364, Load32(pointEntry + 40));
    const uint32_t placePart = Load32(pointEntry + 44);
    Store16(script + 354, 0);
    Store32(script + 368, placePart);
    // How to throw (high, low, ...), if the order says so
    const uint32_t throwKind = SignedShort(order + 2);
    if (int32_t(throwKind) >= 0 && int32_t(throwKind) < 3)
        Store16(script + 354, Load16(order + 2));
    const double number = Real(kTwo);
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const double half = Real(kHalf);
    // Round it to the nearest whole number
    // It may take up to two seconds
    Store16(orderState + 2, ToWhole(Single(ToReal(ticksPerSecond) * number + half)));
    return 1;
})

// Begins the order to use the piece of equipment.
//   In:  r3 actorHandle: the actor
//        r4 unit: its body
//   Out: r3 = 1 if it has one
// (name unconfirmed)
H3_REPLACE_INT(82566488, order_use_equipment_begin, {
    const uint32_t actorHandle = ctx.r3.u32, unit = ctx.r4.u32;
    // Only for the actor's own body
    const uint32_t unit2 = Load32(Actor(ctx, actorHandle) + 20);
    if (unit2 != unit)
        return 0;
    if (unit2 == kNone)
        return 0;
    // What it carries at its belt
    const uint32_t equipment = Load32(Data(ctx, unit2) + 640);
    if (equipment == kNone)
        return 0;
    return Call(ctx, base, equipment_use, equipment, unit2);
})

// Begins the order to get into a vehicle, on a certain free seat if the script names some.
//   In:  r3 actorHandle: the actor
//        r5 the order: {.., +36 the vehicle, +40 the name of the seats}
//   Out: r3 = 1 if it is possible
// (name unconfirmed)
H3_REPLACE_INT(825669E8, order_enter_vehicle_begin, {
    const uint32_t actorHandle = ctx.r3.u32, order = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 848);
    const uint32_t vehicle = Load32(order + 36);
    if (vehicle == kNone)
        return 0;
    // It shall go into this vehicle.
    Call(ctx, base, actor_set_vehicle_to_enter, actorHandle, vehicle, 1u);
    const uint32_t seatName = Load32(order + 40);
    // Any seat will do
    if (seatName == kNone)
        return 1;
    // Which seats with this name are near? (12 bytes for each: vehicle, seat, where)
    const uint32_t nearSeats = Call(ctx, base, unit_find_near_seats, Load32(order + 36), seatName, 0u, 2u, frame.Address(0));
    if (int16_t(nearSeats) <= 0)
        return 0;
    // Which seat near it is free?
    for (uint32_t index = 0; int32_t(index) < int16_t(nearSeats); ++index)
    {
        const uint32_t offset = index * 12;
        const uint32_t seats = frame.Address(0);
        const uint32_t seatEntry = offset + seats;
        const uint32_t seatVehicle = Load32(seatEntry);
        if (seatVehicle == kNone)
            continue;
        const uint32_t seat = Load16(seatEntry + 4);
        if (seat == 0xFFFF)
            continue;
        // It has to know how to climb in there, and nobody may sit there or be about to
        const uint32_t hasBoardingAnimation = Call(ctx, base, seat_has_boarding_animation,
            Load32(Actor(ctx, actorHandle) + 20), seatVehicle, seat);
        if (!True(hasBoardingAnimation))
            continue;
        const uint32_t rider = Call(ctx, base, unit_rider_in_seat, seatVehicle, seat);
        if (rider != kNone || ((Load32(Load32(seatEntry + 8)) >> 11) & 1) != 0)
            continue;
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, actor_set_vehicle_seat, actorHandle, Load32(seatEntry), uint32_t(Load16(seatEntry + 4)), 0u,
            1u);
        return 1;
    }
    return 0;
})

// Goes on with the order to get into a vehicle.
//   In:  r3 actorHandle: the actor
//        r6 orderState: its state: {.., +6 bits}
//   Out: r3 = 2 if it goes on, 0 if it is over
// (name unconfirmed)
H3_REPLACE_INT(82566B18, order_enter_vehicle_update, {
    const uint32_t actorHandle = ctx.r3.u32, orderState = ctx.r6.u32;
    // (0x100: this order has told the actor what to do; now it is over)
    if ((uint32_t(Load16(orderState + 6)) & 0x100) != 0)
        return 0;
    const uint32_t actor = Actor(ctx, actorHandle);
    // The actor sits in nothing yet
    if (Load32(actor + 904) != kNone)
        return 0;
    if (Load16(actor + 1376) != 3)
        return 2;
    if (Load32(actor + 1364) == kNone)
        return 2;
    if (Load16(actor + 1374) == 0xFFFF)
        return 2;
    // It has a vehicle and a seat to go to: begin the behavior "get in" (102)
    Store16(Load32(kNextOrder), 102);
    Store16(orderState + 6, uint32_t(Load16(orderState + 6)) | 256);
    return 2;
})

// A script forgets a vehicle that is gone.
//   In:  r4 scriptHandle: the script
//        r5 vehicle: what is gone
// (name unconfirmed)
H3_REPLACE_INT(82566BA0, script_forget_vehicle, {
    const uint32_t scriptHandle = ctx.r4.u32, vehicle = ctx.r5.u32;
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    if (Load32(script + 72) != vehicle)
        return ctx.r3.u32;
    Store32(script + 72, kNone);
    return ctx.r3.u32;
})

// Begins the order to do what was recorded: looks for the recording by its name.
//   In:  r4 unit: the actor's body
//        r5 the order: {.., +36 the number of the name}
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82566BD8, order_play_recording_begin, {
    const uint32_t unit = ctx.r4.u32, order = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t nameNumber = Load32(order + 36);
    const uint32_t scenario = Load32(kScenario);
    if (int32_t(nameNumber) < 0 || int32_t(nameNumber) >= int32_t(Load32(scenario + 980)))
        return 0;
    // The scenario has a list of names (40 bytes each) and one of recordings (64 bytes each)
    const uint32_t names = Load32(scenario + 984);
    if (int32_t(Load32(scenario + 620)) <= 0)
        return 0;
    uint32_t recording = 0;
    uint32_t index = 0;
    do
    {
        // Compare the names without looking at capitals
        const uint32_t difference = Call(ctx, base, csstricmp, (index << 6) + Load32(scenario + 624), nameNumber * 40 + names);
        if (difference == 0)
        {
            if (int16_t(recording) != -1)
                return Call(ctx, base, recorded_animation_play, unit, recording, 0u);
            return 0;
        }
        const uint32_t next = index + 1;
        recording = Signed16(next);
        index = Signed16(next);
    } while (int32_t(index) < int32_t(Load32(scenario + 620)));
    return 0;
})

// Goes on with the order to do what was recorded.
//   In:  r4 unit: the actor's body
//   Out: r3 = 2 if it goes on, 0 if it is over
// (name unconfirmed)
H3_REPLACE_INT(82566CA8, order_play_recording_update, {
    const uint32_t unit = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isPlaying = Call(ctx, base, recorded_animation_is_playing, unit);
    if (True(isPlaying))
        return 2;
    return 0;
})

// Begins the order to make a gesture.
//   In:  r4 unit: the actor's body
//        r5 the order: {.., +2 which gesture}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82566D88, order_gesture_begin, {
    const uint32_t unit = ctx.r4.u32, order = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    SetToZero(frame.Address(0), 52);
    Store16(frame.Address(16), 0);
    Store16(frame.Address(18), 0);
    // 14 is the kind "gesture"; the order says which one
    Store8(frame.Address(2), 14);
    Store16(frame.Address(0), Load16(order + 2));
    // Nothing else is asked for
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store16(frame.Address(20), kNone);
    Store32(frame.Address(24), kNone);
    Store32(frame.Address(28), kNone);
    Call(ctx, base, unit_play_described_animation, unit, frame.Address(0));
    return 1;
})

// Goes on with the order to make a gesture.
//   In:  r4 unit: the actor's body
//   Out: r3 = 2 if it goes on, 0 if it is over
// (name unconfirmed)
H3_REPLACE_INT(82566E08, order_gesture_update, {
    const uint32_t unit = ctx.r4.u32;
    const uint32_t data = Data(ctx, unit);
    return ((uint32_t(std::countl_zero((Signed8(Load8(SignedShort(data + 1022) + data + 14))) - 14))) >> 4) & 2;
})

// Begins the order to die, or to vanish.
//   In:  r4 unit: the actor's body
//        r5 the order: {.., +2 1 = vanish}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82566E48, order_die_begin, {
    const uint32_t unit = ctx.r4.u32, order = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, unit);
    // 64: die, 128: vanish. The object has to be awake for either
    const uint32_t bits = Load32(data + 276);
    // Vanish
    if (Load16(order + 2) == 1)
    {
        Store32(data + 276, bits | 128);
        Call(ctx, base, object_wake, unit);
        return 1;
    }
    Store32(data + 276, bits | 64);
    Call(ctx, base, object_wake, unit);
    return 1;
})

// Goes on with an order that lets an actor do one of its own behaviors.
//   In:  r5 the order: {.., +2 which behavior}
//        r6 orderState: its state: {.., +6 bits}
//   Out: r3 = 2 if it goes on, 0 if it is over
// (name unconfirmed)
H3_REPLACE_INT(82566EB0, order_begin_behavior_update, {
    const uint32_t order = ctx.r5.u32, orderState = ctx.r6.u32;
    const uint32_t bits = SignedShort(orderState + 6);
    // It was begun already, so it is over now
    if ((bits & 0x100) != 0)
        return 0;
    Store16(orderState + 6, bits | 256);
    // Begin the behavior that the order names
    Store16(Load32(kNextOrder), Load16(order + 2));
    return 2;
})

// Goes on with the order to walk in a formation from one point to another.
//   In:  r5 the order: {.., +2 which formation, +4 for whom, .., +36, +40 the two points}
//        r6 orderState: its state: {.., +6 bits}
//   Out: r3 = 2 if it goes on, 0 if it is over, 1 if there are no such points
// (name unconfirmed)
H3_REPLACE_INT(82566EF0, order_formation_update, {
    const uint32_t order = ctx.r5.u32, orderState = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // It was begun already, so it is over now
    if ((uint32_t(Load16(orderState + 6)) & 0x100) != 0)
        return 0;
    const uint32_t fromPoint = Load32(order + 36);
    const uint32_t isValid = Call(ctx, base, cs_point_reference_valid, fromPoint);
    if (!True(isValid))
        return 1;
    const uint32_t toPoint = Load32(order + 40);
    const uint32_t isValid2 = Call(ctx, base, cs_point_reference_valid, toPoint);
    if (!True(isValid2))
        return 1;
    const uint32_t forWhom = Load32(order + 4);
    // Tell the behavior between which points it goes, and for whom
    const uint32_t nextState = Load32(kNextState);
    Store16(nextState + 50, Load16(order + 2));
    Store8(nextState + 56, 1);
    Store32(nextState + 52, forWhom);
    Store32(nextState + 64, toPoint);
    Store32(nextState + 60, fromPoint);
    Store16(orderState + 6, uint32_t(Load16(orderState + 6)) | 256);
    // (192: walk in a formation)
    Store16(Load32(kNextOrder), 192);
    return 2;
})

// Goes on with the order to set up a turret at a point.
//   In:  r5 the order: {.., +36 the point}
//        r6 orderState: its state: {.., +6 bits}
//   Out: r3 = 2 if it goes on, 0 if it is over, 1 if there is no such point
// (name unconfirmed)
H3_REPLACE_INT(82566FD0, order_deploy_turret_update, {
    const uint32_t order = ctx.r5.u32, orderState = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // It was begun already, so it is over now
    if ((uint32_t(Load16(orderState + 6)) & 0x100) != 0)
        return 0;
    const uint32_t point = Load32(order + 36);
    const uint32_t isValid = Call(ctx, base, cs_point_reference_valid, point);
    if (!True(isValid))
        return 1;
    const uint32_t nextState = Load32(kNextState);
    const uint32_t isValid2 = Call(ctx, base, cs_point_reference_valid, point);
    if (True(isValid2))
    {
        // Tell the behavior where
        Store32(nextState + 60, point);
        Store8(nextState + 57, 1);
    }
    Store16(orderState + 6, uint32_t(Load16(orderState + 6)) | 256);
    // (196: set up a turret)
    Store16(Load32(kNextOrder), 196);
    return 2;
})

// Begins the order to follow an object, with usual distances if the script names none.
//   In:  r3 actorHandle: the actor
//        r7 scriptHandle: the script
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82567088, order_approach_begin, {
    const uint32_t actorHandle = ctx.r3.u32, scriptHandle = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    Call(ctx, base, actor_update_own_location, actorHandle);
    const double distanceSquared = Real(script + 384);
    Store8(script + 373, 0);
    const double nothing = Real(kZero);
    // (+372: the script lets the actor go near something; +384 how near, +388 how far off it may be, both squared)
    Store8(script + 372, 1);
    if (!(distanceSquared > nothing))
        StoreFloat(script + 384, Real(kFollowDistanceSquared));
    const double distanceSquared2 = Real(script + 384);
    // The farther limit has to be at least two steps more than the nearer one
    if (Real(script + 388) < distanceSquared2)
    {
        const double more = Real(kTwo);
        StoreFloat(script + 388, Single(Single(Single(std::sqrt(distanceSquared2)) + more) * Single(Single(std::sqrt(distanceSquared2))
            + more)));
    }
    const uint32_t actor = Actor(ctx, actorHandle);
    // Forget the old way of the actor
    ForgetDestination(ctx, base, actor);
    return 1;
})

// Ends the order to follow an object.
//   In:  r6 scriptHandle: the script
// (name unconfirmed)
H3_REPLACE_INT(825675D8, order_approach_end, {
    const uint32_t scriptHandle = ctx.r6.u32;
    const uint32_t script = TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392);
    // It goes near nothing
    if (Load8(script + 372) == 0 && Load32(script + 376) == kNone)
        return ctx.r3.u32;
    // Forget where to, and stop the walk that belongs to it
    Store8(script + 372, 0);
    Store32(script + 376, kNone);
    Store8(script + 373, 0);
    Store8(script + 302, 0);
    Store8(script + 288, 0);
    return ctx.r3.u32;
})

// A script forgets the object that its actor follows, because it is gone.
//   In:  r4 scriptHandle: the script
//        r5 object: what is gone
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82567630, script_forget_approached_object, {
    const uint32_t argument1 = ctx.r3.u32, scriptHandle = ctx.r4.u32, object = ctx.r5.u32;
    // Does this script go near that object?
    if (Load32(TlsElement(ctx, tls::kCommandScripts, scriptHandle, 392) + 376) != object)
        return argument1;
    Call(ctx, base, cs_approach_stop, scriptHandle);
    return scriptHandle;
})

// Begins the order to go away from a point.
//   In:  r4 unit: the actor's body
//        r5 the order: {.., +36 the point}
//        r6 orderState: its state: {.., +6 bits, +8, .., +12 the direction, +24 where it began}
//   Out: r3 = 1 if there is a point
// (name unconfirmed)
H3_REPLACE_INT(82567908, order_move_away_begin, {
    const uint32_t unit = ctx.r4.u32, order = ctx.r5.u32, orderState = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t isValid = Call(ctx, base, cs_point_reference_valid, Load32(order + 36));
    if (True(isValid))
    {
        const uint32_t point = Load32(order + 36);
        const uint32_t scenario = Load32(kScenario);
        const uint32_t sets = Load32(scenario + 1064);
        const uint32_t setList = Load32(sets + 4);
        // A point of a script is "set, point": 52 bytes for each set, 60 for each point (its place at +32)
        const uint32_t points = Load32(uint32_t(uint16_t(uint32_t(int32_t(point) >> 16))) * 52 + setList + 36);
        const uint32_t beginning = orderState + 24;
        Call(ctx, base, object_get_origin, unit, beginning);
        // From the point to the body, turned round, is the way to go
        const uint32_t direction = orderState + 12;
        Call(ctx, base, point_to_marker_point_vector, beginning, points + uint32_t(uint16_t(point)) * 60 + 32, direction);
        const double minusOne = Real(kMinusOne);
        StoreFloat(orderState + 12, Single(Real(orderState + 12) * minusOne));
        StoreFloat(orderState + 16, Single(Real(orderState + 16) * minusOne));
        StoreFloat(orderState + 20, Single(Real(orderState + 20) * minusOne));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, direction);
        const double length = ctx.f1.f64;
        // The body stands on the point: there is no way to go away from it
        if (length > Real(kZero))
        {
            const uint32_t value6 = SignedShort(orderState + 6);
            Store16(orderState + 8, kNone);
            Store16(orderState + 6, (value6 & 0xFFFFFFF3) | 4);
            return 1;
        }
    }
    return 0;
})

// Goes on with an order to move a way in a direction.
//   In:  r4 unit: the actor's body
//        r5 the order: {.., +4 distance}
//        r6 orderState: its state: {.., +12 the direction, +24 where it began}
//   Out: r3 = 2 if it goes on, 0 if it is over
// (name unconfirmed)
H3_REPLACE_INT(82567A00, order_move_update, {
    const uint32_t unit = ctx.r4.u32, order = ctx.r5.u32, orderState = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, object_get_origin, unit, frame.Address(0));
    // How far has it gone in the direction? (the dot product of the direction and the way so far)
    if ((Single(Real(orderState + 12) * Single(Real(frame.Address(0)) - Real(orderState + 24))
        + (Single(Real(orderState + 20) * Single(Real(frame.Address(8)) - Real(orderState + 32))
        + (Single(Real(orderState + 16) * Single(Real(frame.Address(4)) - Real(orderState + 28)))))))) > Real(order + 4))
        return 0;
    return 2;
})

// Plays a line of speech at a place in the map.
//   In:  r3 position: the place
//        r4 forward: in which direction
//        r5 line: which line
//        r6 style: the style of the voice
//   Out: f1 = how long it lasts
// (name unconfirmed)
H3_REPLACE_DOUBLE(82567DD8, speech_play_line_at_place, {
    const uint32_t position = ctx.r3.u32, forward = ctx.r4.u32, line = ctx.r5.u32, style = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const double nothing = Real(kZero);
    StoreFloat(frame.Address(0), nothing);
    Store32(frame.Address(4), 0);
    // Look for the line in the level's table; +16 is its sound
    const uint32_t entry = Call(ctx, base, scenario_table_entry_find, line, style, frame.Address(4));
    if (entry == 0 || Load32(entry + 16) == kNone)
        return nothing;
    // Is the place inside the level?
    Call(ctx, base, cluster_reference_from_point, frame.Address(56), position);
    if (Load16(frame.Address(58)) == kNone)
        return nothing;
    Store32(frame.Address(16), Load32(position));
    Store32(frame.Address(20), Load32(position + 4));
    Store32(frame.Address(24), Load32(position + 8));
    // Play the sound there, turned the given way and not moving
    Call(ctx, base, node_rotation_from_direction, frame.Address(16), forward);
    const uint32_t sound = Load32(entry + 16);
    Store32(frame.Address(44), Load32(kZeroVector));
    Store32(frame.Address(48), Load32(kZeroVectorY));
    Store32(frame.Address(52), Load32(kZeroVectorZ));
    Call(ctx, base, sound_impulse_start_at_place, sound, frame.Address(16), 0u, 0u, 0u, 0u, frame.Address(0));
    // (the player of sounds has written its length)
    return Real(frame.Address(0));
})
