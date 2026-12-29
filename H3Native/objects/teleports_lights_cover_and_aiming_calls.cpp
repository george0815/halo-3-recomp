// Functions for moving objects to other places, their lights, what covers something from an explosion, aiming animations, and the effects
// of particles that hit something.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82099EA0, object_get_outermost);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D590, collision_test_between);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820C7F60, object_or_parent_is_hidden);
H3_GAME_FUNCTION(820E2080, animation_state_movement_open);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);
H3_GAME_FUNCTION(820FC2E0, object_type_call_at_136);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(8210DC58, reference_record_release_list);
H3_GAME_FUNCTION(8210DCC8, light_connect_to_map);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82149478, hit_note_add);
H3_GAME_FUNCTION(82154188, visible_shape_make);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(8228AD38, line_test_with_result);
H3_GAME_FUNCTION(822B3B50, flight_effect_create);
H3_GAME_FUNCTION(822B3C50, hit_show_marks);
H3_GAME_FUNCTION(82301B60, pose_mix_animation);
H3_GAME_FUNCTION(82318860, object_set_place);
H3_GAME_FUNCTION(8231FBA0, object_update_lights);
H3_GAME_FUNCTION(82328738, unit_drop_all_weapons);
H3_GAME_FUNCTION(82503060, actor_get_facing_for_moving);
H3_GAME_FUNCTION(8260A380, havok_memory_free);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using h3::native::Whole;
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

    constexpr uint32_t kUnitTypes = 4099;                // one bit for each type of object: characters, vehicles and giants

    // Gives the outermost object that an object is attached to, or NONE for none
    uint32_t Outermost(const PPCContext& ctx, uint32_t object)
    {
        uint32_t top = kNone;
        for (; object != kNone; object = Load32(Data(ctx, object) + 16))
            top = object;
        return top;
    }

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Is nothing of a list still in use? An entry isn't in use when nobody needs it and it may be thrown away.
//   In:  r3 {where the table of entries is, .., +24 the list, .., +96 (byte) it isn't ready}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822AC040, list_is_unused, {
    constexpr uint32_t kEntrySize = 20, kMayGo = 8;  // {.., +2 (byte) settings, .., +6 (2 bytes) how many need it, ..}
    const uint32_t owner = ctx.r3.u32;
    // It isn't ready
    if (Load8(owner + 96) != 0)
        return 0;
    GuestFrame frame(ctx, base, 48);
    const uint32_t foundAt = frame.Address(0), walk = frame.Address(4);
    BeginTableSearch(walk, Load32(owner + 24));
    uint32_t isUnused = 1;
    for (;;)
    {
        const uint32_t found = Call(ctx, base, data_iterator_next, walk);
        Store32(foundAt, found);
        if (found == 0)
            return isUnused;
        const uint32_t entry = Element(Load32(owner), Load32(found + 4), kEntrySize);
        // Nobody needs this one, and it may go
        if (Load16(entry + 6) == 0 && (Load8(entry + 2) & kMayGo) != 0)
            isUnused = 0;
    }
})

// Adds a chain of things that shine onto surfaces (such as marks of shots) to the list of what a view draws, in groups with the same look.
//   In:  r3 for each of them the next one {.., +8704 (2 bytes) each}; r4 those, 44 bytes each {.., +4, +6 (2 bytes) which part of the map,
//        +16 its corners, .., +40 how strong, +44}; r5 which group a look has, 2 bytes each; r6 the views, 560 bytes each; r7 which view;
//        r8 the list {.., +3376 how many groups, +3378 those, 26 bytes each, .., +6708 their order, .., +7220 how many entries, .., +7232
//        those, 368 bytes each}; r9 the chain's first; r10 the look
//   Out: r3 = 1, or 0 when the list is full
// (name unconfirmed)
H3_REPLACE_INT(822B0C68, view_list_add_chain, {
    constexpr uint32_t kGroupCount = 3376, kGroups = 3378, kGroupSize = 26, kOrder = 6708, kMostGroups = 128;
    constexpr uint32_t kCount = 7220, kEntries = 7232, kEntrySize = 368, kMostEntries = 512;
    constexpr uint32_t kViewSize = 560, kMapSize = 108, kPartSize = 40, kThingSize = 44;
    const uint32_t nexts = ctx.r3.u32, things = ctx.r4.u32, groupOfLook = ctx.r5.u32, views = ctx.r6.u32, view = ctx.r7.u32, list = ctx.r8.u32;
    const uint32_t look = ctx.r10.u32;
    int32_t thing = int32_t(ctx.r9.u32);
    GuestFrame frame(ctx, base, 128);

    // The group {look, +2 how many entries for each view, +14 the first one of each}
    const uint32_t groupAt = groupOfLook + uint32_t(int32_t(int16_t(look))) * 2;
    int32_t group = Short(groupAt);
    // No group with this look yet: begin one, if there is room
    if (group == -1)
    {
        group = Short(list + kGroupCount);
        if (group >= int32_t(kMostGroups))
            return 0;
        Store16(list + kGroupCount, uint32_t(group) + 1);
        Store16(groupAt, uint32_t(group));
        Store32(list + kOrder + uint32_t(group) * 4, uint32_t(group));
        const uint32_t made = list + kGroups + uint32_t(group) * kGroupSize;
        Store16(made, look);
        for (uint32_t i = 0; i < 6; ++i)
        {
            Store16(made + 2 + i * 2, 0);
            Store16(made + 14 + i * 2, 0xFFFF);
        }
    }
    const uint32_t groupData = list + kGroups + uint32_t(group) * kGroupSize;

    do
    {
        const int32_t number = Short(list + kCount);
        // The list is full
        if (number >= int32_t(kMostEntries))
            return 0;
        const uint32_t source = things + uint32_t(thing) * kThingSize + 4;
        // (this one isn't used)
        if (Load32(source + 40) == kNone)
        {
            Store16(list + kCount, uint32_t(number) + 1);
            const uint32_t entry = list + kEntries + uint32_t(number) * kEntrySize;
            // Only what this view can see
            if (True(Call(ctx, base, visible_shape_make, views + view * kViewSize, view, source + 12, entry)))
            {
                Store16(entry + 98, uint32_t(group));
                Copy(entry + 124, source + 36, 4);
                Store16(source + 6, uint32_t(number));
                // Which part of the map: the upper 6 bits say which map, the lower 10 which part
                const int32_t place = Short(source + 2), map = place >> 10, part = int32_t(uint32_t(place) << 22) >> 22;
                if (map == -1)
                {
                    Store32(entry + 100, kNone);
                    Store16(entry + 104, 0xFFFF);
                }
                else
                {
                    const uint32_t mapTag = Load32(Load32(Load32(kScenario) + 24) + uint32_t(map) * kMapSize + 12);
                    Store32(entry + 100, Load32(Load32(TagOf(mapTag) + 112) + uint32_t(part) * kPartSize + 4));
                    Store16(entry + 104, uint32_t(map));
                }
                // Count it in its group, for this view
                if (const uint32_t first = groupData + 14 + view * 2; Load16(first) == 0xFFFF)
                    Store16(first, uint32_t(number));
                const uint32_t count = groupData + 2 + view * 2;
                Store16(count, Load16(count) + 1);
            }
        }
        // The next one of the chain
        thing = Short(nexts + (uint32_t(thing) + 4352) * 2);
    } while (thing != -1);
    return 1;
})

// Makes the effects of a particle to which something happened (it hit something, or its time is over), as its definition lists them.
//   In:  r3 particle {.., +8 its group, .., +44 place, +56 speed, ..}; r4 what happened; r5 passed on; r6 where it hit {place, +12, +24
//        directions, ..}, or 0; r7 the particle's present numbers, 4 bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B37B0, particle_make_effects, {
    constexpr uint32_t kEmitterSize = 144, kGroupSize = 96, kSystemSize = 88;  // slots
    constexpr uint32_t kEffect = 0x65666665, kFoot = 0x666F6F74;     // "effe" and "foot": kinds of tags (an effect; effects for each material)
    constexpr uint32_t kTagFile = kLevelFile + 12304;                // where the list of all kinds of tags is: {.., +4 those, 16 bytes each}
    constexpr uint32_t kUp = 0x8203AAE4, kPartSize = 20, kByMaterial = 16;
    const uint32_t particle = ctx.r3.u32, what = ctx.r4.u32, who = ctx.r5.u32, hit = ctx.r6.u32, numbers = ctx.r7.u32;
    const uint32_t emitter = TlsElement(ctx, tls::kParticleEmitters, Load32(particle + 8), kEmitterSize);
    const uint32_t group = TlsElement(ctx, tls::kParticleLocations, Load32(emitter + 20), kGroupSize);
    const uint32_t system = TlsElement(ctx, tls::kParticleSystems, Load32(group + 20), kSystemSize);
    const uint32_t event = Load32(TagOf(Load32(system + 12)) + 48) + uint32_t(Load8(system + 16)) * 68;
    const uint32_t tag = Load32(Load32(event + 60) + uint32_t(Load16(system + 10)) * 92 + 16);
    const uint32_t definition = tag != kNone ? TagOf(tag) : 0;  // {settings, +4 how many effects, +8 those}
    GuestFrame frame(ctx, base, 160);
    uint32_t result = particle;
    // A number of the particle; one kind (20) is never given
    const auto Number = [&](uint32_t which) { return (objects::ShiftBit(which) & ~(1u << 20)) != 0 ? Real(numbers + which * 4) : Real(kZero); };
    for (uint32_t i = 0; i < Load32(definition + 4); ++i)
    {
        const uint32_t part = Load32(definition + 8) + i * kPartSize, effect = Load32(part + 12);
        if (Load8(part + 16) != what || effect == kNone)
            continue;
        const int32_t kind = Short(Load32(kTagAddresses) + uint32_t(int32_t(int16_t(effect))) * 8);
        const uint32_t name = Load32(Load32(Load32(kTagFile) + 4) + uint32_t(kind) * 16);
        if (name == kEffect)
        {
            const uint32_t place = hit != 0 ? hit : particle + 44, way = hit != 0 ? hit + 12 : particle + 56, up = hit != 0 ? hit + 24 : kUp;
            const uint32_t first = Load8(part + 18), second = Load8(part + 19);
            Store32(frame.Address(12), system + 32);
            ctx.f1.f64 = Number(first);
            ctx.f2.f64 = Number(second);
            result = Call(ctx, base, hit_note_add, effect, who, first, second, place, way, up);
        }
        else if (name == kFoot)
            result = Call(ctx, base, hit_show_marks, particle, part, hit, (Load32(definition) & kByMaterial) != 0 ? 0u : kNone);
        else
            result = Call(ctx, base, flight_effect_create, particle, part);
    }
    return result;
})

// Is one of the things that a multiplayer game places (such as a flag) away from its place, with nobody carrying it?
//   In:  r3 its number
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822E8B40, engine_object_is_away, {
    constexpr uint32_t kPlaces = 0xE1A0, kFar = 0x82033BC0;  // slot {.., where each one belongs, 12 bytes each}; half a unit, squared
    const uint32_t number = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t record = Call(ctx, base, engine_record_find, uint32_t(int32_t(int16_t(number))));
    if (record == 0 || Load32(record) == kNone || Load32(record + 8) != kNone)
        return 0;
    const uint32_t place = frame.Address(0), home = TlsSlot(ctx, tls::kGameEngineGlobals) + kPlaces + number * 12;
    Call(ctx, base, object_get_origin, Load32(record), place);
    ppc::FlushModeOff flushModeOff(ctx);
    const double x = Single(Real(home) - Real(place)), y = Single(Real(home + 4) - Real(place + 4)), z = Single(Real(home + 8) - Real(place + 8));
    return Single(y * y + Single(x * x + Single(z * z))) > Real(kFar) ? 1 : 0;
})

// Works out how far an object's playing animation has moved it at one frame.
//   In:  r3 animation channel; r5 (2 bytes) frame; r7 where to put it (12 bytes)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822FBCB0, animation_get_movement_at_frame, {
    constexpr uint32_t kReaders = 0x8279D838 + 16, kReaderSize = 52;  // functions for each way in which such data is stored
    const uint32_t channel = ctx.r3.u32, frameNumber = ctx.r5.u32, to = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t movement = frame.Address(0), steps = frame.Address(16);  // {data, +4 {.., +6 (2 bytes) where in it}, +8, +9}
    Store32(movement, 0);
    Store32(movement + 4, 0);
    Store8(movement + 8, 0);
    Store8(movement + 9, 0);
    const uint32_t found = Call(ctx, base, animation_state_movement_open, channel, movement);
    if (!True(found))
    {
        for (uint32_t k = 0; k < 12; k += 4)
            Copy(to + k, kZero, 4);
        return found;
    }
    const uint32_t data = Load32(movement) + uint32_t(Short(Load32(movement + 4) + 6));
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = Real(kZero);
    ctx.r9.u64 = steps;
    const uint32_t result =
        CallIndirect(ctx, base, Load32(kReaders + uint32_t(Load8(data)) * kReaderSize), data, uint32_t(int32_t(int16_t(frameNumber))), 0u, 0u);
    Copy(to, steps + 16, 12);
    return result;
})

// Mixes an aiming animation into a character's pose. Its frames are a grid: each column looks further to one side, each row further up.
// The direction lies between two rows, so two frames are mixed.
//   In:  r3 and r4 passed on; r5 where the pose is, or 0; f1 how far to the side; f2 how far up; r8 the grid {the angle between columns to
//        one side, +4 to the other, +8 (2 bytes) how many to the one side, +10 to the other, +12 .. +22 the same for rows}; f3 how much of
//        it; r10 passed on, and one more
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82302A30, aiming_animation_apply, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, pose = ctx.r5.u32, grid = ctx.r8.u32, tenth = ctx.r10.u32, last = Load32(ctx.r1.u32 + 84);
    const double side = ctx.f1.f64, up = ctx.f2.f64, amount = ctx.f3.f64;
    if (pose == 0)
        return first;
    GuestFrame frame(ctx, base, 144);
    // In which column (or row) is an angle? Counted from the first one, with a fraction
    const auto Position = [&](double angle, uint32_t at) {
        const double step = angle < Real(kZero) ? Real(at) : Real(at + 4);
        // How many columns or rows away from the middle? Not further than the grid goes
        const double steps = step < Real(kAlmostNothing) ? Real(kZero) : Single(angle / step);
        const int32_t before = Short(at + 8), after = Short(at + 10);
        const double lowest = Single(double(-before)), highest = Single(double(after));
        const double atLeast = steps > lowest ? steps : lowest;
        return Single(Single(double(before)) + (atLeast < highest ? atLeast : highest));
    };
    double column;
    double row;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // Where in the grid does the direction lie?
        column = Position(side, grid);
        row = Position(up, grid + 12);
    }
    const int32_t columns = Short(grid + 8) + Short(grid + 10) + 1, rows = Short(grid + 20) + Short(grid + 22) + 1;
    ctx.f1.f64 = row;
    Call(ctx, base, game_floor);  // round down
    // The two rows around it
    double lower = Single(ctx.f1.f64);
    ctx.f1.f64 = row;
    Call(ctx, base, game_ceil);  // round up
    double upper = Single(ctx.f1.f64);

    {
        ppc::FlushModeOff flushModeOff(ctx);
        const double lastRow = Single(double(rows - 1));
        const auto ToGrid = [&](double value) {
            const double atLeast = value > Real(kZero) ? value : Real(kZero);
            return atLeast < lastRow ? atLeast : lastRow;
        };
        lower = ToGrid(lower);
        upper = ToGrid(upper);
        const double width = Single(double(columns));
        const double lowerFrame = Single(width * lower + column), upperFrame = Single(width * upper + column);
        const double aboveLower = Single(row - lower);
        // Is the direction exactly in one of the rows? Then one frame is enough
        const bool isLower = aboveLower < Real(kAlmostNothing), isUpper = !isLower && Single(upper - row) < Real(kAlmostNothing);
        const bool isOne = isLower || isUpper;
        // Hand over: the one frame, how much of it, the other frame, and how far it is on the way there
        ctx.f1.f64 = isUpper ? upperFrame : lowerFrame;
        ctx.f2.f64 = amount;
        ctx.f3.f64 = isOne ? Real(kZero) : upperFrame;
        ctx.f4.f64 = isOne ? Real(kZero) : aboveLower;
        Store8(frame.Address(7), isOne ? 0 : 1);
    }
    ctx.r8.u64 = tenth;
    ctx.r9.u64 = last;
    ctx.r10.u64 = 1;
    return Call(ctx, base, pose_mix_animation, first, second, pose);
})

// Puts an object somewhere else at once, and tells everybody who has to know.
//   In:  r3 object; r4 where, r5 and r6 its forward and up direction, or 0 each; r7 where to put it into the map, or 0; r8 (byte) for the
//        physics
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82318A80, object_move_and_tell, {
    const uint32_t object = ctx.r3.u32, mapPlace = ctx.r7.u32, eighth = ctx.r8.u32;
    const uint32_t given[3] = {ctx.r4.u32, ctx.r5.u32, ctx.r6.u32};
    GuestFrame frame(ctx, base, 128);
    // Own copies: what was given may be part of the object, which changes now
    uint32_t copies[3] = {};
    for (uint32_t i = 0; i < 3; ++i)
        if (given[i] != 0)
        {
            copies[i] = frame.Address(16 + i * 16);
            Copy(copies[i], given[i], 12);
        }
    Call(ctx, base, object_type_call_at_136, object, copies[0], copies[1], copies[2]);
    Store8(frame.Address(7), 0);
    ctx.r10.u64 = eighth;
    const bool isPlaced = True(Call(ctx, base, object_set_place, object, copies[0], copies[1], copies[2], mapPlace, 1u, 1u));
    if (!isPlaced && !True(Call(ctx, base, object_is_map_variant_placed, object)))
        Call(ctx, base, object_delete, object);  // it is outside of the world
    return Call(ctx, base, object_wake, object);
})

// Notes something about an object, and tells each part of its type (function 96 of each).
//   In:  r3 object; r4 what goes to +208 of its data
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231C9E8, object_set_208_and_tell, {
    const uint32_t object = ctx.r3.u32;
    Store32(Data(ctx, object) + 208, ctx.r4.u32);
    // Each type of object is made of parts, each with a table of functions
    const uint32_t type = Load32(kObjectTypes + uint32_t(Byte(Data(ctx, object) + 154)) * 4);
    GuestFrame frame(ctx, base, 32);
    uint32_t result = object;
    for (uint32_t at = type + 172; Load32(at) != 0; at += 4)
        if (const uint32_t function = Load32(Load32(at) + 96); function != 0)
            result = CallIndirect(ctx, base, function, object);
    return result;
})

// Brings the lights of an object up to date with where it is now, and those of all that is attached to it. Hidden objects are left out.
//   In:  r3 object; r4 (byte) take the lights out of where they were; r5 (byte) put them in where they are now; r6 (byte) also do the
//        objects attached to the same one; r7 (byte) what this one is attached to is known to be visible
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231FBA0, object_update_lights, {
    constexpr uint32_t kHasLightList = 16, kHasOwnLights = 64;  // settings of an object
    const uint32_t takeOut = ctx.r4.u32, putIn = ctx.r5.u32, withOthers = ctx.r6.u32;
    const bool parentIsVisible = True(ctx.r7.u32);
    GuestFrame frame(ctx, base, 128);
    const uint32_t foundAt = frame.Address(0), walk = frame.Address(4);
    uint32_t result;
    for (uint32_t object = ctx.r3.u32;;)
    {
        const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
        // Is it hidden? If what it hangs on is seen, only its own marks count
        if (parentIsVisible)
            result = (Load8(entry + 2) & 16) != 0 || (Load32(data + 4) & 1) != 0 ? 1 : 0;
        else
            result = Call(ctx, base, object_or_parent_is_hidden, object);
        if (True(result))
            return result;

        // The lights that belong to its model: {(byte) it isn't a light, .., +4 light}, 8 bytes each
        if ((Load32(data + 4) & kHasLightList) != 0)
        {
            const int32_t count = int32_t(uint32_t(Short(data + 322)) >> 3);
            const uint32_t list = data + uint32_t(Short(data + 324));
            for (int32_t i = 0; i < count; ++i)
            {
                const uint32_t light = list + uint32_t(i) * 8;
                // (it isn't a light)
                if (Load8(light) != 0)
                    continue;
                result = Load32(light + 4);
                if (result == kNone)
                    continue;
                // Take it out of the rooms where it was, and put it into those where it is
                if (True(takeOut))
                    result = Call(ctx, base, reference_record_release_list, result);
                if (True(putIn))
                    result = Call(ctx, base, light_connect_to_map, Load32(light + 4));
            }
        }
        // Lights that were made for it later
        if ((Load32(data + 4) & kHasOwnLights) != 0)
        {
            BeginTableSearch(walk, TlsSlot(ctx, tls::kLights));
            for (;;)
            {
                result = Call(ctx, base, data_iterator_next, walk);
                Store32(foundAt, result);
                if (result == 0)
                    break;
                if (Load32(result + 80) != object)
                    continue;
                const uint32_t light = Load32(walk + 4);
                if (True(takeOut))
                    Call(ctx, base, reference_record_release_list, light);
                if (True(putIn))
                    Call(ctx, base, light_connect_to_map, light);
            }
        }
        // The first thing that is attached to it, which does the others by itself
        result = Load32(data + 12);
        if (result != kNone)
            result = Call(ctx, base, object_update_lights, result, takeOut, putIn, 1u, 1u);
        if (!True(withOthers) || Load32(data + 8) == kNone)
            return result;
        object = Load32(data + 8);
    }
})

// Takes away what a character holds in its two hands, then all its weapons.
//   In:  r3 the character {.., +602 and +603 (a byte each) which weapon is in each hand, 255 none, .., +606 and +607 which one comes next}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823287F0, unit_empty_hands, {
    constexpr uint32_t kEmptyHand = 54, kRequestSize = 52;  // a kind of request, for the first hand; the next number is for the second
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    GuestFrame frame(ctx, base, 160);
    for (uint32_t hand = 0; hand < 2; ++hand)
    {
        const uint32_t held = Load8(data + 602 + hand), request = frame.Address(hand * 64);
        Store8(data + 606 + hand, 0xFF);
        // Nothing in this hand
        if (held == 0xFF)
            continue;
        for (uint32_t k = 0; k < kRequestSize; k += 4)
            Store32(request + k, 0);
        // Ask the hand to become empty
        Store8(request + 4, 1);
        Store32(request, kEmptyHand + hand);
        Call(ctx, base, object_submit_action, unit, request);
    }
    return Call(ctx, base, unit_drop_all_weapons, unit);
})

// Gives a direction that wanders to the left and right by chance, for something that has no exact goal. If a character steers it, its wish
// is the middle.
//   In:  r3 the object {.., +364 the actor that steers it, or -1, .., +900 the present angle, +904 how fast it turns}; r4 where to put the
//        direction
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8232CCC8, object_get_wandering_direction, {
    constexpr uint32_t kForward = 0x8203AACC;                              // 1, 0, 0
    constexpr uint32_t kPi = 0x82024F00, kMinusPi = 0x82000C20, kTwoPi = 0x820249C8, kEighth = 0x82029244;  // 45 degrees
    constexpr uint32_t kPerAngle = 0x82058938, kPerSpeed = 0x82058934;     // make the room that is left to a number up to 1
    constexpr uint32_t kFastest = 0x82058930, kFastestBack = 0x820587F0;   // 36 degrees a second, and the same to the other side
    constexpr uint32_t kMinusOne = 0x82032938;
    const uint32_t data = Data(ctx, ctx.r3.u32), direction = ctx.r4.u32, actor = Load32(data + 364);
    GuestFrame frame(ctx, base, 64);
    uint32_t result = actor;
    if (actor != kNone)
        result = Call(ctx, base, actor_get_facing_for_moving, actor, direction);
    const bool hasGoal = actor != kNone && True(result);
    if (!hasGoal)
        Copy(direction, kForward, 12);
    const double one = Real(kOne), zero = Real(kZero);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // How much may it turn to either side? Less when it is far to that side already, or turns fast
        double left = one;
        double right = one;
        if (hasGoal)
        {
            const double angle = Real(data + 900), most = Real(kEighth), scale = Real(kPerAngle);
            const double leftRoom = Single(Single(most - angle) * scale), rightRoom = Single(Single(angle + most) * scale);
            if (leftRoom < one)
                left = leftRoom;
            if (rightRoom < one)
                right = rightRoom;
        }
        const double speed = Real(data + 904), full = Real(kTwoPi), scale = Real(kPerSpeed);
        const double leftSpeed = Single(Single(full - speed) * scale), rightSpeed = Single(Single(speed + full) * scale);
        if (left > leftSpeed)
            left = leftSpeed;
        if (right > rightSpeed)
            right = rightSpeed;

        // The game's own random numbers: 0 to 1
        const auto Random = [&] {
            // The next random number of the game's own row, which is the same each time a film is played
            const uint32_t seedAt = TlsSlot(ctx, kRandomSeed), seed = Load32(seedAt) * 0x19660Du + 0x3C6EF35Fu;
            Store32(seedAt, seed);
            return Single(Single(double(seed >> 16)) * Real(kRandomToUnit));
        };
        const double fastest = Real(kFastest), fastestBack = Real(kFastestBack);
        double change;
        if (left < right)
        {
            if (left < Real(kMinusOne))
                change = fastestBack;
            else
            {
                const double range = Single((left < one ? left : one) * fastest - fastestBack);
                change = Single(Random() * range - fastest);
            }
        }
        else if (right < Real(kMinusOne))
            change = fastest;
        else
        {
            const double lowest = Single((right < one ? right : one) * fastestBack), range = Single(fastest - lowest);
            change = Single(Random() * range + lowest);
        }

        const double newSpeed = Single(speed + change);
        StoreFloat(data + 904, newSpeed);
        double angle = Single(Real(TlsSlot(ctx, kGameTime) + 8) * newSpeed + Real(data + 900));
        // Keep it within half a turn to each side
        if (angle < Real(kMinusPi))
            angle = Single(angle + full);
        else if (angle > Real(kPi))
            angle = Single(angle - full);
        StoreFloat(data + 900, angle);
    }
    ctx.f1.f64 = Real(data + 900);
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = Real(data + 900);
    Call(ctx, base, math_sine);

    // Turn the direction around the upright axis (0, 0, 1), written out as for any axis
    ppc::FlushModeOff flushModeOff(ctx);
    const double sine = Single(ctx.f1.f64), x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
    const double xZero = Single(x * zero), yZero = Single(y * zero), zZero = Single(z * zero);
    const double along = Single(Single(Single(xZero + yZero) + z) * Single(one - cosine)), alongZero = Single(along * zero);
    const double newZ = Single(z * cosine + along), newX = Single(x * cosine + alongZero), newY = Single(y * cosine + alongZero);
    StoreFloat(direction + 8, -Single(Single(xZero - yZero) * sine - newZ));
    StoreFloat(direction, -Single(Single(y - zZero) * sine - newX));
    StoreFloat(direction + 4, -Single(Single(zZero - x) * sine - newY));
    return result;
})

// Frees an object from the thing that carries it (a lift, a ship, ..), if that is in the list of such things: from now on it moves by
// itself, as fast as that did.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8232F940, object_leave_carrier, {
    constexpr uint32_t kList = 9728, kCount = 9856;  // slot {.., the list, .., how many}
    const uint32_t object = ctx.r3.u32, carriers = TlsSlot(ctx, tls::kEarlyMovers), data = Data(ctx, object);
    const int32_t count = int32_t(Load32(carriers + kCount));
    uint32_t carrier = kNone;
    bool isFound = false;
    // Is what it hangs on in the list?
    for (int32_t i = 0; i < count && !isFound; ++i)
    {
        carrier = Load32(carriers + kList + uint32_t(i) * 4);
        isFound = carrier == Load32(data + 16);
    }
    if (!isFound || carrier == kNone)
        return object;
    GuestFrame frame(ctx, base, 80);
    const uint32_t place = frame.Address(0), turning = frame.Address(16), speed = frame.Address(32);
    Call(ctx, base, objects_detach, object);
    // Remember what carried it, and take over how fast that moves and turns at this place
    Store32(data + 164, carrier);
    Store32(data + 172, Load32(data + 172) | 2 | 4 | 8);
    Call(ctx, base, object_get_center_of_mass, object, place);
    Call(ctx, base, object_early_mover_transform_point, object, place, speed, turning, 1u, 1u);
    return Call(ctx, base, object_set_velocities_and_wake, object, speed, turning);
})

// Frees what was made for a part of the level's shapes, and marks its place as empty.
//   In:  r3 (2 bytes) which one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823330C0, level_shape_free, {
    constexpr uint32_t kIsReady = 0x321CD, kFirst = 2932, kEntrySize = 28;  // slot {functions, .., (byte), ..}; {.., +24 handle}
    constexpr uint32_t kIsBusy = 548;                    // (byte) in the thread's own storage
    constexpr uint32_t kIsOnStack = 0x80000000, kRoom = 2048;
    const uint32_t which = ctx.r3.u32, shapes = TlsSlot(ctx, tls::kObjectBroadphase), storage = Load32(ctx.r13.u32);
    if (Load8(shapes + kIsReady) == 0)
        return which;
    GuestFrame frame(ctx, base, 16448);
    const uint32_t entry = shapes + ((which & 0xFFFF) + kFirst) * kEntrySize;
    const uint32_t list = frame.Address(0);  // {where, +4 how many, +8 room for how many}: it begins on the stack
    Store32(list + 4, 0);
    Store32(list, frame.Address(12));
    Store8(storage + kIsBusy, 1);
    Store32(list + 8, kIsOnStack | kRoom);
    uint32_t result = CallMethod(ctx, base, shapes, 16, entry, list);
    for (uint32_t k = 0; k < 24; k += 4)
        Store32(entry + k, 0);
    Store32(entry + 24, kNone);
    if (const uint32_t room = Load32(list + 8); (room & kIsOnStack) == 0)
    {
        // It needed more room than that
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        result = Call(ctx, base, havok_memory_free, memory, Load32(list), room << 3, 21u);
    }
    Store8(storage + kIsBusy, 0);
    return result;
})

// Is a place on an object covered from an explosion? For characters four lines are tested, which begin a bit beside the middle of the
// explosion, on all four sides: all must hit something. For others one line is enough.
//   In:  r3 object; r4 the place; r5 the explosion {its tag, .., +24 the object that exploded, .., +36 the middle, .., +140 only one line}
//   Out: r3 = 1 (or another number) when it is covered, else 0
// (name unconfirmed)
H3_REPLACE_INT(82337798, damage_is_covered, {
    constexpr uint32_t kWhatCovers = 0x82F03B5C, kWhatCovers2 = 0x82F03B64;  // for searches: what can be hit (64 bits)
    constexpr uint32_t kIsDead = 4, kNeverCovered = 0x8000, kCanCover = 8;   // settings of an object and of two definitions
    constexpr uint32_t kScenery = 8, kNotAttached = 0x20000;                 // a type of object, as a bit; a setting of a search
    constexpr uint32_t kFoot = 0x8275DD10, kTwo = 0x820242D8;
    const uint32_t object = ctx.r3.u32, place = ctx.r4.u32, explosion = ctx.r5.u32, middle = explosion + 36;
    const uint32_t definition = TagOf(Load32(explosion)), data = Data(ctx, object);
    GuestFrame frame(ctx, base, 480);
    const uint32_t way = frame.Address(0), aside = frame.Address(16), begin = frame.Address(32), across = frame.Address(48);
    const uint32_t center = frame.Address(64), line = frame.Address(80), hit = frame.Address(96), lastHit = frame.Address(192);

    const bool isUnit = (objects::ShiftBit(Load8(data + 154)) & kUnitTypes) != 0;
    if (!isUnit || (Load32(data + 276) & kIsDead) != 0 || !(Real(definition + 24) > Real(kAlmostNothing)) || Load32(explosion + 140) != 0)
    {
        // One line, which ends a bit before the place, towards the object's middle
        if ((Load16(TagOf(Load32(data)) + 2) & kNeverCovered) != 0)
            return 0;
        const double step = Single(Real(kFoot) * Real(kTwo));
        Store16(lastHit + 32, 0xFFFF);
        Call(ctx, base, object_get_center_of_mass, object, center);
        {
            ppc::FlushModeOff flushModeOff(ctx);
            for (uint32_t k = 0; k < 12; k += 4)
                StoreFloat(way + k, Single(Real(center + k) - Real(place + k)));
        }
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, way);
        if (ctx.f1.f64 > step)
        {
            ppc::FlushModeOff flushModeOff(ctx);
            for (uint32_t k = 0; k < 12; k += 4)
                StoreFloat(way + k, Single(Real(way + k) * step + Real(place + k)));
        }
        else
            Copy(way, place, 12);
        return Call(ctx, base, collision_test_between, Whole{Load64(kWhatCovers2)}, middle, way, Outermost(ctx, object),
            Load32(explosion + 24), lastHit);
    }

    // Two directions square to the way from the explosion to the place, and to each other
    double x;
    double y;
    double z;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        x = Single(Real(place) - Real(middle));
        y = Single(Real(place + 4) - Real(middle + 4));
        z = Single(Real(place + 8) - Real(middle + 8));
    }
    StoreFloat(begin, x);
    StoreFloat(begin + 4, y);
    StoreFloat(begin + 8, z);
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, Call(ctx, base, vector3d_perpendicular, begin, across));
    {
        ppc::FlushModeOff flushModeOff(ctx);
        const double acrossX = Real(across), acrossY = Real(across + 4), acrossZ = Real(across + 8);
        StoreFloat(way, Single(acrossZ * y - Single(acrossY * z)));
        StoreFloat(way + 4, Single(z * acrossX - Single(acrossZ * x)));
        StoreFloat(way + 8, Single(acrossY * x - Single(y * acrossX)));
    }
    Call(ctx, base, vector3d_normalize, way);
    const double other[3] = {Real(way), Real(way + 4), Real(way + 8)};

    uint32_t isCovered = 0;
    for (uint32_t side = 0; side < 4; ++side)
    {
        // Where does this line begin? As far aside as nothing is in the way
        Store16(hit + 32, 0xFFFF);
        {
            ppc::FlushModeOff flushModeOff(ctx);
            const double distance = (side & 1) == 0 ? Real(definition + 24) : -Real(definition + 24);
            for (uint32_t k = 0; k < 3; ++k)
                StoreFloat(aside + k * 4, Single((side < 2 ? Real(across + k * 4) : other[k]) * distance));
        }
        const uint32_t outer = Call(ctx, base, object_get_outermost, object);
        ctx.r9.u64 = kNone;
        ctx.r10.u64 = hit;
        Call(ctx, base, collision_test_vector, Whole{Load64(kWhatCovers)}, 0u, middle, aside, outer, Load32(explosion + 24));
        Copy(begin, hit + 8, 12);
        const uint32_t outerNow = Call(ctx, base, object_get_outermost, object);
        isCovered = Call(ctx, base, collision_test_between, Whole{Load64(kWhatCovers)}, begin, place, outerNow, Load32(explosion + 24),
            hit);
        if (True(isCovered))
            continue;

        // Something that is attached to the object can cover it too, such as a shield
        for (uint32_t part = Load32(Data(ctx, object) + 12), partData; part != kNone; part = Load32(partData + 8))
        {
            partData = Data(ctx, part);
            if ((objects::ShiftBit(Load8(ObjectEntry(ctx, part) + 3)) & kScenery) == 0 || (Load16(TagOf(Load32(partData)) + 438) & kCanCover) == 0)
                continue;
            {
                ppc::FlushModeOff flushModeOff(ctx);
                for (uint32_t k = 0; k < 12; k += 4)
                    StoreFloat(line + k, Single(Real(place + k) - Real(begin + k)));
            }
            const uint64_t wanted = Load64(kWhatCovers) & ~(uint64_t(kNotAttached) << 32);
            ctx.r9.u64 = hit;
            if (True(Call(ctx, base, line_test_with_result, part, Whole{wanted}, begin, line, kNone, kNone)))
            {
                isCovered = 1;
                break;
            }
        }
        if (!True(isCovered))
            return isCovered;
    }
    return isCovered;
})
