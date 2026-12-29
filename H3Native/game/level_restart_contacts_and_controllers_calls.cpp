// Making the level ready again after it was loaded or changed: which objects have a body in the physics, where they touch, who plays with
// which controller, and the saved game that is read back from the disk.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <atomic>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(820A06D0, player_control_set_direction);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820DF668, physics_any_body_is_active);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(820F4290, point_get_ground_material);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82106EF8, entry_list_remove);
H3_GAME_FUNCTION(82106F78, effect_location_get_cluster);
H3_GAME_FUNCTION(82107118, impact_array_find);
H3_GAME_FUNCTION(821071C8, objects_collide_fully);
H3_GAME_FUNCTION(821131B8, object_begin_contact_effects);
H3_GAME_FUNCTION(82115740, place_get_nearest_camera_distance);
H3_GAME_FUNCTION(8219BB40, delayed_work_run_all);
H3_GAME_FUNCTION(8219C0D0, saved_game_check_code);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821A2A70, voices_stop_or_restart_all);
H3_GAME_FUNCTION(821A9C08, main_suspend_count_change);
H3_GAME_FUNCTION(821B9E60, value_list_append);
H3_GAME_FUNCTION(821BABE0, physics_begin_level);
H3_GAME_FUNCTION(821BB950, object_and_attached_create_bodies);
H3_GAME_FUNCTION(821BDFF0, physics_rest_islands);
H3_GAME_FUNCTION(821BE640, physics_add_level);
H3_GAME_FUNCTION(821C1520, physics_holder_end);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821D62A0, work_finish);
H3_GAME_FUNCTION(821D6948, game_memory_before_loading);
H3_GAME_FUNCTION(821D6A58, game_state_loaded_tell_all);
H3_GAME_FUNCTION(821D7148, game_time_update_pauses);
H3_GAME_FUNCTION(821D7CC0, controllers_give_to_players);
H3_GAME_FUNCTION(821DFAF0, players_assign_to_console);
H3_GAME_FUNCTION(821EBD10, big_memory_get);
H3_GAME_FUNCTION(821EBDA8, big_memory_release);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821ED558, file_work_begin);
H3_GAME_FUNCTION(821F7290, player_set_local_place);
H3_GAME_FUNCTION(821F7568, controller_set_player);
H3_GAME_FUNCTION(821F7750, local_player_set_unit);
H3_GAME_FUNCTION(8223F818, sounds_pause_with_game);
H3_GAME_FUNCTION(822420E0, object_make_havok_proxy);
H3_GAME_FUNCTION(82242238, object_hanging_things_delete);
H3_GAME_FUNCTION(822481A0, impact_begin);
H3_GAME_FUNCTION(82255B00, decal_make_room);
H3_GAME_FUNCTION(82483E80, local_users_describe);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
PPC_EXTERN_FUNC(sub_8261E9E0);
PPC_EXTERN_FUNC(sub_8261ED28);
PPC_EXTERN_FUNC(sub_8261F0F8);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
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

    constexpr uint32_t kBodySize = 144, kPieceSize = 72, kTouchSize = 68;
    constexpr uint32_t kUsers = 4;               // how many can play on one console

    // The body of an object {.., +4 bits, +8 the object, .., +32 its pieces (72 bytes each), +36 how many}
    uint32_t Body(uint32_t handle) { return Element(Load32(kPhysicsBodies), handle, kBodySize); }

    // Gives back the memory of a list {its memory, +4 how much is in use, +8 room for how many, with two bits at the top: this isn't ours}
    void ClearList(PPCContext& ctx, uint8_t* base, uint32_t list)
    {
        constexpr uint32_t kNotOurs = 0x80000000, kOtherBit = 0x40000000, kKind = 21, kItemSize = 8;
        if (const uint32_t room = Load32(list + 8); (room & kNotOurs) == 0)
            ReleaseMemory(ctx, base, list, room * kItemSize, kKind);
        const uint32_t room = Load32(list + 8);
        Store32(list, 0);
        Store32(list + 4, 0);
        Store32(list + 8, (room & kOtherBit) | kNotOurs);
    }
}

// Gives all objects their bodies in the physics again, as after a level was loaded, and wakes the vehicles that touch something.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821BB160, physics_make_all_bodies, {
    constexpr uint32_t kBody = 160;
    GuestFrame frame(ctx, base, 96);
    const uint32_t found = frame.Address(0), object = found + 20;
    // No object has one now
    BeginObjectSearch(found, kNone);
    while (True(Call(ctx, base, object_iterator_next, found)))
        Store32(Data(ctx, Load32(object)) + kBody, kNone);
    // Then make them. The second search only takes objects that are awake; one can also get its body from another one
    BeginObjectSearch(found, kNone);
    Store32(found + 8, 1);
    while (True(Call(ctx, base, object_iterator_next, found)))
        if (const uint32_t handle = Load32(object); Load32(Data(ctx, handle) + kBody) == kNone)
            Call(ctx, base, object_and_attached_create_bodies, handle);
    Call(ctx, base, physics_rest_islands);
    Store8(kPhysicsBodiesAreReady, 1);
    Store32(kPhysicsWorld + 72, Load32(TlsSlot(ctx, kGameTime) + 12));

    // The bodies that move with a character are made anew, too
    const uint32_t entryAt = frame.Address(0), search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kPhysicsProxies));
    while (true)
    {
        const uint32_t entry = Call(ctx, base, data_iterator_next, search);
        Store32(entryAt, entry);
        if (entry == 0)
            return 0;
        Store32(entry + 4, 0);
        if (!True(Call(ctx, base, object_make_havok_proxy, Load32(entry + 60), 0u)))
            Call(ctx, base, object_hanging_things_delete, Load32(entry + 60), 1u);
    }
})

// Forgets where things touch, before the physics is made new.
//   In:  r3 bits {1: keep the groups, 0x80: do nothing}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821BB698, physics_forget_contacts, {
    constexpr uint32_t kNothing = 0x80;
    const uint32_t bits = ctx.r3.u32;
    if ((bits & kNothing) != 0)
        return bits;
    GuestFrame frame(ctx, base, 48);
    const uint32_t entryAt = frame.Address(0), search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kImpacts));
    while (true)
    {
        const uint32_t contact = Call(ctx, base, data_iterator_next, search);
        Store32(entryAt, contact);
        if (contact == 0)
            break;
        // How often it is used. Two kinds keep their number
        if (const uint32_t kind = Load32(contact + 4); kind != 3 && kind != 0)
            Store16(contact + 12, 0);
    }
    // The lists of all bodies are empty, and the level itself comes back into the physics
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kImpactLists));
    return Call(ctx, base, physics_add_level, bits & 1);
})

// Makes the physics' world empty. The first time, this is much work, so a copy of the empty world is kept for the next times.
//   In:  r3 the world, 7440 bytes {.., +7396 a list, ..}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821BC558, physics_world_clear, {
    constexpr uint32_t kCopy = kPhysicsWorld + 0x106E8, kHasCopy = kPhysicsWorld + 0x123F8, kWorldSize = 7440, kList = 7396;
    const uint32_t world = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // The library copies two numbers into the world that it never sets: they are what the original still had in these
    // registers, and what is on the stack from there
    KeptRegister keepPhysics(ctx.r28, kPhysicsWorld), keepWorld(ctx.r30, world);
    if (Load8(kHasCopy) == 0)
    {
        Call(ctx, base, sub_8261ED28, world, 30u, 1u);
        Call(ctx, base, sub_8261F0F8, world);
        ClearList(ctx, base, world + kList);
        Call(ctx, base, sub_8261E9E0, world);
        Call(ctx, base, memory_copy, kCopy, world, kWorldSize);
        Store8(kHasCopy, 1);
        return ctx.r3.u32;
    }
    ClearList(ctx, base, world + kList);
    Call(ctx, base, sub_8261E9E0, world);
    return Call(ctx, base, memory_copy, world, kCopy, kWorldSize);
})

// After the physics' step: looks at every place where a body touches something, and notes what touches what, so that sounds, dust and
// damage can come from it.
//   In:  r3 what the physics reports about one body
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821BC9C0, body_note_contacts, {
    constexpr uint32_t kWasPushed = 8, kSpecialKind = 7;
    GuestFrame frame(ctx, base, 240);
    const uint32_t handle = Call(ctx, base, havok_body_get_object, ctx.r3.u32);
    if (handle == kNone)
        return handle;
    const uint32_t body = Body(handle);
    const bool mayWake = (Load32(Data(ctx, Load32(body + 8)) + 172) >> 9 & 1) != 0;
    // Was one of its pieces pushed? Then the object starts to move
    bool isMoving = false;
    for (int32_t i = 0; i < int32_t(Load32(body + 36)); ++i)
    {
        const uint32_t pieceBits = Load32(body + 32) + uint32_t(i) * kPieceSize + 68;
        if ((Load8(pieceBits) & kWasPushed) == 0)
            continue;
        Store8(pieceBits, Load8(pieceBits) & ~kWasPushed);
        const uint32_t object = Load32(body + 8);
        if (!True(Call(ctx, base, object_is_map_variant_placed, object)))
        {
            Call(ctx, base, object_delete, object);
            isMoving = true;
        }
        break;
    }
    if (!isMoving && (Load32(body + 4) & 8) != 0)
    {
        Call(ctx, base, object_family_wake, Load32(body + 8));
        if (mayWake && True(Call(ctx, base, physics_any_body_is_active, body)))
            Call(ctx, base, object_begin_contact_effects, Load32(body + 8));
    }
    if ((Load32(body + 4) & 1) == 0)
        return ctx.r3.u32;

    // Walks through all places where it touches something {(byte) 1, +4 the object, +8 which piece, +10 which place of that piece}
    const uint32_t walk = frame.Address(8);
    Store16(walk + 8, 0);
    Store8(walk, 1);
    Store32(walk + 4, Load32(body + 8));
    Store16(walk + 10, 0xFFFF);
    Call(ctx, base, object_contact_iterator_next, walk);
    // Something touches here. Finds the entry for it, or makes a new one
    //   touch {.., +4 the entry, .., +12 what our side is made of, .., +16 the other body, +20 the other object, +24 where, +36 which way,
    //   .., +62 bits: 1 new, 2 over, .., +65 our piece, +66 the other's}
    const auto NoteTouch = [&](uint32_t touch) {
        const uint32_t ourMaterial = frame.Address(0), otherMaterial = frame.Address(2);
        Call(ctx, base, point_get_ground_material, ourMaterial, uint32_t(Load16(touch + 12)), touch + 24);
        Call(ctx, base, effect_location_get_cluster, otherMaterial, touch);
        if (Load8(TlsSlot(ctx, tls::kImpactGlobals) + 132) != 0)
            return;
        // {two bytes 1, +2 .., +4 our side: object, piece, material; +16 the other side; +28 where, +40 which way, +52 .., +56 ..}
        const uint32_t contact = frame.Address(32);
        Store16(contact + 12, 0xFFFF);
        Store16(contact + 24, 0xFFFF);
        // The pieces must still be there
        const int32_t ourPiece = Byte(touch + 65), otherPiece = Byte(touch + 66);
        const auto IsThere = [](int32_t piece, uint32_t of) { return piece >= 0 && piece < int32_t(Load32(of + 36)); };
        bool areThere = IsThere(ourPiece, body);
        const uint32_t otherObject = Load32(touch + 20);
        if (otherObject != kNone)
        {
            const uint32_t otherHandle = Load32(Data(ctx, otherObject) + 160);
            areThere = areThere && otherHandle != kNone && IsThere(otherPiece, Body(otherHandle));
        }
        if (!areThere)
            return;
        const uint32_t ourObject = Load32(body + 8), otherBodyHandle = Load32(touch + 16);
        Store8(contact, 1);
        Store8(contact + 1, 1);
        Store16(contact + 2, 0);
        Store32(contact + 4, ourObject);
        Store32(contact + 8, uint32_t(ourPiece));
        Store16(contact + 12, Load16(ourMaterial));
        Store32(contact + 16, otherObject);
        Store32(contact + 20, uint32_t(otherPiece));
        Store16(contact + 24, Load16(otherMaterial));
        Copy(contact + 28, touch + 24, 24);
        Store32(contact + 52, kNone);
        Store16(contact + 56, 0);
        Store16(contact + 58, 0);
        Store32(contact + 60, kNone);
        const uint32_t otherBody = otherBodyHandle == kNone ? 0 : Body(otherBodyHandle);
        // Without another object, only the level itself (or a special kind of piece) counts
        bool isSpecial = true;
        if (otherBody != 0)
            isSpecial = Load8(Load32(Load32(otherBody + 32) + uint32_t(otherPiece) * kPieceSize + 64) + 168) == kSpecialKind;

        uint32_t entry = Call(ctx, base, impact_array_find, body, contact, 1u);
        if (entry == kNone)
        {
            // The other side may have it already
            if (otherBody != 0 && Call(ctx, base, impact_array_find, otherBody, contact, 0u) != kNone)
                return;
            if (otherObject == kNone && !isSpecial)
                return;
            if (!True(Call(ctx, base, objects_collide_fully, ourObject, otherObject)))
                return;
            // How far is it from the players? That is left in f1, for the next function
            Call(ctx, base, place_get_nearest_camera_distance, contact + 28);
            if (!True(Call(ctx, base, decal_make_room, body, ctx.r4.u32, ourPiece)))
                return;
            entry = Call(ctx, base, impact_begin, contact);
            Call(ctx, base, value_list_append, body, entry);
            if (entry == kNone)
                return;
        }
        // One more that uses it
        const uint32_t uses = TlsElement(ctx, tls::kImpacts, entry, 180) + 12;
        Store32(touch + 4, entry);
        Store16(uses, Load16(uses) + 1);
    };
    while (True(Call(ctx, base, object_contact_iterator_is_valid, walk)))
    {
        const uint32_t piece = uint32_t(Short(walk + 8)) * kPieceSize;
        const int32_t which = Short(walk + 10);
        const uint32_t pieces = Load32(Body(Load32(Data(ctx, Load32(walk + 4)) + 160)) + 32);
        const uint32_t touch = Load32(pieces + piece) + uint32_t(which) * kTouchSize;
        const uint32_t bits = Load16(touch + 62);
        Store16(touch + 62, 0);
        if ((bits & 1) != 0)
            NoteTouch(touch);
        if ((bits & 2) != 0)
        {
            // It doesn't touch there any more: take it out, and look at this number again
            Call(ctx, base, entry_list_remove, Load32(body + 32) + piece, which);
            Store16(walk + 10, uint32_t(which - 1));
        }
        Call(ctx, base, object_contact_iterator_next, walk);
    }
    return ctx.r3.u32;
})

// Puts the level's own parts into the physics' world.
//   In:  r3 (byte) 1: as usual; 0: this is a new start, which others can see meanwhile
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821BE640, physics_add_level, {
    const bool isNewStart = !True(ctx.r3.u32);
    GuestFrame frame(ctx, base, 32);
    if (isNewStart)
        Store8(kPhysicsWorld + 82, 1);
    Call(ctx, base, physics_begin_level);
    if (isNewStart)
        Store8(kPhysicsWorld + 82, 0);
    return ctx.r3.u32;
})

// The end of an object of the physics that has another one inside of it, 20 bytes behind its start.
//   In:  r3 the object; r4 bit 0: also give its memory back
//   Out: r3 the object
// (name unconfirmed)
H3_REPLACE_INT(821BFFC0, physics_part_end, {
    constexpr uint32_t kOwnFunctions = 0x82014854, kKind = 37;
    const uint32_t object = ctx.r3.u32, how = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, physics_holder_end, object + 20);
    Store32(object, kOwnFunctions);
    ReleaseSelf(ctx, base, object, how, kKind);
    return object;
})

// Makes an empty map variant: what Forge changes in a level. It has room for 640 things and 256 kinds of things, all unused.
//   In:  r3 the memory
//   Out: r3 the same
// (name unconfirmed)
H3_REPLACE_INT(821CE8D0, map_variant_construct, {
    constexpr uint32_t kThings = 640, kThingSize = 84, kKinds = 256, kKindSize = 12, kMinusOne = 0x82032938;
    const uint32_t memory = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < kThings; ++i)
        Call(ctx, base, map_placement_construct, memory + 304 + i * kThingSize);
    for (uint32_t i = 0; i < kKinds; ++i)
    {
        const uint32_t kind = memory + 0x10000 - 11444 + i * kKindSize;
        // Each kind: {+0 which, or -1, +4 three bytes, +7 (byte) 255, +8 a number, -1 so far}
        Store32(kind, kNone);
        Store32(kind + 4, 0xFF);
        StoreFloat(kind + 8, Real(kMinusOne));
    }
    // It belongs to no level yet
    Call(ctx, base, map_variant_begin, memory, kNone);
    return memory;
})

// Reads the saved game from the disk, and puts it into the game's memory if it isn't damaged.
//   In:  r3 which of the places for it; r4 is passed on to what stops and starts the game
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821D65F0, saved_game_read, {
    // How it is stored {.., +12 the game's memory, .., +20 its size, .., +40 one byte for each place: is it ready, +44 the file of each,
    // +56 what runs in the background, .., +76 memory for a copy}
    constexpr uint32_t kCopy = kStateMemoryIsThere + 76, kPool = 4, kIsFinished = 0x82084F90;
    const uint32_t which = ctx.r3.u32, how = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    if (const uint32_t running = Load32(kStateMemoryIsThere + 56); running != 0)
        Call(ctx, base, work_finish, running);
    if (Load8(kStateMemoryIsThere + 40 + which) == 0)
        return 0;
    // If there is enough memory, read it into a copy first. Else straight into the game's memory, so everything has to stop now
    const uint32_t copy = Call(ctx, base, big_memory_get, kPool, 2u, Load32(kStateMemoryIsThere + 20), kSavedGamePoolUser);
    Store32(kCopy, copy);
    if (copy == 0)
    {
        Call(ctx, base, game_memory_before_loading, how);
        Call(ctx, base, main_suspend_count_change, 1u);
    }
    const uint32_t isDone = frame.Address(0), bytesRead = frame.Address(4);
    Store32(isDone, 0);
    Store32(bytesRead, 0);
    const uint32_t file = Load32(kStateMemoryIsThere + 44 + which * 4), to = copy != 0 ? copy : Load32(kStateMemoryIsThere + 12);
    Call(ctx, base, file_work_begin, file, to, Load32(kStateMemoryIsThere + 20), 0u, 8u, 9u, bytesRead, isDone);
    Call(ctx, base, wait_until_done, isDone, kIsFinished, 0u, 0u, 0u, 0u);  // waits
    const uint32_t read = Load32(bytesRead);
    std::atomic_thread_fence(std::memory_order_acquire);  // the other thread wrote all of it before
    bool works = read == Load32(kStateMemoryIsThere + 20);
    if (copy == 0)
    {
        works = (Call(ctx, base, saved_game_check_code, 0u, 0u) & 1) != 0 && works;
        Call(ctx, base, delayed_work_run_all);
        Call(ctx, base, game_state_loaded_tell_all, how);
        Call(ctx, base, main_suspend_count_change, 0u);
        return works ? 1 : 0;
    }
    if (works && (works = (Call(ctx, base, saved_game_check_code, copy, 0u) & 1) != 0))
    {
        // It is a good one: stop everything, put it in place, and go on
        Call(ctx, base, game_memory_before_loading, how);
        Call(ctx, base, memory_copy, Load32(kStateMemoryIsThere + 12), copy, Load32(kStateMemoryIsThere + 20));
        Call(ctx, base, delayed_work_run_all);
        Call(ctx, base, game_state_loaded_tell_all, how);
    }
    Call(ctx, base, big_memory_release, kPool, Load32(kCopy));
    Store32(kCopy, 0);
    return works ? 1 : 0;
})

// Stops the game's time for one of several reasons, or takes that reason back. The sound stops and goes on with it.
//   In:  r3 (byte) 1: stop; r4 which reason
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D6FE8, game_time_set_paused, {
    const bool stop = True(ctx.r3.u32);
    const uint32_t reasons = TlsSlot(ctx, kGameTime) + 2, reason = ShiftBit(ctx.r4.u32);
    GuestFrame frame(ctx, base, 16);
    // One bit for each reason; the time stands while any is left
    Store16(reasons, stop ? Load16(reasons) | reason : Load16(reasons) & ~reason);
    Call(ctx, base, game_time_update_pauses);
    Call(ctx, base, sounds_pause_with_game, Call(ctx, base, game_time_paused));
    // Has it changed for the sound?
    const bool isStopped = True(Call(ctx, base, game_time_paused));
    const uint32_t soundStopped = Load8(Load32(kSoundSystem) + 155);
    if (isStopped && soundStopped != 1)
        Call(ctx, base, voices_stop_or_restart_all, 0u, 1u);
    else if (!isStopped && soundStopped != 0)
        Call(ctx, base, voices_stop_or_restart_all, 1u, 0u);
    return ctx.r3.u32;
})

// After something about the level or the players changed: makes the list of players again, and gives the controllers to them.
//   In:  r3 bits {4: the list of players too}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D77C8, players_make_again, {
    constexpr uint32_t kPlayersToo = 4, kPlayerCount = 16, kPlayerSize = 296;
    const uint32_t bits = ctx.r3.u32;
    GuestFrame frame(ctx, base, 4784);
    if ((bits & kPlayersToo) != 0)
    {
        // {.., +24 16 players: +0 200 bytes about who it is, +200 72 bytes: how the player looks, with two words that say -1: nobody}
        const uint32_t options = frame.Address(0), other = frame.Address(8), players = frame.Address(16);
        for (uint32_t i = 0; i < kPlayerCount; ++i)
        {
            const uint32_t player = players + 24 + i * kPlayerSize;
            for (uint32_t k = 0; k < 272; k += 4)
                Store32(player + k, 0);
            Store32(player + 236, kNone);
            Store32(player + 232, kNone);
        }
        Call(ctx, base, local_users_describe, options, other, players);
        Call(ctx, base, players_assign_to_console, options, players);
    }
    // In a film the controllers have to be given out anew
    if (True(Call(ctx, base, game_is_playback)))
        Call(ctx, base, controllers_give_to_players, 1u);
    return ctx.r3.u32;
})

// Decides which player each of the four controllers of this console moves.
//   In:  r3 (byte) 1: take them away from everybody first
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D7CC0, controllers_give_to_players, {
    constexpr uint32_t kIsOnlineGame = vars::kFilm + 0x101F9;
    // Who plays here {.., +2 how many players, .., +36 a word for each entry, .., +52 for each player: its entry or -1, .., +180 how many
    // controllers, +184 which player each of them moves, .., +216 for each player: one bit for each controller}
    constexpr uint32_t kEntries = 36, kEntryOfPlayer = 52, kControllerCount = 180, kMoves = 184, kBits = 216;
    const bool takeAway = True(ctx.r3.u32);
    GuestFrame frame(ctx, base, 96);
    if (!True(Call(ctx, base, game_is_playback)))
        return ctx.r3.u32;
    // Walks through all players {the player's data, or 0, +4 the table, +8 the player's handle, +12 its number}
    const uint32_t playerAt = frame.Address(0), search = frame.Address(4), handleAt = frame.Address(8);
    const auto NextPlayer = [&] {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(playerAt, player);
        return player;
    };
    const auto CountDown = [](uint32_t address) { Store16(address, Load16(address) - 1u); };
    if (takeAway)
    {
        BeginTableSearch(search, TlsSlot(ctx, kPlayers));
        while (NextPlayer() != 0)
        {
            const uint32_t player = Load32(handleAt);
            Call(ctx, base, player_set_local_place, player, kNone);
            const uint32_t local = TlsSlot(ctx, tls::kPlayerMappingGlobals), entryAt = local + kEntryOfPlayer + (player & 0xFFFF) * 4;
            const uint32_t entry = Load32(entryAt);
            if (entry == kNone)
                continue;
            Store32(local + kEntries + entry * 4, kNone);
            Store32(entryAt, kNone);
            CountDown(local + 2);
        }
        for (uint32_t i = 0; i < kUsers; ++i)
        {
            const uint32_t player = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kMoves + i * 4);
            if (player == kNone)
                continue;
            Call(ctx, base, local_player_set_unit, i, kNone);
            const uint32_t local = TlsSlot(ctx, tls::kPlayerMappingGlobals), bits = local + kBits + (player & 0xFFFF);
            Store8(bits, Load8(bits) & ~ShiftBit(i));
            Store32(local + kMoves + i * 4, kNone);
            CountDown(local + kControllerCount);
        }
    }
    const uint32_t console = TlsSlot(ctx, tls::kPlayersGlobals);  // {.., +116 its number in the network game, or -1}
    const auto Give = [&](uint32_t controller, uint32_t player) { return Call(ctx, base, controller_set_player, controller, player); };
    if (Load8(kIsOnlineGame) != 0)
    {
        // Each player says which console and controller {.., +26 the console, +28 the controller}
        const uint32_t players = frame.Address(16);
        for (uint32_t i = 0; i < kUsers; ++i)
            Store32(players + i * 4, kNone);
        BeginTableSearch(search, TlsSlot(ctx, kPlayers));
        while (const uint32_t player = NextPlayer())
            if (Short(player + 26) == int32_t(Load32(console + 116)))
                Store32(players + uint32_t(Short(player + 28)) * 4, Load32(handleAt));
        for (uint32_t i = 0; i < kUsers; ++i)
            Give(i, Load32(players + i * 4));
        return ctx.r3.u32;
    }

    // Everybody gets the same one: the first player of this console, or else the first of all
    uint32_t chosen = kNone;
    const auto NextActive = [&] { return True(Call(ctx, base, players_iterator_next_active, playerAt)); };
    if (Load32(console + 116) != kNone)
    {
        BeginTableSearch(search, TlsSlot(ctx, kPlayers));
        while (NextActive())
            if (Short(Load32(playerAt) + 26) == int32_t(Load32(console + 116)))
            {
                chosen = Load32(handleAt);
                break;
            }
    }
    if (chosen == kNone)
    {
        BeginTableSearch(search, TlsSlot(ctx, kPlayers));
        if (NextActive())
            chosen = Load32(handleAt);
    }
    // Only controllers with somebody at them who has no player yet
    for (uint32_t i = 0; i < kUsers; ++i)
        if (Call(ctx, base, signed_in_user_find, i) != kNone && Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kMoves + i * 4) == kNone)
            Give(i, chosen);
    if (Load16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kControllerCount) == 0)
        Give(0, chosen);
    return ctx.r3.u32;
})

// Turns a player to look in a direction: the body, the aim and the camera. Not in a film, where the film says it.
//   In:  r3 which player; r4 the direction
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D9370, player_set_facing, {
    constexpr uint32_t kPlayerSize = 880;
    constexpr uint32_t kFacing = 400, kFacingWanted = 412, kLooking = 448;  // three directions in the body's data
    const uint32_t handle = ctx.r3.u32, direction = ctx.r4.u32, player = TlsElement(ctx, kPlayers, handle, kPlayerSize);
    GuestFrame frame(ctx, base, 32);
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
        if (const uint32_t unit = Load32(player + 40); unit != kNone)
        {
            const uint32_t data = Data(ctx, unit);
            Copy(data + kFacing, direction, 12);
            Copy(data + kFacingWanted, direction, 12);
            Copy(data + kLooking, direction, 12);
            Call(ctx, base, object_changed, Load32(player + 40), 0x10000u);
        }
    // Does a controller of this console move the player?
    const uint32_t controller = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((handle & 0xFFFF) + 29) * 4);
    if (controller == kNone)
        return kNone;
    return Call(ctx, base, player_control_set_direction, controller, direction);
})
