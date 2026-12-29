// Sounds in the world: how loud a sound is for a distance, through which openings of the level it comes, whose sound it is, the background
// sounds and echo at each player's ear. Further a queue of the drawing's buffers, a character's input for the unit it moves, and which
// player a film's camera follows.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82089438, latched_value_get_byte);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(820993F0, player_get_look_direction);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820A8730, unit_control_begin);
H3_GAME_FUNCTION(820A8828, unit_control_apply);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820F68C0, user_first_with_player);
H3_GAME_FUNCTION(820F9318, real_inverse_interpolate_clamped);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820FD418, background_sounds_update);
H3_GAME_FUNCTION(821275A0, sound_global_propagation_get);
H3_GAME_FUNCTION(82127DF0, structure_get_room_effects);
H3_GAME_FUNCTION(8212A658, controller_is_taken);
H3_GAME_FUNCTION(8212AA90, observer_set_player);
H3_GAME_FUNCTION(8213B680, reference_get_second);
H3_GAME_FUNCTION(821D5488, buffer_end_use);
H3_GAME_FUNCTION(821D5D50, buffer_queue_tell_listeners);
H3_GAME_FUNCTION(821FA140, sound_group_end);
H3_GAME_FUNCTION(821FA7D8, sound_channel_get_place);
H3_GAME_FUNCTION(821FB868, sound_find_walls);
H3_GAME_FUNCTION(821FC7D0, sound_flag_5_applies_to_object);
H3_GAME_FUNCTION(821FCA20, sound_source_initialize);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(821FDA88, sound_begin);
H3_GAME_FUNCTION(821FEC60, circle_part_behind_disc);
H3_GAME_FUNCTION(821FF7F0, object_sound_find_place);
H3_GAME_FUNCTION(821FFD40, sound_speaker_animate);
H3_GAME_FUNCTION(822002E8, zone_set_portal_map_offset);
H3_GAME_FUNCTION(822008F0, player_controller_claim);
H3_GAME_FUNCTION(82201B88, player_request_respawn_at);
H3_GAME_FUNCTION(82202280, director_show_watching_screen);
H3_GAME_FUNCTION(82202308, director_find_next_player);
H3_GAME_FUNCTION(822879A8, sound_effect_find);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    void ReleaseLock(PPCContext& ctx, uint8_t* base, uint32_t which)
    {
        const uint32_t lock = kLocks + which * 36;
        h3::native::cseries::atomics::Add(base, lock + 8, -1);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, lock + 12);
    }

    // Sounds that play {.., +140 the group it belongs to, +144 the functions of its owner}, and groups of sounds {.., +4 bits}
    constexpr uint32_t kSoundBytes = 192, kSoundGroupBytes = 20;
    uint32_t SoundGroup(uint32_t handle) { return Element(Load32(kPendingSounds), handle, kSoundGroupBytes); }

    // Slot: the numbers of players; +184 which player, +200 which unit each one is, for four of them
    constexpr uint32_t kLocalPlayers = 184, kLocalUnits = 200, kMostLocalPlayers = 4;

    // What carries an object, or what carries that .. up to the last one; or -1
    uint32_t CarrierOf(const PPCContext& ctx, uint32_t object)
    {
        uint32_t carrier = kNone;
        for (; object != kNone; object = Load32(Data(ctx, object) + 16))
            carrier = object;
        return carrier;
    }

    // (The number is signed: for a room that is -1, which is no room, the original looks at the bits just before the list)
    bool BitInList(uint32_t list, uint32_t bit)
    {
        const uint32_t word = uint32_t(int32_t(bit) >> 5);
        return (Load32(list + word * 4) >> (bit & 31) & 1) != 0;
    }

    // The owner of a sound can have functions that are asked {.., +4 .., +8 .., +12 ..}: calls one of them, if it is there
    std::optional<uint32_t> AskOwner(PPCContext& ctx, uint8_t* base, uint32_t functions, uint32_t which)
    {
        const uint32_t function = functions != 0 ? Load32(functions + which) : 0;
        if (function == 0)
            return std::nullopt;
        return CallIndirect(ctx, base, function, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32);
    }

    // Describes how a sound is played {bits, .., +4 how loud, .., +76 and +80 nobody's}: simply as it is
    void DescribePlainSound(uint32_t description)
    {
        Store8(description + 2, 0);
        Store8(description + 3, 0);
        Store16(description, 0);
        StoreFloat(description + 4, Real(kOne));
        Store32(description + 8, 0);
        Store32(description + 76, kNone);
        Store32(description + 80, kNone);
        for (uint32_t at = 84; at <= 96; at += 4)
            Store32(description + at, 0);
    }
}

// Ends the use of a buffer: gives back the lock that belongs to it.
//   In:  r3 the buffer {.., +8 which lock, or -1, .., +20 who uses it}
// (name unconfirmed)
H3_REPLACE_INT(821D5488, buffer_end_use, {
    const uint32_t buffer = ctx.r3.u32, lock = Load32(buffer + 8);
    Store32(buffer + 20, kNone);
    if (lock != kNone)
        ReleaseLock(ctx, base, lock);
    return ctx.r3.u32;
})

// Is done with the buffer of a queue that is read now: the next one follows.
//   In:  r3 the queue: {1 while it is read, .., +12 sixteen bytes for each buffer: {1 if it is full, .., +8 the buffer}, .., +76 how many
//          were read, .., +108 how many buffers}
//        r4 tells: 1 to tell those who wait for that
// (name unconfirmed)
H3_REPLACE_INT(821D5B30, buffer_queue_end_reading, {
    const uint32_t queue = ctx.r3.u32, tells = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The buffers are used in turn
    const int32_t buffers = int32_t(Load32(queue + 108)), wasRead = int32_t(Load32(queue + 76));
    const int32_t current = buffers != 0 ? wasRead % buffers : wasRead;
    if (True(tells))
        Call(ctx, base, buffer_queue_tell_listeners, queue);
    // It is empty now, and one more was read. Other threads look at these numbers, so the order counts
    h3::native::cseries::atomics::Barrier();
    const uint32_t entry = queue + 12 + (uint32_t(current) << 4);
    h3::native::cseries::atomics::Exchange(base, entry, 0);
    h3::native::cseries::atomics::Add(base, queue + 76, 1);
    h3::native::cseries::atomics::Exchange(base, queue, 0);
    return Call(ctx, base, buffer_end_use, Load32(entry + 8));
})

// Calls all functions that want to know when a queue of buffers goes on.
//   In:  r3 the queue {.., +116 how many functions, .., +132 those, 24 bytes each}
// (name unconfirmed)
H3_REPLACE_INT(821D5D50, buffer_queue_tell_listeners, {
    const uint32_t queue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < Load32(queue + 116); ++i)
    {
        if (const uint32_t function = Load32(queue + 132 + i * 24))
            CallIndirect(ctx, base, function, 0u);
    }
    return ctx.r3.u32;
})

// Gives a unit what its player does: where they look and go, which buttons they press.
//   In:  r3 the player
//        r4 the unit
//        r5 input: what they do: {.., +8 bits, +12 where they look, two angles, +20 where they go, .., +40 1 for up and 2 for down, .., +44 and
//          +48 triggers, .., +54 weapons, .., +76 what they aim at, .., +112 1 if they are helped with that}
// (name unconfirmed)
H3_REPLACE_INT(821DC288, player_control_unit, {
    // Of the unit's control {+0 what it does, .., +16 bits, +20 the way it goes, .., +40, +52 and +64 three directions, .., +88 its target}
    constexpr uint32_t kPlayerControls = 138, kIsPlayer = 0x10000, kIsHelped = 0x10000000;
    enum : uint32_t { kGoesUp = 1, kGoesDown = 2 };
    const uint32_t player = ctx.r3.u32, unit = ctx.r4.u32, input = ctx.r5.u32;
    GuestFrame frame(ctx, base, 208);
    const uint32_t direction = frame.Address(24), control = frame.Address(48);
    Call(ctx, base, player_get_look_direction, player, input + 12, direction);
    const uint64_t way = Load64(input + 20);
    Call(ctx, base, unit_control_begin, control);
    // The buttons. The body, the head and the weapon all look in the player's direction
    Store32(control + 16, Load32(input + 8));
    for (const uint32_t looks : {40u, 52u, 64u})
        Copy(control + looks, direction, 12);
    Store64(control + 20, way);
    // Up and down, for those who fly
    const uint32_t moves = Load16(input + 40);
    double up = (moves & kGoesUp) != 0 ? Real(kOne) : Real(kZero);
    if ((moves & kGoesDown) != 0)
        up = Single(up - Real(kOne));
    StoreFloat(control + 28, up);
    // The triggers, the weapons that they want to have, and what they aim at
    Copy(control + 32, input + 44, 8);
    Store32(control + 6, Load32(input + 54));
    Store16(control + 10, Load16(input + 58));
    Store32(control, kPlayerControls);
    Store16(control + 12, Load16(input + 60));
    Store16(control + 4, 0);
    Copy(control + 88, input + 76, 36);
    Store32(control + 16, Load32(control + 16) | kIsPlayer);
    // Note in the unit if the player is helped with aiming, and let it do all that
    const uint32_t bitsAt = Data(ctx, unit) + 372, bits = Load32(bitsAt);
    Store32(bitsAt, Load8(input + 112) != 0 ? bits | kIsHelped : bits & ~kIsHelped);
    Call(ctx, base, unit_control_apply, unit, control);
    return ctx.r3.u32;
})

// Notes what the drawing shall do in the next picture.
//   In:  r3 bits; r4 nine numbers, which only count with bit 0
// (name unconfirmed)
H3_REPLACE_INT(821E26B8, drawing_set_request, {
    constexpr uint32_t kNumbersBytes = 36, kHasNumbers = 1;
    const uint32_t bits = ctx.r3.u32, numbers = ctx.r4.u32;
    Store32(kFilmCameraBits, bits);
    // The old numbers don't count any more
    for (uint32_t i = 0; i < kNumbersBytes; i += 4)
        Store32(kFilmCameraBits + 4 + i, 0);
    if ((bits & kHasNumbers) != 0)
        Copy(kFilmCameraBits + 4, numbers, kNumbersBytes);
    return ctx.r3.u32;
})

// Lists what is in a table of loaded things, each name once.
//   In:  r3 names: where to put the names
//        r4 countAt: how many fit there, changed to how many there are
// (name unconfirmed)
H3_REPLACE_INT(821E58E8, loaded_things_list_names, {
    constexpr uint32_t kIsReady = 1794, kLock = 22;
    const uint32_t names = ctx.r3.u32, countAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    int32_t count = 0;
    // Nobody may change the table while it is read
    if (Load8(kCampaigns + kIsReady) != 0)
    {
        Call(ctx, base, lock_take, kLock);
        const int32_t most = int32_t(Load32(countAt));
        Call(ctx, base, memory_fill, names, kNone, uint32_t(most) << 2);
        const uint32_t search = frame.Address(4);
        BeginTableSearch(search, Load32(kCampaigns + 12));
        const auto Next = [&] { return Call(ctx, base, data_iterator_next, search); };
        // Note each name that isn't in the list yet
        for (uint32_t thing = Next(); thing != 0 && count < most; thing = Next())
        {
            const uint32_t name = Load32(thing + 4);
            bool isNew = true;
            for (int32_t i = 0; i < count && isNew; ++i)
                isNew = Load32(names + uint32_t(i) * 4) != name;
            if (isNew)
                Store32(names + uint32_t(count++) * 4, name);
        }
        ReleaseLock(ctx, base, kLock);
    }
    Store32(countAt, uint32_t(count));
    return ctx.r3.u32;
})

// Calls the function that stands at the beginning of a thing, with what the thing has for it.
//   In:  r3 the thing {a function, +4 what it is given, .., +286 a number}
//   Out: r3 = what that gives
// (name unconfirmed)
H3_REPLACE_INT(821EDA88, thing_run_own_function, {
    const uint32_t thing = ctx.r3.u32;
    return CallIndirect(ctx, base, Load32(thing), thing, thing + 4, uint32_t(Short(thing + 286)));
})

// How much quieter is a sound at this distance? Near ones fade in, far ones fade out.
//   In:  r3 the sound's bits; r4 the sound {.., +2 which distances}; f1 the distance
//   Out: r3 = the change of loudness in decibels, as a fraction, or 0
// (name unconfirmed)
H3_REPLACE_INT(821F7C20, sound_get_distance_fade, {
    constexpr uint32_t kHasDistances = 0x800, kDistancesBytes = 14, kDecibelsToPower = 0x820009BC;
    constexpr double kSilence = -64.0;
    const uint32_t bits = ctx.r3.u32, sound = ctx.r4.u32;
    const double distance = ctx.f1.f64;
    GuestFrame frame(ctx, base, 64);
    if ((Load16(bits) & kHasDistances) == 0)
        return 0;
    // {.., +2 and +6 from where to where it fades in, +4 and +8 from where to where it fades out}
    const uint32_t distances = Load32(Load32(kSoundTags) + 52) + uint32_t(Short(sound + 2)) * kDistancesBytes;
    const auto Differs = [&](double other) { return !(std::fabs(Single(distance - other)) < Real(kAlmostNothing)); };
    const double nearEnd = double(Short(distances + 6)), farBegin = double(Short(distances + 8));
    const bool isNear = Differs(nearEnd) && distance < nearEnd;
    // In between it is as loud as it is
    if (!isNear && !(Differs(farBegin) && distance > farBegin))
        return 0;
    ctx.f1.f64 = double(Short(distances + (isNear ? 2 : 4)));
    ctx.f2.f64 = isNear ? nearEnd : farBegin;
    ctx.f3.f64 = distance;
    Call(ctx, base, real_inverse_interpolate_clamped, 0u, 0u, 0u, isNear ? 1u : 0u);
    const double part = ClampToUnit(ctx.f1.f64);

    // Between silence and the full loudness, so that the power changes evenly
    const auto Power = [&](double decibels) {
        ctx.f1.f64 = Single(decibels * Real(kDecibelsToPower));
        Call(ctx, base, game_exp);
        return Single(ctx.f1.f64);
    };
    const double silent = Power(kSilence), full = Power(0.0);
    const double share = Single(std::sqrt(silent < full ? part : Single(Real(kOne) - part)));
    ctx.f1.f64 = Single(std::fma(Single(full - silent), share, silent));
    return Call(ctx, base, gain_to_decibels);
})

// Tells where a sound of a group is, unless the group has ended.
//   In:  r5 the sound {.., +40 its group}; r6 where to put the place
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(821FA5C0, group_sound_get_place, {
    const uint32_t group = Load32(ctx.r5.u32 + 40), to = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    if ((Load16(SoundGroup(group) + 4) >> 4 & 1) != 0)
        return 0;
    Call(ctx, base, sound_channel_get_place, group, to);
    return 1;
})

// Tells the owner of a sound's group something, if they want to know: that it begins.
//   In:  r3, r4 and r5 for the owner; r6 the group {.., +44 the owner's functions}
// (name unconfirmed)
H3_REPLACE_INT(821FA630, group_sound_tell_begin, {
    return AskOwner(ctx, base, Load32(ctx.r6.u32 + 44), 4).value_or(ctx.r3.u32);
})

// Tells the owner of a sound's group something, if they want to know: that it ends.
//   In:  r3 for the owner; r4 the group {.., +44 the owner's functions}
// (name unconfirmed)
H3_REPLACE_INT(821FA658, group_sound_tell_end, {
    return AskOwner(ctx, base, Load32(ctx.r4.u32 + 44), 8).value_or(ctx.r3.u32);
})

// Asks the owner of a sound's group to change how it is played.
//   In:  r3 and r4 for the owner; r5 the group {.., +44 the owner's functions}; r6 .. what they can change
//   Out: r3 = 1 if they did
// (name unconfirmed)
H3_REPLACE_INT(821FA680, group_sound_ask_levels, {
    return AskOwner(ctx, base, Load32(ctx.r5.u32 + 44), 12).value_or(0);
})

// Tells the owner of a sound that it stops, and ends its group.
//   In:  r3 for the owner; r4 the sound; r5 why it stops
// (name unconfirmed)
H3_REPLACE_INT(821FA6B0, group_sound_stop, {
    enum : uint32_t { kIsReplaced = 2, kGoesOn = 10 };
    constexpr uint32_t kWasStopped = 2;  // a bit of the group
    const uint32_t why = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if (why == kGoesOn)
        return ctx.r3.u32;
    const uint32_t sound = Element(Load32(kPlayedSounds), ctx.r4.u32, kSoundBytes), group = SoundGroup(Load32(sound + 140));
    AskOwner(ctx, base, Load32(sound + 144), 16);
    const uint32_t bits = Load16(group + 4);
    Store16(group + 4, why != kIsReplaced ? bits | kWasStopped : bits & ~kWasStopped);
    return Call(ctx, base, sound_group_end, Load32(sound + 140));
})

// Finds out how well sounds from other rooms are heard at an ear: through each opening of the ear's room, depending on how far that is
// open; and then what walls take away from each sound.
//   In:  r3 the level's rooms {the map of them, .., +8 for each part of the level its first number}; r4 the ear {its place, .., +16 the
//        part and the room}; r5 the sounds {how many, +4 80 bytes each}
// (name unconfirmed)
H3_REPLACE_INT(821FB3D0, ear_find_sounds_in_rooms, {
    constexpr uint32_t kMostRooms = 1024, kSourceBytes = 80, kNowhere = 0xFF;  // slot: how far each opening is open
    const uint32_t rooms = ctx.r3.u32, ear = ctx.r4.u32, sources = ctx.r5.u32;
    h3::native::cseries::ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4224);
    const uint32_t heard = frame.Address(32);  // for each room how well it is heard, 0 to 1
    const uint32_t map = Load32(rooms);
    if (map == 0 || Load8(ear + 16) == kNowhere)
        return ctx.r3.u32;
    for (uint32_t i = 0; i < kMostRooms; ++i)
        Store32(heard + i * 4, 0);
    const auto EarRoom = [&] {
        const uint32_t numbers = Load32(rooms + uint32_t(Byte(ear + 16) + 1) * 8);
        return Short(numbers + Load8(ear + 17) * 2);
    };
    // The map {how many openings, +4 how many rooms, .., +20 two lists of rooms for each opening: those on both sides, .., +32 for each
    // room a list of its openings, .., +64 how many parts have openings, +68 {the first one, how many}}
    const int32_t openings = int32_t(Load32(map));
    const uint32_t own = openings > 0 ? Load32(map + 32) + uint32_t((openings + 31) >> 5) * uint32_t(EarRoom()) * 4 : 0;
    for (int32_t opening = 0; opening < openings; ++opening)
    {
        if (!BitInList(own, uint32_t(opening)))
            continue;
        // In which part of the level is it, and which number has it there?
        const uint32_t part = Load32(rooms);
        uint32_t which = kNone, number = kNone;
        for (int32_t i = 0; i < int32_t(Load32(part + 64)); ++i)
        {
            const uint32_t range = Load32(part + 68) + uint32_t(i) * 8;
            const int32_t inside = opening - int32_t(Load32(range));
            if (inside >= 0 && uint32_t(inside) < Load32(range + 4))
            {
                which = uint32_t(i);
                number = uint32_t(inside);
            }
        }
        if (which == kNone)
            continue;
        // On which side is the ear? What lies on the other one is heard
        const int32_t room = EarRoom();
        const uint32_t words = uint32_t(int32_t(Load32(part + 4) + 31) >> 5);
        const uint32_t oneSide = Load32(part + 20) + uint32_t(opening) * 2 * words * 4, otherSide = oneSide + words * 4;
        uint32_t beyond = 0;
        if (BitInList(oneSide, uint32_t(room)))
            beyond = otherSide;
        else
        {
            if (!BitInList(otherSide, uint32_t(room)))
                continue;
            beyond = oneSide;
        }
        ctx.f1.f64 = Real(kZero);
        const uint32_t state = Call(ctx, base, zone_set_portal_map_offset, which, number);
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, real_dequantize, uint32_t(Load16(TlsSlot(ctx, tls::kGameSound) + (state + 28) * 2)), 0u, 0u, 16u, 0u);
        const double open = ctx.f1.f64;
        const int32_t roomCount = int32_t(Call(ctx, base, reference_get_second, rooms));
        for (int32_t i = 0; i < roomCount; ++i)
        {
            if (i == room || !BitInList(beyond, uint32_t(i)))
                continue;
            const uint32_t at = heard + uint32_t(i) * 4;
            if (!(Real(at) > open))
                StoreFloat(at, open);
        }
    }
    // Walls, for the sounds of the ear's own object
    const int32_t count = int32_t(Load32(sources));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t source = sources + 4 + uint32_t(i) * kSourceBytes;
        if (Load32(source) == Load32(ear))
            Call(ctx, base, sound_find_walls, rooms, heard, ear, source);
    }
    return ctx.r3.u32;
})

// Plays a sound at an object, if a player can hear it there.
//   In:  r3 what: what to play: {an effect, +4 the sound, +8 how loud, +12 a number}
//        r4 the object
//        r5 the bone
//        r6 place: the place there
//        r7 direction: the direction there
//   Out: r3 = the sound that plays, or -1
// (name unconfirmed)
H3_REPLACE_INT(821FC848, object_play_sound, {
    constexpr uint32_t kFunctions = 0x82035FAC, kFunctionsBytes = 32;  // two lists of functions for the owner
    const uint32_t what = ctx.r3.u32, object = ctx.r4.u32, bone = ctx.r5.u32, place = ctx.r6.u32, direction = ctx.r7.u32;
    GuestFrame frame(ctx, base, 240);
    const uint32_t usersAt = frame.Address(0), description = frame.Address(16), source = frame.Address(128);
    Store8(source + 1, 0);
    Store32(description + 96, 0);
    Store8(usersAt, 1);
    // Whose object is it?
    Call(ctx, base, player_controller_claim, object, usersAt, 0u);
    const uint32_t sound = Load32(what + 4);
    Call(ctx, base, sound_source_initialize, sound, object, bone, place, direction, source);
    const uint32_t users = Load8(usersAt);
    StoreFloat(description + 4, Real(what + 8));
    Store8(description + 2, 0);
    Store32(description + 92, Load32(what + 12));
    Store16(description, 0);
    Store32(description + 8, 0);
    Store32(description + 52, kNone);
    Store8(description + 3, users << 4 | (users & 0xF));
    if (!True(Call(ctx, base, object_sound_find_place, object, sound, source, description)))
        return kNone;
    // The sound stays with the object, and moves with it
    Store32(description + 80, object);
    Store32(description + 88, source);
    Store32(description + 76, Call(ctx, base, sound_effect_find, Load32(what)));
    const uint32_t played = Load32(what + 4);
    const bool usesOwn = True(Call(ctx, base, sound_flag_5_applies_to_object, played, object));
    Store32(description + 84, usesOwn ? kFunctions + kFunctionsBytes : kFunctions);
    return Call(ctx, base, sound_begin, played, description);
})

// Updates what surrounds each player's ear: the background sounds of the room, its echo, and the sounds for diving into something else
// and coming out of it.
//   In:  f1 how much time has passed
// (name unconfirmed)
H3_REPLACE_INT(821FEF30, sounds_update_surroundings, {
    // An ear {.., +4 the part of the level, +5 the room, .., +10 1 if it is used, +11 in what it is, +12 the place .., +52 its middle}
    constexpr uint32_t kEars = 172, kEarBytes = 80, kEchoState = 492, kEchoBytes = 60;
    constexpr uint32_t kPartInfoBytes = 108;
    constexpr uint32_t kPlaceBytes = 12;  // slot: for each player {.., +4 what plays, +8 in what the ear was}
    constexpr uint32_t kZoneBytes = 84, kEntryBytes = 28, kMostEchoes = 2, kFar = 2;
    constexpr uint32_t kDiveLoudness = 0x82000994, kFullTurn = 0x820249C8, kLongFade = 0x820242D8;
    const double time = ctx.f1.f64, zero = Real(kZero), one = Real(kOne);
    GuestFrame frame(ctx, base, 624);
    const uint32_t foundAt = frame.Address(16), openings = frame.Address(24), entry = frame.Address(48), circle = frame.Address(80);
    const uint32_t zones = frame.Address(96), zoneRooms = frame.Address(104), middle = frame.Address(112), echoes = frame.Address(144);
    const uint32_t oldSound = frame.Address(208), newSound = frame.Address(320);
    const auto Surroundings = [&](uint32_t kind) { return Call(ctx, base, sound_global_propagation_get, kind); };
    for (uint32_t player = 0; player < kMostLocalPlayers; ++player)
    {
        if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kLocalPlayers + player * 4) == kNone)
            continue;
        const uint32_t ear = Load32(kSoundSystem) + kEars + player * kEarBytes;
        const uint32_t part = uint32_t(Byte(ear + 4));
        // Rooms only count for the first player: there is only one echo
        if (player == Call(ctx, base, user_first_with_player) && Load8(ear + 10) != 0 && part <= 15
            && (Load32(kActiveParts) >> part & 1) != 0)
        {
            const uint32_t room = Load8(ear + 5), info = Load32(Load32(kScenario) + 24) + part * kPartInfoBytes;
            const uint32_t partTag = TagData(Load32(info + 12)), place = ear + 12, where = ear + 4;
            Copy(middle, ear + 52, 12);
            const uint32_t inWhat = Surroundings(Load8(ear + 11));
            ctx.f1.f64 = time;
            Call(ctx, base, background_sounds_update, where, player, place, kNone, inWhat);

            // Which echoes are near {which zone, which opening, which room}
            const uint32_t carrier = CarrierOf(ctx, Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kLocalUnits + player * 4));
            Store32(frame.Address(12), foundAt);
            Store32(frame.Address(4), zoneRooms);
            ctx.f1.f64 = Real(kLargest);
            Call(ctx, base, structure_get_room_effects, Load32(kScenarioTagNumber), where, place, carrier, 0u, zones, 0u, openings);
            int32_t found = int32_t(Load32(foundAt));
            if (found < int32_t(kMostEchoes))
            {
                for (const uint32_t list : {zoneRooms, openings, zones})
                {
                    for (int32_t i = found; i < int32_t(kMostEchoes); ++i)
                        Store32(list + uint32_t(i) * 4, kNone);
                }
                found = int32_t(kMostEchoes);
                Store32(foundAt, kMostEchoes);
            }
            if (Load32(openings) == kNone)
                Store32(openings, Load32(openings + 4));

            // {how long it takes, +4 how loud, +8 which echo, +12 the direction and how wide, 4 fractions}
            const uint32_t countAt = echoes + kMostEchoes * kEntryBytes;
            Store32(countAt, 0);
            const uint32_t dived = Surroundings(Load8(ear + 11));
            if (dived != 0 && Load32(dived + 12) != kNone)
            {
                // Under water: its own echo from everywhere
                Store32(entry + 8, Load32(dived + 12));
                StoreFloat(entry, Real(kDiveLoudness));
                StoreFloat(entry + 4, one);
                StoreFloat(entry + 12, zero);
                StoreFloat(entry + 16, Real(kFullTurn));
                StoreFloat(entry + 20, one);
                StoreFloat(entry + 24, zero);
                Store32(countAt, 1);
                Copy(echoes, entry, kEntryBytes);
            }
            for (int32_t i = 0; i < found && Load32(countAt) != kFar; ++i)
            {
                const uint32_t zone = Load32(zones + uint32_t(i) * 4);
                const uint32_t zoneOffset = zone * kZoneBytes, tags = Load32(partTag + 268);
                const uint32_t echo = zone != kNone && tags + zoneOffset != 0 ? Load32(tags + zoneOffset + 16) : kNone;
                double fade = Real(kLongFade);
                if (zone != kNone)
                {
                    const double speed = Real(Load32(Load32(kScenario) + 1228) + zoneOffset + 24);
                    if (!(std::fabs(speed) < Real(kAlmostNothing)))
                        fade = Single(one / speed);
                }
                StoreFloat(entry, fade);
                Store32(entry + 8, echo);
                StoreFloat(entry + 4, one);
                if (zone == kNone)
                {
                    StoreFloat(circle, zero);
                    StoreFloat(circle + 4, Real(kFullTurn));
                    StoreFloat(circle + 8, zero);
                    StoreFloat(circle + 12, zero);
                }
                else
                {
                    // From where it is heard: through the opening, or from all around
                    const bool isHere = Load32(zoneRooms + uint32_t(i) * 4) == room;
                    ctx.f1.f64 = Real(Load32(Load32(kScenario) + 1228) + zoneOffset + 20);
                    const uint32_t opening = Load32(openings + uint32_t(i) * 4);
                    Call(ctx, base, circle_part_behind_disc, ear, middle, partTag, room, opening, 0u, isHere ? 1u : 0u, circle);
                }
                const uint32_t number = Load32(countAt);
                Store32(countAt, number + 1);
                Copy(entry + 12, circle, 16);
                Copy(echoes + number * kEntryBytes, entry, kEntryBytes);
            }
            Call(ctx, base, memory_copy, Load32(kSoundSystem) + kEchoState, echoes, kEchoBytes);
        }

        // A sound that belonged to a place stops; no new one ever begins here
        const uint32_t sounds = TlsSlot(ctx, tls::kGameSound) + player * kPlaceBytes, before = Load32(sounds + 4);
        if (before != kNone)
        {
            const uint32_t ending = Load32(TagData(before) + 128);
            if (ending != kNone)
            {
                ctx.f1.f64 = one;
                Call(ctx, base, sound_play_without_place, ending);
            }
            Store32(sounds + 4, kNone);
        }
        // Out of one thing and into another: water, air
        const uint32_t was = Load8(sounds + 8), is = Load8(ear + 11);
        ctx.r3.u64 = is;  // what the original leaves there
        if (was == is)
            continue;
        const uint32_t now = Surroundings(is), last = Surroundings(was);
        if (last != 0)
        {
            DescribePlainSound(oldSound);
            Call(ctx, base, sound_begin, Load32(last + 68), oldSound);
        }
        if (now != 0)
        {
            DescribePlainSound(newSound);
            Call(ctx, base, sound_begin, Load32(now + 52), newSound);
        }
        Store8(sounds + 8, Load8(ear + 11));
    }
    return ctx.r3.u32;
})

// Moves the mouth of a character while one of its sounds plays.
//   In:  r3 the character, or -1; f1 how loud; r5 the sound; r6 which of its recordings; r7 where in the recording it is, or 0
// (name unconfirmed)
H3_REPLACE_INT(821FFC90, sound_move_mouth, {
    constexpr uint32_t kUnitTypes = 0x1003, kRecordingBytes = 12;
    const uint32_t object = ctx.r3.u32, sound = ctx.r5.u32, which = ctx.r6.u32, at = ctx.r7.u32;
    const double loudness = ctx.f1.f64;
    GuestFrame frame(ctx, base, 32);
    if (object == kNone || at == 0 || Call(ctx, base, object_try_and_get_and_verify_type, object, kUnitTypes) == 0)
        return ctx.r3.u32;
    // How far into the recording, in pieces of 16 bytes
    const uint32_t tags = Load32(kSoundTags);
    const uint32_t recording = Load32(tags + 64) + (uint32_t(Short(TagData(sound) + 6)) + which) * kRecordingBytes;
    const uint32_t begin = uint32_t(int32_t(Load32(recording + 8) << 12) >> 12) << 4;
    const uint32_t piece = uint32_t(int32_t(at - begin - Load32(tags + 76)) >> 4);
    ctx.f1.f64 = loudness;
    return Call(ctx, base, sound_speaker_animate, object, sound, which, piece);
})

// Do two sounds belong to the same group?
//   In:  r4 and r6 the sounds {.., +36 the group, or -1}
//   Out: r3 = 1 if yes
// (name unconfirmed)
H3_REPLACE_INT(822001C8, sounds_have_same_group, {
    const uint32_t one = Load32(ctx.r4.u32 + 36);
    if (one == kNone)
        return 0;
    const uint32_t other = Load32(ctx.r6.u32 + 36);
    return other != kNone && one == other ? 1 : 0;
})

// Does a camera move freely, or does it follow nobody?
//   In:  r3: the director: {.., +4 the camera, with functions of its own}
//   Out: r3 = 1 if yes
// (name unconfirmed)
H3_REPLACE_INT(82201588, director_camera_is_free, {
    enum : uint32_t { kFlying = 2, kFollowing = 7, kScripted = 6 };
    const uint32_t camera = ctx.r3.u32 + 4;
    GuestFrame frame(ctx, base, 32);
    const auto Ask = [&](uint32_t which) { return CallMethod(ctx, base, camera, which); };
    const uint32_t kind = Ask(0);
    if (kind == kFlying || kind == kScripted)
        return 1;
    // One that follows somebody is only free as long as there is nobody
    return kind == kFollowing && Ask(12) == kNone ? 1 : 0;
})

// Lets somebody who only looks on choose another player with the buttons, and moves the camera there.
//   In:  r3 the director: {.., +4 the camera: {.., +8 bits, +12 how it moves}, .., +320 which user, +324 which player is seen}
//   Out: r3 = 1 if another player is seen now
// (name unconfirmed)
H3_REPLACE_INT(82201C60, director_choose_player, {
    constexpr uint32_t kNextButton = 36, kLastButton = 24, kUserBytes = 256;
    constexpr uint32_t kPlayerBytes = 880, kJumps = 5, kWasMoved = 1;
    const uint32_t director = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t user = Load32(director + 320), controller = Call(ctx, base, signed_in_user_find, user);
    if (controller == kNone)
        return 0;
    uint32_t player = Load32(director + 324), ownPlayer = kNone;
    const auto IsFilm = [&] { return True(Call(ctx, base, game_is_playback)); };
    if (!IsFilm() && user != kNone)
        ownPlayer = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 1) * 4);
    if (!True(Call(ctx, base, controller_is_taken, controller)))
    {
        // Is one of the two buttons pressed just now?
        const uint32_t buttons = kButtons + controller * kUserBytes;
        const uint32_t onlyOwnTeam = IsFilm() ? 0 : 1;
        const auto IsPressed = [&](uint32_t button) { return (Call(ctx, base, latched_value_get_byte, buttons + button) & 0xFF) == 1; };
        const uint32_t step = IsPressed(kLastButton) ? kNone : IsPressed(kNextButton) ? 1 : 0;
        if (step != 0)
        {
            player = Call(ctx, base, director_find_next_player, kNone, player, ownPlayer, step, onlyOwnTeam, 0u, 1u, 0u);
            Call(ctx, base, director_show_watching_screen, director);
        }
    }
    if (player == kNone || player == Load32(director + 324))
        return 0;
    // {.., +40 their unit, +44 the last one that they had}
    const uint32_t data = TlsElement(ctx, kPlayers, player, kPlayerBytes);
    const uint32_t unit = Load32(data + 40) != kNone ? Load32(data + 40) : Load32(data + 44);
    Call(ctx, base, observer_set_player, director, player);
    // Go there at once, without a flight through the level
    if (unit != kNone)
    {
        const uint32_t camera = director + 4;
        CallMethod(ctx, base, camera, 16, CarrierOf(ctx, unit));
        Store32(camera + 12, kJumps);
        Store32(camera + 8, Load32(camera + 8) | kWasMoved);
    }
    // Who waits for a new life comes back near the player that they look at
    if (ownPlayer != kNone && player != ownPlayer && Load32(data + 40) != kNone)
        Call(ctx, base, player_request_respawn_at, ownPlayer, player);
    return 1;
})
