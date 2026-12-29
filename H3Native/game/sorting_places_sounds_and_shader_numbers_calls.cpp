// Functions that sort a list, go through the objects of a multiplayer game, choose where an AI character stands, end sounds, and hand
// numbers for particles and pictures to the graphics chip.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <cstdint>
#include <utility>

H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820CCF60, actor_wish_get_goal);
H3_GAME_FUNCTION(820EAA18, function_interpolate_linear);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(820FAA18, sound_data_request);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(8211EA28, firing_position_record_initialize);
H3_GAME_FUNCTION(8211EBA8, actor_set_destination);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(8214AC58, particles_apply_physics);
H3_GAME_FUNCTION(8214AEE0, particles_bounce);
H3_GAME_FUNCTION(8214D8E0, shader_set_numbers);
H3_GAME_FUNCTION(82151EF0, device_set_view_part);
H3_GAME_FUNCTION(82155D58, line_get_plane);
H3_GAME_FUNCTION(82155DF8, polygon_cut_by_line);
H3_GAME_FUNCTION(82172FA8, material_number_get_value);
H3_GAME_FUNCTION(821F7BB0, counted_datum_release);
H3_GAME_FUNCTION(82233D30, effect_start_at_hit);
H3_GAME_FUNCTION(82313FD0, particles_apply_swarm);
H3_GAME_FUNCTION(823145A8, particles_apply_wind);
H3_GAME_FUNCTION(82515290, actor_wish_go_to_cover);
H3_GAME_FUNCTION(82515F70, actor_stay_here);
H3_GAME_FUNCTION(82562330, actor_recent_value_add);
H3_GAME_FUNCTION(82562508, actor_take_firing_position);
H3_GAME_FUNCTION(8256A6B8, firing_point_direction_get);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Gives the next object that has a job in a multiplayer game, such as a place where players appear, a teleporter or a hill.
//   In:  r3 cursor {.., +12 what it has to be, one bit each, 0 for all, .., +20 the object}. All of the bits have to fit
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(82111810, multiplayer_object_iterator_next, {
    // What an object is for in a multiplayer game {(2 bytes) settings, +2 (byte) kind}
    constexpr uint32_t kGrenadeOrSo = 2, kTeleporter = 9, kTeleporterIn = 10, kTeleporterOut = 11, kStart = 12;
    constexpr uint32_t kFirstStart = 2, kSpecial = 256;  // settings
    const uint32_t cursor = ctx.r3.u32;
    for (;;)
    {
        // Go through all objects of the kinds that are wanted
        const uint32_t found = Call(ctx, base, object_iterator_next, cursor);
        if (!True(found))
            return found;
        const uint32_t wanted = Load32(cursor + 12);
        if (wanted == 0)
            return found;
        const uint32_t object = Call(ctx, base, object_try_and_get_and_verify_type, Load32(cursor + 20), kNone);
        const int32_t offset = object != 0 ? Short(object + 340) : -1;
        if (offset == -1 || object + uint32_t(offset) == 0)
            continue;
        const uint32_t data = object + uint32_t(offset), kind = Load8(data + 2), settings = Load16(data);

        bool fits = (wanted & 1) == 0 || kind == 0;
        if ((wanted & 4) != 0)
            fits = fits && kind == kStart && (settings & kFirstStart) != 0;
        if ((wanted & 2) != 0)
            fits = fits && kind == kStart && (settings & kFirstStart) == 0;
        if ((wanted & 8) != 0)
            fits = fits && kind == 13;
        // A teleporter that goes both ways always fits. The others have a bit each
        if ((wanted & 0x70) != 0)
            fits = fits
                && (kind == kTeleporter || (kind == kTeleporterIn && (wanted & 0x20) != 0)
                    || (kind == kTeleporterOut && (wanted & 0x10) != 0));
        // Bits 7 to 16 are the kinds 14 to 23
        for (uint32_t bit = 7; bit <= 16; ++bit)
            if ((wanted >> bit & 1) != 0)
                fits = fits && kind == bit + 7;
        if ((wanted & 0x20000) != 0)
            fits = fits && (kind == kGrenadeOrSo || kind == kGrenadeOrSo + 1);
        if ((wanted & 0x40000) != 0)
            fits = fits && (settings & kSpecial) != 0;
        if (fits)
            return 1;
    }
})

// Sorts a list of 4-byte values. It splits the list in two around its middle value again and again; short pieces are sorted by moving the
// largest one to the end.
//   In:  r3 the list; r4 how many; r5 a function that tells whether its first value has to come after its second one; r6 passed on to it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82115A00, sort_values, {
    constexpr uint32_t kShort = 8, kMostPieces = 32;
    uint32_t low = ctx.r3.u32, high = low + ctx.r4.u32 * 4 - 4;
    const uint32_t function = ctx.r5.u32, data = ctx.r6.u32;
    uint32_t result = low;
    GuestFrame frame(ctx, base, 336);
    // Asks the caller's function about two entries of the list
    const auto ComesAfter = [&](uint32_t firstAt, uint32_t secondAt) {
        result = CallIndirect(ctx, base, function, Load32(firstAt), Load32(secondAt), data);
        return True(result);
    };
    const auto Swap = [&](uint32_t oneAt, uint32_t otherAt) {
        const uint32_t one = Load32(oneAt), other = Load32(otherAt);
        Store32(oneAt, other);
        Store32(otherAt, one);
    };
    // The pieces that still have to be sorted, from low to high
    std::pair<uint32_t, uint32_t> waiting[kMostPieces];
    uint32_t waitingCount = 0;
    const auto NextPiece = [&] {
        if (waitingCount == 0)
            return false;
        --waitingCount;
        low = waiting[waitingCount].first;
        high = waiting[waitingCount].second;
        return true;
    };
    for (;;)
    {
        const uint32_t count = uint32_t(int32_t(high - low) >> 2) + 1;
        // A short piece: find the largest one, put it at the end, and make the piece one shorter
        if (count <= kShort)
        {
            for (; high > low; high -= 4)
            {
                uint32_t largest = low;
                for (uint32_t at = low + 4; at <= high; at += 4)
                    if (ComesAfter(at, largest))
                        largest = at;
                Swap(largest, high);
            }
            if (!NextPiece())
                return result;
            continue;
        }

        // The middle value goes to the front. Then those that come after it go to the right side and the others to the left
        Swap(low, low + count / 2 * 4);
        uint32_t left = low, right = high + 4;
        for (;;)
        {
            // From the left: the next one that belongs to the right side. From the right: the next one that belongs to the left side
            do
                left += 4;
            while (left <= high && !ComesAfter(left, low));
            do
                right -= 4;
            while (right > low && !ComesAfter(low, right));
            if (right < left)
                break;
            Swap(left, right);
        }
        // The middle value goes between the two sides; it is at its final place now
        Swap(low, right);

        // Go on with the shorter side; the longer one waits
        const int32_t leftSize = int32_t((right - low - 4) & ~3u), rightSize = int32_t((high - left) & ~3u);
        const bool hasLeft = low + 4 < right, hasRight = left < high;
        // (a side with one entry or none is finished)
        if (leftSize >= rightSize)
        {
            if (hasLeft)
                waiting[waitingCount++] = { low, right - 4 };
            if (hasRight)
                low = left;
            else if (!NextPiece())
                return result;
        }
        else
        {
            if (hasRight)
                waiting[waitingCount++] = { left, high };
            if (hasLeft)
                high = right - 4;
            else if (!NextPiece())
                return result;
        }
    }
})

// Lets an AI character take a place to stand at (a firing position). The place that it had is remembered as one that it had lately, and it
// is worked out where the character aims from there.
//   In:  r3 the actor; r4 the place, or the number that means none; r5 what it wants to aim at {.., +102 (2 bytes) from which side it
//        leans out, 0 for none, +104 (byte), +108 where it stands then (16 bytes), +124 direction}, or 0; r6 an actor that has to give up
//        its place, or -1; r7 passed on, and whether it is 0 is noted when the place is new; r8 (byte) also work out the way to it
//   Out: r3 = the place that it has now
// (name unconfirmed)
H3_REPLACE_INT(8211E740, actor_set_firing_position, {
    constexpr uint32_t kNoPlace = 0x8272D274;  // where the number is that means no place
    constexpr uint32_t kActorPlace = 1488, kGoalSize = 104;
    const uint32_t actor = ctx.r3.u32, place = ctx.r4.u32, aim = ctx.r5.u32, other = ctx.r6.u32, setting = ctx.r7.u32;
    const bool isWayWanted = True(ctx.r8.u32);
    const uint32_t data = Actor(ctx, actor);
    // No place: it stays where it is
    if (place == Load32(kNoPlace))
    {
        Call(ctx, base, actor_stay_here, actor);
        Call(ctx, base, actor_take_firing_position, actor, Load32(kNoPlace));
        return Load32(data + kActorPlace);
    }
    GuestFrame frame(ctx, base, 256);
    const uint32_t direction = frame.Address(0), goal = frame.Address(16), stand = frame.Address(128);
    const uint32_t before = Load32(data + kActorPlace);
    // Remember the place that it had
    if (before != Load32(kNoPlace) && before != place)
        Call(ctx, base, actor_recent_value_add, actor, before, 1u);
    if (other != kNone && Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kActors), other) != 0)
    {
        Call(ctx, base, actor_stay_here, other);
        Call(ctx, base, actor_take_firing_position, other, Load32(kNoPlace));
    }
    // Take the new one
    if (Load32(data + kActorPlace) != place)
    {
        Call(ctx, base, actor_take_firing_position, actor, place);
        Store8(data + 1444, setting == 0 ? 1 : 0);
    }
    if (!isWayWanted)
        return Load32(data + kActorPlace);

    uint32_t succeeded = 0;
    if (const uint32_t position = Call(ctx, base, firing_position_get, place); position != 0)
    {
        for (uint32_t k = 0; k < kGoalSize; k += 8)
            Store64(goal + k, 0);
        succeeded = Call(ctx, base, firing_position_record_initialize, goal, place);
        if (True(succeeded) && aim != 0 && Load16(aim + 102) != 0)
        {
            // It leans out from behind something. Remember where it stands while it does
            if (True(Call(ctx, base, actor_wish_go_to_cover, goal, actor, aim + 108, aim + 124, uint32_t(Load16(aim + 102)),
                uint32_t(Load8(aim + 104)))))
            {
                Copy(data + 1492, aim + 108, 16);
                Store8(data + 1508, 1);
            }
        }
        else if ((Load16(position + 16) & 0x20) != 0)
        {
            // A place that has a direction, for characters that know how to use one
            const uint32_t style = Call(ctx, base, character_get_movement_properties, Load32(data + 92));
            if (style != 0 && (Load32(style) & 0x200) != 0 && True(Call(ctx, base, firing_point_direction_get, position, direction))
                && Load16(goal) != 0)
            {
                Store32(goal + 56, 0);
                if (True(Call(ctx, base, actor_wish_get_goal, goal, actor, stand, 0u)))
                {
                    Store32(goal + 56, 3);
                    Store8(goal + 60, 1);
                    Copy(goal + 68, stand, 16);
                    Store32(goal + 84, 5);
                    Store16(goal + 2, Load16(goal + 2) | 8);
                    Copy(goal + 88, direction, 12);
                }
            }
        }
        // Is there a way to it? If not it gives the place up again
        if (True(succeeded))
            succeeded = Call(ctx, base, actor_set_destination, actor, goal, setting);
    }
    if (!True(succeeded))
        Call(ctx, base, actor_take_firing_position, actor, Load32(kNoPlace));
    return Load32(data + kActorPlace);
})

// Starts up to three effects a little in front of a place, such as those of something that is hit.
//   In:  r3 {.., +12 three effects, -1 for none}; r4 the place; r5 passed on; r6 the direction; r7 and r8 passed on
//   Out: r3 = 1 when at least one was started, else 0
// (name unconfirmed)
H3_REPLACE_INT(82122888, effects_start_three_at_place, {
    constexpr uint32_t kGap = 0x820334A8;  // 0.01; slot: may effects be started now?
    const uint32_t effects = ctx.r3.u32 + 12, place = ctx.r4.u32, way = ctx.r5.u32, direction = ctx.r6.u32;
    const uint32_t first = ctx.r7.u32, second = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t effectAt = frame.Address(0), start = frame.Address(8);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // The place, moved a little in that direction, so that the effect isn't inside of a wall
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(start + k, Single(Real(direction + k) * Real(kGap) + Real(place + k)));
    }
    uint32_t wasStarted = 0;
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t effect = Load32(effects + i * 4);
        // (there may be fewer than three)
        if (effect == kNone || TlsSlot(ctx, tls::kSharedState) == 0)
            continue;
        Store32(effectAt, effect);
        Call(ctx, base, effect_start_at_hit, effect, start, way, direction, 0u, 0u, second, first);
        wasStarted = 1;
    }
    return wasStarted;
})

// Is a part of the display shown at all? The scripts' commands "chud_show" and so on switch them, for example for a film scene.
//   In:  r3 {(byte) all, then (bytes) +1 the weapon's numbers, +2 crosshair, +3 shield, +4 grenades, +5 messages, +6 motion sensor, +7 spike
//          grenades, +8 fire grenades}; r4 (2 bytes) which, 1 to 8. Any other number asks only about the first byte
//   Out: r3 = not 0 when it is on
// (name unconfirmed)
H3_REPLACE_INT(8212F520, chud_part_is_shown, {
    const uint32_t switches = ctx.r3.u32, all = Load8(switches);
    const int32_t which = int16_t(ctx.r4.u32);
    if (which < 1 || which > 8)
        return all;
    return all != 0 && Load8(switches + uint32_t(which)) != 0 ? 1u : 0u;
})

// Ends a sound: tells its owner, lets go of what it shares with others, and deletes it. While sounds are stopped it is only marked.
//   In:  r3 the sound; r4 (byte) why, which is noted when it is only marked
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8213B1A8, sound_end, {
    constexpr uint32_t kSoundSize = 192, kSharedSize = 28, kEndLater = 2048;
    const uint32_t handle = ctx.r3.u32, why = ctx.r4.u32, sounds = Load32(kPlayedSounds), sound = Element(sounds, handle, kSoundSize);
    GuestFrame frame(ctx, base, 32);
    if (Load32(kSoundsAreStopped) != 0 || Load8(Load32(kSoundSystem) + 156) != 0)
    {
        Store16(sound + 4, Load16(sound + 4) | kEndLater);
        Store8(sound + 179, why);
        return sounds;
    }
    // The owner has a list of functions; the one at +16 wants to know of the end
    if (const uint32_t owner = Load32(sound + 20); owner != 0 && Load32(owner + 16) != 0)
        CallIndirect(ctx, base, Load32(owner + 16), Load32(sound + 16), handle);

    const uint32_t now = Element(Load32(kPlayedSounds), handle, kSoundSize);
    if (const uint32_t shared = Load32(now + 172); shared != kNone)
    {
        const uint32_t entry = Element(Load32(kSoundImpulses), shared, kSharedSize);
        if (Load8(now + 3) == 255 && Load32(entry + 4) != kNone)
        {
            // The upper six bits count how many play it. Bit 0 goes too
            const uint32_t bits = Load8(entry + 3);
            Store8(entry + 3, ((bits >> 2) - 1) << 2 | (bits & 2));
        }
        Call(ctx, base, counted_datum_release, Load32(now + 172));
    }
    return Call(ctx, base, datum_delete, Load32(kPlayedSounds), handle);
})

// Gives a voice that plays sounds one more piece of sound to play; two at most wait at a time.
//   In:  r3 the voice {(2 bytes) the upper 4 bits: its state, 3 bits from bit 6 on: how many pieces wait, +2 (2 bytes) settings, +4 the
//        pieces}; r4 the piece {.., +4 bit 31: with a certain setting, ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8213D6D0, voice_add_sound_piece, {
    constexpr uint32_t kFirstState = 2, kPlays = 4, kPlaysOn = 5, kSetting = 256, kMost = 2;
    const uint32_t voice = ctx.r3.u32, piece = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const auto State = [&] { return uint32_t(Load16(voice)) >> 12; };
    const auto SetState = [&](uint32_t state) { Store16(voice, (Load16(voice) & 0xFFF) | state << 12); };
    // How many wait: a number of 3 bits with a sign
    const auto Waiting = [&] { return int32_t(uint32_t(Load16(voice)) << 23) >> 29; };

    const uint32_t state = State();
    if (state == kFirstState)
    {
        const uint32_t settings = Load16(voice + 2);
        Store16(voice + 2, Load32(piece + 4) >> 31 != 0 ? settings | kSetting : settings & ~kSetting);
    }
    // It plays now, or goes on to play
    switch (state)
    {
    case 2:
    case 3:
        SetState(kPlays);
        break;
    case 4:
        SetState(kPlaysOn);
        break;
    }

    if (Waiting() >= int32_t(kMost))
        return voice;
    // Get the sound ready, and let it wait behind the others
    const uint32_t result = Call(ctx, base, sound_data_request, kNone, piece, 2u);
    Store32(voice + uint32_t(Waiting() + 1) * 4, piece);
    Store16(voice, (Load16(voice) & ~0x1C0u) | (uint32_t(Waiting() + 1) & 7) << 6);
    return result;
})

// Moves all particles of an emitter, by everything that works on them: weight and air, walls, and two more.
//   In:  r3 its settings {.., +16 a number that is passed on, +20 how many things work on them, +24 those {(2 bytes) kind, ..}, 24 bytes
//        each}; r4, r5 and r6 passed on; f1 how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214AB60, particles_apply_movers, {
    constexpr uint32_t kMoverSize = 24;
    const uint32_t settings = ctx.r3.u32, fourth = ctx.r4.u32, fifth = ctx.r5.u32, sixth = ctx.r6.u32;
    const double seconds = ctx.f1.f64;
    // One function for each kind of mover, 0 to 3
    PPCFunc* const kMovers[] = { particles_apply_physics, particles_bounce, particles_apply_swarm, particles_apply_wind };
    GuestFrame frame(ctx, base, 64);
    uint32_t result = settings;
    for (int32_t i = 0; i < int32_t(Load32(settings + 20)); ++i)
    {
        // Each kind has its own function
        const uint32_t mover = Load32(settings + 24) + uint32_t(i) * kMoverSize, kind = Load16(mover);
        result = mover;
        // (a kind that this version doesn't know)
        if (kind > 3)
            continue;
        // Its function gets the passed time and the number from the settings, too
        ctx.f1.f64 = seconds;
        ctx.r8.u64 = Load32(settings + 16);
        result = Call(ctx, base, kMovers[kind], mover, fourth, fifth, sixth);
    }
    return result;
})

// Hands the graphics chip the numbers that a group of particles is drawn with.
//   In:  r3 what is drawn {.., +4 the group, ..}; r4 {.., +4 the shader's data}; r5 numbers that take the place of the usual ones {.., +12
//        ten of them}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214E5A0, particles_set_shader_numbers, {
    // Slots and sizes of three tables: the group is part of an emitter, and that is part of a system
    constexpr uint32_t kGroupSize = 52, kEmitterSize = 44, kSystemSize = 44;
    constexpr uint32_t kDefinitionSize = 380, kNumbers = 10;
    const uint32_t shader = ctx.r4.u32, given = ctx.r5.u32;
    const uint32_t group = TlsElement(ctx, tls::kLightVolumesSecond, Load32(ctx.r3.u32 + 4), kGroupSize);
    const uint32_t emitter = TlsElement(ctx, tls::kLightVolumes, Load32(group + 16), kEmitterSize);
    const uint32_t system = TlsElement(ctx, tls::kLightVolumeSystems, Load32(emitter + 8), kSystemSize);
    const uint32_t definition = Load32(TagOf(Load32(system + 16)) + 4) + Load32(group + 12) * kDefinitionSize;
    GuestFrame frame(ctx, base, 336);
    // The shader takes them four at a time, but uses only the first one of most fours
    const uint32_t numbers = frame.Address(16);
    const auto At = [&](uint32_t four) { return numbers + four * 16; };
    {
        ppc::FlushModeOff flushModeOff(ctx);
        StoreFloat(At(0), double(Load16(definition + 68)));
        StoreFloat(At(1), Real(definition + 72));
        StoreFloat(At(2), Real(group + 28));
        StoreFloat(At(3), Single(Real(group + 24) * Real(group + 32)));
        StoreFloat(At(4), Single(Real(kOne) / Real(group + 32)));
        StoreFloat(At(5), Real(group + 36));
        Copy(At(6), emitter + 20, 12);
        Copy(At(7), emitter + 32, 12);
        StoreFloat(At(8), Real(kZero));
        for (uint32_t k = 0; k < 144; k += 4)
            Store32(At(9) + k, 0);
        // The definition tells which of the ten can change
        for (uint32_t i = 0; i < kNumbers; ++i)
            if ((Load32(definition + 336) >> i & 1) != 0)
                StoreFloat(At(8 + i), Real(given + 12 + i * 4));
    }
    return Call(ctx, base, shader_set_numbers, shader, Load32(shader + 4) + 24, numbers);
})

// Tells the graphics chip which part of the picture to draw into, given as whole pixels.
//   In:  r3 {top, left, bottom, right}, 2 bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82151DF0, render_set_view_part, {
    constexpr uint32_t kShift = 0x828C4688;  // {x, y}: how far every picture is moved
    const uint32_t edges = ctx.r3.u32;
    const int32_t top = Short(edges), left = Short(edges + 2), bottom = Short(edges + 4), right = Short(edges + 6);
    GuestFrame frame(ctx, base, 80);
    // {left, top, width, height, nearest, furthest, and a number that nobody uses}
    const uint32_t part = frame.Address(32);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // The original treats a number below zero as a very large one
        const auto Number = [](int32_t value) { return Single(double(uint32_t(value))); };
        StoreFloat(part, Single(Number(left) + Real(kShift)));
        StoreFloat(part + 4, Single(Number(top) + Real(kShift + 4)));
        StoreFloat(part + 8, Number(right - left));
        StoreFloat(part + 12, Number(bottom - top));
        StoreFloat(part + 16, Real(kZero));
        StoreFloat(part + 20, Real(kOne));
        Store32(part + 24, 0);
    }
    return Call(ctx, base, device_set_view_part, Load32(kDevice), part);
})

// Cuts off the part of a flat shape that is outside of another one, one edge of that at a time.
//   In:  r3 (2 bytes) how many corners the other one has; r4 those corners, 2 fractions each; r5 (2 bytes) how many corners the shape has;
//        r6 those; r8 where the corners of the result go
//   Out: r3 = how many corners the result has, or -1 when there were too many
// (name unconfirmed)
H3_REPLACE_INT(82155C40, polygon_cut_by_polygon, {
    constexpr uint32_t kNarrow = 0x8202490C, kMostCorners = 128, kRoomSize = 4096;  // 0.0001: a corner so near to the edge is on it
    const uint32_t cutCorners = ctx.r4.u32, result = ctx.r8.u32;
    const int32_t cutCount = int16_t(ctx.r3.u32);
    uint32_t count = ctx.r5.u32, shape = ctx.r6.u32;
    GuestFrame frame(ctx, base, 8288);
    const uint32_t edge = frame.Address(0), rooms = frame.Address(16);
    int32_t previous = cutCount - 1;
    for (int32_t i = 0; i < cutCount && int16_t(count) > 0; ++i)
    {
        // Two rooms take turns. The last cut goes to the result right away
        const uint32_t next = i == cutCount - 1 ? result : rooms + uint32_t(i & 1) * kRoomSize;
        if (Call(ctx, base, line_get_plane, edge, cutCorners + uint32_t(i) * 8, cutCorners + uint32_t(previous) * 8) != 0)
        {
            ctx.f1.f64 = Real(kNarrow);
            count = Call(ctx, base, polygon_cut_by_line, uint32_t(int32_t(int16_t(count))), shape, edge, kMostCorners, next);
            if (int16_t(count) == -1)
                return kNone;
        }
        else  // two corners at the same place have no edge between them
            Call(ctx, base, memory_copy, next, shape, uint32_t(int32_t(int16_t(count))) * 8);
        shape = next;
        previous = i;
    }
    return count;
})

// Finds a texture of a shader, and how it is laid on the surface at the moment: how large and how far moved. Those can change with time.
//   In:  r3 the shader's data {.., +20 textures, 24 bytes each, .., +32 how they are laid, 16 bytes each, .., +96 what changes, 36 bytes
//        each, .., +116 which texture is used for what}; r4 what it is used for; r5 where to put {two sizes, two distances}, or 0; r6
//        where to put the picture's tag, or 0; r7 where to put which picture of it, or 0
//   Out: r3 = 1, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(8215FAC0, shader_get_texture, {
    constexpr uint32_t kTextureSize = 24, kChangeSize = 36;
    const uint32_t shader = ctx.r3.u32, layoutAt = ctx.r5.u32, pictureAt = ctx.r6.u32, numberAt = ctx.r7.u32;
    const int32_t which = Short(shader + (ctx.r4.u32 + 58) * 2);
    if (which == -1)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Without anything else: as large as it is, and not moved
    const uint32_t layout = frame.Address(16);
    StoreFloat(layout, Real(kOne));
    StoreFloat(layout + 4, Real(kOne));
    StoreFloat(layout + 8, Real(kZero));
    StoreFloat(layout + 12, Real(kZero));
    // Which picture it is
    const uint32_t texture = Load32(shader + 20) + uint32_t(which) * kTextureSize;
    if (pictureAt != 0)
        Store32(pictureAt, Load32(texture + 12));
    if (numberAt != 0)
        Store32(numberAt, Load16(texture + 16));

    // How it is laid on the surface, and what changes in that
    if (const uint32_t usual = Load8(texture + 21); usual != 255)
    {
        Copy(layout, Load32(shader + 32) + usual * 16, 16);
        // {6 bits: how many changes, 10 bits: the first one}
        const auto End = [&] { return (uint32_t(Load16(texture + 22)) >> 10) + (Load16(texture + 22) & 1023); };
        for (uint32_t i = Load16(texture + 22) & 1023; i < End(); ++i)
        {
            // The value of the change now
            const uint32_t change = Load32(shader + 96) + i * kChangeSize;
            Call(ctx, base, material_number_get_value, kNone, change);
            const double value = ctx.f1.f64;
            switch (Load32(change))
            {
            case 2:  // both sizes
                StoreFloat(layout + 4, value);
                StoreFloat(layout, value);
                break;
            case 3:
                StoreFloat(layout, value);
                break;
            case 4:
                StoreFloat(layout + 4, value);
                break;
            case 5:
                StoreFloat(layout + 8, value);
                break;
            case 6:
                StoreFloat(layout + 12, value);
                break;
            case 7:  // which picture. After the last one it begins again
                if (numberAt == 0 || pictureAt == 0)
                    break;
                {
                    const double count = ToReal(Load32(TagOf(Load32(pictureAt)) + 96));
                    ctx.f2.f64 = count;
                    Call(ctx, base, function_interpolate_linear, change + 16);
                    ctx.f2.f64 = count;
                    Call(ctx, base, game_fmod);
                    ctx.f1.f64 = Single(ctx.f1.f64);
                    Call(ctx, base, game_floor);
                    Store32(numberAt, ToWhole(Single(Single(ctx.f1.f64) + Real(kHalf))));
                }
                break;
            default:
                break;
            }
        }
    }
    if (layoutAt != 0)
        Copy(layoutAt, layout, 16);
    return 1;
})

// Tells how much of the picture is seen while the screen fades to black for a player.
//   In:  r3 which controller
//   Out: f1 = 0 to 1; 1 when it doesn't fade
// (name unconfirmed)
H3_REPLACE_FLOAT(82166490, controller_get_fade, {
    constexpr uint32_t kOfUsers = 0x828C4934, kOfAll = 0x828C4944;  // how black it is for each user, and at least for everybody
    constexpr uint32_t kGameRuns = 0xF820, kNoFading = 3;           // in the game's own data: (byte) is a level played; a kind of game
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const double one = Real(kOne);
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || Load8(game + kGameRuns) == 0 || Load8(game) != 0 || Load8(game + 1) == 0 || Load32(game + 16) == kNoFading)
        return one;
    const uint32_t user = Call(ctx, base, signed_in_user_find, ctx.r3.u32);
    if (user == kNone)
        return one;
    const double own = Real(kOfUsers + user * 4), all = Real(kOfAll);
    return Single(one - (own > all ? own : all));
})
