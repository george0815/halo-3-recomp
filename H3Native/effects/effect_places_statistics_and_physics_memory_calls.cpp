// Effects: where they are, which event comes next, and how they push things. Also damage on the screen, cutscenes, statistics of multiplayer
// games, variables of the script language, and the memory of physics bodies.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__KeTlsGetValue);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820AADA8, hs_thread_record_new);
H3_GAME_FUNCTION(820AAF90, script_thread_evaluate);
H3_GAME_FUNCTION(820AB278, script_thread_run);
H3_GAME_FUNCTION(820AB9C0, hs_global_get_type);
H3_GAME_FUNCTION(820D4560, hs_thread_cursor_reset);
H3_GAME_FUNCTION(820EA4F8, function_evaluate);
H3_GAME_FUNCTION(820F53B0, object_set_vector_192);
H3_GAME_FUNCTION(820F6D30, effect_new_data_initialize);
H3_GAME_FUNCTION(820F6DD8, effect_make);
H3_GAME_FUNCTION(820F7848, data_array_new_in_range);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82120570, object_list_get_next);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821F6CA8, direction_randomize);
H3_GAME_FUNCTION(82217148, slot_pick_replace);
H3_GAME_FUNCTION(82232D30, effect_is_persistent);
H3_GAME_FUNCTION(82234870, effect_release_attachments);
H3_GAME_FUNCTION(82234E78, random_real_in_range);
H3_GAME_FUNCTION(82235DA0, effect_place_get_matrix);
H3_GAME_FUNCTION(8223AEB0, effect_location_next);
H3_GAME_FUNCTION(8223AF38, chain_cursor_next);
H3_GAME_FUNCTION(8223AFA0, effect_get_node_matrix);
H3_GAME_FUNCTION(8223EC88, damage_response_set_flash);
H3_GAME_FUNCTION(8223ED80, view_push_begin);
H3_GAME_FUNCTION(8223EE80, camera_kick_begin);
H3_GAME_FUNCTION(8223F188, view_shaking_begin);
H3_GAME_FUNCTION(822450E0, statistics_add_event);
H3_GAME_FUNCTION(822473E8, player_get_place_for_event);
H3_GAME_FUNCTION(82247518, statistics_award_achievement);
H3_GAME_FUNCTION(8224CE10, hs_runtime_initialize_for_new_map);
H3_GAME_FUNCTION(8224CFE8, script_forget_level_values);
H3_GAME_FUNCTION(82250980, physics_body_set_note_1);
H3_GAME_FUNCTION(82250A20, body_note_number);
H3_GAME_FUNCTION(82250AC0, physics_body_set_note_2);
H3_GAME_FUNCTION(822583E8, body_make);
H3_GAME_FUNCTION(82259B00, two_lists_release);
H3_GAME_FUNCTION(8225E550, memory_region_contains);
H3_GAME_FUNCTION(82318D78, object_add_speed);
H3_GAME_FUNCTION(82471800, hud_event_slot_fill);
H3_GAME_FUNCTION(82473418, first_person_get_markers);
H3_GAME_FUNCTION(82473B48, first_person_weapon_find);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8260A1B0, havok_memory_give_back);
H3_GAME_FUNCTION(8260A380, havok_memory_free);
H3_GAME_FUNCTION(8263AC60, havok_reference_remove);
H3_GAME_FUNCTION(8264C0F8, havok_motion_get_mass);  // how heavy a body of the physics is

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using h3::native::CallIndirect;

    // An effect that runs: 156 bytes {.., +4 bits, +8 its tag, +12 a part, .., +16 a marker's name, +20 (byte) which marker, .., +48
    // object, +66 (byte) it is on a weapon in first person, +67 (byte) whose, .., +72 what it does now, .., +92 the first place at each
    // location}
    constexpr uint32_t kPlaceBytes = 64;  // slots
    constexpr uint32_t kUsesTurns = 0x10, kFollowsViews = 0x200;  // bits of its definition: places have no matrix of their own, ..
    constexpr uint32_t kNoTurn = 0x8203AAC8;                      // a matrix {scale 1, no turn, at 0}, 52 bytes
    constexpr uint32_t kTiny = 0x8202490C;                        // 0.0001
    uint32_t Location(uint32_t effect, uint32_t location) { return effect + (location + 23) * 4; }

    // The matrix of a piece (node) of an object, as the game keeps it for drawing: 52 bytes {scale, turn, +40 place}
    uint32_t NodeMatrix(const PPCContext& ctx, uint32_t object, uint32_t node)
    {
        const uint32_t data = Data(ctx, object);
        return data + uint32_t(Short(data + 316)) + node * 52;
    }
    // Where an object is, without how it is turned
    void PlaceWithoutTurn(uint32_t out, uint32_t matrix)
    {
        Copy(out, kNoTurn, 40);
        Copy(out + 40, matrix + 40, 12);
    }
}

// Starts the effect of a piece of glass that breaks.
//   In:  r3 effect; r4 the broken piece's handle; f2 how strong
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82234360, effect_start_at_broken_glass, {
    constexpr uint32_t kPieceBytes = 1124, kHere = 187;  // a slot; a marker's name
    const uint32_t effect = ctx.r3.u32, piece = ctx.r4.u32, entry = TlsElement(ctx, tls::kBrokenSurfaces, piece, kPieceBytes);
    const double strong = ctx.f2.f64;
    GuestFrame frame(ctx, base, 272 - 80);
    // Everything that a new effect must know is filled in on the stack: first the usual values, then what is special here
    const uint32_t start = frame.Address(32), place = frame.Address(0);  // {point, direction, marker's name}
    Store32(start, 0);
    Call(ctx, base, effect_new_data_initialize, start);
    StoreFloat(start + 80, strong);
    // Which effect, how strong, which piece it belongs to, and from which object that piece came
    Store32(start + 4, effect);
    Store32(start + 96, piece);
    Store32(start + 100, Load32(entry + 1064));
    // One place is given: in the middle of the piece, in the direction that the piece notes for itself
    Store32(start + 40, place);
    Store32(start + 44, 1);
    StoreFloat(start + 76, Real(kOne));
    Copy(place + 12, entry + 1092, 12);
    Copy(place, kZeroVector, 12);
    Store32(place + 24, kHere);
    Store32(start + 60, kHere);
    return Call(ctx, base, effect_make, start);
})

// Works out where all locations of an effect are, and makes the places that belong to them.
//   In:  r3 effect; r4 object, or -1; r5 (byte) not 0 = also for the player's own view; r6 places that were given {28 bytes each: point,
//        direction, +24 name}; r7 how many; r8 node of the object, or -1; r9 (byte) not 0 = the places are there already, only move them
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82235728, effect_update_places, {
     constexpr uint32_t kRootName = 200, kOwnName = 488, kAnyway = 489, kNoTurnName = 181, kGivenBytes = 28, kMarkerBytes = 112, kMostMarkers = 16;
     constexpr uint32_t kNoMarker = 255, kMostCounted = 100, kHasPlace = 0x8319A428;
     const uint32_t handle = ctx.r3.u32, object = ctx.r4.u32, given = ctx.r6.u32, givenCount = ctx.r7.u32, node = ctx.r8.u32;
     const bool forOwnView = True(ctx.r5.u32), onlyMoves = True(ctx.r9.u32);
     const uint32_t effect = TlsElement(ctx, tls::kEffects, handle, 156);
     GuestFrame frame(ctx, base, 2112 - 80);
     // Which of the given places has this name?
     const auto FindGiven = [&](uint32_t name) {
      for (uint32_t i = 0; int32_t(i) < int32_t(givenCount); ++i)
       if (Load32(given + i * kGivenBytes + 24) == name)
        return i;
      return kNone;
     };
     // The place that everything without a marker of its own gets
     const uint32_t root = FindGiven(kRootName);
     const uint32_t definition = TagData(Load32(effect + 8));
     if (!onlyMoves)
      Call(ctx, base, effect_release_attachments, handle);

     // What the effect belongs to: {(16 bits) node, +4 its matrix, +56 how many places were given, +60 those}
     const uint32_t owner = frame.Address(16), markers = frame.Address(80);
     Store32(owner + 56, givenCount);
     Store32(owner + 60, given);
     if (object == kNone)
      Store16(owner, 0xFFFF);
     else
     {
      Store16(owner, node == kNone ? 0 : node);
      const uint32_t matrix = NodeMatrix(ctx, object, uint32_t(Short(owner)));
      if ((Load32(definition) & kUsesTurns) != 0)
       PlaceWithoutTurn(owner + 4, matrix);
      else
       Call(ctx, base, memory_copy, owner + 4, matrix, 52u);
     }

     // The tag has a list of locations {the marker's name, +4 bits, +8 importance}, 12 bytes each, and the effect a list of places for each
     if (int32_t(Load32(definition + 32)) > 0)
     {
      const uint32_t globals = Load32(kEffectLimits);
      uint32_t counted = Load32(kEffectPlaceCount);
      uint32_t ownBits = 0;  // which of the markers are for the player's own view
      // The markers that were found {(16 bits) node, +4 the matrix, ..}
      const auto Marker = [&](uint32_t i) { return markers + i * kMarkerBytes; };
      // One of the given places becomes the only marker
      const auto TakeGiven = [&](uint32_t which) {
       const uint32_t plane = (Load32(effect + 4) >> 18 & 1) != 0 ? effect + 140 : 0;
       Call(ctx, base, effect_place_get_matrix, markers, owner, uint32_t(int32_t(int16_t(which))), plane);
       return 1;
      };
      // An effect can be started for only one of the object's markers (+20). Then this one goes to the front of the list. Gives how many are left.
      // The number is read anew each time, as the called functions could change it
      const auto KeepOne = [&](uint32_t first, int32_t count) {
       const uint32_t which = Load8(effect + 20);
       if (which == kNoMarker)
        return count;
       Call(ctx, base, memory_copy, Marker(first), Marker(first + uint32_t(int32_t(which) % count)), kMarkerBytes);
       return 1;
      };
      // Asks the object for its markers with a name. Gives how many there are
      const auto TakeFromObject = [&](uint32_t name) {
       int32_t count = int16_t(Call(ctx, base, object_markers_get, object, name, markers, kMostMarkers, 0u));
       if (count == 0 && name == kAnyway)
        count = 1;
       else if (count > 0)
        count = KeepOne(0, count);
       if (!forOwnView)
        return count;

       // The arms and the weapon that the player sees have markers, too
       const uint32_t room = uint32_t(int32_t(int16_t(kMostMarkers - uint32_t(count))));
       int32_t own = int16_t(Call(ctx, base, first_person_get_markers, object, name, Marker(uint32_t(count)), room));
       if (own == 0)
        return count;
       if ((Load32(definition) & kFollowsViews) != 0)
       {
        // An effect that follows the views has places for each view anyway
        if (int32_t(counted) < int32_t(kMostCounted))
         ++counted;
        return count;
       }
       own = KeepOne(uint32_t(count), own);
       for (int32_t i = 0; i < own; ++i)
        ownBits |= ShiftBit(uint32_t(i + count) & 63);
       return count + own;
      };
      // Finds the markers for a location, by its name. Gives how many there are
      const auto FindMarkers = [&](uint32_t name) {
       if (name == 0)
        return 0;
       // Was a place with this name given? Then that one is used, and the object isn't asked
       if (const uint32_t place = FindGiven(name); place != kNone)
       {
        TakeGiven(place);
        if (name == kNoTurnName)
         Store16(markers, 0xFFFF);
        return 1;
       }
       const int32_t count = object != kNone ? TakeFromObject(name) : 0;
       // Nothing found: the root marker is better than no place at all
       return count == 0 && root != kNone ? TakeGiven(root) : count;
      };
      // Makes new places for a location. There are 1152, half of them for effects that follow the views; each quality setting allows only so many
      const auto MakePlaces = [&](uint32_t which, int32_t count) {
       constexpr uint32_t kHalf = 576;
       const uint32_t location = Load32(definition + 36) + which * 12, counts = TlsSlot(ctx, tls::kEffectCounts);
       const uint32_t group = counts + (Load32(effect + 4) >> 14 & 1) * 12;
       for (int32_t i = 0; i < count; ++i)
       {
        const uint32_t importance = Load8(location + 8), limits = Load32(Load32(globals + 4) + 52) + importance * 16;
        const bool isAllowed = Load32(group + 8) + 1 <= Load32(limits + 12);
        Store8(kHasPlace + importance, isAllowed ? 1 : 0);
        if (!isAllowed)
         continue;
        const uint32_t follows = Load32(TagData(Load32(effect + 8))) >> 9 & 1;
        const uint32_t place = Call(ctx, base, data_array_new_in_range, TlsSlot(ctx, tls::kEffectLocations), follows != 0 ? 0u : kHalf, kHalf,
            follows ^ 1);
        // Count it, and put it at the front of the location's list
        const uint32_t ownGroup = counts + follows * 12, first = Location(effect, uint32_t(int32_t(int16_t(which))));
        Store32(ownGroup + 8, Load32(ownGroup + 8) + 1);
        Store32(TlsElement(ctx, tls::kEffectLocations, place, kPlaceBytes) + 8, Load32(first));
        Store32(first, place);
       }
      };

      for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 32)); ++i)
      {
       ownBits = 0;
       // The name "own" stands for the one that the effect was started with
       const uint32_t name = Load32(Load32(definition + 36) + i * 12);
       const int32_t count = FindMarkers(name == kOwnName ? Load32(effect + 16) : name);
       if (!onlyMoves)
        MakePlaces(i, count);
       // Now give each place the node and the matrix of its marker
       uint32_t place = Load32(effect + 92 + i * 4);
       for (int32_t j = 0; j < count && place != kNone; ++j)
       {
        const uint32_t marker = Marker(uint32_t(j)), itsNode = Load16(marker), entry = TlsElement(ctx, tls::kEffectLocations, place, kPlaceBytes);
        const uint32_t isOwn = (ShiftBit(uint32_t(j) & 63) & ownBits) != 0 ? 0x8000 : 0;
        Store16(entry + 2, itsNode == 0xFFFF ? 0xFFFF : (itsNode & 0x7FFF) | isOwn);
        Call(ctx, base, memory_copy, entry + 12, marker + 4, 52u);
        place = Load32(entry + 8);
        Store32(entry + 4, kNone);
       }
      }
      Store32(kEffectPlaceCount, counted);
     }

     // The part that it belongs to must hear if no place is left
     if (Load32(effect + 12) != kNone)
     {
      constexpr uint32_t kPartBytes = 28, kHasNoPlace = 2;
      const uint32_t part = Load32(effect + 12);
      const int32_t location = Byte(definition + 72);
      bool hasPlace = false;
      if (location != -1)
      {
       const uint32_t cursor = frame.Address(4);
       Store32(cursor, Load32(Location(effect, uint32_t(location))));
       hasPlace = Call(ctx, base, chain_cursor_next, effect, cursor, 0u) != 0;
      }
      if (!hasPlace)
      {
       const uint32_t entry = TlsElement(ctx, tls::kLoopingSounds, part, kPartBytes);
       Store16(entry + 4, Load16(entry + 4) | kHasNoPlace);
       Store32(effect + 12, kNone);
      }
     }
     return ctx.r3.u32;
})

// Chooses what an effect does next: the event after the one that it does now, but some are left out by chance.
//   In:  r3 effect
//   Out: r3 = the event's number; as many as there are events = the effect is over
// (name unconfirmed)
H3_REPLACE_INT(82238708, effect_choose_next_event, {
    constexpr uint32_t kSeed = 0x8203E940, kHasEvent = 0x2000, kGoesOn = 0x201, kEventBytes = 68;
    const uint32_t effect = ctx.r3.u32, definition = TagData(Load32(effect + 8)), bits = Load32(effect + 4);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144 - 80);
    uint32_t again = uint32_t(Short(definition + 24));  // where an effect that goes on begins again
    const uint32_t last = Load32(definition + 44) - 1;
    uint32_t event = (bits & kHasEvent) != 0 ? Load8(TlsElement(ctx, tls::kEffectEvents, Load32(effect + 72), 20) + 3) : kNone;
    if ((bits & kGoesOn) != 0 && again == kNone)
        again = 0;
    for (;;)
    {
        const bool goesOn = True(Call(ctx, base, effect_is_persistent, effect));
        event = goesOn && event == last && again != kNone ? again : event + 1;
        if (int32_t(event) >= int32_t(Load32(definition + 44)))
            return event;
        const uint32_t events = TagData(Load32(effect + 8));
        if (int32_t(event) < 0 || int32_t(event) >= int32_t(Load32(events + 44)))
            return event;
        const uint32_t entry = Load32(events + 48) + event * kEventBytes;
        // +12 is how likely it is that this event is left out. 0: never
        if (!(Real(entry + 12) > Real(kZero)))
            return event;
        // Throw the dice: a number between 0 and 1
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, random_real_in_range, kSeed, 1u, effect);
        if (!(ctx.f1.f64 < Real(entry + 12)))
            return event;
        // Left out: look at the one after it
    }
})

// An effect pushes the object that it is on, as the flame of a rocket does.
//   In:  r3 effect; r4 what it does now; f1 for how long
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82239928, effect_push_object, {
    constexpr uint32_t kSeedName = 0x8203E8F0, kSeedFile = 0x8203E7EC, kSeedLine = 6095;
    const uint32_t effect = ctx.r3.u32, event = ctx.r4.u32, object = Load32(effect + 48);
    const double seconds = ctx.f1.f64;
    if (!(seconds > Real(kZero)))
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352 - 80);
    const uint32_t definition = TagData(Load32(effect + 8));
    const uint32_t entry = Load32(definition + 48) + Load8(TlsElement(ctx, tls::kEffectEvents, event, 20) + 3) * 68;
    if (object == kNone)
        return ctx.r3.u32;
    // Its tag says how much it lets itself be pushed (+20)
    const uint32_t itsKind = TagData(Load32(Data(ctx, object)));
    // Each push that the event has, at each place of its location
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(entry + 44)); ++i)
    {
        const uint32_t push = Load32(entry + 48) + i * 20;  // {.., +4 (16 bits) location, +8 how strong, +12 and +16 how far to the side}
        if (Short(push + 4) == -1)
            continue;
        uint32_t next = Load32(Location(effect, uint32_t(Short(push + 4))));
        for (;;)
        {
            const uint32_t handle = Call(ctx, base, effect_location_next, effect, next, 0u);
            if (handle == kNone)
                break;
            const uint32_t place = TlsElement(ctx, tls::kEffectLocations, handle, kPlaceBytes), node = Load16(place + 2);
            const uint32_t speed = frame.Address(8), direction = frame.Address(24), point = frame.Address(40), matrix = frame.Address(64);
            next = Load32(place + 8);
            // Without this bit in its tag an effect doesn't push anything, but still goes through its places
            if ((Load32(definition) & kFollowsViews) == 0)
                continue;
            if (node == 0xFFFF)
            {
                Copy(point, place + 52, 12);
                Copy(direction, place + 16, 12);
            }
            else
            {
                // The place is relative to its node: turn it, and add where the node is
                Call(ctx, base, effect_get_node_matrix, effect, node, matrix);
                const double scale = Real(matrix);
                const double y = Single(Real(place + 56) * scale), z = Single(Real(place + 60) * scale), x = Single(Real(place + 52) * scale);
                const double sideX = Real(place + 16), sideY = Real(place + 20), sideZ = Real(place + 24);
                double turned[3], moved[3];
                for (uint32_t axis = 0; axis < 3; ++axis)
                {
                    const double forward = Real(matrix + 4 + axis * 4), left = Real(matrix + 16 + axis * 4), up = Real(matrix + 28 + axis * 4);
                    turned[axis] = Single(forward * sideX + Single(up * sideZ + Single(left * sideY)));
                    const double offset = Single(forward * x + Single(up * z + Single(left * y)));
                    moved[axis] = Single(offset + Real(matrix + 40 + axis * 4));
                }
                for (uint32_t axis = 0; axis < 3; ++axis)
                {
                    StoreFloat(direction + axis * 4, turned[axis]);
                    StoreFloat(point + axis * 4, moved[axis]);
                }
            }
            ctx.f1.f64 = Real(push + 12);
            ctx.f2.f64 = Real(push + 16);
            Call(ctx, base, direction_randomize, TlsSlot(ctx, tls::kRandomState), kSeedName, kSeedFile, kSeedLine, direction, 0u, 0u, speed);

            // How strong: as the tags say, and by the time
            double x = Real(speed), y = Real(speed + 4), z = Real(speed + 8);
            const double length = Single(std::sqrt(Single(x * x + Single(y * y + Single(z * z)))));
            if (!(std::fabs(length) < Real(kTiny)))
            {
                const double scale = Single(Real(kOne) / length);
                x = Single(scale * x);
                y = Single(y * scale);
                z = Single(z * scale);
            }
            const double ticks = Single(Single(double(Short(TlsSlot(ctx, kGameTime) + 4))) * seconds);
            const double strength = Single(Single(ticks * Real(push + 8)) * Real(itsKind + 20));
            StoreFloat(speed, Single(x * strength));
            StoreFloat(speed + 4, Single(y * strength));
            StoreFloat(speed + 8, Single(z * strength));
            Call(ctx, base, object_set_vector_192, Load32(effect + 48), effect + 52, 0u);
            Call(ctx, base, object_add_speed, Load32(effect + 48), kNone, point, speed, 0u);
        }
    }
    return ctx.r3.u32;
})

// Gives the matrix of the node that an effect's place belongs to. For a weapon that a player at this console holds, it is the one of
// the player's own view.
//   In:  r3 effect; r4 (16 bits) node, bit 15 = for the player's own view, or -1; r5 where to put it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8223AFA0, effect_get_node_matrix, {
    constexpr uint32_t kViewBytes = 9264, kHandBytes = 4540, kInOwnView = 0x8000;
    const uint32_t effect = ctx.r3.u32, node = ctx.r4.u32, out = ctx.r5.u32, object = Load32(effect + 48);
    const bool hasNode = (node & 0xFFFF) != 0xFFFF;
    GuestFrame frame(ctx, base, 96 - 80);
    // +66: the weapon is in the hands of a player here, +67 which player. The view has 9264 bytes for each player, and 4540 for
    // each hand
    if (hasNode && (node & kInOwnView) != 0 && Load8(effect + 66) != 0)
    {
        const uint32_t player = uint32_t(Byte(effect + 67)), view = TlsSlot(ctx, tls::kFirstPersonWeapons) + player * kViewBytes;
        const uint32_t hand = Call(ctx, base, first_person_weapon_find, player, object);
        return Call(ctx, base, matrix4x3_multiply, view + 9200, view + hand * kHandBytes + (node & 0x7FFF) * 52 + 1188, out);
    }
    // For everybody else: the node of the object itself
    const uint32_t matrix = NodeMatrix(ctx, object, hasNode ? node & 0x7FFF : kNone);
    if ((Load32(TagData(Load32(effect + 8))) & kUsesTurns) == 0)
        return Call(ctx, base, memory_copy, out, matrix, 52u);
    PlaceWithoutTurn(out, matrix);
    return out;
})

// Works out how strong an effect on the screen is now, such as one after damage: by its age, by how far away it is, and by where the player
// looks.
//   In:  r3 its settings {.., +4 bits, +8 for how long, +12 curve, +32 how far, +36 curve, +56 curve}; f1 its age; f2 the angle; f3 how
//        far away
//   Out: f1 = the strength
// (name unconfirmed)
H3_REPLACE_FLOAT(8223D9F8, screen_effect_get_strength, {
    constexpr uint32_t kStays = 2, kPerHalfTurn = 0x820008D4;  // 1 / pi
    const uint32_t settings = ctx.r3.u32;
    const double age = ctx.f1.f64, angle = ctx.f2.f64, distance = ctx.f3.f64;
    // It is over, unless it is one that stays
    if ((Load32(settings + 4) & kStays) == 0 && age > Real(settings + 8))
        return Real(kZero);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160 - 80);
    const auto Clamp = [](double value) { return !(value > Real(kZero)) ? Real(kZero) : value < Real(kOne) ? value : Real(kOne); };
    const auto Curve = [&](uint32_t curve, double value) {
        ctx.f1.f64 = value;
        ctx.f2.f64 = Real(kHalf);
        Call(ctx, base, function_evaluate, curve);
        return ctx.f1.f64;
    };
    // Three curves from the tag, multiplied: by age, by distance and by angle. Each takes a number from 0 to 1
    const double byAge = Curve(settings + 12, Clamp(Single(age / Real(settings + 8))));
    const double part = Real(settings + 32) > Real(kTiny) ? Clamp(Single(distance / Real(settings + 32))) : distance;
    const double both = Single(Curve(settings + 36, part) * byAge);
    return Single(Curve(settings + 56, Clamp(Single(angle * Real(kPerHalfTurn)))) * both);
})

// Shows on the screen of a player that their character was hurt: flashes, a sign for where it came from, and shaking. The first entry of
// the tag that fits is used.
//   In:  r3 the player's character, or -1; r4 which player at this console; r5 tag; r7 where it came from; r10 (byte) not 0 = also the flash; f2 how
//        strong
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8223E610, damage_response_start_for_user, {
    constexpr uint32_t kEntryBytes = 192, kOnlyWithFlash = 1;  // two slots
    enum : uint32_t { kWithoutShield, kWithShield };
    const uint32_t unit = ctx.r3.u32, user = ctx.r4.u32, tag = ctx.r5.u32, from = ctx.r7.u32;
    const bool withFlash = True(ctx.r10.u32);
    const double strength = ctx.f2.f64;
    const uint32_t definition = TagData(tag), state = TlsSlot(ctx, tls::kPlayerEffects) + user * 164 + 52;
    if (unit == kNone)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160 - 80);
    // +252 is the shield. An entry is left out if it is for the other state of the shield
    const uint32_t leftOut = Real(Data(ctx, unit) + 252) > Real(kZero) ? kWithShield : kWithoutShield;
    const int32_t count = int32_t(Load32(definition));
    uint32_t which = 0;
    uint32_t entry = Load32(definition + 4);
    for (; int32_t(which) < count && Load16(entry) == leftOut; ++which)
        entry += kEntryBytes;
    if (int32_t(which) >= count)
        return ctx.r3.u32;
    if (withFlash)
    {
        Call(ctx, base, damage_response_set_flash, user, state, entry + 4);
        // The sign at the edge of the screen: for how long, how large, and how bright in the beginning and at the end
        const double seconds = Real(entry + 56), size = Real(entry + 64), first = Real(entry + 68), last = Real(entry + 72);
        const uint32_t kind = Load16(entry + 60);
        if (user <= 3 && size > Real(kTiny) && seconds > Real(kTiny) && (first > last ? first : last) > Real(kTiny))
        {
            ctx.f1.f64 = seconds;
            ctx.f2.f64 = size;
            ctx.f3.f64 = first;
            ctx.f4.f64 = last;
            Call(ctx, base, hud_event_slot_fill, TlsSlot(ctx, tls::kChudUserData) + user * 10368 + 120, from, 0u, kind, 0u, 0u, 0u, entry + 76);
        }
    }
    // Without the flash, this entry does nothing at all
    else if ((Load16(entry + 2) & kOnlyWithFlash) != 0)
        return ctx.r3.u32;
    ctx.f1.f64 = strength;
    // The view is pushed, kicked away from where it came from, and shakes for a while
    Call(ctx, base, view_push_begin, user, state, entry + 36);
    Call(ctx, base, slot_pick_replace, user, tag, which);
    Call(ctx, base, camera_kick_begin, user, state, entry + 140, from);
    ctx.f1.f64 = strength;
    return Call(ctx, base, view_shaking_begin, user, state, entry + 164);
})
PPC_EXTERN_FUNC(__imp__KeTlsGetValue);

namespace
{
    // Statistics that are sent to the players after a multiplayer game
    constexpr uint32_t kPlayerStatistics = kMatchStatistics + 1072, kPlayerBytes = 304, kMostPlayers = 16;
    bool Collects() { return Load8(kKeepsStatistics) != 0 && Load8(kKeepsStatistics + 1) == 0; }

    // Script variables that the game itself has: {(16 bits) type, .., +4 where it is}, and a value of 8 bytes for each one, first for those
    constexpr uint32_t kIsOfGame = 0x8000, kOwnVariables = 1262;
    enum VariableKind : uint8_t { kSkip, kBool, kReal, kNumber16, kNumber32, kText, kIndex16, kNumber32OrNone, kDifficulty, kShort16 };

    // Lists of the physics: {address, how many, room}. Bit 31 of the room says that the memory belongs to somebody else
    constexpr uint32_t kNotOwn = 0x80000000, kListKind = 21;
    uint32_t PhysicsMemory(PPCContext& ctx, uint8_t* base) { return Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot)); }
    void FreeList(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t entryBytes)
    {
        const uint32_t room = Load32(list + 8);
        if ((room & kNotOwn) == 0)
            Call(ctx, base, havok_memory_free, PhysicsMemory(ctx, base), Load32(list), (room & 0x3FFFFFFF) * entryBytes, kListKind);
    }
}

// Goes forward in a cutscene by some ticks: tells somebody about each shot that begins in this time.
//   In:  r3 how many ticks; r4 the function to call for each shot (r3 the scene's data, r4 shot, r5 ticks that are left, r6 = r5 of this
//        function); r5 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82241478, cinematic_visit_shots, {
    constexpr uint32_t kShotBytes = 164;  // slot: {cutscene, scene, shot}
    const uint32_t function = ctx.r4.u32, passedOn = ctx.r5.u32, now = TlsSlot(ctx, tls::kCinematicNow);
    uint32_t left = ctx.r3.u32;
    const uint32_t cinematic = Load32(now), scene = Load32(now + 4), shotNow = Load32(now + 8);
    if (cinematic == kNone || scene == kNone || int32_t(shotNow) < 0 || int32_t(shotNow) >= int32_t(Load32(TagData(scene) + 72)))
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 176 - 80);
    // Which of the cutscene's scenes is it?
    const uint32_t definition = TagData(cinematic);
    uint32_t which = kNone;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 124)); ++i)
        if (Load32(Load32(definition + 128) + i * 16 + 12) == scene)
        {
            which = i;
            break;
        }
    if (int32_t(which) < 0)
        return ctx.r3.u32;
    // From the next shot on, as long as ticks are left; then with the first shot of the next scene
    for (uint32_t shot = shotNow + 1; int32_t(left) > 0 && int32_t(which) < int32_t(Load32(definition + 124)); ++which, shot = 0)
    {
        const uint32_t data = TagData(Load32(Load32(definition + 128) + which * 16 + 12));
        for (; int32_t(shot) >= 0 && int32_t(shot) < int32_t(Load32(data + 72)); ++shot)
        {
            const uint32_t entry = Load32(data + 76) + shot * kShotBytes;
            CallIndirect(ctx, base, function, data, shot, left, passedOn);
            left -= Load32(entry + 148);
        }
    }
    return ctx.r3.u32;
})

// Adds something to a number of the statistics, for a player and for a team. The numbers stay between their limits.
//   In:  r3 player (0 to 15), or -1; r4 team, or -1; r5 which number; r6 how much
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82244BB8, statistics_add, {
    constexpr uint32_t kLimits = 0x827450E0, kPlayerNumbers = kMatchStatistics + 6000, kTeams = kMatchStatistics + 5936,
        kTeamNumbers = kMatchStatistics + 23792;
    const uint32_t player = ctx.r3.u32, team = ctx.r4.u32, which = ctx.r5.u32, amount = ctx.r6.u32;
    if (!Collects())
        return ctx.r3.u32;
    const int32_t least = Load16(kLimits + which * 16 + 8), most = Load16(kLimits + which * 16 + 10);
    // Bit 0 isn't part of the number
    const auto Add = [&](uint32_t at) {
        const uint32_t old = Load16(at);
        const int32_t sum = std::max(int32_t((old >> 1) + amount), least);
        Store16(at, uint32_t(sum >= most ? most : sum) << 1 | (old & 1));
    };
    // Only players and teams that take part have numbers. A player has 1,048 bytes of them, a team 102
    if (player != kNone && Load8(kPlayerStatistics + player * kPlayerBytes) != 0)
    {
        ctx.r3.u64 = kPlayerNumbers;
        Add(kPlayerNumbers + (player * 524 + which) * 2);
    }
    if (team < 16 && Load8(kTeams + team * 4) != 0)
        Add(kTeamNumbers + (team * 51 + which) * 2);
    return ctx.r3.u32;
})

// Notes for the statistics where a player is, about once a millisecond at most.
//   In:  r3 player; r4 and r5 two numbers about the player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82245250, statistics_note_player_place, {
    constexpr uint32_t kPlace = 2, kBeginTime = kMatchStatistics + 1056;  // a kind of event
    const uint32_t player = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    if (!Collects())
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 176 - 80);
    const uint32_t time = Call(ctx, base, time_get_seconds, 0u);
    // +8 is when the last place was noted. Too soon: nothing to do
    if (time - Load32(kKeepsStatistics + 8) <= 1)
        return ctx.r3.u32;
    // {(bytes) kind, player, another player, +4 place, +16 and +20 the numbers, +32 time}
    const uint32_t event = frame.Address(0);
    Call(ctx, base, memory_fill, event + 1, 0u, 35u);
    Store8(event + 1, player);
    Store8(event, kPlace);
    Store8(event + 2, 0xFF);
    const uint32_t now = Call(ctx, base, time_get_seconds, 0u);
    Store32(event + 20, first);
    Store32(event + 16, second);
    Store32(event + 32, now - Load32(kBeginTime));
    // A player without a character is nowhere
    if (True(Call(ctx, base, player_get_place_for_event, player, event + 4)))
        Call(ctx, base, statistics_add_event, event);
    Store32(kKeepsStatistics + 8, time);
    return ctx.r3.u32;
})

// Finds the first team of the statistics that has everything it needs.
//   In:  nothing
//   Out: r3 = its number, or -1
// (name unconfirmed)
H3_REPLACE_INT(822470A0, statistics_find_team, {
    constexpr uint32_t kTeams = kMatchStatistics + 0xEFF6, kTeamBytes = 22, kMostTeams = 16;
    for (uint32_t i = 0; i < kMostTeams; ++i)
        if (Load8(kTeams + i * kTeamBytes) != 0 && Load8(kTeams + i * kTeamBytes + 2) != 0)
            return i;
    return kNone;
})

// Notes who has won: sorts the players of the statistics, and gives the first one the medal for it.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82247650, statistics_note_winner, {
    constexpr uint32_t kCompare = 0x82247838, kFirstPlace = 35;
    GuestFrame frame(ctx, base, 160 - 80);
    const uint32_t players = frame.Address(0);
    // A list of 16 players, -1 for nobody
    for (uint32_t i = 0; i < 64; i += 8)
        Store64(players + i, ~0ull);
    uint32_t count = 0;
    // Everybody who took part
    for (uint32_t i = 0; i < kMostPlayers; ++i)
        if (Load8(kPlayerStatistics + i * kPlayerBytes) != 0)
            Store32(players + count++ * 4, i);
    if (Load8(kMatchStatistics + 96) == 0 || count == 0)
        return ctx.r3.u32;
    // The function that compares two of them finds the statistics here
    Store32(kResultsToSort, kMatchStatistics);
    Call(ctx, base, crt_sort, players, count, 4u, kCompare);
    Store32(kResultsToSort, 0);
    return Call(ctx, base, statistics_award_achievement, Load32(players), kFirstPlace);
})

// Works out an expression of the script language at once, outside of any running script.
//   In:  r3 expression, or -1
//   Out: r3 = its value, or -1
// (name unconfirmed)
H3_REPLACE_INT(8224D160, script_expression_get_value, {
    constexpr uint32_t kThreadBytes = 1316, kForValue = 2, kIsBusy = 1, kStops = 4;
    const uint32_t expression = ctx.r3.u32;
    if (expression == kNone)
        return kNone;
    GuestFrame frame(ctx, base, 144 - 80);
    // Scripts may not be ready yet, for example in the editor
    const bool begins = Load8(TlsSlot(ctx, tls::kScriptRuntime)) == 0;
    uint32_t value = kNone;
    if (begins)
        Call(ctx, base, hs_runtime_initialize_for_new_map);
    if (Load8(TlsSlot(ctx, tls::kScriptRuntime)) != 0)
        if (const uint32_t thread = Call(ctx, base, hs_thread_record_new, kForValue, kNone); thread != kNone)
        {
            const uint32_t entry = TlsElement(ctx, tls::kScriptThreads, thread, kThreadBytes), place = frame.Address(0);
            // The value goes to the thread itself (+20), and the thread mustn't wait for anything
            Store32(place, 0);
            Store16(place, 3);
            Store8(entry + 29, Load8(entry + 29) & ~kStops);
            Call(ctx, base, script_thread_evaluate, thread, expression, Load32(place), 0u);
            // A call that needs longer goes on as a script of its own, and there is no value yet
            if ((Load8(entry + 29) & kIsBusy) != 0)
                Call(ctx, base, script_thread_run, thread);
            else
                value = Load32(entry + 20);
        }
    if (begins)
        Call(ctx, base, script_forget_level_values);
    return value;
})

// Finds the thread that runs a script.
//   In:  r3 (16 bits) script
//   Out: r3 = thread, or -1
// (name unconfirmed)
H3_REPLACE_INT(8224DC70, script_find_thread, {
    constexpr uint32_t kThreadBytes = 1316;
    const uint32_t script = ctx.r3.u32 & 0xFFFF;
    GuestFrame frame(ctx, base, 144 - 80);
    const uint32_t cursor = frame.Address(0);
    Call(ctx, base, hs_thread_cursor_reset, cursor);
    const uint32_t scripts = TlsSlot(ctx, tls::kScriptRuntime);  // {(byte) are scripts running?, ..}
    uint32_t thread = Load32(cursor);
    while (Load8(scripts) != 0 && thread != kNone)
    {
        // First look which thread comes next, then whether it is this one
        const uint32_t table = TlsSlot(ctx, tls::kScriptThreads), index = Call(ctx, base, data_next_index, table, (thread + 1) & 0xFFFF);
        const uint32_t next = index == kNone ? kNone : uint32_t(Load16(Load32(table + 36) * index + Load32(table + 68))) << 16 | index;
        if (Load16(TlsElement(ctx, tls::kScriptThreads, thread, kThreadBytes) + 2) == script)
            return thread;
        thread = next;
    }
    return kNone;
})

// Copies a variable of the game (such as whether it is paused) to where scripts read it.
//   In:  r3 (16 bits) its number; bit 15 must be set, all others belong to scripts anyway
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8224E1F8, script_variable_read_from_game, {
    // What to do for each type, from 5 on
    static constexpr VariableKind kKinds[] = {
        kBool, kReal, kShort16, kNumber32, kText, kIndex16, kNumber32, kNumber32OrNone, kIndex16, kIndex16, kIndex16, kIndex16, kIndex16,
        kNumber32OrNone, kNumber32, kIndex16, kIndex16, kIndex16, kIndex16, kNumber32OrNone, kIndex16, kIndex16, kIndex16, kSkip,
        kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone,
        kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone,
        kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kSkip, kIndex16, kIndex16,
        kShort16, kShort16, kShort16, kShort16, kShort16, kDifficulty, kShort16, kSkip, kShort16, kIndex16, kIndex16, kIndex16, kShort16,
        kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kIndex16,
        kSkip, kSkip, kSkip, kSkip, kSkip, kSkip, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone, kNumber32OrNone};
    static_assert(std::size(kKinds) == 78);
    constexpr uint32_t kEmptyText = 0x820009C0;
    const uint32_t variable = ctx.r3.u32, index = variable & 0x7FFF;
    // A variable of the level's own scripts: there is nothing to copy
    if ((variable & kIsOfGame) == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 96 - 80);
    // 8 bytes for each variable, the value at +4. The game has a list of where its own variables are
    const uint32_t value = Load32(TlsSlot(ctx, tls::kHsGlobals) + 68) + index * 8 + 4, from = Load32(kGameScriptGlobals + index * 4);
    const uint32_t type = uint32_t(int32_t(int16_t(Call(ctx, base, hs_global_get_type, variable)))) - 5;
    if (type >= std::size(kKinds))
        return ctx.r3.u32;
    // Variables that this version of the game doesn't have get a value that means nothing
    const auto At = [&] { return Load32(from + 4); };
    // Copy it as its type says, or give a value that stands for "nothing" if the game doesn't have it
    switch (kKinds[type])
    {
    case kBool: Store8(value, At() != 0 ? Load8(At()) : 0); break;
    case kReal: StoreFloat(value, Real(At() != 0 ? At() : kZero)); break;
    case kShort16: Store16(value, At() != 0 ? Load16(At()) : 0); break;
    case kIndex16: Store16(value, At() != 0 ? Load16(At()) : 0xFFFF); break;
    case kDifficulty: Store16(value, At() != 0 ? Load16(At()) : 2); break;
    case kNumber32: Store32(value, At() != 0 ? Load32(At()) : 0); break;
    case kText: Store32(value, At() != 0 ? Load32(At()) : kEmptyText); break;
    case kNumber32OrNone: Store32(value, At() != 0 ? Load32(At()) : kNone); break;
    default: break;
    }
    return ctx.r3.u32;
})

// A script has changed a variable: copies it to the game if it belongs to that, and notes objects in it as used by a script, so that they
// aren't deleted.
//   In:  r3 (16 bits) its number; bit 15 = it belongs to the game
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8224E598, script_variable_write_to_game, {
    static constexpr VariableKind kKinds[] = {
        kBool, kReal, kNumber16, kNumber32, kNumber32, kNumber16, kNumber32, kNumber32, kNumber16, kNumber16, kNumber16, kNumber16, kNumber16,
        kNumber32, kNumber32, kNumber16, kNumber16, kNumber16, kNumber16, kNumber32, kNumber16, kNumber16, kNumber16, kSkip, kNumber32,
        kNumber32, kNumber32, kNumber32, kNumber32, kNumber32, kNumber32, kNumber32, kNumber32, kNumber32, kNumber32, kNumber32, kNumber32,
        kNumber32, kNumber32, kNumber32, kNumber32, kNumber32, kNumber32, kNumber32, kSkip, kNumber16, kNumber16, kNumber16, kNumber16,
        kShort16, kShort16, kShort16, kDifficulty, kShort16, kSkip, kShort16, kNumber16, kNumber16, kNumber16, kNumber16, kNumber32,
        kNumber32, kNumber32, kNumber32, kNumber32, kNumber32, kNumber32, kNumber16, kSkip, kSkip, kSkip, kSkip, kSkip, kSkip, kNumber32,
        kNumber32, kNumber32, kNumber32};
    static_assert(std::size(kKinds) == 78);
    constexpr uint32_t kUsedByScript = 0x10000000, kFirstObject = 65, kLastObject = 71, kObjectList = 31;
    const uint32_t variable = ctx.r3.u32, index = variable & 0x7FFF;
    const bool isOfGame = (variable & kIsOfGame) != 0;
    GuestFrame frame(ctx, base, 112 - 80);
    // The game's variables have their type in the game's list, the others in the level (40 bytes each)
    const uint32_t itsType = isOfGame ? Load32(Load32(kGameScriptGlobals + index * 4)) : Load16(Load32(Load32(kScenario) + 1028) + index * 40 + 32);
    const int32_t type = int16_t(itsType);
    const uint32_t value = Load32(TlsSlot(ctx, tls::kHsGlobals) + 68) + (isOfGame ? index : index + kOwnVariables) * 8 + 4;
    // The value goes to the game, as large as its type is
    if (isOfGame && uint32_t(type - 5) < std::size(kKinds))
    {
        const uint32_t to = Load32(Load32(kGameScriptGlobals + index * 4) + 4);
        switch (kKinds[type - 5])
        {
        case kBool:
            if (to != 0)
                Store8(to, Load8(value));
            break;
        case kReal:
            if (to != 0)
                StoreFloat(to, Real(value));
            break;
        case kNumber16:
            if (to != 0)
                Store16(to, Load16(value));
            break;
        case kNumber32:
            if (to != 0)
                Store32(to, Load32(value));
            break;
        // These can't be changed by scripts: they get the game's value back
        case kShort16: Store16(value, to != 0 ? Load16(to) : 0); break;
        case kDifficulty: Store16(value, to != 0 ? Load16(to) : 2); break;
        default: break;
        }
    }

    const auto Note = [&](uint32_t object) {
        const uint32_t data = Data(ctx, object);
        Store32(data + 4, Load32(data + 4) | kUsedByScript);
    };
    const uint32_t handle = Load32(value);
    // Types 65 to 71 are objects: units, vehicles, weapons ..
    if (type >= int32_t(kFirstObject) && type <= int32_t(kLastObject))
    {
        if (handle != kNone)
            Note(handle);
        return ctx.r3.u32;
    }
    if (type != int32_t(kObjectList))
        return ctx.r3.u32;
    if (handle == kNone)
        return kNone;
    // All objects of a list
    const uint32_t cursor = frame.Address(0);
    Store32(cursor, Load32(TlsElement(ctx, tls::kObjectLists, handle, 12) + 8));
    const uint32_t first = Call(ctx, base, object_list_get_next, handle, cursor);
    uint32_t next = Load32(cursor);
    for (uint32_t object = first; object != kNone;)
    {
        Note(object);
        if (next == kNone)
            break;
        const uint32_t entries = TlsSlot(ctx, tls::kObjectListEntries), entry = Load32(entries + 68) + (next & 0xFFFF) * Load32(entries + 36);
        object = Load32(entry + 4);
        next = Load32(entry + 8);
    }
    return first;
})

// Tells where a joint is, seen from each of the two bodies that it holds together.
//   In:  r3 the bodies of an object {.., +116 their joints (12 bytes each) {.., +1 (byte) kind, .., +8 {.., +12 its data}}}; r4 which joint;
//        r5 and r6 get the places (three numbers each)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82250320, body_joint_get_pivots, {
    const uint32_t entry = Load32(ctx.r3.u32 + 116) + ctx.r4.u32 * 12, first = ctx.r5.u32, second = ctx.r6.u32;
    const uint32_t kind = Load8(entry + 1), data = Load32(Load32(entry + 8) + 12);
    const bool isSmall = kind == 3 || kind == 4;  // a spring or a ball: its data have places, but no directions
    const uint32_t firstAt = data + (isSmall ? 32 : 80), secondAt = data + (isSmall ? 48 : 144);
    // In this order, as they may be in the same place
    const auto Give = [](uint32_t to, uint32_t from) {
        const double z = Real(from + 8), y = Real(from + 4), x = Real(from);
        StoreFloat(to, x);
        StoreFloat(to + 8, z);
        StoreFloat(to + 4, y);
    };
    Give(first, firstAt);
    Give(second, secondAt);
    return ctx.r3.u32;
})

// Gives back a list of the physics, and the 12 bytes that describe it.
//   In:  r3 list {address, how many, room}, entries of 12 bytes
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82250B60, physics_list_delete, {
    constexpr uint32_t kFree = 16, kSmall = 2;
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112 - 80);
    FreeList(ctx, base, list, 12);
    // First its entries, then the 12 bytes themselves. In the simple kind of memory, its manager takes them
    const uint32_t memory = PhysicsMemory(ctx, base);
    if (Load32(kPhysicsMemoryKind) == 1)
    {
        CallMethod(ctx, base, kPhysicsMemoryManager, kFree, list, 12u, kListKind);
        return list;
    }
    // Small pieces are kept for the next one who needs one: {.., +52 how many at most, .., +72 the first, +76 how many}
    if (int32_t(Load32(memory + 76)) >= int32_t(Load32(memory + 52)))
        Call(ctx, base, havok_memory_give_back, memory, kSmall, 0u);
    const uint32_t first = Load32(memory + 72);
    Store32(memory + 76, Load32(memory + 76) + 1);
    Store32(list, first);
    Store32(memory + 72, list);
    return list;
})

// Makes a body for the physics that is like another one, for something that is held.
//   In:  r3 the object's physics {.., +32 its bodies, 72 bytes each}; r4 which one
//   Out: r3 = the new body
// (name unconfirmed)
H3_REPLACE_INT(82250ED0, physics_copy_body, {
    constexpr uint32_t kGetMatrix = 16, kKind = 19;
    const uint32_t physics = ctx.r3.u32, body = Load32(Load32(physics + 32) + ctx.r4.u32 * 72 + 64), motion = body + 160, shape = Load32(body + 16);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256 - 80);
    // Where the other body is now
    const uint32_t matrix = frame.Address(64);
    CallMethod(ctx, base, motion, kGetMatrix, matrix);
    // It gets the same mass, bounciness and roughness, and hits the same kinds of things
    const double bounce = Real(body + 352), rub = Real(body + 348);
    const uint32_t layer = Load8(body + 168);
    Call(ctx, base, havok_motion_get_mass, motion);
    ctx.f4.f64 = ctx.f1.f64;  // how heavy
    ctx.f5.f64 = rub;
    ctx.f6.f64 = bounce;
    ctx.f1.f64 = Real(kOne);
    ctx.f2.f64 = Real(kZero);
    ctx.f3.f64 = Real(kZero);
    // More of what it wants to know, on the stack
    Store32(frame.Address(12), layer);
    Store8(frame.Address(47), 0);
    Store8(frame.Address(39), 1);
    Store32(frame.Address(28), kKind);
    Store32(frame.Address(20), body + 176);
    const uint32_t copy = Call(ctx, base, body_make, physics, shape, 0u, 0u, body + 304, 0u, 0u, matrix);
    // Nobody has noted anything about the new body
    Call(ctx, base, physics_body_set_note_1, copy, kNone);
    Call(ctx, base, body_note_number, copy, kNone);
    Call(ctx, base, physics_body_set_note_2, copy, kNone);
    return copy;
})

// Gives back everything that an object has in the physics.
//   In:  r3 the object's physics {.., +4, +12 to +14 (bytes), .., +32 bodies (list, 72 bytes each), .., +116 shapes (list, 12 bytes each),
//        +132 and +136 two more bodies}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82251170, physics_delete_all, {
    const uint32_t physics = ctx.r3.u32, bodies = physics + 32, shapes = physics + 116;
    GuestFrame frame(ctx, base, 144 - 80);
    // Shapes are shared: {its functions, +4 (16 bits) it can be deleted, +6 (16 bits) how many use it}
    // First the shapes. The last user deletes the shape, except for those in the level's own memory
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(shapes + 4)); ++i)
    {
        const uint32_t entry = Load32(shapes) + i * 12, shape = Load32(entry + 8);
        if (Load16(shape + 4) != 0)
        {
            const uint32_t users = (Load16(shape + 6) - 1) & 0xFFFF;
            Store16(shape + 6, users);
            if (users == 0)
            {
                if (True(Call(ctx, base, memory_region_contains, shape)))
                    Store16(shape + 6, 1);
                else
                    CallMethod(ctx, base, shape, 0, 1u);
            }
        }
        Store32(entry + 8, 0);
    }
    // Then the bodies: nobody's any more, one user less, out of the world
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(bodies + 4)); ++i)
    {
        const uint32_t entry = Load32(bodies) + i * 72;
        const uint32_t body = Load32(entry + 64);
        Call(ctx, base, physics_body_set_note_1, body, kNone);
        Call(ctx, base, physics_body_set_note_2, body, kNone);
        Call(ctx, base, havok_reference_remove, body);
        Call(ctx, base, two_lists_release, entry);
    }
    // No bodies: +12 and +13 were numbers in the list
    Store32(physics + 4, 0);
    Store8(physics + 14, 0);
    Store8(physics + 12, 0xFF);
    Store8(physics + 13, 0xFF);

    // Both lists are empty then, and have no memory of their own
    const auto EmptyList = [&](uint32_t list, uint32_t entryBytes) {
        FreeList(ctx, base, list, entryBytes);
        const uint32_t room = Load32(list + 8);
        Store32(list, 0);
        Store32(list + 4, 0);
        Store32(list + 8, (room & 0x40000000) | kNotOwn);
    };
    EmptyList(bodies, 72);
    EmptyList(shapes, 12);
    // At last the two bodies that stand alone
    for (const uint32_t at : {132, 136})
    {
        ctx.r3.u64 = Load32(physics + at);
        if (ctx.r3.u32 == 0)
            continue;
        Call(ctx, base, physics_body_set_note_1, Load32(physics + at), kNone);
        Call(ctx, base, physics_body_set_note_2, Load32(physics + at), kNone);
        Call(ctx, base, havok_reference_remove, Load32(physics + at));
        Store32(physics + at, 0);
    }
    return ctx.r3.u32;
})
