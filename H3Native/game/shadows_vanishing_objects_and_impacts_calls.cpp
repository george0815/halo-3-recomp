// Four functions that go through many things at once: the views from which the shadows of a light are drawn, what the AI and the scripts
// do when an object vanishes, and the sounds and dust of bodies that touch.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(820A8BF0, ai_iterator_next_marked);
H3_GAME_FUNCTION(820D4560, hs_thread_cursor_reset);
H3_GAME_FUNCTION(820D5218, object_lists_collect_garbage);
H3_GAME_FUNCTION(820DF668, physics_any_body_is_active);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F4290, point_get_ground_material);
H3_GAME_FUNCTION(82106F78, effect_location_get_cluster);
H3_GAME_FUNCTION(821134B0, impact_update);
H3_GAME_FUNCTION(82115740, place_get_nearest_camera_distance);
H3_GAME_FUNCTION(82154188, visible_shape_make);
H3_GAME_FUNCTION(82156290, bounds2d_add_points);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(82248478, impact_delete);  // effect_delete
H3_GAME_FUNCTION(822486C8, objects_handle_contacts);
H3_GAME_FUNCTION(822488C8, body_note_contact);
H3_GAME_FUNCTION(82248B70, contact_groups_join);
H3_GAME_FUNCTION(82248F88, effect_list_sort);
H3_GAME_FUNCTION(822494B0, impact_lose_contact);
H3_GAME_FUNCTION(8224E1F8, script_variable_read_from_game);
H3_GAME_FUNCTION(8224E598, script_variable_write_to_game);
H3_GAME_FUNCTION(82263C78, owner_remove_object);
H3_GAME_FUNCTION(823AA5D0, unit_release_from_player);
H3_GAME_FUNCTION(82500D78, actor_forget_object);
H3_GAME_FUNCTION(82501138, actor_delete);
H3_GAME_FUNCTION(8250C9E0, object_is_pathfinding_mobile);
H3_GAME_FUNCTION(82524418, object_vocalizations_delete);
H3_GAME_FUNCTION(82528518, object_leave_group);
H3_GAME_FUNCTION(8254BC78, squad_remove_vehicle);
H3_GAME_FUNCTION(82557798, ai_forget_object);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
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

    using namespace h3::native::cseries::vectors;
    Vector Negative(const Vector& a) { return {-a.x, -a.y, -a.z}; }
    // Goes through a data array with sub_82084740: {array, handle, index}, a loop at a time
    template <typename Body>
    void ForEach(PPCContext& ctx, uint8_t* base, uint32_t iterator, uint32_t array, const Body& body)
    {
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, kNone);
        Store32(iterator, TlsSlot(ctx, array));
        for (uint32_t i = Call(ctx, base, data_iterator_next, iterator); i != 0; i = Call(ctx, base, data_iterator_next, iterator))
            body(i);
    }
}

// Makes the views from which the shadows of a light are drawn. A lamp that shines in all directions needs six, one for each side of a
// cube; any other light needs one.
//   In:  r3 the direction in which the light shines; r4 a direction at a right angle to it; r5 the light {+0 kind, +12 .., +28 a third
//        direction, +40 how far away it begins, +44 place, +60 .., +68 how far away it begins for a lamp, +88 and +92 how large its
//        picture is, +100 how far it reaches}; r6 where to put the views (560 bytes each); r7 where to put how many (16 bits)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210FF88, light_make_shadow_views, {
    constexpr uint32_t kMinusOne = 0x82032938, kTiny = 0x8202490C, kForward = 0x8203AACC, kLeft = 0x8203AAD8, kEmptyRectangle = 0x827C5D34;
    // In a view: {+0 yes or no, +4 the matrix that undoes the next one, +56 a matrix {scale, three directions, place}, +108 whether it has
    // a near end, and +112 where, +116 a plane, +132 to +140 yes or no, +136 how far, +144 what is worked out from this, +512 how many
    // corners, +516 the corners}
    constexpr uint32_t kViewSize = 560, kMatrix = 56, kAcross = 60, kSide = 72, kBack = 84, kPlace = 96, kCornerCount = 512, kCorners = 516;
    // The six sides of a cube, and which of its eight corners belong to each
    constexpr int8_t kSides[6][3] = {{0, 0, -1}, {1, 0, 0}, {0, 1, 0}, {-1, 0, 0}, {0, -1, 0}, {0, 0, 1}};
    constexpr uint8_t kSideCorners[6][4] = {{0, 1, 2, 3}, {0, 3, 7, 4}, {0, 4, 5, 1}, {1, 5, 6, 2}, {2, 6, 7, 3}, {4, 7, 6, 5}};
    constexpr bool kIsPositive[8][3] = {{true, true, false},  {false, true, false}, {false, false, false}, {true, false, false},
                                        {true, true, true},   {false, true, true},  {false, false, true},  {true, false, true}};
    const uint32_t shines = ctx.r3.u32, sideways = ctx.r4.u32, light = ctx.r5.u32, views = ctx.r6.u32, countOut = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 528);
    const uint32_t rectangle = frame.Address(16), corners = frame.Address(240);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf), tiny = Real(kTiny), minusOne = Real(kMinusOne);
    Store16(countOut, int16_t(Load32(light)) == 0 ? 6 : 1);
    for (int32_t i = 0; i < Short(countOut); ++i)
    {
        const uint32_t view = views + uint32_t(i) * kViewSize, matrix = view + kMatrix;
        Copy(rectangle, kEmptyRectangle, 16);
        Call(ctx, base, memory_fill, view, 0u, kViewSize);
        if (int16_t(Load32(light)) == 0)
        {
            const double begins = Real(light + 68), size = begins > tiny ? begins : tiny;
            for (uint32_t j = 0; j < 8; ++j)
                for (uint32_t k = 0; k < 3; ++k)
                    StoreFloat(corners + j * 12 + k * 4, kIsPositive[j][k] ? size : -size);
            Store8(view, 0);
            Store8(view + 108, 0);
            StoreFloat(view + 136, begins);
            const auto Number = [&](int8_t value) { return value == 0 ? zero : value > 0 ? one : minusOne; };
            const Vector back = Negative({Number(kSides[i][0]), Number(kSides[i][1]), Number(kSides[i][2])});
            WriteVector(view + kBack, back);
            // Two more directions, at right angles
            const Vector to = ReadVector(i == 1 || i == 3 ? kLeft : kForward);
            Vector side = {Single(back.y * to.z - Single(back.z * to.y)), Single(back.z * to.x - Single(back.x * to.z)),
                           Single(back.x * to.y - Single(back.y * to.x))};
            const double length = Single(std::sqrt(Single(side.z * side.z + Single(side.y * side.y + Single(side.x * side.x)))));
            if (!(std::fabs(length) < tiny))
            {
                const double by = Single(one / length);
                side = {Single(side.x * by), Single(side.y * by), Single(side.z * by)};
            }
            WriteVector(view + kSide, side);
            WriteVector(view + kAcross, {Single(back.z * side.y - Single(back.y * side.z)), Single(back.x * side.z - Single(side.x * back.z)),
                                         Single(side.x * back.y - Single(back.x * side.y))});
            Copy(view + kPlace, light + 44, 12);
            StoreFloat(matrix, one);
            // Where the four corners of this side are in the picture
            const uint32_t seen = frame.Address(48);
            for (uint32_t j = 0; j < 4; ++j)
            {
                Call(ctx, base, matrix4x3_inverse_transform_vector, matrix, corners + kSideCorners[i][j] * 12u, seen);
                const double perDepth = Single(one / Real(seen + 8));
                StoreFloat(view + kCorners + j * 8, -Single(perDepth * Real(seen)));
                StoreFloat(view + kCorners + j * 8 + 4, -Single(perDepth * Real(seen + 4)));
            }
            Store32(view + kCornerCount, 4);
            Call(ctx, base, bounds2d_add_points, rectangle, 4u, view + kCorners);
        }
        else
        {
            Store16(countOut, 1);
            // The original clears it a second time here
            Call(ctx, base, memory_fill, view, 0u, kViewSize);
            Copy(view + kAcross, light + 28, 12);
            Copy(view + kSide, sideways, 12);
            WriteVector(view + kBack, Negative(ReadVector(shines)));
            Copy(view + kPlace, light + 44, 12);
            StoreFloat(matrix, one);
            Store8(view, Load32(light) == 1 && Real(light + 12) < tiny ? 1 : 0);
            // The plane at which it begins
            const double begins = Real(light + 40);
            Store8(view + 108, begins > zero ? 1 : 0);
            StoreFloat(view + 112, begins);
            const Vector d = ReadVector(shines), place = ReadVector(view + kPlace);
            const Vector at = {Single(d.x * begins + place.x), Single(d.y * begins + place.y), Single(d.z * begins + place.z)};
            Copy(view + 116, shines, 12);
            StoreFloat(view + 128, Single(at.x * d.x + Single(d.z * at.z + Single(d.y * at.y))));
            StoreFloat(view + 136, Single(Real(light + 100) + begins));
            // The picture is a rectangle around the middle of the light
            const uint32_t seen = frame.Address(32);
            Call(ctx, base, matrix4x3_inverse_transform_vector, matrix, light + 60, seen);
            const double perBegin = Single(one / Real(light + 40)), perDepth = Single(one / Real(seen + 8));
            const double halfWidth = Single(Single(Real(light + 88) * perBegin) * half),
                         halfHeight = Single(Single(Real(light + 92) * perBegin) * half);
            const double x = -Single(perDepth * Real(seen)), y = -Single(perDepth * Real(seen + 4));
            const double left = Single(x - halfWidth), right = Single(halfWidth + x), low = Single(y - halfHeight), high = Single(halfHeight + y);
            const double places[4][2] = {{left, low}, {right, low}, {right, high}, {left, high}};
            for (uint32_t j = 0; j < 4; ++j)
            {
                StoreFloat(view + kCorners + j * 8, places[j][0]);
                StoreFloat(view + kCorners + j * 8 + 4, places[j][1]);
            }
            Store32(view + kCornerCount, 4);
            StoreFloat(rectangle, left);
            StoreFloat(rectangle + 4, right);
            StoreFloat(rectangle + 8, low);
            StoreFloat(rectangle + 12, high);
        }
        Store8(view + 140, 1);
        Store8(view + 132, 1);
        Store8(view + 133, 0);
        Call(ctx, base, matrix4x3_inverse, matrix, view + 4);
        Call(ctx, base, visible_shape_make, view, 0u, rectangle, view + 144);
    }
    return ctx.r3.u32;
})

// An object vanishes: everything in the AI that knows about it has to forget it.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82111030, ai_object_deleted, {
    constexpr uint32_t kSquads = 132;  // {+1 the AI is on, .., +968 how many objects of interest, +972 which, .., +1020 8 events}
    constexpr uint32_t kEvents = 1020, kInterest = 968;
    constexpr uint32_t kUnits = 0x1003, kOnesThatAreKnown = 0x1803, kOnesToStandOn = 0x14C3;  // types of objects, one bit each
    constexpr uint32_t kCreature = 11, kProjectile = 5;
    const uint32_t object = ctx.r3.u32, ai = TlsSlot(ctx, tls::kAiGlobals);
    // The AI is off: nothing knows about the object
    if (Load8(ai + 1) == 0)
        return object;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t data = Data(ctx, object), iterator = frame.Address(4);
    const int32_t type = int8_t(Load8(data + 154));
    // One of the noted events may be about it (a sound, an explosion)
    for (uint32_t i = 0; i < 8; ++i)
        if (const uint32_t event = ai + kEvents + i * 16; Load32(event) == object)
        {
            Store32(event, kNone);
            Store32(event + 4, kNone);
            StoreFloat(event + 12, Real(kZero));
            Store16(event + 10, 0);
            Store16(event + 8, 0);
            break;
        }

    const uint32_t typeBit = ShiftBit(uint32_t(type));
    const bool isMarked = (Load8(data + 187) & 2) != 0;
    if ((typeBit & kOnesThatAreKnown) != 0 || isMarked)
    {
        Call(ctx, base, ai_forget_object, object);
        if ((typeBit & kUnits) != 0)
        {
            // The actor who moves it, and who used to move it
            const uint32_t unit = Data(ctx, object);
            if (Load32(unit + 368) != kNone)
                Call(ctx, base, unit_release_from_player, object);
            if (const uint32_t actor = Load32(unit + 364); actor != kNone)
                Call(ctx, base, actor_delete, actor, 0u);
            // A vehicle that was made for a squad of the level
            if (Load8(unit + 154) == 1)
                if (const uint32_t squad = Load32(unit + 1280); int32_t(squad & 0xFFFF) < int32_t(Load32(Load32(kScenario) + 908)))
                    Call(ctx, base, squad_remove_vehicle, squad, object);
            ForEach(ctx, base, iterator, kTrackings, [&](uint32_t tracking) {
                if (Load32(tracking + 72) != object)
                    return;
                Store32(tracking + 72, kNone);
                Store8(tracking + 111, 0);
                Store8(tracking + 110, 0);
            });
            // The last one of the list takes its place
            for (int32_t i = 0; i < Short(ai + kInterest); ++i)
            {
                const uint32_t entry = ai + kInterest + 4 + uint32_t(i) * 4;
                if (Load32(entry) != object)
                    continue;
                const int32_t count = int16_t(Short(ai + kInterest) - 1);
                Store16(ai + kInterest, uint32_t(count));
                if (count > 0)
                    Store32(entry, Load32(ai + kInterest + 4 + uint32_t(count) * 4));
            }
            if (Load8(ai + 1) != 0)
                ForEach(ctx, base, iterator, kSquads, [&](uint32_t squad) {
                    if (Load32(squad + 132) == object)
                        Store32(squad + 132, kNone);
                });
        }
        else if (type == int32_t(kCreature))
            Call(ctx, base, object_leave_group, object);
        Call(ctx, base, object_vocalizations_delete, object);
    }

    if ((typeBit & kOnesToStandOn) != 0)
    {
        // Actors can walk on it
        constexpr uint32_t kMoverCount = 150, kFiringPlaces = 408;
        if (True(Call(ctx, base, object_is_pathfinding_mobile, object)))
            for (uint32_t i = 0; i < kMoverCount; ++i)
                if (const uint32_t mover = TlsSlot(ctx, tls::kReferenceFrames) + i * 8; Load32(mover) == object)
                {
                    Store32(mover, kNone);
                    Store16(mover + 4, 0);
                }
        ForEach(ctx, base, iterator, kFiringPlaces, [&](uint32_t place) {
            if (Load32(place + 4) == object)
                Store32(place + 4, kNone);
        });
    }
    // A projectile only if it is marked
    if (type != int32_t(kProjectile) || (Load8(data + 187) & 2) != 0)
    {
        // Every actor who gets out of its way: {actor, +4 the array, .., +16 only active ones, +20 handle}
        const uint32_t cursor = frame.Address(0);
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        {
            Store32(cursor + 12, kNone);
            Store32(cursor + 8, kNone);
            Store8(cursor + 16, 0);
            Store32(cursor + 4, TlsSlot(ctx, kActors));
        }
        while (Call(ctx, base, ai_iterator_next_marked, cursor) != 0)
            Call(ctx, base, actor_forget_object, Load32(cursor + 20), object);
        constexpr uint32_t kDangerCount = 5, kDangerSize = 120, kSwarmSize = 52;
        for (uint32_t i = 0; i < kDangerCount; ++i)
        {
            const uint32_t danger = TlsSlot(ctx, tls::kSwarmSpawners) + i * kDangerSize;
            if (Load32(danger + 16) != object)
                continue;
            if (const uint32_t swarm = Load32(danger); swarm != kNone)
                Store8(TlsElement(ctx, tls::kSwarms, swarm, kSwarmSize) + 49, 0);
            Store32(danger + 16, kNone);
            Store32(danger, kNone);
            Store16(danger + 4, 0);
        }
    }
    constexpr uint32_t kLastCount = 4, kLastSize = 44;
    for (uint32_t i = 0; i < kLastCount; ++i)
        if (const uint32_t last = TlsSlot(ctx, tls::kAiPlayerStates) + i * kLastSize; Load32(last + 4) == object)
        {
            Store32(last + 4, kNone);
            Store16(last + 8, 0xFFFF);
            Store16(last + 10, 0);
        }
    return ctx.r3.u32;
})

// An object vanishes: takes it out of all variables of the level's scripts, and out of the lists of objects that they hold.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82111C60, scripts_object_deleted, {
    constexpr uint32_t kGlobals = 456, kThreadSize = 1316, kListSize = 12;
    constexpr uint32_t kIsKnownToScripts = 0x10000000;
    // Global variables are numbered in two groups: first those of the game, then those of the level. A number with this bit is one of the
    // game
    constexpr int32_t kGameGlobalCount = 1262;
    constexpr uint32_t kIsGameGlobal = 0x8000;
    constexpr int32_t kObjectList = 31, kFirstObject = 65, kLastObject = 71;  // types of variables
    const uint32_t object = ctx.r3.u32;
    if ((Load32(Data(ctx, object) + 4) & kIsKnownToScripts) == 0)
        return object;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t scenario = Load32(kScenario), iterator = frame.Address(4);
    const auto IsObject = [&](int32_t type) { return type >= kFirstObject && type <= kLastObject; };
    // A variable with a list doesn't need it any more if the object is in it. Says whether to clear the variable
    const auto LeavesList = [&](uint32_t list) {
        if (list == kNone || !True(Call(ctx, base, owner_remove_object, list, object)))
            return false;
        const uint32_t entry = TlsElement(ctx, tls::kObjectLists, list, kListSize);
        if (Load16(entry + 6) != 0)
            return false;
        Store16(entry + 4, Load16(entry + 4) - 1);
        return true;
    };

    ForEach(ctx, base, iterator, kGlobals, [&](uint32_t global) {
        const int32_t index = int16_t(Load32(iterator + 4));
        const bool isGame = index < kGameGlobalCount;
        const uint32_t number = uint32_t(isGame ? index : index - kGameGlobalCount) & 0x7FFF;
        const uint32_t name = uint32_t(int32_t(int16_t(number | (isGame ? kIsGameGlobal : 0))));
        const int32_t type = isGame ? int16_t(Load32(Load32(kGameScriptGlobals + number * 4))) : Short(Load32(scenario + 1028) + number * 40 + 32);
        if (!IsObject(type) && type != kObjectList)
            return;
        Call(ctx, base, script_variable_read_from_game, name);
        const uint32_t slot = isGame ? number : number + uint32_t(kGameGlobalCount);
        const uint32_t value = Load32(Load32(TlsSlot(ctx, tls::kHsGlobals) + 68) + slot * 8 + 4);
        if (IsObject(type) ? value != object : !LeavesList(value))
            return;
        Store32(global + 4, kNone);
        Call(ctx, base, script_variable_write_to_game, name);
    });

    // And in the scripts that run: each keeps the variables of its own on a stack
    const uint32_t cursor = frame.Address(0);
    Store32(cursor, 0);  // (the end of the list above; if no scripts run, the next function doesn't touch it)
    Call(ctx, base, hs_thread_cursor_reset, cursor);
    uint32_t handle = Load32(cursor);
    const uint32_t scripts = TlsSlot(ctx, tls::kScriptRuntime);
    while (Load8(scripts) != 0 && handle != kNone)
    {
        const uint32_t threads = TlsSlot(ctx, tls::kScriptThreads), thread = Load32(threads + 68) + (handle & 0xFFFF) * kThreadSize;
        const uint32_t next = Call(ctx, base, data_next_index, threads, (handle + 1) & 0xFFFF);
        handle = next == kNone ? kNone : uint32_t(Load16(Load32(threads + 68) + Load32(threads + 36) * next)) << 16 | next;
        for (int32_t at = Short(thread + 16); at != -1;)
        {
            // {.., +40 which script, .., +48 where its variables are, +50 where the script is that called it}
            const uint32_t level = thread + uint32_t(at);
            const int32_t which = int32_t(Load32(level + 40));
            if (which >= 0 && which < int32_t(Load32(scenario + 1012)))
            {
                constexpr uint32_t kScriptSize = 52, kParameterSize = 36;
                const uint32_t script = Load32(scenario + 1016) + uint32_t(which) * kScriptSize;
                const uint32_t values = thread + uint32_t(Short(level + 48)) + 36;
                for (int32_t i = 0; i < int32_t(Load32(script + 40)); ++i)
                {
                    const int32_t type = Short(Load32(script + 44) + uint32_t(i) * kParameterSize + 32);
                    const uint32_t value = values + uint32_t(i) * 4;
                    if (IsObject(type) ? Load32(value) == object : type == kObjectList && LeavesList(Load32(value)))
                        Store32(value, kNone);
                }
            }
            at = Short(level + 50);
        }
    }
    return Call(ctx, base, object_lists_collect_garbage);
})

// Goes on with everything that comes from two bodies that touch: sounds of rolling and sliding, dust, sparks. Those that have ended are
// removed.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82112D58, impacts_update, {
    // An impact {.., +4 kind, +8 how old another must be to be replaced, +12 how many contacts it has, +14 ticks without one (s8), +16 ..,
    // +44 object, +52 material, +54 cluster, +56 to +80 its sounds and effects, .., +124 .., +168 when it was heard last}
    constexpr uint32_t kImpacts = 260, kBodySize = 144, kShapeSize = 72, kContactSize = 68;
    constexpr uint32_t kLeastTime = 0x8203385C, kLongerWithParts = 0x82026484;  // 0.2 seconds, and 1.5
    constexpr uint32_t kInWater = 3;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // The body in the physics of a handle, and that of an object
    const auto Body = [&](uint32_t handle) { return Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * kBodySize; };
    const auto BodyOf = [&](uint32_t object) { return Load32(Data(ctx, object) + 160); };
    Call(ctx, base, objects_handle_contacts);

    // A contact that is on another kind of ground now, or in another room, gets a new impact
    const uint32_t iterator = frame.Address(20), cursor = frame.Address(32), material = frame.Address(0), cluster = frame.Address(4);
    ForEach(ctx, base, iterator, kImpacts, [&](uint32_t impact) {
        const uint32_t body = BodyOf(Load32(impact + 44));
        if (body == kNone)
            return;
        Store16(cursor + 8, 0);
        Store16(cursor + 10, 0xFFFF);
        Store8(cursor, 0);
        Store32(cursor + 4, Load32(Body(body) + 8));
        const uint32_t handle = Load32(iterator + 4);
        for (Call(ctx, base, object_contact_iterator_next, cursor); True(Call(ctx, base, object_contact_iterator_is_valid,
            cursor)); Call(ctx, base, object_contact_iterator_next, cursor))
        {
            const uint32_t group = Load32(Load32(Body(BodyOf(Load32(cursor + 4))) + 32) + uint32_t(Short(cursor + 8)) * kShapeSize);
            const uint32_t contact = group + uint32_t(Short(cursor + 10)) * kContactSize;
            if (Load32(contact + 4) != handle)
                continue;
            Call(ctx, base, point_get_ground_material, material, uint32_t(Load16(contact + 12)), contact + 24);
            Call(ctx, base, effect_location_get_cluster, cluster, contact);
            if (Load16(material) == Load16(impact + 52) && Load16(cluster) == Load16(impact + 54))
                continue;
            Call(ctx, base, impact_lose_contact, impact, handle, 0u);
            Store32(contact + 4, kNone);
            Call(ctx, base, body_note_contact, Load32(impact + 44), contact);
        }
    });

    const uint32_t second = frame.Address(52);
    ForEach(ctx, base, second, kImpacts, [&](uint32_t impact) {
        const uint32_t handle = Load32(second + 4);
        const auto HasParts = [&] {
            for (const uint32_t at : {56u, 64u, 72u, 76u, 80u})
                if (Load32(impact + at) != kNone)
                    return true;
            return false;
        };
        if (Load16(impact + 12) != 0 &&
            (True(Call(ctx, base, physics_any_body_is_active, Body(BodyOf(Load32(impact + 44))))) || Load32(impact + 4) == kInWater))
        {
            // The bodies still touch, and at least one of them moves
            Store8(impact + 14, 0);
            Call(ctx, base, impact_update, impact, handle);
        }
        else
        {
            // It ends when nothing is left of it, or after a short time
            constexpr int32_t kMostTicks = 126;
            const int32_t next = int8_t(Load8(impact + 14)) + 1, ticks = next < kMostTicks ? next : kMostTicks;
            Store8(impact + 14, uint32_t(ticks));
            const uint32_t time = TlsSlot(ctx, kGameTime);
            const auto WasHeard = [&] {
                const uint32_t last = Load32(impact + 168);
                if (last == kNone)
                    return false;
                const double ticksPerSecond = Single(double(Short(time + 4)));
                return int32_t(Load32(time + 12) - last) <= objects::TruncateToInt32(Single(ticksPerSecond * Real(kLeastTime) + Real(kHalf)));
            };
            if ((!HasParts() && !WasHeard()) || !(Single(Real(time + 8) * Single(double(ticks))) < Real(kLeastTime)))
            {
                Call(ctx, base, impact_delete, handle);
                return;
            }
        }
        Call(ctx, base, place_get_nearest_camera_distance, impact + 124);
        const double age = ctx.f1.f64;
        StoreFloat(impact + 8, HasParts() ? Single(age * Real(kLongerWithParts)) : age);
    });
    Call(ctx, base, contact_groups_join);
    return Call(ctx, base, effect_list_sort);
})
