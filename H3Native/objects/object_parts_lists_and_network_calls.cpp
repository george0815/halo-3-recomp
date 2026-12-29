// Functions around objects and the parts that their types are made of, lists of particle systems, blocks of memory that are moved together,
// and the network's state.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/network_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82082370, text_format_values);  // puts numbers and words into a text, as vsnprintf does
H3_GAME_FUNCTION(820852B0, stream_store_finish_reading);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(8209D068, matrix4x3_from_point_and_quaternion);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // finds the part of the level that a place is in
H3_GAME_FUNCTION(820D9970, object_place_outside_of_walls);
H3_GAME_FUNCTION(820DBED0, smooth_number_set_goal);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820EE150, unit_draw_wanted_weapon);
H3_GAME_FUNCTION(8210AB90, biped_get_collision_pill);
H3_GAME_FUNCTION(8214B4A0, particle_system_end);
H3_GAME_FUNCTION(8215BEB0, object_note_colors);
H3_GAME_FUNCTION(821FC968, object_play_sound_at_marker);
H3_GAME_FUNCTION(822AC478, stream_cache_release_unwanted);
H3_GAME_FUNCTION(822B1610, character_movement_set_way);  // begins a feeling that a character's face shows
H3_GAME_FUNCTION(822B4EE8, particle_systems_delete);
H3_GAME_FUNCTION(822B5558, particle_system_delete);
H3_GAME_FUNCTION(822B71B8, beam_systems_delete);
H3_GAME_FUNCTION(822B7420, beams_delete);
H3_GAME_FUNCTION(82301B60, pose_mix_animation);
H3_GAME_FUNCTION(823174D0, object_forget_note);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82320360, object_bones_to_local);
H3_GAME_FUNCTION(82332470, level_find_cluster_near);
H3_GAME_FUNCTION(823476E8, unit_begin_dead_movement);
H3_GAME_FUNCTION(82352080, area_from_object);
H3_GAME_FUNCTION(823A0E00, network_get_local_address);
H3_GAME_FUNCTION(823A72D0, network_get_nat_type);
H3_GAME_FUNCTION(823A94C8, object_player_is_here_on_client);
H3_GAME_FUNCTION(823A9548, object_get_player_in_control);
H3_GAME_FUNCTION(823A9638, object_get_consoles_to_tell);
H3_GAME_FUNCTION(823B2788, network_connection_changed);
H3_GAME_FUNCTION(823BFB50, session_stop);
H3_GAME_FUNCTION(823BFBB0, simulation_set_wait_state);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823D2E50, connections_measure_dispose);
H3_GAME_FUNCTION(823DD420, life_cycle_change_state);
H3_GAME_FUNCTION(8240A4D8, simulation_event_send);  // sends an event to the other consoles
H3_GAME_FUNCTION(8244F740, object_light_forget);
H3_GAME_FUNCTION(824649C8, beam_gpu_delete);
H3_GAME_FUNCTION(824739B8, first_person_start_movement);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(826099D0, XNetCleanup);
H3_GAME_FUNCTION(82609A70, XNetXnAddrToMachineId);
H3_GAME_FUNCTION(82609C18, network_library_dispose);
H3_GAME_FUNCTION(826BD1E8, XOnlineCleanup);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace life_cycle = h3::native::life_cycle;  // what the console is doing in the network
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    // The network's sessions {(byte) ready, .., +8 what it does, .., +88 that of the group, .., +96 that of the game}
    constexpr uint32_t kSessionState = 0x679F8;      // in a session
    constexpr uint32_t kParticleSystems = 496, kParticleSystemSize = 96;  // slot
    constexpr uint32_t kBeamSystems = 504, kBeamSystemSize = 48;          // slot
    constexpr uint32_t kBeams = 536, kBeamSize = 52;                      // slot

    // An object's type is made of several parts (such as object, item, weapon), and each has a list of functions. Calls the one at `at` of
    // each part that has it, with the object and up to three more values
    template <class... Values>
    uint32_t CallTypeParts(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t at, Values... values)
    {
        constexpr uint32_t kParts = 172;
        const uint32_t type = Load32(kObjectTypes + uint32_t(Byte(Data(ctx, object) + 154)) * 4);
        uint32_t result = object;
        for (uint32_t i = 0; Load32(type + kParts + i * 4) != 0; ++i)
            if (const uint32_t function = Load32(Load32(type + kParts + i * 4) + at); function != 0)
                result = CallIndirect(ctx, base, function, object, values...);
        return result;
    }

    // Deletes an entry of a table, what it has at `contentAt`, and all entries that come after it
    //   entry {.., +4 the next one, ..}
    uint32_t DeleteChain(PPCContext& ctx, uint8_t* base, uint32_t slot, uint32_t size, uint32_t contentAt, PPCFunc* deleteContent,
                         PPCFunc* deleteNext)
    {
        const uint32_t handle = ctx.r3.u32, table = TlsSlot(ctx, slot), entry = Element(table, handle, size);
        GuestFrame frame(ctx, base, 48);
        if (const uint32_t content = Load32(entry + contentAt); content != kNone)
            Call(ctx, base, deleteContent, content);
        if (const uint32_t next = Load32(entry + 4); next != kNone)
            Call(ctx, base, deleteNext, next);
        return Call(ctx, base, datum_delete, table, handle);
    }

    // Puts an entry of a table at the end of a chain of them
    void AppendToChain(const PPCContext& ctx, uint32_t slot, uint32_t size)
    {
        uint32_t next = ctx.r3.u32 + 4;
        while (Load32(next) != kNone)
            next = TlsElement(ctx, slot, Load32(next), size) + 4;
        Store32(next, ctx.r4.u32);
    }

    // Lets a character begin to lower or raise their weapon: the weight "weapon_down" of the mixing board goes to a goal in f1 seconds
    uint32_t LowerWeapon(PPCContext& ctx, uint8_t* base, uint32_t goal, uint32_t curve)
    {
        constexpr uint32_t kKindSize = 300, kWhich = 0x8273DDF4;
        const uint32_t unit = ctx.r3.u32;
        if (unit == kNone)
            return unit;
        const uint32_t data = Data(ctx, unit), body = data + uint32_t(Short(data + 336)), kind = Load32(body + 116);
        const uint32_t place = kind <= 2 ? Load32(kMixingBoards + kind * kKindSize + 20) : 0;
        return Call(ctx, base, smooth_number_set_goal, body + 176 + place + Load32(kWhich) * 3, goal, curve);
    }
}

// Moves all blocks of a store of memory together, so that the free room is in one piece.
//   In:  r3 {.., +12 the store {.., +32 for the function, .., +48 a function that moves the contents, .., +72 the first block, .., +112 the
//        table of blocks {.., +4 how many pages, +8 where, +12 the next one}}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822AC770, block_store_compact, {
    const uint32_t owner = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Throw out first what nobody needs; what stays is pushed towards the beginning
    uint32_t result = Call(ctx, base, stream_cache_release_unwanted, owner), to = 0;
    // Take the blocks in the order in which they lie; `to` is the first free page
    const uint32_t store = Load32(owner + 12);
    for (uint32_t block = Load32(store + 72); block != kNone;)
    {
        const uint32_t entry = Element(Load32(store + 112), block, 24), from = Load32(entry + 8);
        if (from > to)
        {
            // The owner moves the contents, because it may have to correct addresses in them
            if (const uint32_t move = Load32(store + 48); move != 0)
                result = CallIndirect(ctx, base, move, Load32(store + 32), block, from, to);
            Store32(entry + 8, to);
        }
        // The table can have moved, too
        const uint32_t now = Element(Load32(store + 112), block, 24);
        // The next one goes right behind this one
        to += Load32(entry + 4);
        block = Load32(now + 12);
    }
    return result;
})

// Makes a store of memory work until nothing waits any more.
//   In:  r3 the store {.., +24 {.., +56 how many wait}}; r4 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822AC808, block_store_finish, {
    const uint32_t store = ctx.r3.u32, how = ctx.r4.u32;
    uint32_t result = store;
    GuestFrame frame(ctx, base, 32);
    while (int32_t(Load32(Load32(store + 24) + 56)) > 0)
        result = Call(ctx, base, stream_store_finish_reading, store, how);
    return result;
})

// Changes how much a loaded thing is needed. From 2 on, its block of memory may not be given to others.
//   In:  r3 {the store {the things, .., +12 {.., +112 the blocks}}}; r4 which one; r5 how much
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822ACC78, cache_entry_set_need, {
    constexpr int32_t kMustStay = 2;
    constexpr uint32_t kIsLoaded = 1, kIsLocked = 2;
    const uint32_t store = Load32(ctx.r3.u32), which = ctx.r4.u32, entry = Element(Load32(store), which, 20);
    // How much it was needed until now, and how much from now on
    const int32_t before = Short(entry + 6), now = int32_t(ctx.r5.u32);
    Store16(entry + 6, ctx.r5.u32);
    // Not in memory, or nothing changes about whether it must stay
    if ((Load8(entry + 2) & kIsLoaded) == 0 || (before >= kMustStay) == (now >= kMustStay))
        return ctx.r3.u32;
    // The entry's block has the same number as the entry (24 bytes each); there the mark is set or taken away
    const uint32_t block = Element(Load32(Load32(store + 12) + 112), which, 24);
    Store16(block + 2, now >= kMustStay ? Load16(block + 2) | kIsLocked : Load16(block + 2) & ~kIsLocked);
    return ctx.r3.u32;
})

// Gives a store another size.
//   In:  r3 {how large a page is, as a power of two; +4 where its memory comes from; +8 the store; +12 its memory, +16 how large that is};
//        r4 the wanted size
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822ACDF8, block_store_resize, {
    constexpr uint32_t kChange = 8;
    const uint32_t owner = ctx.r3.u32, page = 1u << Load32(owner), source = Load32(owner + 4);
    GuestFrame frame(ctx, base, 16);
    // Only whole pages: round up
    const uint32_t size = (ctx.r4.u32 + page - 1) & ~(page - 1);
    // The source gives or takes back memory, and writes the new address and size to +12 and +16
    const uint32_t result = CallMethod(ctx, base, source, kChange, owner + 12, size);
    const uint32_t store = Load32(owner + 8), pages = Load32(owner + 16) >> Load32(owner);
    // The store must know how many pages it has now ...
    Store32(store + 56, pages);
    const uint32_t blocks = Load32(store + 112);
    // ... and how many it may use for each block (an eighth each, by the number of blocks)
    Store32(store + 64, pages == 0 || blocks == 0 ? kNone : pages / Load32(blocks + 32) * 8);
    return result;
})

// Asks a source of data how large something is.
//   In:  r3 {what, .., +8 the source}
//   Out: r3 = its size, or 0
// (name unconfirmed)
H3_REPLACE_INT(822AD008, data_source_get_size, {
    const uint32_t what = Load32(ctx.r3.u32), source = Load32(ctx.r3.u32 + 8);
    GuestFrame frame(ctx, base, 64);
    const uint32_t answer = frame.Address(0);
    return True(CallMethod(ctx, base, source, 0, what, answer)) ? Load32(answer + 4) : 0;
})

// Adds an entry to a list as a copy of another one, with two things changed.
//   In:  r3 the list {how many, +4 the entries, 44 bytes each}; r4 (short) which one to copy; r5 (short), r6 (byte) the changes
//   Out: r3 = its place in the list, or NONE when there are 256 already
// (name unconfirmed)
H3_REPLACE_INT(822B0078, list256_add_copy, {
    constexpr uint32_t kMost = 256, kSize = 44;
    const uint32_t list = ctx.r3.u32, count = Load32(list);
    // No room for one more
    if (count == kMost)
        return kNone;
    // The numbers are short ones (16 bits, with a sign) in the original
    const uint32_t place = uint32_t(int32_t(int16_t(count)));
    const uint32_t from = list + 4 + uint32_t(int32_t(int16_t(ctx.r4.u32))) * kSize, to = list + 4 + place * kSize;
    Store32(list, count + 1);
    // Everything as in the other one, except +4 and +8
    Store16(to, Load16(from));
    Store16(to + 4, ctx.r5.u32);
    Store16(to + 2, Load16(from + 2));
    Store16(to + 6, Load16(from + 6));
    Copy(to + 12, from + 12, 32);
    Store8(to + 8, ctx.r6.u32);
    return place;
})

// Ends all systems of particles in a list that come after one of them.
//   In:  r3 {.., +64 the first one, +68 the last one}; r4 which one stays the last, or NONE: end all
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B4148, particle_list_cut, {
    constexpr uint32_t kSize = 96;  // slot: {.., +16 the next one}
    const uint32_t list = ctx.r3.u32, last = ctx.r4.u32;
    uint32_t result = list, system;
    GuestFrame frame(ctx, base, 32);
    if (last == kNone)
    {
        // None stays: the list is empty
        system = Load32(list + 64);
        Store32(list + 64, kNone);
    }
    else
    {
        // Cut the chain behind the one that stays: it has no next one any more
        const uint32_t entry = TlsElement(ctx, tls::kParticleLocations, last, kSize);
        system = Load32(entry + 16);
        Store32(entry + 16, kNone);
    }
    Store32(list + 68, last);
    while (system != kNone)
    {
        // Look up the next one before this one is gone
        const uint32_t next = Load32(TlsElement(ctx, tls::kParticleLocations, system, kSize) + 16);
        result = Call(ctx, base, particle_system_end, system);
        system = next;
    }
    return result;
})

// Deletes a group of particle systems, and all groups that come after it.
//   In:  r3 the group {.., +4 the next one, .., +12 its first system}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B4EE8, particle_systems_delete,
               { return DeleteChain(ctx, base, kParticleSystems, kParticleSystemSize, 12, particle_system_delete,
                   particle_systems_delete); })

// Puts such a group at the end of a chain.
//   In:  r3 {.., +4 the first one, or NONE}; r4 the group
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822B4F50, particle_systems_append, {
    AppendToChain(ctx, kParticleSystems, kParticleSystemSize);
    return ctx.r3.u32;
})

// Deletes a group of beams (such as those of lasers), and all groups that come after it.
//   In:  r3 the group {.., +4 the next one, .., +12 its first beam}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B71B8, beam_systems_delete,
               { return DeleteChain(ctx, base, kBeamSystems, kBeamSystemSize, 12, beams_delete, beam_systems_delete); })

// Puts such a group at the end of a chain.
//   In:  r3 {.., +4 the first one, or NONE}; r4 the group
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822B7220, beam_systems_append, {
    AppendToChain(ctx, kBeamSystems, kBeamSystemSize);
    return ctx.r3.u32;
})

// Deletes a beam, and all that come after it.
//   In:  r3 the beam {.., +4 the next one, +8 what the graphics chip keeps for it}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B7420, beams_delete, { return DeleteChain(ctx, base, kBeams, kBeamSize, 8, beam_gpu_delete, beams_delete); })

// How long is a text with letters of 16 bits?
//   In:  r3 the text
//   Out: r3 = how many letters, 128 at most
// (name unconfirmed)
H3_REPLACE_INT(822F6F20, wide_text_get_length_128, {
    uint32_t length = 0;
    while (length < 128 && Load16(ctx.r3.u32 + length * 2) != 0)
        ++length;
    return length;
})

// Prepares numbers that are used divided by a first one.
//   In:  r3 where to put them; f1 the first one; f2, f3, f4, f5, f6 the others
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822F8FD8, scaled_numbers_set, {
    const uint32_t to = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // Dividing once and multiplying five times is quicker than dividing five times
    const double scale = Single(Real(kOne) / ctx.f1.f64);
    StoreFloat(to + 16, Single(scale * ctx.f4.f64));
    StoreFloat(to, Single(scale * ctx.f2.f64));
    StoreFloat(to + 4, Single(scale * ctx.f3.f64));
    StoreFloat(to + 8, Single(scale * ctx.f5.f64));
    StoreFloat(to + 12, Single(scale * ctx.f6.f64));
    // The rest begins with zeros
    Call(ctx, base, large_memset, to + 20, 0u, 12u);
    return Call(ctx, base, large_memset, to + 36, 0u, 8u);
})

// How much of an animation is still left?
//   In:  r3 the animation {.., +28 how far it is, 0 to 1}
//   Out: f1 = 1 to 0; 0 when nothing plays
// (name unconfirmed)
H3_REPLACE_FLOAT(822FB110, animation_get_rest, {
    ppc::FlushModeOff flushModeOff(ctx);
    return AnimationIsPlaying(ctx.r3.u32) ? Single(Real(kOne) - Real(ctx.r3.u32 + 28)) : Real(kZero);
})

// Works out where a bone of a face or a body is at one moment of an animation, as a matrix.
//   In:  r3, r4, r6 passed on: the animation and the bone; f1 when, in seconds; r7 where to put the matrix
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822FCBB8, animation_get_bone_matrix, {
    constexpr uint32_t kNoMovement = 0x8203AAA8, kPicturesPerSecond = 0x8202AF7C;
    const uint32_t matrix = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t bone = frame.Address(32);  // {how it is turned, +16 its place, +28 its size}
    // Begin with a bone that isn't turned or moved, in its usual size
    Copy(bone, kNoMovement, 32);
    Store8(frame.Address(7), 0);
    // Animations count in pictures, 30 in a second
    ctx.f1.f64 = Single(ctx.f1.f64 * Real(kPicturesPerSecond));
    // Take the animation fully (1), without any fading
    ctx.f2.f64 = Real(kOne);
    ctx.f3.f64 = Real(kZero);
    ctx.f4.f64 = Real(kZero);
    Call(ctx, base, pose_mix_animation, ctx.r3.u32, ctx.r4.u32, 1u, ctx.r6.u32, 0u, 0u, bone, 1u);
    // Its turning and place as one matrix
    return Call(ctx, base, matrix4x3_from_point_and_quaternion, matrix, bone + 16, bone);
})

// Switches an area of a match (a hill, a goal, a territory, a teleporter) on or off, and tells the other consoles. The bit for it is kept
// in the object that marks the area; game_area_is_on reads it.
//   In:  r3 area: the area {.., +96 the object that marks it}
//        r4 isOn: (byte) 1 to switch it on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822FE928, game_area_switch, {
    constexpr uint32_t kFlag = 0x100, kChange = 0x1000;
    const uint32_t owner = ctx.r3.u32, isOn = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Is the object still there, and is it one made for matches? Only those have the part with this bit (+340: where that begins)
    const uint32_t data = Load32(owner + 96) == kNone ? 0 : Call(ctx, base, object_try_and_get_and_verify_type, Load32(owner + 96), kNone);
    if (data == 0 || Short(data + 340) == -1)
        return data;
    // Set the bit or take it away
    const uint32_t part = data + uint32_t(Short(data + 340));
    Store16(part, True(isOn) ? Load16(part) | kFlag : Load16(part) & ~kFlag);
    // The other consoles get it with the next message about this object
    return Call(ctx, base, object_changed, Load32(owner + 96), kChange);
})

// Lets each part of an object's type forget what it keeps for drawing it.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231CAC0, object_parts_end_drawing, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 48);
    const uint32_t result = CallTypeParts(ctx, base, object, 100);
    Store32(data + 208, kNone);
    Store8(data + 214, 0);
    return result;
})

// Finds the part of the level in which an object is.
//   In:  r3 object {.., +48 the middle of the ball around it, +60 how large that is, .., +84 its place}; r4 where to put it {(byte) part of
//        the level, (byte) cluster}
//   Out: r3 = 1, or 0 when it is outside
// (name unconfirmed)
H3_REPLACE_INT(8231FFB8, object_find_cluster, {
    constexpr uint32_t kOutside = 255;
    const uint32_t data = Data(ctx, ctx.r3.u32), cluster = ctx.r4.u32, middle = data + 48;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, cluster_reference_from_point, cluster, middle);
    if (Load8(cluster) == kOutside)
    {
        // The middle is in a wall. Is another part of the ball inside, or at least the object's own place?
        ctx.f1.f64 = Real(data + 60);
        if (!True(Call(ctx, base, level_find_cluster_near, Load32(kActiveParts), middle, 0u, cluster)))
            Call(ctx, base, cluster_reference_from_point, cluster, data + 84);
    }
    return Load8(cluster) != kOutside ? 1 : 0;
})

// Works out how each bone of an object is turned relative to the one that it hangs on. An animation goes on from there.
//   In:  r3 object; r4 one bit for each bone that is wanted, or 0 = all
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823202D0, object_note_pose, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    // It has no room for a pose
    if (Load16(data + 312) == 0xFFFF)
        return object;
    // From the object's type to its model, and from there to its animations. Without them there is nothing to do
    const uint32_t model = Load32(TagData(Load32(data)) + 64);
    if (model == kNone)
        return object;
    const uint32_t animations = Load32(TagData(model) + 12);
    if (animations == kNone)
        return object;
    // The room for the pose: its size in bytes, 32 for each bone
    return Call(ctx, base, object_bones_to_local, object, ctx.r4.u32, TagData(animations), uint32_t(Short(data + 310)) >> 5,
                data + uint32_t(Short(data + 312)));
})

// Does what another thread has asked for about an object.
//   In:  r3 {the object, +4 (short) what: 0 forget its note, 1 .., 2 note its colors, +6 (short) for the last one}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82320760, object_do_request, {
    const uint32_t request = ctx.r3.u32, object = Load32(request);
    GuestFrame frame(ctx, base, 16);
    const uint32_t exists = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (exists == 0)
        return 0;
    // A number below 0 becomes a very large one here, so that nothing is done for it
    const uint32_t what = uint32_t(Short(request + 4));
    if (what == 0)
        return Call(ctx, base, object_forget_note, object);
    if (what == 1)
        return Call(ctx, base, object_light_forget, object);
    return what == 2 ? Call(ctx, base, object_note_colors, object, Load16(request + 6) != 0 ? 1u : 0u) : exists;
})

// Plays the sound that belongs to a kind of thing, at an object. Such as when a grenade is taken.
//   In:  r3 object; r4 (short) which kind
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823220E0, object_play_kind_sound, {
    constexpr uint32_t kSize = 16;
    const uint32_t object = ctx.r3.u32, kinds = Load32(Load32(kGameGlobalsTag) + 348);
    // The game's globals have a list of the kinds, 16 bytes each, beginning at +156
    const uint32_t sound = Load32(kinds + uint32_t(int32_t(int16_t(ctx.r4.u32))) * kSize + 156);
    if (sound == kNone)
        return object;
    GuestFrame frame(ctx, base, 32);
    const uint32_t record = frame.Address(0);
    // Not at a certain bone (none), and as loud as it is meant (1)
    Store32(record + 4, sound);
    StoreFloat(record + 8, Real(kOne));
    Store32(record + 12, 0);
    Store32(record, kNone);
    return Call(ctx, base, object_play_sound_at_marker, record, object);
})

// Lets an object disappear within some seconds.
//   In:  r3 object; r5 (byte) 1: one more flag; f1 how many seconds
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8232DAE0, object_begin_disappearing, {
    constexpr uint32_t kDisappears = 8, kOther = 16, kChange = 0x08000000;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    Store32(data + 372, Load32(data + 372) | kDisappears | (True(ctx.r5.u32) ? kOther : 0));
    // At least one step of the game's time
    const double step = Real(TlsSlot(ctx, kGameTime) + 8), seconds = ctx.f1.f64 > step ? ctx.f1.f64 : step;
    StoreFloat(data + 868, Single(Real(kOne) / seconds));
    return Call(ctx, base, object_changed, object, kChange);
})

// Hands a request for a task to the state that a unit's body is in (walking, sitting, flying .., see types/motor_names.h). The state begins
// the task if it is one that is possible in it.
//   In:  r3 unit: the unit
//        r4 request: {there is one, +1 at once, +4 the task, +8 the action, +12 what the task needs}
//   Out: r3 = 0 it can't, 1 done, 2 it goes on for a while
// (name unconfirmed)
H3_REPLACE_INT(8233E620, motor_submit_task, {
    constexpr uint32_t kStates = 16, kQuestion = 12;
    const uint32_t unit = ctx.r3.u32, request = ctx.r4.u32, data = Data(ctx, unit), state = Load32(data + uint32_t(Short(data + 358)));
    if (state >= kStates)
        return 0;
    const uint32_t functions = Load32(kMotorStates + state * 4);
    if (functions == 0 || Load32(functions + kQuestion) == 0)
        return 0;
    return CallIndirect(ctx, base, Load32(functions + kQuestion), unit, request);
})

// Moves an object to a place where it isn't inside of a wall. The distance can be given in widths of a character.
//   In:  r3 object; r4 to r7, r10 passed on (see object_place_outside_of_walls); f2 how far; on the stack (byte) 1: in widths
//   Out: r3 = 1 when it was moved
// (name unconfirmed)
H3_REPLACE_INT(82345970, object_place_near, {
    const uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, d = ctx.r7.u32, e = ctx.r10.u32;
    // (The ninth value of a call lies on the stack)
    const uint32_t isInWidths = Load8(ctx.r1.u32 + 87);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    if (isInWidths != 0)
    {
        const uint32_t width = frame.Address(0);
        const double distance = ctx.f2.f64;
        // How wide is this character? Then the distance is that many widths
        Call(ctx, base, biped_get_collision_pill, object, frame.Address(8), frame.Address(4), width);
        ctx.f2.f64 = Single(Real(width) * distance);
    }
    ctx.f1.f64 = Real(kZero);
    return Call(ctx, base, object_place_outside_of_walls, object, a, b, c, d, 0u, 0u, e);
})

// Moves a character to a place at a wall (for example into cover), and changes its way of moving to the one that is used there.
//   In:  r3 character; r4 the place
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82347670, unit_place_at_wall, {
    constexpr uint32_t kAtWall = 5;
    const uint32_t unit = ctx.r3.u32, place = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, character_movement_set_way, Data(ctx, unit) + 1216, kAtWall);
    return Call(ctx, base, object_move_and_tell, unit, place, 0u, 0u, 0u, 0u);
})

// Lets a character move in its usual way again: the dead have their own way, some flying characters fly, and all others walk.
//   In:  r3 character
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82347760, unit_begin_usual_movement, {
    constexpr uint32_t kIsDead = 4, kIsFlyer = 0x10;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    if ((Load32(data + 276) & kIsDead) != 0)
        return Call(ctx, base, unit_begin_dead_movement, unit);
    const uint32_t way = (Load32(TagData(Load32(data)) + 908) & kIsFlyer) != 0 ? 2 : 1;
    return Call(ctx, base, character_movement_set_way, data + 1216, way);
})

// Tells each part of an object's type about something that happened to it.
//   In:  r3 object; r4 what
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82349560, object_parts_call_60, {
    const uint32_t object = ctx.r3.u32, what = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    return CallTypeParts(ctx, base, object, 60, what);
})

// The same for another thing, with three values.
//   In:  r3 object; r4, r5, r6 the values
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823496A8, object_parts_call_148, {
    const uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    return CallTypeParts(ctx, base, object, 148, a, b, c);
})

// The same for a third thing.
//   In:  r3 object; r4 what
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82349760, object_parts_call_140, {
    const uint32_t object = ctx.r3.u32, what = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    return CallTypeParts(ctx, base, object, 140, what);
})

// Is a weapon's trigger being held, and how long already?
//   In:  r3 weapon; r4 (short) which trigger; r5 where to put how long, or 0
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8234CF10, weapon_trigger_is_held, {
    const uint32_t trigger = Data(ctx, ctx.r3.u32) + uint32_t(int32_t(int16_t(ctx.r4.u32))) * 24, to = ctx.r5.u32;
    const int32_t state = Short(trigger + 564);
    const bool isHeld = state >= 1 && state <= 6, isCounted = state >= 1 && state <= 3;
    if (to != 0)
        Store16(to, isCounted ? Load16(trigger + 580) : 0xFFFF);
    return isHeld ? 1 : 0;
})

// Describes how a character is built, for its physics.
//   In:  r3 character; r4 where to put the description, 80 bytes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82351FF8, unit_describe_body, {
    const uint32_t unit = ctx.r3.u32, to = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t result = Call(ctx, base, memory_fill, to, 0u, 80u);
    const uint32_t data = Data(ctx, unit);
    if (Short(data + 340) == -1)
        return result;
    return Call(ctx, base, area_from_object, unit, data + uint32_t(Short(data + 340)), to);
})

// Gives a character something to do that needs no more than its name.
//   In:  r3 character; r4 which task (see types/motor_names.h)
//   Out: r3 = 1 when it does it
// (name unconfirmed)
H3_REPLACE_INT(823549A8, unit_begin_plain_task, {
    const uint32_t unit = ctx.r3.u32, which = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t task = frame.Address(0);
    for (uint32_t i = 4; i <= 48; i += 4)
        Store32(task + i, 0);
    Store32(task, which);
    return Call(ctx, base, object_submit_action, unit, task);
})

// Lets a character raise their weapon again.
//   In:  r3 character; f1 seconds
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82362988, unit_raise_weapon, { return LowerWeapon(ctx, base, 1, 1); })

// Lets a character lower their weapon.
//   In:  r3 character; f1 seconds
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82362A08, unit_lower_weapon, { return LowerWeapon(ctx, base, 3, 6); })

// Takes an entry out of one list, and puts it at the front of another one.
//   In:  r3 which entry; r4 where the first list begins; r5 where the other one begins
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82364070, linked_entry_move, {
    constexpr uint32_t kSize = 20;  // slot: {.., +8 the one before, +12 the one after}
    const uint32_t which = ctx.r3.u32, entries = TlsSlot(ctx, tls::kRecyclingVolumes), first = ctx.r5.u32;
    const auto Entry = [&](uint32_t number) { return entries + number * kSize; };
    const uint32_t entry = Entry(which);
    // The neighbors now belong together
    if (const uint32_t before = Load32(entry + 8); before != kNone)
        Store32(Entry(before) + 12, Load32(entry + 12));
    else
        Store32(ctx.r4.u32, kNone);
    if (const uint32_t after = Load32(entry + 12); after != kNone)
        Store32(Entry(after) + 8, Load32(entry + 8));
    Store32(entry + 8, kNone);
    const uint32_t second = Load32(first);
    Store32(entry + 12, second);
    if (second != kNone)
        Store32(Entry(second) + 8, which);
    Store32(first, which);
    return which;
})

// Changes the state of a character: ends the old one, and begins the new one.
//   In:  r3 where the state is noted; r4 the character; r5 the new state, or NONE
//   Out: r3 = what the new state's first function says, or 1
// (name unconfirmed)
H3_REPLACE_INT(8236D508, unit_state_change, {
    constexpr uint32_t kBegin = 0, kEnd = 4;
    const uint32_t state = ctx.r3.u32, unit = ctx.r4.u32, wanted = ctx.r5.u32;
    const auto Function = [&](uint32_t which, uint32_t at) { return Load32(Load32(kMotorStates + which * 4) + at); };
    GuestFrame frame(ctx, base, 48);
    // Each state has a function for its beginning and one for its end; both can be missing
    if (const uint32_t now = Load32(state); now != kNone && Function(now, kEnd) != 0)
        CallIndirect(ctx, base, Function(now, kEnd), unit);
    Store32(state, wanted);
    if (wanted == kNone || Function(wanted, kBegin) == 0)
        return 1;
    // The new state can refuse
    return CallIndirect(ctx, base, Function(wanted, kBegin), unit);
})

// Gives something to a team, and tells the other consoles.
//   In:  r3 {.., +24 (byte) the team, +25 (byte)}; r4 the object; r5 the team
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82373DF0, object_set_team_for_all, {
    constexpr uint32_t kEvent = 21, kHowImportant = 0x82808DC4;
    const uint32_t record = ctx.r3.u32, object = ctx.r4.u32, team = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t value = frame.Address(0), objects = frame.Address(4);
    // Here at once
    Store8(record + 24, team);
    Store8(record + 25, 0);
    Store32(objects, object);
    Store32(value, kNone);
    // Which other consoles have to hear about it? None: that was all
    const uint32_t isKnown = Call(ctx, base, object_get_consoles_to_tell, object, 0u, value);
    if (!True(isKnown))
        return isKnown;
    const uint32_t to = Load32(value);
    Store32(value, team);
    // Send them the event: which object, and the team as the only number (4 bytes)
    return Call(ctx, base, simulation_event_send, kEvent, 1u, objects, to, 4u, value, Load32(kHowImportant));
})

// Plays an effect of the weapon that a character holds.
//   In:  r3 character; r4 which effect: 19, 21 and 25 are those of the weapon in the other hand
//   Out: r3 is what the called function says
// (name unconfirmed)
H3_REPLACE_INT(8237E638, unit_play_weapon_effect, {
    const uint32_t unit = ctx.r3.u32, which = ctx.r4.u32, data = Data(ctx, unit);
    const uint32_t hand = which == 19 || which == 21 || which == 25 ? 1 : 0;
    const int32_t place = Byte(data + 602 + hand);
    const uint32_t weapon = place == -1 ? kNone : Load32(data + uint32_t(place + 152) * 4);
    return Call(ctx, base, first_person_start_movement, unit, weapon, which, hand);
})

// How does the game's animation of this name begin: at once, or mixed with the last one?
//   In:  r4 the name (see tools/re/string_ids.py)
//   Out: r3 = 0, 1, or 2 for all others
// (name unconfirmed)
H3_REPLACE_INT(823846F8, animation_name_get_kind, {
    constexpr uint8_t kKinds[] = { 0, 2, 2, 0, 0, 2, 2, 2, 2, 1, 1, 1, 1 };  // for names 12 to 24
    const uint32_t name = ctx.r4.u32;
    if (name >= 12 && name <= 24)
        return kKinds[name - 12];
    return name == 31 || name == 79 || name == 988 ? 1 : 2;
})

// The moment in the task "weapon draw" at which the hand reaches the weapon: takes it, if that hand is still empty.
//   In:  r3 character
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(82396718, motor_task_weapon_draw_key, {
    constexpr uint32_t kAny = 226;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    const int32_t place = Byte(data + 602);
    if (place == -1 || Load32(data + uint32_t(place + 152) * 4) == kNone)
    {
        GuestFrame frame(ctx, base, 16);
        Call(ctx, base, unit_draw_wanted_weapon, unit, kAny, 1u, 0u, 1u);
    }
    return 1;
})

// Gives the color that players or teams can have in a multiplayer game.
//   In:  r3 where to put it {red, green, blue}; r4 which one
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8239D880, multiplayer_color_get, {
    constexpr uint32_t kDefault = 0x8203AD24;
    const uint32_t to = ctx.r3.u32;
    const int32_t which = int32_t(ctx.r4.u32);
    // White, if there is nothing better
    Copy(to, kDefault, 12);
    // The game's globals name the file with the settings for multiplayer
    const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 416);
    if (tag == kNone || int32_t(Load32(TagData(tag))) <= 0)
        return to;
    const uint32_t settings = Load32(TagData(tag) + 4);  // {.., +32 how many colors, +36 the colors}
    if (which >= 0 && which < int32_t(Load32(settings + 32)))
        Copy(to, Load32(settings + 36) + uint32_t(which) * 12, 12);
    return to;
})

// Prepares a list of up to four texts for a request to a server.
//   In:  r3 the list {its functions, +4 (short), +6 (short), +8, +12 the texts, 256 letters of 16 bits each, .., +2064 (bytes) one for
//        each}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8239DC80, text_request_initialize, {
    constexpr uint32_t kFunctions = 0x8204410C, kTextSize = 512;
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    Store16(list + 4, 0);
    Store16(list + 6, 0);
    Store32(list, kFunctions);
    Store32(list + 8, 0);
    for (uint32_t i = 0; i < 4; ++i)
    {
        // Begin with everything 0
        Call(ctx, base, memory_fill, list + 12 + i * kTextSize, 0u, kTextSize);
        Store8(list + 2064 + i, 0);
    }
    return list;
})

// Puts texts into such a list.
//   In:  r3 the list; r4 for +8; r5 the addresses of the texts; r6 how many
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8239DCE8, text_request_set, {
    constexpr uint32_t kLetters = 256;
    const uint32_t list = ctx.r3.u32, texts = ctx.r5.u32, count = ctx.r6.u32;
    Store32(list + 8, ctx.r4.u32);
    // 256 letters at most for each text, together with the zero at the end
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t from = Load32(texts + i * 4), to = list + 12 + i * kLetters * 2;
        for (uint32_t at = 0; at < kLetters; ++at)
        {
            const uint32_t letter = Load16(from + at * 2);
            Store16(to + at * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + (kLetters - 1) * 2, 0);
        // (Not dealt with yet)
        Store8(list + 2064 + i, 0);
    }
    Store32(list + 2060, count);
    return list;
})

// Empties a list of 16 entries.
//   In:  r3 {.., +328 the entries, 280 bytes each {.., +232, +236}}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8239EAC0, list16_initialize, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    for (uint32_t i = 0; i < 16; ++i)
    {
        const uint32_t entry = list + 328 + i * 280;
        // Begin with everything 0
        Call(ctx, base, memory_fill, entry, 0u, 200u);
        Call(ctx, base, memory_fill, entry + 200, 0u, 72u);
        Store32(entry + 236, kNone);
        Store32(entry + 232, kNone);
    }
    return list;
})

// May the game's own menu be opened? In the campaign not while something certain is shown.
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8239F1C8, menu_may_open, {
    constexpr uint32_t kCampaign = 1, kList = 4;
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || (Load8(game) == 0 && Load8(game + 1) == 0) || Load32(game + 16) != kCampaign)
        return 1;
    GuestFrame frame(ctx, base, 16);
    return Call(ctx, base, slot_list_find_last, kMenus, kList, menu::kCarnageReport) != 0 ? 0 : 1;
})

// Begins to end the session that the consoles play in.
//   In:  r3 why
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823A0350, network_session_begin_end, {
    // {.., +3 (byte) it ends, +4 since when, +8 why, .., +20 the session {.., +8 its state, .., +24 what kind}}
    const uint32_t why = ctx.r3.u32, session = Load32(kSimulation + 20);
    // No session, or it ends already
    if (Load32(session + 8) == 0 || Load8(kSimulation + 3) != 0)
        return why;
    GuestFrame frame(ctx, base, 32);
    // Note why, and since when
    Store8(kSimulation + 3, 1);
    Store32(kSimulation + 8, why);
    const uint32_t now = Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4) : Call(ctx, base, system_milliseconds);
    Store32(kSimulation + 4, now);
    const uint32_t ending = Load32(kSimulation + 20);
    // Kind 1 plays on this console alone: nobody has to be told
    if (Load32(ending + 24) == 1)
        return now;
    Call(ctx, base, session_stop, ending);
    return Call(ctx, base, simulation_set_wait_state, ending, 1u);
})

// Gives this console's number in the network.
//   Out: r3 = the number (64 bits), or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT64(823A10B0, network_get_console_number, {
    GuestFrame frame(ctx, base, 80);
    const uint32_t number = frame.Address(0), address = frame.Address(16);
    if (!True(Call(ctx, base, network_get_local_address, address)))
        return 0;
    Store64(number, 0);
    if (!True(Call(ctx, base, console_is_online)) || Call(ctx, base, XNetXnAddrToMachineId, address, number) != 0)
        return 0;
    return Load64(number);
})

// Is this console leaving the session already?
//   In:  r3 the session {.., +0x679F8 its state, .., +0x67A00 (byte), +0x67A04 (byte)}
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(823A1660, session_is_leaving, {
    const uint32_t session = ctx.r3.u32;
    // The states 3, 5 and 7 are all on the way out
    switch (Load32(session + kSessionState))
    {
    case 3:
    case 5:
    case 7:
        return 1;
    case 8:  // it is just changing
        return Load8(session + 0x67A00);
    case 9:
        return Load8(session + 0x67A04);
    default:
        return 0;
    }
})

// Asks the network's life cycle to leave (state 5) at its next step, unless it is leaving already.
//   In:  r3 (byte) goes with the request
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823A2818, network_request_leaving, {
    // {.., +104 (byte) there is a request, +108 which state, +112 how many bytes go with it, +116 those bytes}
    constexpr uint32_t kState = 5;
    const uint32_t value = ctx.r3.u32;
    // It does so already
    if (Load32(kLifeCycle + life_cycle::kState) == kState)
        return value;
    GuestFrame frame(ctx, base, 16);
    const uint32_t copy = frame.Address(0);
    Store8(copy, value);
    // Write the request down: one byte goes with it
    Store32(kLifeCycle + 112, 1);
    Store8(kLifeCycle + 104, 1);
    Store32(kLifeCycle + 108, kState);
    for (uint32_t i = 116; i <= 128; i += 4)
        Store32(kLifeCycle + i, 0);
    return Call(ctx, base, memory_copy, kLifeCycle + 116, copy, 1u);
})

// Leaves both sessions: the one of the group and the one of the game.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823A2890, network_leave_all_sessions, {
    constexpr uint32_t kMustLeave = 0x68310;
    GuestFrame frame(ctx, base, 48);
    for (uint32_t at : { 88u, 96u })
        if (const uint32_t session = Load32(kLifeCycle + at); Load32(session + kSessionState) != 0)
        {
            Store32(session + kMustLeave, 1);
            Call(ctx, base, session_close, session);
        }
    return Call(ctx, base, life_cycle_change_state, kLifeCycle + 8, 0u, 0u, 0u);
})

// Is the network in one of the states without a game?
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(823A2CC8, network_is_idle, {
    constexpr uint32_t kIdle = 1u << 0 | 1u << 1 | 1u << 3 | 1u << 4 | 1u << 15 | 1u << 17;
    const uint32_t state = Load8(kLifeCycle) != 0 ? Load32(kLifeCycle + life_cycle::kState) : 0;
    return state <= 17 ? kIdle >> state & 1 : 0;
})

// Ends the network: tells all who want to know, and lets go of the console's part.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823A7710, network_end, {
    // {.., +1 (byte) running, .., +4 how many want to know, .., +40 their functions, .., +104 a value for each}
    if (Load8(kNetworkCanBeUsed + 1) == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, network_connection_changed, 3u);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kNetworkCanBeUsed + 4)); ++i)
        if (const uint32_t function = Load32(kNetworkCanBeUsed + 40 + i * 4); function != 0)
            CallIndirect(ctx, base, function, Load32(kNetworkCanBeUsed + 104 + i * 4));
    Call(ctx, base, connections_measure_dispose);
    Store8(kNetworkCanBeUsed + 1, 0);
    Call(ctx, base, XOnlineCleanup);
    Call(ctx, base, network_library_dispose);
    return Call(ctx, base, XNetCleanup);
})

// Puts numbers and words into a text of at most 32 letters, as printf does.
//   In:  r3 where to put it, 33 bytes; r4 the text with places for them; r5 and all others are what goes there
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823A9300, text_print_32, {
    const uint32_t to = ctx.r3.u32, format = ctx.r4.u32, list = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 32);
    Store32(frame.Address(0), list);
    Call(ctx, base, text_format_values, to, 32u, format, list);
    Store8(to + 32, 0);
    return to;
})

// Gives the consoles that must hear about something that happens to an object.
//   In:  r3 object; r4 passed on; r5 where to put them, one bit each
//   Out: r3 = 1 when there are any; on a client 1 if the player of the object plays on this console
// (name unconfirmed)
H3_REPLACE_INT(823A9638, object_get_consoles_to_tell, {
    const uint32_t object = ctx.r3.u32, how = ctx.r4.u32, to = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // A client tells nobody; the answer says whether the object's player plays on this console
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
    {
        const uint32_t isHereOnClient = Call(ctx, base, object_player_is_here_on_client, object, how);
        Store32(to, kNone);
        return isHereOnClient;
    }
    // The host tells all others that are concerned
    Call(ctx, base, object_get_player_in_control, object, how, to);
    return 1;
})

// Creates an entry in a table, empty.
//   Out: r3 = its handle, or NONE when the table is full
// (name unconfirmed)
H3_REPLACE_INT(823AF0D0, table384_new, {
    constexpr uint32_t kSize = 16;  // slot
    GuestFrame frame(ctx, base, 32);
    const uint32_t handle = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kNetworkEntities));
    if (handle == kNone)
        return kNone;
    const uint32_t entry = TlsElement(ctx, tls::kNetworkEntities, handle, kSize);
    Store32(entry + 8, kNone);
    Store32(entry + 4, kNone);
    Store8(entry + 12, 0);
    return handle;
})

// Gives what is known about this console's way into the network.
//   In:  r3 where to put its address (32 bytes); r4, r5, r6 where to put three numbers
//   Out: r3 = 1, or 0 when it isn't known yet
// (name unconfirmed)
H3_REPLACE_INT(823B2DB8, network_get_connection, {
    const uint32_t to = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32;
    // Not known yet
    if (Load8(kOwnReports + 98) == 0)
        return 0;
    GuestFrame frame(ctx, base, 48);
    // The address, how open the way is for others (NAT), and two measured numbers
    Copy(to, kOwnReports + 100, 32);
    Store32(a, Call(ctx, base, network_get_nat_type));
    Store32(b, Load32(kOwnReports + 132));
    Store32(c, Load32(kOwnReports + 136));
    return 1;
})
