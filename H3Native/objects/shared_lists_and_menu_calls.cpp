// Small functions from many places: locks and lists that several threads share, what a console user may do, commands for the
// graphics chip, parts of the menu, and what characters hold and wear.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cstdint>
#include <optional>

// Functions of the console's own system
PPC_EXTERN_FUNC(__imp__InterlockedFlushSList);
PPC_EXTERN_FUNC(__imp__InterlockedPopEntrySList);
PPC_EXTERN_FUNC(__imp__NtRemoveIoCompletion);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
PPC_EXTERN_FUNC(__imp__XamGetSystemVersion);
PPC_EXTERN_FUNC(__imp__XamUserCheckPrivilege);
PPC_EXTERN_FUNC(__imp__XamUserGetSigninState);

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82085708, job_give_back);
H3_GAME_FUNCTION(820900C8, module_find);
H3_GAME_FUNCTION(82090108, module_find_section);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AADA8, hs_thread_record_new);
H3_GAME_FUNCTION(820AAF90, script_thread_evaluate);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820DB528, animation_state_initialize);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820ED108, linked_flag_set);
H3_GAME_FUNCTION(820FC388, object_set_frozen);
H3_GAME_FUNCTION(82101518, used_list_begin_round);
H3_GAME_FUNCTION(821036D0, memory_pool_is_full);
H3_GAME_FUNCTION(82106E50, geometry_remove);
H3_GAME_FUNCTION(82110A38, object_delete_at_once);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(8211E598, unit_point_at_place);
H3_GAME_FUNCTION(821421B8, milliseconds_stamp_widened_48);
H3_GAME_FUNCTION(82142420, decal_lists_clear);
H3_GAME_FUNCTION(82142500, milliseconds_stamp_widened_56);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214E7F0, vertex_shader_set_rows);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82167A60, device_set_texture);
H3_GAME_FUNCTION(8216B798, picture_open_for_writing);
H3_GAME_FUNCTION(8216B7B0, texture_open_part);
H3_GAME_FUNCTION(8216D528, stencil_choose_way);
H3_GAME_FUNCTION(821710C8, device_begin_corners);
H3_GAME_FUNCTION(82171168, device_make_room);
H3_GAME_FUNCTION(82175490, map_piece_draw);
H3_GAME_FUNCTION(821878D0, set_last_error_thunk);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(821D5888, collected_data_hand_over);
H3_GAME_FUNCTION(821E4640, main_request_menu);
H3_GAME_FUNCTION(821F6230, async_task_is_done);
H3_GAME_FUNCTION(8223CB20, shared_queue_make_empty);
H3_GAME_FUNCTION(82242710, object_get_havok_proxy);
H3_GAME_FUNCTION(82250B60, physics_list_delete);
H3_GAME_FUNCTION(82251170, physics_delete_all);
H3_GAME_FUNCTION(82251BE0, body_remove_from_world);
H3_GAME_FUNCTION(8225E758, garbage_make_room);
H3_GAME_FUNCTION(8225E8D8, physics_restart);
H3_GAME_FUNCTION(822605B0, named_lock_take);
H3_GAME_FUNCTION(82286E08, cache_delete_entry);
H3_GAME_FUNCTION(822AA950, waiting_entry_take);
H3_GAME_FUNCTION(822B1610, character_movement_set_way);
H3_GAME_FUNCTION(822FA908, animation_channel_reset);
H3_GAME_FUNCTION(82317420, fiber_holder_release);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(823202D0, object_note_pose);
H3_GAME_FUNCTION(8232A060, unit_lose_item);
H3_GAME_FUNCTION(82357718, unit_begin_task_with_animation);
H3_GAME_FUNCTION(8245C1F0, menu_character_set_light);
H3_GAME_FUNCTION(82482A48, triple_value_get);
H3_GAME_FUNCTION(824838C0, menu_texts_check);
H3_GAME_FUNCTION(82489610, menu_part_place);
H3_GAME_FUNCTION(8248B808, menu_part_get_color);
H3_GAME_FUNCTION(8248D4C0, triple_value_reset);
H3_GAME_FUNCTION(824E4C10, draw_record_initialize);
H3_GAME_FUNCTION(824E5DB8, text_widget_read_layout);
H3_GAME_FUNCTION(824E6D20, text_look_apply_skin);
PPC_EXTERN_FUNC(sub_82582CF0);
H3_GAME_FUNCTION(8258A4F0, base_format_timeout);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
H3_GAME_FUNCTION(8259FC10, GetCurrentFiber);
H3_GAME_FUNCTION(8259FC20, ConvertThreadToFiber);
H3_GAME_FUNCTION(8259FD00, CreateFiber);
H3_GAME_FUNCTION(8260C210, havok_array_grow);
PPC_EXTERN_FUNC(sub_825AA870);
PPC_EXTERN_FUNC(sub_8260C530);
PPC_EXTERN_FUNC(sub_8260C540);
PPC_EXTERN_FUNC(sub_8263AC40);
H3_GAME_FUNCTION(8263AC60, havok_reference_remove);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kLockList = 0x827CE570;   // the first of all locks with a name
    constexpr uint32_t kLockListLock = 0x827CE578;
    constexpr uint32_t kUserIsSignedIn = 1;      // the console's number for "signed in on this console only"

    // Many lists are {address, how many, how many have room}. Bits 30 and 31 of the last number mean something else
    // Makes a list longer if it is full
    uint32_t MakeRoom(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t size, uint32_t result)
    {
        if (Load32(list + 4) != (Load32(list + 8) & 0x3FFFFFFF))
            return result;
        return Call(ctx, base, havok_array_grow, list, size);
    }

    // Lets a creature begin its usual animation. Two of the values go on the stack, behind the first eight
    void BeginUsualAnimation(PPCContext& ctx, uint8_t* base, uint32_t object)
    {
        GuestFrame frame(ctx, base, 48);
        Store32(frame.Address(4), 31);
        Store8(frame.Address(15), 0);
        ctx.f1.f64 = Real(kZero);  // takes the place of the sixth value
        Call(ctx, base, unit_begin_task_with_animation, object, 0u, kNone, 1u, 1u, 0u, 1u, 2u);
    }

    // Shows another entry in a part of the menu: works out where the part is, and tells `apply` for the entry's tag and for the
    // entry itself
    void ShowEntry(PPCContext& ctx, uint8_t* base, uint32_t widget, uint32_t entry, h3::native::GuestFunction apply)
    {
        GuestFrame frame(ctx, base, 48);
        const uint32_t place = frame.Address(0), target = widget + 212;
        Call(ctx, base, menu_part_get_color, Call(ctx, base, triple_value_get, widget + 16), place);
        // The look comes from two places: first the shared tag, if the entry names one, and then the entry itself.
        // The last value says whether an empty rectangle means "not given". That is only so when the tag has already
        // given one: without a tag, the entry's own rectangle always counts, or the part would have no place at all
        // (that is how the warning icons on The Ark's terminal went missing).
        uint32_t emptyIsNone = 0;
        if (const uint32_t tag = Load32(entry + 12); tag != kNone)
        {
            Call(ctx, base, apply, TagData(tag), target, place, 0u);
            emptyIsNone = 1;
        }
        Call(ctx, base, apply, entry + 16, target, place, emptyIsNone);
    }
}

// Reads what all players do with their controllers, and hands it on.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82084820, players_input_update, {
    const uint32_t unchanged = ctx.r3.u32, doing = Load32(kLevelStage + 4);
    // In these two situations nobody may play
    if (doing == 2 || doing == 6)
        return unchanged;
    GuestFrame frame(ctx, base, 63520);  // room for everything the players want to do
    // Ask all controllers
    uint32_t result = Call(ctx, base, game_description_clear, frame.Address(0));
    // Hand it on, unless the game stands still: then say that there is nothing to hand on
    if (Load8(kLevelStage + 270) == 0)
        return Call(ctx, base, main_request_menu);
    Store8(kMainRequests, 0);
    return result;
})

// Takes a lock out of the list of all locks.
//   In:  r3 lock {+0 name, +4 the one before it, +8 the one after it}
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(820CC528, named_lock_remove_from_list, {
    const uint32_t lock = ctx.r3.u32;
    Call(ctx, base, sub_8260C530, kLockListLock);  // the list has a lock itself
    // The one before it now leads to the one after it. Without one before it, this was the first of the list
    if (const uint32_t before = Load32(lock + 4); before != 0)
        Store32(before + 8, Load32(lock + 8));
    else
        Store32(kLockList, Load32(lock + 8));
    // And the one after it leads back to the one before it
    if (const uint32_t after = Load32(lock + 8); after != 0)
        Store32(after + 4, Load32(lock + 4));
    return Call(ctx, base, sub_8260C540, kLockListLock, 1u);
})

// Lets shaders read one of the renderer's own pictures, into which something was drawn before.
//   In:  r3 which of the chip's 26 places for textures; r4 the picture (surfaces::)
//   Out: r3 is what the called function leaves
// (name after what it does)
H3_REPLACE_INT(8217FD48, texture_choose_surface, {
    const uint32_t texture = ctx.r3.u32, surface = ctx.r4.u32;
    // Forget what was chosen here, so that nobody thinks the old texture is still there
    Store32(kChosenPictures + texture * 4, kNone);
    // Find the picture first; +4 is how shaders read it
    const uint32_t made = Call(ctx, base, drawing_table_find_entry, kDrawTargets + surface * 80, surface);
    // The last value says which texture changes: one bit for each, from the top
    return Call(ctx, base, device_set_texture, Load32(kDevice), texture, Load32(made + 4), ShiftRight(0x80000000, texture));
})

// Puts an item away that a character has, such as the weapon that isn't in its hands now: it isn't seen any more.
//   In:  r3 item {+16 what it hangs on, +353 0 on its own, 1 in a hand, 2 put away}
//   Out: r3 is what the last function leaves
// (name after what it does)
H3_REPLACE_INT(8235CDA0, item_put_away, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    if (Load32(data + 16) != kNone)
        Call(ctx, base, objects_detach, object);  // it hangs on something: let go
    // 2 = put away. Hide it and stop it, so that it is only in the list of what the character has
    Store8(data + 353, 2);
    Call(ctx, base, object_set_hidden, object, 1u);
    Call(ctx, base, object_set_frozen, object, 1u);
    return Call(ctx, base, object_set_active, object);
})

// Where is an object's middle, or a certain point of it?
//   In:  r3 object; r4 to r8 which point; r9 where to put the position
//   Out: r3 is what the called function leaves, or the object
// (name unconfirmed)
H3_REPLACE_INT(8211E510, object_get_point, {
    const uint32_t object = ctx.r3.u32, out = ctx.r9.u32, data = Data(ctx, object);
    // Characters, vehicles and creatures (types 0, 1 and 12) have such points. The function gets the same values
    if ((ShiftBit(uint32_t(Byte(data + 154))) & 0x1003) != 0)
    {
        GuestFrame frame(ctx, base, 32);  // not used, but what comes back is an address on the stack
        return Call(ctx, base, unit_point_at_place);
    }
    // All other things have only their middle
    Copy(out, data + 32, 12);
    return object;
})

// Makes one of the pictures that are drawn into ready to be read, and forgets what was chosen for drawing.
//   In:  r4 which one
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82182688, drawn_picture_finish, {
    const uint32_t picture = ctx.r4.u32, form = uint32_t(Short(kDrawingSteps + 6284 + picture * 16));
    // Two ways to do it; the second one needs something prepared first
    uint32_t how = 3;
    if (Load32(kDrawingSteps + 4 + form * 4) == 0)
    {
        how = 5;
        Call(ctx, base, menu_character_set_light);
    }
    const uint32_t result = Call(ctx, base, map_piece_draw, picture, how, 4u);
    // Read this before the choice is forgotten
    const bool stays = Load8(kKeepsStates) != 0;
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(kDrawingSteps + 30912 + i, kNone);
    return stays ? result : Call(ctx, base, stencil_choose_way, 0u);
})

// Takes away the flag of a team, or what stands for it, and its name.
//   In:  r3 which one, 40 bytes each: +20 name, +52 object
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82240EA0, team_object_clear, {
    constexpr uint32_t kNoName = 0x820009C0;
    const uint32_t place = ctx.r3.u32 * 40;
    // Does it still have an object? Delete that, but only if it really exists, and forget it in any case
    if (const uint32_t object = Load32(TlsSlot(ctx, tls::kCinematicNow) + place + 52); object != kNone)
    {
        if (Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) != 0)
            Call(ctx, base, object_delete_at_once, object);
        Store32(TlsSlot(ctx, tls::kCinematicNow) + place + 52, kNone);
    }
    // An empty name. At most 32 letters, and a 0 at the end to be sure
    const uint32_t name = TlsSlot(ctx, tls::kCinematicNow) + place + 20;
    const uint32_t result = Call(ctx, base, csstrncpy, name, kNoName, 32u);
    Store8(name + 31, 0);
    return result;
})

// Lets a character put away the weapon that it is about to take.
//   In:  r3 character: +640 of its data that weapon, +644 how far, +364 its AI
//   Out: r3 is what the last function leaves, or the character
// (name unconfirmed)
H3_REPLACE_INT(823282F0, unit_cancel_weapon_pickup, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), weapon = Load32(data + 640);
    // It isn't about to take one
    if (weapon == kNone)
        return object;
    // Let go of it
    Call(ctx, base, unit_lose_item, object, weapon, 1u);
    Store32(data + 640, kNone);
    Store32(data + 644, kNone);
    // Tell the other players' consoles
    const uint32_t result = Call(ctx, base, object_changed, object, 0x10000000u);
    // If the computer plays this character, its AI has to forget the weapon as well
    if (const uint32_t actor = Load32(data + 364); actor != kNone)
        Store32(Actor(ctx, actor) + 96, kNone);
    return result;
})

// Begins to draw into the whole of a picture, and empties it.
//   In:  r3 picture: +4136 width, +4140 height
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8245CA80, picture_begin_whole, {
    const uint32_t picture = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t area = frame.Address(0), again = frame.Address(8);  // {top, left, bottom, right}, two bytes each
    const uint32_t width = Load32(picture + 4136), height = Load32(picture + 4140);
    // The whole picture begins at the top left
    Store16(area, 0);
    Store16(area + 2, 0);
    Store16(area + 4, height);
    Store16(area + 6, width);
    Copy(again, area, 8);
    // Things are sorted by how far away they are, from 0 (near) to 1 (far): use all of that
    ctx.f2.f64 = Real(kOne);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, render_set_view_part, area);
    // Note the area twice, as the chip's functions want it: {top and left in one word, bottom and right in the next}
    const uint32_t size = height << 16 | (width & 0xFFFF);
    Store32(kDrawnArea + 8, 0);
    Store32(kDrawnArea + 12, size);
    const uint32_t result = Call(ctx, base, device_set_rectangle, again);
    Store32(kDrawnArea, 0);
    Store32(kDrawnArea + 4, size);
    return result;
})

// Makes room in the memory for pictures and sounds by throwing out what isn't needed, up to four times.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82103460, resources_make_room, {
    uint32_t result = ctx.r3.u32;
    if (Load8(kPhysicsIsBusy) != 0)
        return result;  // this is already going on
    Store8(kPhysicsIsBusy, 1);
    // Look what could go; while there is something, throw it out and look again
    for (uint32_t i = 0; i < 4; ++i)
    {
        Call(ctx, base, garbage_make_room);
        result = Call(ctx, base, memory_pool_is_full, Load32(kPhysicsStoreSecond));
        if (!True(result))
            break;
        result = Call(ctx, base, physics_restart);
    }
    Store8(kPhysicsIsBusy, 0);
    return result;
})

// One less uses a recording: throws it out when nobody needs it any more.
//   In:  r3 {+8 which recording}
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82137AA8, recording_use_ended, {
    const uint32_t holder = ctx.r3.u32, recording = Element(Load32(kSoundPieces), Load32(holder + 8), 40);
    // One less uses it
    Store8(recording + 2, Load8(recording + 2) - 1);
    // Is there anybody left?
    const uint32_t inUse = Call(ctx, base, async_task_is_done, 0u, Load32(holder + 8));
    if (True(inUse) || Load32(recording + 28) != 0)
        return inUse;
    // Nobody: its memory can be used for something else
    return Call(ctx, base, cache_delete_entry, Load32(kSoundPieces + 8), Load32(holder + 8), 0u);
})

// Puts something shared into a queue that several threads use.
//   In:  r3 queue: +8 list of addresses, +24 whether it takes anything, +32 lock; r4 the thing
//   Out: r3 is what the lock leaves
// (name unconfirmed)
H3_REPLACE_INT(822606B8, shared_queue_add, {
    const uint32_t queue = ctx.r3.u32, thing = ctx.r4.u32, lock = queue + 32, list = queue + 8;
    Call(ctx, base, named_lock_take, lock);
    // A queue that is being closed doesn't take anything any more
    if (Load8(queue + 24) != 0)
    {
        Call(ctx, base, sub_8263AC40, thing);  // one more uses it
        MakeRoom(ctx, base, list, 4, 0);
        // Read the address again: the list may have moved to a larger piece of memory
        Store32(Load32(list) + Load32(list + 4) * 4, thing);
        Store32(list + 4, Load32(list + 4) + 1);
    }
    Store64(lock + 40, ~0ull);  // nobody holds the lock
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, lock + 12);
})

// May a player do something online? Someone who is signed in on this console only may not.
//   In:  r3 which controller, 255 = all; r4 what; r5 where to put the answer
//   Out: r3 = 0, or a number that says what went wrong
// (name unconfirmed)
H3_REPLACE_INT(8208A438, user_check_privilege, {
    constexpr uint32_t kAnyUser = 255, kNotSignedIn = 1245;
    const uint32_t user = ctx.r3.u32, privilege = ctx.r4.u32, out = ctx.r5.u32;
    // Newer consoles look at that themselves
    if (Call(ctx, base, __imp__XamGetSystemVersion) < 0x20096B00)
    {
        // Ask for one player, or for all four
        const uint32_t first = user == kAnyUser ? 0 : user, last = user == kAnyUser ? 3 : user;
        for (uint32_t i = first; i <= last; ++i)
        {
            if (Call(ctx, base, __imp__XamUserGetSigninState, i) == kUserIsSignedIn)
            {
                Store32(out, 0);
                return kNotSignedIn;
            }
            if (i == last)
                break;
        }
    }
    // At least the sign-in is fine: now ask the console what this player may do
    return Call(ctx, base, __imp__XamUserCheckPrivilege, user, privilege, out);
})

// Prepares a cache for its next round: nothing is in use yet.
//   In:  r3 cache: +60 and +64 one bit for each block and how many there are, +68 its store, +84 which round, +88 a number, +92 and
//        +94 marks, +93 switched on; r4 {another cache: +36 and +40 the same}
//   Out: r3 is what the last function leaves, or the cache
// (name unconfirmed)
H3_REPLACE_INT(8213FAD8, cache_begin_round, {
    const uint32_t cache = ctx.r3.u32, others = ctx.r4.u32;
    // Switched off
    if (Load8(cache + 93) == 0)
        return cache;
    auto bytesForBits = [](uint32_t bits) { return (bits + 31) >> 3 & 0x1FFFFFFC; };  // in whole words
    Store8(cache + 94, 1);
    // The next round. The top bit stays 0, so the number is never negative
    Store32(cache + 84, (Load32(cache + 84) + 1) & 0x7FFFFFFF);
    // One bit for each block says "in use": set all of them to 0
    Call(ctx, base, memory_fill, Load32(cache + 60), 0u, bytesForBits(Load32(cache + 64)));
    // The same for the other cache
    const uint32_t other = Load32(others);
    Call(ctx, base, memory_fill, Load32(other + 36), 0u, bytesForBits(Load32(other + 40)));
    const uint32_t store = Load32(cache + 68);
    Store8(cache + 92, 1);
    Store32(cache + 88, 0);
    return Call(ctx, base, used_list_begin_round, Load32(Load32(store) + 12));
})

// Ends the block of commands that is written now, and begins another.
//   In:  r3 device: +10908 where its commands go, +10912 bits, +12428 the current block, +13508 and +13512 a list with notes and
//        its end; r4 the next block
//   Out: r3 is what the called function leaves, or the device
// (name unconfirmed)
H3_REPLACE_INT(8214EA28, device_change_block, {
    const uint32_t device = ctx.r3.u32, next = ctx.r4.u32, block = Load32(device + 12428);
    uint32_t result = device;
    // Finish the current block, if there is one
    if (block != 0)
    {
        GuestFrame frame(ctx, base, 48);
        if (const uint32_t commands = Load32(device + 10908); commands != 0)
            Store32(block + 8, commands);
        else if ((Load32(device + 10912) & Load32(block)) != 0)
        {
            // Note the block's address, for somebody who wants to look at it later
            // Is the list of notes full? Then get a new piece of it
            uint32_t note = Load32(device + 13508);
            if (note >= Load32(device + 13512))
                note = result = Call(ctx, base, sub_825AA870, device);
            else
                result = note;
            // The original never sets the topmost bit: it is what was in this place of the stack before
            const uint32_t leftover = Load32(frame.Address(0)) & 0x80000000;
            Store32(note, leftover | block >> 2);
            Store32(note + 4, kNone);
            Store32(device + 13508, note + 8);
        }
    }
    // From now on commands belong to this one
    Store32(device + 12428, next);
    return result;
})

// Shows another entry of a list in a part of the menu, in the form for texts.
//   In:  r3 the part: +64 how large it is, +212 what it shows; r4 the entry, or 0
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(824E64E8, text_widget_show_entry, {
    const uint32_t widget = ctx.r3.u32, entry = ctx.r4.u32;
    // Without an entry it stays as it is
    if (entry != 0)
    {
        ShowEntry(ctx, base, widget, entry, text_look_apply_skin);
        Store32(widget + 64, Load32(widget + 216));
    }
    return Call(ctx, base, menu_part_place, widget);
})

// Clears the notes about what threads have done, at the end of a round, and gives all their entries back.
//   In:  r3 whether to give them back
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82142468, thread_notes_clear, {
    const bool giveBack = True(ctx.r3.u32);
    const uint32_t notes = TlsSlot(ctx, tls::kEffectMessages);
    Store32(kEffectMessageCount, 0);
    // Each thread has its own notes; clear those of this one
    uint32_t result = Call(ctx, base, shared_queue_make_empty, notes);
    if (!giveBack)
        return result;
    // Takes the whole list at once, so that no other thread can come between
    result = Call(ctx, base, __imp__InterlockedFlushSList, kEffectNotes + 10240);
    // Put them all in the list of free ones, one after the other
    for (uint32_t entry = result; entry != 0;)
    {
        const uint32_t next = Load32(entry);
        result = Call(ctx, base, InterlockedPushEntrySList, kEffectNotes + 10248, entry);
        entry = next;
    }
    return result;
})

// Lets an object's animation begin anew.
//   In:  r3 animations: +0 the one that plays, +52 the one before it, +104, +108 and +114 how far the change between both is
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8228F1A8, animations_restart, {
    const uint32_t animations = ctx.r3.u32;
    Call(ctx, base, animation_state_initialize, animations + 52);
    // Stop what is playing
    if (AnimationIsPlaying(animations))
        Call(ctx, base, animation_channel_reset, animations);
    const double zero = Real(kZero);
    // All times begin at 0 again
    StoreFloat(animations + 104, zero);
    StoreFloat(animations + 108, zero);
    Store16(animations + 114, 0);
    return Call(ctx, base, linked_flag_set, animations, 1u);
})

// Prepares a small thread within this thread (a "fiber"): the game switches between them itself.
//   In:  r3 {+8 the new one, +12 this one}; r4 isn't used; r5 what the new one gets
//   Out: r3 whether that worked
// (name unconfirmed)
H3_REPLACE_INT(82317388, fiber_create, {
    constexpr uint32_t kFiberMain = 0x823169F8, kStackSize = 0x8000;
    const uint32_t fibers = ctx.r3.u32, argument = ctx.r5.u32;
    Store32(ctx.r1.u32 + 28, ctx.r4.u32);  // where the caller has left room for it
    // Give back what was here before
    Call(ctx, base, fiber_holder_release, fibers);
    if (Load32(fibers + 12) == 0)
    {
        // This thread must be a fiber itself. A small number means that it isn't one yet
        uint32_t own = Call(ctx, base, GetCurrentFiber);
        Store32(fibers + 12, own);
        if (own < 0x10000)
        {
            own = Call(ctx, base, ConvertThreadToFiber, 0u);
            Store32(fibers + 12, own);
        }
        if (Load32(fibers + 12) == 0)
            return 0;
    }
    // Now the new one, with 32 KB of stack for itself
    const uint32_t made = Call(ctx, base, CreateFiber, kStackSize, kFiberMain, argument);
    Store32(fibers + 8, made);
    return made != 0 ? 1 : 0;
})

// Prepares a part of the menu that moves through several states.
//   In:  r3 the part; r4 what it belongs to
//   Out: r3 the part
// (name unconfirmed)
H3_REPLACE_INT(822014C0, state_widget_create, {
    const uint32_t widget = ctx.r3.u32, owner = ctx.r4.u32, list = widget + 4;
    Store32(widget, 0x8203DCA8);  // the address of its functions
    // Begin with zeros
    Call(ctx, base, memory_fill, widget + 80, 0u, 236u);
    const double zero = Real(kZero);
    Store32(widget + 320, owner);
    StoreFloat(widget + 316, zero);
    // -1 = no state chosen yet
    Store32(widget + 324, kNone);
    Store8(widget + 328, 0);
    // The list in it has functions of its own
    Store32(list + 8, 0);
    Store32(list + 4, kNone);
    Store32(list + 12, 0);
    Store32(list, 0x8203DCDC);
    return widget;
})

// Lets the program write into a list of corners that belongs to the graphics chip.
//   In:  r3 {the list, 0 or -1 = none}; r4 whether what was in it must stay; r5 where to put how long a row is
//   Out: r3 where to write, or 0
// (name unconfirmed)
H3_REPLACE_INT(8245ED90, buffer_open_for_writing, {
    const uint32_t buffer = Load32(ctx.r3.u32), keeps = ctx.r4.u32, out = ctx.r5.u32;
    const bool isThere = buffer != 0 && buffer != kNone;
    // Say "nothing", in case that there is no list
    Store32(out, 0);
    if (!isThere)
        return 0;
    GuestFrame frame(ctx, base, 32);
    const uint32_t opened = frame.Address(0);  // {how long a row is, address}
    // If the old corners don't have to stay, the chip needn't wait until it has read them
    constexpr uint32_t kThrowAway = 4096;
    Call(ctx, base, picture_open_for_writing, buffer, 0u, opened, 0u, keeps == 0 ? kThrowAway : 0u);
    const uint32_t address = Load32(opened + 4);
    Store32(out, Load32(opened));
    return address;
})

// Shows another entry of a list in a part of the menu, in the form for pictures.
//   In:  r3 the part: +64 how large it is, +212 what it shows, +288 its picture; r4 the entry, or 0
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(824E4D70, picture_widget_show_entry, {
    const uint32_t widget = ctx.r3.u32, entry = ctx.r4.u32;
    // Show the entry, and let its picture be loaded
    if (entry != 0)
    {
        ShowEntry(ctx, base, widget, entry, text_widget_read_layout);
        Call(ctx, base, menu_texts_check, Load32(widget + 288));
    }
    // The part is as large as what it shows
    Store32(widget + 64, Load32(widget + 216));
    return Call(ctx, base, menu_part_place, widget);
})

// Ends all waiting jobs of one owner.
//   In:  r3 jobs: +208 list (+52 how many, +56 32 bytes each: {which job, .., +28 in use}), +320 and +448 where they wait; r4 owner
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(820855F0, waiting_jobs_cancel, {
    const uint32_t jobs = ctx.r3.u32, owner = ctx.r4.u32, list = jobs + 208;
    // Take out those of this owner one by one, until there are none left
    while (const uint32_t job = Call(ctx, base, waiting_entry_take, jobs + 448, owner))
    {
        const int32_t count = int32_t(Load32(list + 52));
        uint32_t found = 0;  // every job is in the list
        for (int32_t i = 0; i < count && found == 0; ++i)
            if (const uint32_t entry = Load32(list + 56) + uint32_t(i) * 32; Load32(entry) == job)
                found = entry;
        // Its place in the list is free, and the job itself goes back to the free ones
        Store8(found + 28, 0);
        Call(ctx, base, job_give_back, jobs + 320, job);
    }
    return 0;
})

// Makes room in the commands for the graphics chip for corners that come right behind the command to draw them.
//   In:  r3 device: +48 where the next command goes, +12708 bits for drawing; r4 the first corner; r5 where the program is; r6 how
//        many words
//   Out: r3 where the corners go, or 0
// (name unconfirmed)
H3_REPLACE_INT(821710C8, device_begin_corners, {
    const uint32_t device = ctx.r3.u32, first = ctx.r4.u32, place = ctx.r5.u32, bytes = ctx.r6.u32 * 4;
    // A little more than the corners themselves: for the command and the empty words before it
    const uint32_t room = Call(ctx, base, device_make_room, device, bytes + 5);
    if (room == 0)
        return 0;
    // The corners must begin at a multiple of 16: up to three empty commands before
    const uint32_t start = room + 4, command = start + ((0u - 8 - start) & 15);
    constexpr uint32_t kEmpty = 0x80000000, kDraw = 0xC0002D00;
    // Fill the gap with commands that do nothing
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(start + i, kEmpty);
    const uint32_t bits = Load32(device + 12708);
    // The command itself: what is drawn and how many words follow
    Store32(command + 4, (place - (first << 8)) << 2 & 0x7FC);
    Store32(command, bits | bytes << 16 | kDraw);
    const uint32_t corners = command + 8;
    // The next command goes behind the corners, which the caller fills in now
    Store32(device + 48, corners + bytes * 4 - 4);
    return corners;
})

// Prepares what all parts of the menu have in common.
//   In:  r3 the part: +16, +28, +40 and +52 four lists, +80 how it moves; r4 what kind it is
//   Out: r3 the part
// (name unconfirmed)
H3_REPLACE_INT(82489570, widget_create, {
    const uint32_t widget = ctx.r3.u32, kind = ctx.r4.u32;
    Store32(widget + 8, kind);
    // It is shown and can be used; the other two marks are off
    Store8(widget + 12, 1);
    Store32(widget, 0x8204E940);  // the address of its functions
    Store8(widget + 13, 1);
    Store8(widget + 14, 0);
    Store8(widget + 15, 0);
    // Four empty lists
    for (uint32_t list = 16; list <= 52; list += 12)
        Call(ctx, base, triple_value_reset, widget + list);
    Store64(widget + 72, 0);
    Call(ctx, base, draw_record_initialize, widget + 80);
    Store32(widget + 192, 0);
    return widget;
})

// Waits until something that was read or written is done.
//   In:  r3 where such notes arrive; r4 where to put how many bytes; r5 where to put what it was for; r6 where to put which one;
//        r7 how long to wait at most, in milliseconds, -1 = forever
//   Out: r3 whether something was done, without a mistake
// (name unconfirmed)
H3_REPLACE_INT(82084EF0, io_completion_wait, {
    constexpr int32_t kTimeIsOver = 258;
    const uint32_t port = ctx.r3.u32, bytesOut = ctx.r4.u32, purposeOut = ctx.r5.u32, whichOut = ctx.r6.u32;
    const uint32_t milliseconds = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t which = frame.Address(0), done = frame.Address(8);  // `done` = {went well or not, bytes}
    // The console counts time in another way than in milliseconds
    const uint32_t time = Call(ctx, base, base_format_timeout, frame.Address(16), milliseconds);
    const int32_t waited = int32_t(Call(ctx, base, __imp__NtRemoveIoCompletion, port, purposeOut, which, done, time));
    // It went wrong, or the time is over: note why, and answer no
    if (waited < 0 || waited == kTimeIsOver)
    {
        Store32(whichOut, 0);
        if (waited == kTimeIsOver)
            Call(ctx, base, set_last_error_thunk, uint32_t(kTimeIsOver));
        else
            Call(ctx, base, sub_82582CF0, uint32_t(waited));
        return 0;
    }
    // Something was done. But was it done well?
    const uint32_t file = Load32(which), bytes = Load32(done + 4), answer = Load32(done);
    Store32(whichOut, file);
    Store32(bytesOut, bytes);
    if (int32_t(answer) >= 0)
        return 1;
    // No: note what went wrong
    Call(ctx, base, sub_82582CF0, answer);
    return 0;
})

// Gives a job back to those that are free.
//   In:  r3 jobs: +224 three of 56 bytes each, +80 and +88 lists of free ones, +392 how many are in use; r4 the job
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82085708, job_give_back, {
    const uint32_t jobs = ctx.r3.u32, wanted = ctx.r4.u32;
    uint32_t job = 0;  // it is always one of the three
    for (uint32_t i = 0; wanted != 0 && i < 3 && job == 0; ++i)
        if (jobs + 224 + i * 56 == wanted)
            job = wanted;
    // It belongs to nobody now
    Store32(job + 52, 0);
    Store64(job + 40, 0);
    // An empty note takes it into the list
    const uint32_t note = Call(ctx, base, __imp__InterlockedPopEntrySList, jobs + 88);
    Store32(note + 4, job);
    const uint32_t result = Call(ctx, base, InterlockedPushEntrySList, jobs + 80, note);
    Store32(jobs + 392, Load32(jobs + 392) - 1);
    return result;
})

// Puts a number into a list of bytes, where one is free (255), or at its end.
//   In:  r3 list {address, how many, how many have room}; r4 the number
//   Out: r3 where it is
// (name unconfirmed)
H3_REPLACE_INT(821060B8, byte_list_add, {
    const uint32_t list = ctx.r3.u32, value = ctx.r4.u32;
    const uint32_t bytes = Load32(list);
    // From the end to the beginning
    for (int32_t i = int32_t(Load32(list + 4)) - 1; i >= 0; --i)
        if (Load8(bytes + uint32_t(i)) == 0xFF)
        {
            Store8(bytes + uint32_t(i), value);
            return uint32_t(i);
        }
    // None is free: put it at the end
    MakeRoom(ctx, base, list, 1, 0);
    Store8(Load32(list) + Load32(list + 4), value);
    const uint32_t count = Load32(list + 4) + 1;
    Store32(list + 4, count);
    return count - 1;
})

// Starts a script of the level in a thread of its own: it runs beside the others from now on, a piece in each tick.
//   In:  r3 which script (52 bytes each: +32 of which sort it is, +36 where its first step is); r4 the sort that it must be (4: a command
//        script, which tells a character of the AI what to do); r5 what kind of thread
//   Out: r3 the new thread, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8224D250, level_script_start, {
    const uint32_t which = uint32_t(int16_t(ctx.r3.u32)), threadKind = ctx.r5.u32;
    const uint32_t script = Load32(Load32(kScenario) + 1016) + which * 52;
    // It isn't of the right sort: whoever asks has made a mistake
    if (uint32_t(Short(script + 32)) != ctx.r4.u32)
        return kNone;
    const uint32_t thread = Call(ctx, base, hs_thread_record_new, threadKind, which);
    // Begin with its first step
    if (thread != kNone)
        Call(ctx, base, script_thread_evaluate, thread, Load32(script + 36), 0x00030000u, 0u);  // two numbers in one: 3 and 0
    return thread;
})

// Notes a joint that holds an object's bodies together, at the end of their list.
//   In:  r3 the bodies of an object: +116 the joints, 12 bytes for each {has a motor, kind, number, .., +4, +8 the joint}; r4 the joint in the
//        physics library; r5 its kind and r6 its number in the physics model; r7 (bool) it has a motor
//   Out: r3 is what the called function leaves, or the owner
// (name unconfirmed)
H3_REPLACE_INT(822510D0, body_joint_add, {
    const uint32_t owner = ctx.r3.u32, joint = ctx.r4.u32, list = owner + 116;
    // Three small values share one word: the yes or no on top, then the kind and the number
    const uint32_t numbers = uint32_t(True(ctx.r7.u32)) << 24 | (ctx.r5.u32 & 0xFF) << 16 | (ctx.r6.u32 & 0xFF) << 8;
    // Make the list longer if it is full, then write the entry behind the last one
    const uint32_t result = MakeRoom(ctx, base, list, 12, owner);
    const uint32_t count = Load32(list + 4), entry = Load32(list) + count * 12;
    Store32(list + 4, count + 1);
    Store32(entry + 4, kNone);
    Store32(entry + 8, joint);
    Store32(entry, numbers);
    return result;
})

// Switches an object's part of the display on or off.
//   In:  r3 object: +312 of its data its name there, +4 bit 29 switched on; r4 on
//   Out: r3 is what the called function leaves, or the object
// (name unconfirmed)
H3_REPLACE_INT(82320230, object_set_display_part, {
    const uint32_t object = ctx.r3.u32;
    const bool on = True(ctx.r4.u32);
    if (object == kNone)
        return object;
    const uint32_t data = Data(ctx, object);
    // It has no name there, so there is nothing to switch
    if (Load16(data + 312) == 0xFFFF)
        return object;
    uint32_t result = object;
    constexpr uint32_t kIsOn = 0x20000000;
    // Switched off only now: take it away from the display
    if (!on && (Load32(data + 4) & kIsOn) != 0)
        result = Call(ctx, base, object_note_pose, object, 0u);
    // Remember it
    Store32(data + 4, on ? Load32(data + 4) | kIsOn : Load32(data + 4) & ~kIsOn);
    return result;
})

// A creature (an infection form) gets onto the ground: begins the animation for that.
//   In:  r3 creature: +358 of its data says where the motor's part is
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82392610, motor_creature_ground_enter, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), part = data + uint32_t(Short(data + 358));
    // Bit 5: it is busy with that
    Store16(data + 364, Load16(data + 364) | 0x20);
    Call(ctx, base, character_movement_set_way, data + 440, 1u);
    BeginUsualAnimation(ctx, base, object);
    // Three notes of what it did before
    Store8(part + 8, 0);
    Store8(part + 9, 0);
    Store8(part + 10, 0);
    return 1;
})

// The same for getting into the air.
//   In:  r3 creature
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82392F98, motor_creature_airborne_enter, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    Call(ctx, base, character_movement_set_way, data + 440, 2u);
    BeginUsualAnimation(ctx, base, object);
    // Bit 5: it is busy with that
    Store16(data + 364, Load16(data + 364) | 0x20);
    return 1;
})

// Hands the notes of this round over at its end, if there are enough of them.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82080278, round_notes_hand_over, {
    uint32_t result = ctx.r3.u32;
    // Only with one thread, and only if there are any notes
    if (Load32(kChipUser) != 1 || (Load32(TlsSlot(ctx, tls::kGameStateTiming)) & 0xFFF) == 0)
        return result;
    Call(ctx, base, milliseconds_stamp_widened_48);
    result = Call(ctx, base, collected_data_hand_over, kMappingStatePart);
    // Nobody wants them now
    if (!True(result))
        return result;
    // Begin new notes
    const uint32_t round = TlsSlot(ctx, tls::kGameStateTiming);
    const double zero = Real(kZero);
    StoreFloat(round + 4, zero);
    Store32(round, 0);
    StoreFloat(round + 8, zero);
    Store32(round + 16, 0);
    StoreFloat(round + 12, zero);
    Call(ctx, base, decal_lists_clear);
    return Call(ctx, base, milliseconds_stamp_widened_56);
})

// Finds one of the console's own programs' data that is part of the game's file.
//   In:  r3 which one; r4 where to put its address; r5 where to put how long it is
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82090020, embedded_data_find, {
    constexpr uint32_t kPlaces = 0x8203AA80;  // {where it begins, how long it is}
    constexpr int32_t kAll = 0xA000;          // how long all of them are together
    const uint32_t which = ctx.r3.u32, addressOut = ctx.r4.u32, lengthOut = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t start = frame.Address(0), length = frame.Address(4);
    Store32(start, 0);
    Store32(length, 0);
    uint32_t result = Call(ctx, base, module_find, 0u);  // the game's file itself
    if (result != 0)
        result = Call(ctx, base, module_find_section, result, 0x82000B30u, start, length);  // the part with this name
    // Not there, or not complete: say "nothing"
    const uint32_t data = Load32(start);
    if (data == 0 || int32_t(Load32(length)) < kAll)
    {
        Store32(addressOut, 0);
        Store32(lengthOut, 0);
        return result;
    }
    // All of them lie one after the other. A list says where each one begins
    const uint32_t place = Load32(kPlaces + which * 8), size = Load32(kPlaces + which * 8 + 4);
    Store32(lengthOut, size);
    Store32(addressOut, place + data);
    return result;
})

// Lets the program write into a picture: the simple form of the next function, for pictures that aren't in several layers.
//   In:  r3 picture; r4 which of its sizes; r5 where to put {how long a row is, address}; r6 which part; r7 how
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8216B798, picture_open_for_writing, {
    return Call(ctx, base, texture_open_part, ctx.r3.u32, 0u, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
})

// Gives the shaders the bones of a model: three rows of four numbers for each.
//   In:  r3 the bones, 48 bytes each; r4 how many
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82171020, shader_set_bones, {
    constexpr uint32_t kBones = 0x8281DC00, kBoneCount = 0x8281DACC;
    const uint32_t bones = ctx.r3.u32, count = ctx.r4.u32;
    uint32_t result;
    // There are two ways to the chip: right behind the command to draw, or in its registers
    if (Load8(kInFirstPass) == 0)
        result = Call(ctx, base, vertex_shader_set_rows, 16u, count * 3, bones);
    else
    {
        const uint32_t room = Call(ctx, base, device_begin_corners, Load32(kDevice), 0u, 16u, ((count + 1) * 3) & ~3u);
        result = Call(ctx, base, memory_copy, room, bones, count * 48);
    }
    // Note which bones it has now, so that the same ones aren't sent twice
    Store32(kBones, bones);
    Store32(kBoneCount, count);
    return result;
})

// Takes away a character's cloth or other things that hang and swing on it.
//   In:  r3 object; r4 whether to give the entry back too
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82242238, object_hanging_things_delete, {
    constexpr uint32_t kHasHanging = 0x4000;
    const uint32_t object = ctx.r3.u32, giveBack = ctx.r4.u32, handle = Call(ctx, base, object_get_havok_proxy, object);
    uint32_t result = handle;
    // It has none
    if (handle == kNone)
        return result;
    const uint32_t data = Data(ctx, object), entry = TlsElement(ctx, tls::kPhysicsProxies, handle, 68);
    // First out of the physics, then let go of them
    const uint32_t things = result = Load32(entry + 4);
    if (things != 0)
    {
        Call(ctx, base, geometry_remove, things);
        result = Call(ctx, base, havok_reference_remove, Load32(entry + 4));  // one less uses them
        Store32(entry + 4, 0);
    }
    // The bit says that there are such things: take it away together with the entry
    if (True(giveBack))
    {
        Store32(data + 172, Load32(data + 172) & ~kHasHanging);
        return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kPhysicsProxies), handle);
    }
    return result;
})

// The end of the bodies that an object has in the physics simulation.
//   In:  r3 the bodies: +4 bits (8 they are in the world), +116 their joints (12 bytes each) and +124 how many have room, +128 one more thing
//        of the physics library that belongs to them
//   Out: r3 the bodies
// (name unconfirmed)
H3_REPLACE_INT(82250570, physics_bodies_destroy, {
    const uint32_t bodies = ctx.r3.u32;
    // They are still in the world: take them out first
    if ((Load32(bodies + 4) & 8) != 0)
        Call(ctx, base, body_remove_from_world, bodies);
    Call(ctx, base, physics_delete_all, bodies);
    // This belongs to these bodies alone, so it goes with them
    if (const uint32_t owned = Load32(bodies + 128); owned != 0)
    {
        Call(ctx, base, physics_list_delete, owned);
        Store32(bodies + 128, 0);
    }
    if (const uint32_t room = Load32(bodies + 124); (room & 0x80000000) == 0)  // else the memory belongs to somebody else
        ReleaseMemory(ctx, base, bodies + 116, (room & 0x3FFFFFFF) * 12, 21);
    return bodies;
})
