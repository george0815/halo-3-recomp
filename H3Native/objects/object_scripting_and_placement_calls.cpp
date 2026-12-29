// Functions for commands from scripts to objects, for putting the objects of a level at their places, and for lights.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E3730, object_get_render_description);
H3_GAME_FUNCTION(820F1820, object_involves_player);
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(820FC388, object_set_frozen);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(821105C0, light_get_shape);
H3_GAME_FUNCTION(82110A38, object_delete_at_once);
H3_GAME_FUNCTION(82116558, matrix4x3_from_angles);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(82219D28, status_line_begin);
H3_GAME_FUNCTION(82219ED8, status_line_end);
H3_GAME_FUNCTION(82318B88, object_set_scale);
H3_GAME_FUNCTION(8231A598, object_apply_description);
H3_GAME_FUNCTION(82320050, object_find_by_placement);
H3_GAME_FUNCTION(82330458, object_set_scale_with_children);
H3_GAME_FUNCTION(823305F8, object_scripting_add_to_buffer);
H3_GAME_FUNCTION(82330868, object_schedule_add_to_buffer);
H3_GAME_FUNCTION(82331088, object_placement_describe);
H3_GAME_FUNCTION(823319B8, object_remove_or_freeze);
H3_GAME_FUNCTION(82331DE0, objects_place_for_parts);
H3_GAME_FUNCTION(82332238, placement_get_kind_entry);
H3_GAME_FUNCTION(82332308, object_definition_can_be_damaged);
H3_GAME_FUNCTION(82332788, object_placement_add_to_buffer);
H3_GAME_FUNCTION(82332D90, object_broadphase_fixup_pointers);
H3_GAME_FUNCTION(82332FB8, object_note_visible_rooms);
H3_GAME_FUNCTION(82333248, object_broadphase_add_to_buffer);
H3_GAME_FUNCTION(82333E30, light_update);
H3_GAME_FUNCTION(82335498, light_draw_data_add_to_buffer);
H3_GAME_FUNCTION(82335570, light_globals_add_to_buffer);
H3_GAME_FUNCTION(82349360, object_type_complete_placement);
H3_GAME_FUNCTION(82349560, object_parts_call_60);
H3_GAME_FUNCTION(82349608, object_parts_call_64);
H3_GAME_FUNCTION(82577698, cluster_lists_new);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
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
    constexpr uint32_t kNoText = 0x820009C0;  // an empty text
    constexpr uint32_t kCollectorFunctions = 0x820167D4;  // the functions of a class of the physics library
    constexpr uint32_t kOneFrame = 0x8202AED4;  // 1/30: the seconds of one frame
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kGlobalName = 0x8203B220;  // the text "global"
    constexpr uint32_t kScriptingName = 0x82042BDC;  // the text "object scripting"
    constexpr uint32_t kScheduleName = 0x82042BF8;  // the text "object schedule globals"
    constexpr uint32_t kRegionsName = 0x82042C18;  // the text "object activation regions"
    constexpr uint32_t kPlacementName = 0x82042C3C;  // the text "object placement globals"
    constexpr uint32_t kPlacingName = 0x82042C58;  // the text "placing objects on bsp"
    constexpr uint32_t kBroadphaseName = 0x82042C78;  // the text "object_broadphase"
    constexpr uint32_t kLightsName = 0x82042C94;  // the text "lights"
    constexpr uint32_t kDrawnLightsName = 0x82042C9C;  // the text "render lights"
    constexpr uint32_t kLightDataName = 0x82042CAC;  // the text "nondet_light_data"
    constexpr uint32_t kLightGlobalsName = 0x82042CC0;  // the text "lights globals"
    constexpr uint32_t kLightName = 0x82042CD0;  // the text "light"
    constexpr uint32_t kConnectRegions = 0x82330940;  // activation_regions_connect
    constexpr uint32_t kScriptingPart = 0x8279DAE0;  // the part of memory for scripted objects
    constexpr uint32_t kSchedulePart = 0x8279DAEC;  // the part of memory for the schedule
    constexpr uint32_t kRegionsPart = 0x8279DAF8;  // the part of memory for those areas
    constexpr uint32_t kPlacementPart = 0x8279DB04;  // the part of memory for the placement
    constexpr uint32_t kBroadphasePart = 0x8279DB10;  // the part of memory for the coarse search
    constexpr uint32_t kLightPart1 = 0x8279DB28;  // the parts of memory for the lights
    constexpr uint32_t kLightPart2 = 0x8279DB34;  // (the second one)
    constexpr uint32_t kLightPart3 = 0x8279DB40;  // (the third one)
    constexpr uint32_t kLightPart4 = 0x8279DB4C;  // (the fourth one)
    constexpr uint32_t kLightPart5 = 0x8279DB58;  // (the fifth one)
    constexpr uint32_t kLightPart6 = 0x8279DB64;  // (the sixth one)
}

// Gives the memory for the objects that move before all others back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8232FE28, early_movers_free, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t number = Load32(part + 4);
    Store32(tls::kEarlyMovers + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, number);
})

// Asks for memory for what scripts do with objects, when the game starts.
//   Out: r3 = the memory
H3_REPLACE_INT(8232FE58, object_scripting_initialize, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t memory = Call(ctx, base, object_scripting_add_to_buffer, kScriptingPart, kScriptingName, 0u, 772u);
    Store32(tls::kObjectScripting + Load32(ctx.r13.u32), memory);
    Store8(memory + 768, 0);
    return memory;
})

// Forgets that memory when the game ends.
H3_REPLACE_INT(8232FEA8, object_scripting_dispose, {
    Store32(tls::kObjectScripting + Load32(ctx.r13.u32), 0);
    return ctx.r3.u32;
})

// Forgets, when a new level begins, all objects with which a script does something.
H3_REPLACE_INT(8232FEC0, object_scripting_initialize_for_new_map, {
    // Nothing is noted yet in any of the 32 places
    FillWords(TlsSlot(ctx, tls::kObjectScripting) + 640, kNone, 32);
    Store8(TlsSlot(ctx, tls::kObjectScripting) + 768, 1);
    return ctx.r3.u32;
})

// Marks that memory as not in use when a level is left.
H3_REPLACE_INT(8232FEF8, object_scripting_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kObjectScripting) + 768, 0);
    return ctx.r3.u32;
})

// Gives how much shield an object has.
//   In:  r3 the object
//   Out: f1 = the shield, 0 if it is dead, or -1 if there is no such object
H3_REPLACE_DOUBLE(82330210, object_get_shield, {
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (data == 0)
        return Real(kMinusOne);
    // Bit 4: it is dead
    if (((Load32(data + 276) >> 2) & 1) != 0)
        return Real(kZero);
    return Real(data + 252);
})

// Finds the object that is attached to another one at a place with a name.
//   In:  r3 parent: the other object
//        r4 marker: the name of the place
//   Out: r3 = the object, or kNone
H3_REPLACE_INT(82330378, object_at_marker, {
    const uint32_t parent = ctx.r3.u32, marker = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    if (parent == kNone)
        return kNone;
    const uint32_t data = Data(ctx, parent);
    // Go through the objects that hang on it
    const uint32_t firstChild = Load32(data + 12);
    Call(ctx, base, object_markers_get, parent, marker, frame.Address(0), 1u, 0u);
    if (firstChild == kNone)
        return kNone;
    // It has to be on the same bone, and nearer than 1 unit
    const double markerZ = Real(frame.Address(52));
    const uint32_t wantedBone = SignedShort(frame.Address(0));
    const double markerY = Real(frame.Address(48));
    const double markerX = Real(frame.Address(44));
    const double one = Real(kOne);
    uint32_t child = firstChild;
    do
    {
        const uint32_t childData = Data(ctx, child);
        if (Signed8(Load8(childData + 20)) == wantedBone)
        {
            const double z = Real(childData + 92);
            const double x = Real(childData + 84);
            const double y = Real(childData + 88);
            const double dy = Single(y - markerY);
            const double dx = Single(x - markerX);
            const double dz = Single(z - markerZ);
            if (Single(std::sqrt(Single(dy * dy + Single(dx * dx + Single(dz * dz))))) < one)
                return child;
        }
        // The next one that hangs on the same parent
        child = Load32(childData + 8);
    } while (child != kNone);
    return kNone;
})

// A script lets an object, and all that is attached to it, grow or shrink.
//   In:  r3 the object
//        r5 frames: how much time it takes, in frames (30 per second)
//   Out: r3 = a leftover
H3_REPLACE_INT(82330458, object_set_scale_with_children, {
    const double scale = ctx.f1.f64;
    const uint32_t object = ctx.r3.u32, frames = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    if (object == kNone)
        return object;
    const uint32_t data = Data(ctx, object);
    // Go through the objects that hang on it
    const uint32_t firstChild = Load32(data + 12);
    // Frames into seconds
    ctx.f2.f64 = Single(Single(double(int16_t(frames))) * Real(kOneFrame));
    const uint32_t wasSet = Call(ctx, base, object_set_scale, object, 0u, 0u, 1u);
    if (firstChild == kNone)
        return wasSet;
    uint32_t child = firstChild;
    // The same for each of them, and for what hangs on them
    do
    {
        const uint32_t childData = Data(ctx, child);
        ctx.f1.f64 = scale;
        Call(ctx, base, object_set_scale_with_children, child, 0u, frames);
        child = Load32(childData + 8);
    } while (child != kNone);
    return ctx.r3.u32;
})

// A script gives an object a speed: forward, to the left, and up, as the object is turned now.
//   In:  r3 the object
//   Out: r3 = a leftover
H3_REPLACE_INT(82330508, object_set_velocity, {
    const double upSpeed = ctx.f3.f64;
    const double leftSpeed = ctx.f2.f64;
    const double forwardSpeed = ctx.f1.f64;
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (object == kNone)
        return object;
    const uint32_t data = Data(ctx, object);
    // How is the object turned? +96 its front, +108 its top
    const double forwardZ = Real(data + 104);
    const double forwardY = Real(data + 100);
    const double forwardX = Real(data + 96);
    const double upY = Real(data + 112);
    const double upX = Real(data + 108);
    const double upZ = Real(data + 116);
    // Each direction times its speed, all added. "Left" is up and forward multiplied as vectors
    StoreFloat(frame.Address(0), Single((Single(Single(forwardX * forwardSpeed)
        + Single(Single(forwardZ * upY - Single(forwardY * upZ)) * leftSpeed))) + Single(upX * upSpeed)));
    StoreFloat(frame.Address(4), Single((Single(Single(forwardY * forwardSpeed)
        + Single(Single(forwardX * upZ - Single(upX * forwardZ)) * leftSpeed))) + Single(upY * upSpeed)));
    StoreFloat(frame.Address(8), Single((Single(Single(forwardZ * forwardSpeed)
        + Single(Single(upX * forwardY - Single(forwardX * upY)) * leftSpeed))) + Single(upZ * upSpeed)));
    return Call(ctx, base, object_set_velocities_and_wake, object, frame.Address(0), 0u);
})

// Asks for memory for what scripts do with objects, in the block with the game's state.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(823305F8, object_scripting_add_to_buffer, {
    constexpr uint32_t kGameStateSetObjectScripting = 0x8232FE48;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kObjectScripting, kGameStateSetObjectScripting);
})

// Asks for memory for what scripts do with objects. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(82330698, object_scripting_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, object_scripting_add_to_buffer, part, name, kNoText, size);
})

// Gives the memory for what scripts do with objects back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823306B0, object_scripting_free, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t number = Load32(part + 4);
    Store32(tls::kObjectScripting + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, number);
})

// Asks for memory for the plan of which objects do their work when, at the start of the game.
//   Out: r3 = the memory
H3_REPLACE_INT(823306E0, object_schedule_initialize, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t memory = Call(ctx, base, object_schedule_add_to_buffer, kSchedulePart, kScheduleName, 0u, 636u);
    Store32(tls::kObjectSchedule + Load32(ctx.r13.u32), memory);
    return memory;
})

// Empties that plan when a new level begins.
//   Out: r3 = the plan
H3_REPLACE_INT(82330728, object_schedule_initialize_for_new_map, {
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kObjectSchedule), 0u, 636u);
    return TlsSlot(ctx, tls::kObjectSchedule);
})

// Forgets that memory when the game ends.
H3_REPLACE_INT(82330740, object_schedule_dispose, {
    Store32(tls::kObjectSchedule + Load32(ctx.r13.u32), 0);
    return ctx.r3.u32;
})

// Asks for memory for the plan of the objects' work, in the block for one level.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82330868, object_schedule_add_to_buffer, {
    constexpr uint32_t kGameStateSetObjectScheduleGlobals = 0x823306D0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kObjectSchedule, kGameStateSetObjectScheduleGlobals);
})

// Asks for memory for the plan of the objects' work. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(82330908, object_schedule_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, object_schedule_add_to_buffer, part, name, kNoText, size);
})

// Gives the memory for the plan of the objects' work back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82330920, object_schedule_free, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t number = Load32(part + 4);
    Store32(tls::kObjectSchedule + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, number);
})

// Connects this thread with the list of the areas in which objects are awake.
//   In:  r3 the list
//   Out: r3 = where the thread notes it
H3_REPLACE_INT(82330940, activation_regions_connect, {
    const uint32_t list = ctx.r3.u32;
    const uint32_t noteAt = tls::kActivationRegions + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, noteAt, list);
    return noteAt;
})

// Asks for memory for the areas in which objects are awake, at the start of the game.
//   Out: r3 = the list
H3_REPLACE_INT(82330958, object_activation_regions_initialize, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t list = Call(ctx, base, data_make, kRegionsName, 128u, 40u, 0u, kRegionsPart);
    Store32(tls::kActivationRegions + Load32(ctx.r13.u32), list);
    return list;
})

// Empties the list of those areas when a new level begins.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823309A0, object_activation_regions_initialize_for_new_map, {
    Store8(TlsSlot(ctx, tls::kActivationRegions) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kActivationRegions));
})

// Marks the list of those areas as not in use when a level is left.
H3_REPLACE_INT(823309B8, object_activation_regions_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kActivationRegions) + 41, 0);
    return ctx.r3.u32;
})

// Gives the list of those areas back when the game ends.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823309D0, object_activation_regions_dispose, {
    return Call(ctx, base, data_dispose, TlsSlot(ctx, tls::kActivationRegions));
})

// Asks for memory for the list of areas in which objects are awake, in the block for one level.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82330B08, activation_regions_allocate, {
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kActivationRegions, kConnectRegions);
})

// Gives the memory for that list back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82330BA8, activation_regions_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kActivationRegions + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(part + 4));
})

// Prepares, at the start of the game, for putting objects at their places: each kind of object gets a range of numbers for its places.
//   Out: r3 = the memory
H3_REPLACE_INT(82330BD8, object_placement_initialize, {
    constexpr uint32_t kKinds = 14, kBytes = 4;
    GuestFrame frame(ctx, base, 16);
    // In the memory it is noted which of these places have an object already
    const uint32_t memory = Call(ctx, base, object_placement_add_to_buffer, kPlacementPart, kPlacementName, 0u, kBytes);
    Store32(Load32(ctx.r13.u32) + tls::kObjectPlacement, memory);
    uint32_t firstNumber = 0;
    for (uint32_t i = 0; i < kKinds; ++i)
    {
        // {.., +10 and +12 (2 bytes) where the lists of this kind are in the level's file, +16 how many places}. Kinds that can't be placed
        // have no lists
        const uint32_t kind = Load32(kObjectTypes + i * 4);
        const bool canBePlaced = Load16(kind + 10) != 0xFFFF && Load16(kind + 12) != 0xFFFF;
        Store32(kFirstPlacement + i * 4, canBePlaced ? firstNumber : kNone);
        if (canBePlaced)
            firstNumber += Load32(kind + 16);
    }
    return memory;
})

// Sets the facts about the placement to 0 when a new level begins.
H3_REPLACE_INT(82330C78, object_placement_initialize_for_new_map, {
    Store32(TlsSlot(ctx, tls::kObjectPlacement), 0);
    return ctx.r3.u32;
})

// Puts the objects at their places when a new part of the level is there.
//   Out: r3 = a leftover
H3_REPLACE_INT(82330C90, object_placement_initialize_for_new_structure_bsp, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, status_line_begin, kPlacingName);
    // Everything until this is taken back counts as "the physics are being changed"
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) + 1);
    // While a film scene runs that brings its own objects, only those are placed
    const uint32_t isCinematic = TlsSlot(ctx, tls::kCinematics) != 0 ? uint32_t(Load8(TlsSlot(ctx, tls::kCinematics) + 5)) : 0;
    const uint32_t mode = !True(isCinematic) || Load8(TlsSlot(ctx, tls::kCinematics) + 7) == 0 ? 1 : 2;
    Call(ctx, base, objects_place_for_parts, mode);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) - 1);
    return Call(ctx, base, status_line_end);
})

// Before a new part of the level is there: looks which objects may stay. An object with a place in the level can belong to some parts
// only. Those that don't belong to the new part are removed or put to sleep.
//   In:  r3 oldParts: one bit for each part that was there
//        r4 newParts: one bit for each part that will be there
//   Out: r3 = a leftover
H3_REPLACE_INT(82330D28, object_placement_prepare_for_new_structure_bsp, {
    constexpr uint32_t kIsActive = 1 << 7, kIsFrozen = 1 << 27;         // bits of an object
    enum Origin : uint32_t { kFromLevel = 0, kFromLevel2 = 1, kFromForge = 4 };  // who made the object
    enum Rule : uint32_t { kStaysAlways = 0, kStaysInParts1 = 1, kStaysInParts2 = 2 };  // -1: never
    const uint32_t oldParts = ctx.r3.u32, newParts = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) + 1);

    // The object's place in the level {.., +80 (2 bytes) one bit for each part of the level to which it belongs, ..}, or 0
    const auto PlacementOf = [&](uint32_t object) -> uint32_t {
        const uint32_t number = SignedShort(object + 22);
        // {.., +10 where in the level's tag the list is, +12 where the list of definitions, or -1, +14 the size of an entry}
        const uint32_t kind = Load32(kObjectTypes + Signed8(Load8(object + 154)) * 4);
        if (Load16(kind + 10) == 0xFFFF || Load16(kind + 12) == 0xFFFF)
            return 0;
        const uint32_t list = Load32(kScenario) + SignedShort(kind + 10);
        if (int32_t(number) < 0 || int32_t(number) >= int32_t(Load32(list)))
            return 0;
        return Load32(list + 4) + number * SignedShort(kind + 14);
    };

    // Goes through all objects {the object's data, which types, .., +20 the object, ..}
    const uint32_t cursor = frame.Address(0);
    for (uint32_t at = 0; at < 24; at += 4)
        Store32(cursor + at, 0);
    Store32(cursor + 4, kNone);
    Store32(cursor + 20, kNone);
    Store32(cursor + 24, 0x86868686);  // marks memory that is in use
    while (newParts != oldParts && True(Call(ctx, base, object_iterator_next, cursor)))
    {
        const uint32_t data = Load32(cursor), object = Load32(cursor + 20);
        const uint32_t origin = Signed8(Load8(data + 155));
        // What hangs on another object goes with that one
        if (Load32(data + 16) != kNone || origin == kNone)
            continue;
        const uint32_t placement = (ShiftBit(origin) & (1 << kFromLevel | 1 << kFromLevel2)) != 0 ? PlacementOf(data) : 0;
        const uint32_t bits = Load32(data + 4), rule = Signed8(Load8(Data(ctx, object) + 158));
        bool stays = rule == kStaysAlways;
        if (rule == kStaysInParts1 || rule == kStaysInParts2)
            stays = (Load16(placement + 80) & newParts) != 0;
        if (origin == kFromForge && Load8(kForgeKeepsObjects) != 0)
        {
            Call(ctx, base, object_delete_at_once, object);
            continue;
        }
        // What a player uses always stays
        if (True(Call(ctx, base, object_involves_player, object)))
            stays = true;
        if ((bits & kIsActive) == 0)
        {
            if (!stays)
                Call(ctx, base, object_remove_or_freeze, object);
        }
        else if (stays && (bits & kIsFrozen) != 0)
        {
            // It is frozen, but should be there: let it go
            Call(ctx, base, object_set_frozen, object, 0u);
            Store32(data + 4, Load32(data + 4) & ~kIsFrozen);
        }
    }
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) - 1);
    return ctx.r3.u32;
})

// Puts an object to sleep that doesn't belong to the new part of the level, or removes it, if nothing is lost by that.
//   In:  r3 the object
//   Out: r3 = a leftover
H3_REPLACE_INT(823319B8, object_remove_or_freeze, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, object);
    // No name for scripts, and not something that a player has built in Forge (4), unless that is wanted
    if (Load16(data + 156) == 0xFFFF && (Load8(data + 155) != 4 || Load8(kForgeKeepsObjects) != 0))
    {
        const uint32_t canBeDamaged = Call(ctx, base, object_definition_can_be_damaged, Signed8(Load8(data + 154)), Load32(data));
        // Nothing can have happened to it: it can be made anew at any time. (Things of the map editor stay)
        if (!True(canBeDamaged))
        {
            const uint32_t isMapVariantPlaced = Call(ctx, base, object_is_map_variant_placed, object);
            if (True(isMapVariantPlaced))
                return isMapVariantPlaced;
            return Call(ctx, base, object_delete_at_once, object);
        }
    }
    const uint32_t wasFrozen = Call(ctx, base, object_set_frozen, object, 1u);
    // Bit 0x8000000: asleep because its part of the level is gone
    Store32(data + 4, Load32(data + 4) | 0x8000000);
    return wasFrozen;
})

// Finds the entry in the level's list of kinds that belongs to a place: which tag the object there has.
//   In:  r3 scenario: the level
//        r4 placement: the place: +0 the number of the entry, +62 the kind of object
//   Out: r3 = the entry, or 0
H3_REPLACE_INT(82332238, placement_get_kind_entry, {
    const uint32_t scenario = ctx.r3.u32, placement = ctx.r4.u32;
    const uint32_t number = SignedShort(placement);
    // Nothing chosen, a kind that doesn't exist, or one without such a list
    if (number == kNone)
        return 0;
    const uint32_t kind = Load8(placement + 62);
    if (Signed8(kind) > 13)
        return 0;
    const uint32_t listOffset = SignedShort((Load32(kObjectTypes + (Signed8(kind) << 2))) + 12);
    if (listOffset == kNone)
        return 0;
    if (int32_t(number) < 0)
        return 0;
    const uint32_t list = listOffset + scenario;
    if (int32_t(number) >= int32_t(Load32(list)))
        return 0;
    // 48 bytes for each entry
    return Load32(list + 4) + number * 48;
})

// Says whether the object of a place in the level can be damaged, or has a name. Such objects must exist from the beginning.
//   In:  r3 scenario: the level
//        r4 placement: the place
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82332388, placement_can_be_damaged, {
    const uint32_t scenario = ctx.r3.u32, placement = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // It has a name for scripts
    if (Load16(placement + 2) != 0xFFFF)
        return 1;
    // Otherwise it depends on the object's type
    const uint32_t entry = Call(ctx, base, placement_get_kind_entry, scenario, placement);
    if (entry == 0)
        return 0;
    const uint32_t tag = Load32(entry + 12);
    if (tag != kNone)
        return Call(ctx, base, object_definition_can_be_damaged, Signed8(Load8(placement + 62)), tag);
    return 0;
})

// Gives all objects with a name, whose places are marked, everything again that is written in the level.
//   In:  r3 marked: one bit for each place
//        r4 scenario: the level
//   Out: r3 = a leftover
H3_REPLACE_INT(823325B0, placements_apply_again, {
    const uint32_t marked = ctx.r3.u32, scenario = ctx.r4.u32;
    GuestFrame frame(ctx, base, 528);
    constexpr uint32_t kTypes = 14, kMostNames = 2048;
    const uint32_t description = frame.Address(0);
    for (uint32_t type = 0; type < kTypes; ++type)
    {
        // {.., +10 where the list of the placed objects is in the level's file, +12 the list of their kinds, +14 how large an entry is}
        const uint32_t about = Load32(kObjectTypes + type * 4);
        if (Load16(about + 10) == 0xFFFF || Load16(about + 12) == 0xFFFF)
            continue;
        const uint32_t list = scenario + SignedShort(about + 10), entrySize = SignedShort(about + 14),
            firstNumber = Load32(kFirstPlacement + type * 4);
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list)); ++i)
        {
            // Is this one marked?
            const uint32_t number = firstNumber + i;
            if ((Load32(marked + uint32_t(int32_t(number) >> 5) * 4) & ShiftBit(number & 31)) == 0)
                continue;
            // Only one with a name that exists just now
            const uint32_t placement = Load32(list + 4) + i * entrySize;
            const int32_t name = Short(placement + 70);
            if (name < 0 || name >= int32_t(kMostNames) || Load32(TlsSlot(ctx, tls::kNamedObjects) + uint32_t(name) * 4) == kNone)
                continue;
            const uint32_t object = Call(ctx, base, object_find_by_placement, placement + 56);
            if (object == kNone)
                continue;
            // Describe the object as if it were new, and use that for the one that exists
            const uint32_t kinds = scenario + SignedShort(Load32(kObjectTypes + type * 4) + 12);
            Store16(description + 340, 0);
            Store8(description + 347, 0);
            if (!True(Call(ctx, base, object_placement_describe, type, i, placement, kinds, 0u, 1u, description)))
                continue;
            if (Load32(Data(ctx, object) + 16) == kNone)
                Call(ctx, base, object_set_frozen, object, 0u);
            Call(ctx, base, object_type_complete_placement, description);
            Call(ctx, base, object_parts_call_64, object);
            Call(ctx, base, object_apply_description, object, description);
            Call(ctx, base, object_parts_call_60, object, placement);
        }
    }
    return ctx.r3.u32;
})

// Asks for memory for the facts about the placement, in the block for one level.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82332788, object_placement_add_to_buffer, {
    constexpr uint32_t kGameStateSetObjectPlacementGlobals = 0x82330BC8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kObjectPlacement, kGameStateSetObjectPlacementGlobals);
})

// Asks for memory for the facts about the placement. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(82332828, object_placement_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, object_placement_add_to_buffer, part, name, kNoText, size);
})

// Gives the memory for the facts about the placement back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82332840, object_placement_free, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t number = Load32(part + 4);
    Store32(tls::kObjectPlacement + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, number);
})

// Physics library: ends an object that collects what a search has found, and gives its memory back if wanted.
//   In:  r3 collector: the object
//        r4 bits: bit 1: give the memory back
H3_REPLACE_INT(82332860, broadphase_collector_delete, {
    const uint32_t collector = ctx.r3.u32, bits = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // From now on it is only the simplest kind of collector: that is what C++ does when it deletes one
    Store32(collector, kCollectorFunctions);
    if ((bits & 1) != 0)
    {
        const uint32_t library = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, library, 0u, collector);
    }
    return collector;
})

// Asks for memory for the coarse search for objects, at the start of the game.
//   Out: r3 = the memory
H3_REPLACE_INT(823328B8, object_broadphase_initialize, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t memory = Call(ctx, base, object_broadphase_add_to_buffer, kBroadphasePart, kBroadphaseName, kGlobalName, 0x321D0u, 4u);
    Store32(tls::kObjectBroadphase + Load32(ctx.r13.u32), memory);
    // Begin with everything 0
    Call(ctx, base, memory_fill, memory, 0u, 0x321D0u);
    Store32(kBroadphasePointer, 0);
    Store8(memory + 205260, 0);
    return memory;
})

// Does nothing.
H3_REPLACE_INT(82332D88, unused_function_82332d88, {
    return ctx.r3.u32;
})

// Goes through all objects that are drawn and lie in the level, and notes from which rooms each one can be seen.
//   Out: r3 = a leftover
H3_REPLACE_INT(82332EC0, object_broadphase_note_all_objects, {
    constexpr uint32_t kAllKinds = kNone, kIsInLevel = 1 << 8, kIsDrawn = 1 << 9;
    GuestFrame frame(ctx, base, 80);
    // Tell the table of what is seen that it is being filled
    Store8(TlsSlot(ctx, tls::kObjectBroadphase) + 205261, 1);
    const uint32_t description = frame.Address(0), walk = frame.Address(32);
    BeginObjectSearch(walk, kAllKinds);
    while (True(Call(ctx, base, object_iterator_next, walk)))
    {
        const uint32_t bits = Load32(Load32(walk) + 4), object = Load32(walk + 20);
        if ((bits & kIsDrawn) == 0 || (bits & kIsInLevel) == 0)
            continue;
        Call(ctx, base, object_get_render_description, object, description);
        Call(ctx, base, object_note_visible_rooms, object, description);
    }
    return ctx.r3.u32;
})

// Takes a piece of the game state for the coarse search for objects, and corrects the addresses in it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//        r7 alignment: it begins at a multiple of this power of two
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82333248, object_broadphase_add_to_buffer, {
    constexpr uint32_t kObjectBroadphaseSet = 0x82332D70;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32, alignment = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t piece = Call(ctx, base, shared_buffer_add_part, kGameBlock.pieces, name, secondName, bytes, alignment, kObjectBroadphaseSet, 0u,
        0u);
    const uint32_t memory = PlaceOfPiece(ctx, kGameBlock, piece);
    Store32(Load32(ctx.r13.u32) + tls::kObjectBroadphase, memory);
    if (memory != 0)
        Call(ctx, base, object_broadphase_fixup_pointers, memory);
    NotePiece(ctx, owner, piece);
    return PlaceOfPiece(ctx, kGameBlock, piece);
})

// Asks for memory for the coarse search for objects. (The same without a name for the group.)
//   In:  r3 part: gets the number of the part and its owner
//        r4 size: how many bytes
//        r5 name: the name of the part
//   Out: r3 = the memory
H3_REPLACE_INT(823332D8, object_broadphase_allocate, {
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, object_broadphase_add_to_buffer, part, name, kNoText, size, 0u);
})

// Gives the memory for the coarse search for objects back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823332F0, object_broadphase_free, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t number = Load32(part + 4);
    Store32(tls::kObjectBroadphase + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, number);
})

// Prepares everything for lights when the game starts: at most 400 lights, and tables of which light reaches which part of the level.
//   Out: r3 = a leftover
H3_REPLACE_INT(82333390, lights_initialize, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t lights = Call(ctx, base, data_make, kLightsName, 400u, 228u, 0u, kLightPart4);
    Store32(Load32(ctx.r13.u32) + tls::kLights, lights);
    // What the drawing needs of each light, 24 bytes for each of the 400
    const uint32_t drawnLights = Call(ctx, base, light_draw_data_add_to_buffer, kLightPart5, kLightDataName, kDrawnLightsName, 9600u);
    Store32(Load32(ctx.r13.u32) + tls::kLightData, drawnLights);
    // What all lights share; +8: they are switched on
    const uint32_t globals = Call(ctx, base, light_globals_add_to_buffer, kLightPart6, kLightGlobalsName, 0u, 64u);
    Store8(globals + 8, 1);
    Store32(Load32(ctx.r13.u32) + tls::kLightGlobals, globals);
    if (TlsSlot(ctx, tls::kLights) == 0)
        return globals;
    // Which light reaches which part of the level, and the other way round
    return Call(ctx, base, cluster_lists_new, Load32(ctx.r13.u32) + tls::kClusterLights, kLightName, 0u, kLightPart1, kLightPart2, kLightPart3);
})

// Creates a light at a place of the level.
//   In:  r3 lightTag: the kind of light
//        r4 owner: is noted in the light at +8
//        r5 isForced: 1 to create it even if it never changes
//        r6 placement: the place: +8 where, +20 the turn, +94 bits, +96 the kind, +108 where it ends
//   Out: r3 = the light, or kNone
// (name unconfirmed)
H3_REPLACE_INT(823338B0, light_new_for_vehicle_place, {
    const uint32_t lightTag = ctx.r3.u32, owner = ctx.r4.u32, isForced = ctx.r5.u32, placement = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    const uint32_t definition = TagData(lightTag);
    uint32_t isWanted = 1;
    // Light that is painted into the level already is not needed, unless it moves
    // (Kind 3 is painted in; +144 of the definition: it changes with time)
    if (Load16(placement + 96) == 3 && !True(isForced))
        isWanted = 0;
    if (Load32(definition + 144) != kNone)
        isWanted = 1;
    if (!True(isWanted))
        return kNone;
    const uint32_t newLight = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kLights));
    if (newLight != kNone)
    {
        const double one = Real(kOne);
        const uint32_t entry = TlsElement(ctx, tls::kLights, newLight, 228);
        // At first, it belongs to nothing
        StoreFloat(entry + 200, one);
        Store32(entry + 4, lightTag);
        Store16(entry + 2, 5);
        StoreFloat(entry + 196, one);
        Store32(entry + 16, kNone);
        Store32(entry + 8, owner);
        Store32(entry + 68, kNone);
        Store16(entry + 76, kNone);
        Store32(entry + 80, kNone);
        Store16(entry + 84, kNone);
        Store32(entry + 72, 0);
        Store16(entry + 78, 0);
        // Bit 4 of the place becomes bit 32 of the light
        const uint32_t bits = Load16(placement + 94);
        Store32(entry + 12, kNone);
        Store16(entry + 2, ((bits << 3) & 0x20) | 5);
        // {0 a ball or 1 a cone, +4 width, +8 height, .., +20 how far}
        Call(ctx, base, light_get_shape, newLight, frame.Address(80));
        ctx.f1.f64 = Real(placement + 20);
        ctx.f2.f64 = Real(placement + 24);
        ctx.f3.f64 = Real(placement + 28);
        // Where it is, and in which direction it shines
        Call(ctx, base, matrix4x3_from_angles, frame.Address(16));
        const uint32_t upX = Load32(frame.Address(32));
        const uint32_t upY = Load32(frame.Address(36));
        const uint32_t upZ = Load32(frame.Address(40));
        const uint32_t lookX = Load32(frame.Address(44));
        Store32(entry + 124, Load32(placement + 8));
        const uint32_t lookY = Load32(frame.Address(48));
        const uint32_t lookZ = Load32(frame.Address(52));
        Store32(entry + 128, Load32(placement + 12));
        const uint32_t z = Load32(placement + 16);
        Store32(entry + 176, upX);
        Store32(entry + 180, upY);
        Store32(entry + 184, upZ);
        Store32(entry + 164, lookX);
        Store32(entry + 132, z);
        Store32(entry + 168, lookY);
        Store32(entry + 172, lookZ);
        // The direction to the point where it should end
        StoreFloat(frame.Address(0), Single(Real(placement + 108) - Real(placement + 8)));
        const double endZ = Real(placement + 116);
        const double placeZ = Real(placement + 16);
        StoreFloat(frame.Address(4), Single(Real(placement + 112) - Real(placement + 12)));
        StoreFloat(frame.Address(8), Single(endZ - placeZ));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, frame.Address(0));
        const double length = ctx.f1.f64;
        const uint32_t shape = Load32(frame.Address(80));
        // No such point, or it lies behind a cone: take the direction in which the light looks
        if (length == Real(kZero))
        {
            Store32(frame.Address(8), lookZ);
            Store32(frame.Address(4), lookY);
            Store32(frame.Address(0), lookX);
        }
        else if (int16_t(shape) != 0 && (Single(Real(frame.Address(0)) * Real(entry + 164)
            + (Single(Real(entry + 172) * Real(frame.Address(8)) + Single(Real(entry + 168) * Real(frame.Address(4))))))) < Real(kHalf))
        {
            Store32(frame.Address(8), lookZ);
            Store32(frame.Address(4), lookY);
            Store32(frame.Address(0), lookX);
        }
        double reach = 0;
        // How far does it reach? A round one as far as it is large
        if (int16_t(shape) == 0)
        {
            const double width = Real(frame.Address(84));
            const double height = Real(frame.Address(88));
            reach = width;
            if (!(width > height))
                reach = height;
        }
        else
        {
            reach = Single((Single(Real(entry + 164) * Real(frame.Address(0))
                + (Single(Real(entry + 172) * Real(frame.Address(8))
                + Single(Real(entry + 168) * Real(frame.Address(4))))))) * Real(frame.Address(100)));
        }
        const double directionX = Real(frame.Address(0));
        StoreFloat(entry + 136, Single(directionX * reach + Real(entry + 124)));
        const double directionY = Real(frame.Address(4));
        StoreFloat(entry + 140, Single(directionY * reach + Real(entry + 128)));
        const double directionZ = Real(frame.Address(8));
        StoreFloat(entry + 144, Single(directionZ * reach + Real(entry + 132)));
        // Some begin a tiny bit in front of their place
        if ((Load32(definition) & 2) != 0)
        {
            const double thousandth = Real(kThousandth);
            StoreFloat(entry + 124, Single(directionX * thousandth + Real(entry + 124)));
            StoreFloat(entry + 128, Single(directionY * thousandth + Real(entry + 128)));
            StoreFloat(entry + 132, Single(directionZ * thousandth + Real(entry + 132)));
        }
        // Which parts of the level does it reach?
        Call(ctx, base, light_update, newLight);
        Store32(entry + 224, kNone);
    }
    return newLight;
})
