// Small functions that mostly prepare something and then let another function do the work: drawing states, locks, text, sounds,
// and cleaning up.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/variables_drawing.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cstdint>
#include <optional>

// Functions of the console's own system: locks. One thread at a time may hold one
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);
PPC_EXTERN_FUNC(__imp__RtlInitializeCriticalSectionAndSpinCount);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
PPC_EXTERN_FUNC(__imp__RtlTryEnterCriticalSection);

H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(8208F5E0, online_signin_update);
H3_GAME_FUNCTION(820FC388, object_set_frozen);
H3_GAME_FUNCTION(82103AE8, pool_block_allocate);
H3_GAME_FUNCTION(82142278, resource_holder_try_lock);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(8214B4A0, particle_system_end);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(82151030, text_print_checked);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82167F60, device_set_high_precision_blend_all);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(82168710, device_set_depth_surface);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(8216DCB0, renderer_rechoose_targets);
H3_GAME_FUNCTION(8216E068, device_begin_corners_for_caller);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(821A35D0, sound_fade_out);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BF968, string_list_get_text);
H3_GAME_FUNCTION(821BFA90, unicode_string_list_get_string);
H3_GAME_FUNCTION(821FA1A8, sound_group_play_event);
H3_GAME_FUNCTION(8222D758, cluster_iterator_next_cluster);
H3_GAME_FUNCTION(8222D878, cluster_part_iterator_next);
H3_GAME_FUNCTION(82260548, named_lock_add_to_list);
H3_GAME_FUNCTION(822605B0, named_lock_take);
H3_GAME_FUNCTION(822E0608, pool_free_block_push);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(823282F0, unit_cancel_weapon_pickup);
H3_GAME_FUNCTION(82328738, unit_drop_all_weapons);
H3_GAME_FUNCTION(823A74A0, network_cable_is_in);
H3_GAME_FUNCTION(823A74F8, network_begin);
H3_GAME_FUNCTION(823A7710, network_end);
H3_GAME_FUNCTION(8248BCE8, menu_delete_parts);
H3_GAME_FUNCTION(824E6988, text_widget_describe_drawing);
H3_GAME_FUNCTION(82524338, unit_drop_line);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8259F080, XGetLanguage);
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
H3_GAME_FUNCTION(8259FDE0, DeleteFiber);
H3_GAME_FUNCTION(825A4D88, D3DSurface_GetDesc);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
PPC_EXTERN_FUNC(sub_8260C530);
PPC_EXTERN_FUNC(sub_8260C540);
H3_GAME_FUNCTION(8260C688, get_current_thread_id_wrapper);

namespace
{
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kThreadWaits = 0x827CE574;  // the number of the value that notes what a thread waits for
    constexpr uint32_t kLockList = 0x827CE570;     // the first of all locks with a name
    constexpr uint32_t kLockListLock = 0x827CE578;

    // Which language does the console use? Asks only once
    uint32_t Language(PPCContext& ctx, uint8_t* base)
    {
        uint32_t language = Load32(kConsoleLanguage);
        if (language == kNone)
        {
            Call(ctx, base, XGetLanguage);
            language = Call(ctx, base, language_from_console);
            Store32(kConsoleLanguage, language);
        }
        return language;
    }

    // Holds the one lock with the number 37 for as long as the thread doesn't have it yet. +0 of `holds` says whether this one
    // took it, so that only that one gives it back
    void TakeLock37(PPCContext& ctx, uint8_t* base, uint32_t holds)
    {
        constexpr uint32_t kHeldLock = 244;
        if (TlsSlot(ctx, tls::kFontCache) != 0)
            return;
        Call(ctx, base, lock_take, 37u);
        Store8(holds, 1);
        Store32(Load32(ctx.r13.u32) + kHeldLock, kLettersInPicture);
    }

    // The end of an object of the network code: bit 0 of `how` also gives its memory back
    uint32_t DestroyMessage(PPCContext& ctx, uint8_t* base, uint32_t message, uint32_t how, uint32_t kind)
    {
        Store32(message, 0x82014854);  // its functions are now those of the simplest kind
        ReleaseSelf(ctx, base, message, how, kind);
        return message;
    }
}

// Begins a new list of commands for the graphics chip.
//   In:  r3 device: +10908 where the list is, +10928 where the current one begins
//   Out: r3 where the list was before
// (name unconfirmed)
H3_REPLACE_INT(8214DE98, device_begin_command_list, {
    const uint32_t device = ctx.r3.u32, list = Load32(device + 10908);
    // The new list begins where the old one ends
    Store32(device + 10928, list);
    Call(ctx, base, device_begin_command_part, device);
    return list;
})

// Goes to the next part of a list and begins to read it; after the last one it begins again.
//   In:  r3 state: +24 what is read (+56 its parts, 16 bytes each), +28 how many parts, +32 which one is next, +36 the current one,
//        +552 where it ends
//   Out: r3 is what the called function answers
// (name unconfirmed)
H3_REPLACE_INT(8222D830, part_reader_next, {
    const uint32_t state = ctx.r3.u32, next = Load32(state + 32);
    // That was the last part: the next call begins at the front again
    if (next >= Load32(state + 28))
    {
        Store32(state + 32, 0);
        return Call(ctx, base, cluster_iterator_next_cluster, state);
    }
    // Note which part it is and where it ends, then begin to read it
    const uint32_t part = Load32(Load32(state + 24) + 56) + next * 16;
    Store32(state + 36, part);
    const uint32_t end = Load32(part + 4);
    Store32(state + 32, next + 1);
    Store32(state + 552, end);
    return Call(ctx, base, cluster_part_iterator_next, state);
})

// Puts numbers and words into a text, as printf does.
//   In:  r3 to r5 are passed on; r6 and all others are what goes into the text
//   Out: r3 is what the called function answers
// (name unconfirmed)
H3_REPLACE_INT(82150FE8, text_print_list, {
    // The values that go into the text come one after the other, first in registers, then on the stack. Put them all in a
    // row in memory, so that the called function can walk through them
    const uint32_t list = StoreArgumentList(ctx, 3);
    return Call(ctx, base, text_print_checked, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, 0u, list);
})

// Hands corners to the graphics chip that are drawn at once, without a list of their own in memory.
//   In:  r3 device; r4 which shape; r5 how many corners; r6 the corners; r7 how many bytes each has
//   Out: r3 where they were put, or 0
// (name unconfirmed)
H3_REPLACE_INT(8216E020, device_draw_corners_now, {
    const uint32_t device = ctx.r3.u32, count = ctx.r5.u32, corners = ctx.r6.u32, size = ctx.r7.u32;
    // Room in the list of commands
    const uint32_t room = Call(ctx, base, device_begin_corners_for_caller, device, ctx.r4.u32, count, size);
    // The list of commands is full: nothing is drawn
    if (room == 0)
        return 0;
    // The corners go right behind the command that draws them
    Call(ctx, base, memory_copy, room, corners, count * size);
    // This is how far the list of commands is filled now
    Store32(device + 48, Load32(device + 13428));
    return room;
})

// Gives an entry back to the list of free ones, with its three values moved to where a free one has them.
//   In:  r3 entry {three values, the second is the free entry's address}, or 0
//   Out: r3 is what the list answers, or the entry
// (name unconfirmed)
H3_REPLACE_INT(82139528, entry_return_to_free_list, {
    const uint32_t entry = ctx.r3.u32;
    // Nothing to give back
    if (entry == 0)
        return 0;
    const uint32_t free = Load32(entry + 4);
    if (free == 0)
        return entry;  // the original stops the game here, if somebody looks for mistakes
    // Move the three values over, then put the entry at the front of the list of free ones
    Copy(free + 4, entry, 12);
    return Call(ctx, base, InterlockedPushEntrySList, kSoundsSent, free);
})

// Chooses how the graphics chip reads a texture at its edges, if that is another way than now.
//   In:  r3 which texture; r4 the way
//   Out: r3 the texture, or what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82167CC8, texture_set_edge_mode, {
    const uint32_t texture = ctx.r3.u32, mode = ctx.r4.u32, noted = kSamplerSettings + texture * 4;
    // The chip already does it like that. Every command that isn't needed is time saved
    if (Load32(noted) == mode)
        return texture;
    // There are only notes for 26 textures
    if (texture < 26)
        Store32(noted, mode);
    // Three bits are all that the chip has for it
    if (mode > 7)
        return texture;
    // The same way to the side and up
    return Call(ctx, base, texture_set_filter_mode, Load32(kDevice), texture, mode, mode);
})

// Fills in what a part of the menu hands down to those in it, and one value more.
//   In:  r3 the part: +288 the value; r4 where to put it: +4 bits, +48 the value; r5 is passed on
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82492410, widget_get_draw_state, {
    const uint32_t widget = ctx.r3.u32, state = ctx.r4.u32;
    // First what is the same for every part of the menu
    const uint32_t result = Call(ctx, base, text_widget_describe_drawing, widget, state, ctx.r5.u32);
    // Then our one value, and the bit that says that it counts
    Store32(state + 4, Load32(state + 4) | 1);
    Store32(state + 48, Load32(widget + 288));
    return result;
})

// Prepares a lock with a name: only one thread at a time may hold it.
//   In:  r3 lock: +12 the console's own lock, +40 who holds it; r4 name
//   Out: r3 the lock
// (name unconfirmed)
H3_REPLACE_INT(820D1320, named_lock_initialize, {
    const uint32_t lock = ctx.r3.u32, name = ctx.r4.u32;
    // Put it on the list of all locks, under its name
    Call(ctx, base, named_lock_add_to_list, lock, name);
    // The console's own lock does the real work
    Call(ctx, base, __imp__RtlInitializeCriticalSectionAndSpinCount, lock + 12, name);
    // Nobody holds it
    Store64(lock + 40, ~0ull);
    return lock;
})

// Tells the shaders in one yes or no whether something is switched off.
//   In:  r3 switched on
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82178860, shader_set_first_switch, {
    const uint32_t on = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = frame.Address(0);
    // Our own note says "on", the shaders ask for "off": turn it around for them
    const uint32_t device = Load32(kDevice);
    Store8(kDrawsDepthFirst, on);
    Store32(value, (on & 0xFF) == 0 ? 1 : 0);
    return Call(ctx, base, device_set_bool_constants, device, 0u, value, 1u);
})

// Looks up a text in the console's language.
//   In:  r3 list of texts; r4 which one; r5 is passed on
//   Out: r3 is what the called function answers
// (name unconfirmed)
H3_REPLACE_INT(821BF918, text_list_find, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, more = ctx.r5.u32;
    return Call(ctx, base, string_list_get_text, list, name, Language(ctx, base), more);
})

// The same in another form.
//   In:  r3 list of texts; r4 which one; r5 is passed on
//   Out: r3 is what the called function answers
// (name unconfirmed)
H3_REPLACE_INT(821BFA40, text_list_read, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, more = ctx.r5.u32;
    return Call(ctx, base, unicode_string_list_get_string, list, name, Language(ctx, base), more);
})

// Takes the lock with the number 37, if this thread doesn't have it already.
//   In:  r3 where to note whether it was taken here (a byte)
//   Out: r3 the same
// (name unconfirmed)
H3_REPLACE_INT(8218E8C0, lock_37_take, {
    const uint32_t holds = ctx.r3.u32;
    // Not taken here, until it really is
    Store8(holds, 0);
    TakeLock37(ctx, base, holds);
    return holds;
})

// The same (lock 37 is the lock of the fonts), for a holder that has functions of its own too: when it goes away, it gives the lock back.
//   In:  r3 {+0 the address of its functions, +4 whether it was taken here}
//   Out: r3 the same
// (name unconfirmed)
H3_REPLACE_INT(82189960, font_lock_holder_create, {
    const uint32_t holder = ctx.r3.u32;
    // The address of its functions; the last one of them gives the lock back
    Store32(holder, 0x820010B0);
    // Not taken here, until it really is
    Store8(holder + 4, 0);
    TakeLock37(ctx, base, holder + 4);
    return holder;
})

// Takes a piece of memory from a store that several threads use.
//   In:  r3 the store; r4 how much; r5 is passed on
//   Out: r3 the memory, or 0
// (name unconfirmed)
H3_REPLACE_INT(822E0558, memory_store_take_locked, {
    const uint32_t store = ctx.r3.u32, size = ctx.r4.u32, lock = store + 0x384D50;
    // Only one thread at a time may take or give back
    Call(ctx, base, named_lock_take, lock);
    const uint32_t memory = Call(ctx, base, pool_block_allocate, store, size);
    // Note first that nobody holds the lock, then let the next thread have it: the other way around, that thread's own
    // note could be overwritten
    Store64(lock + 40, ~0ull);  // nobody holds it
    Call(ctx, base, __imp__RtlLeaveCriticalSection, lock + 12);
    return memory;
})

// Gives a piece of memory back to such a store.
//   In:  r3 the store; r4 the memory; r5 how much; r6 is passed on
//   Out: r3 is what the lock leaves
// (name unconfirmed)
H3_REPLACE_INT(822E05B0, memory_store_give_back, {
    const uint32_t store = ctx.r3.u32, memory = ctx.r4.u32, size = ctx.r5.u32, lock = store + 0x384D50;
    // Only one thread at a time may take or give back
    Call(ctx, base, named_lock_take, lock);
    Call(ctx, base, pool_free_block_push, store, memory, size);
    // In this order for the same reason as above
    Store64(lock + 40, ~0ull);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, lock + 12);
})

// Gives back the memory that something holds, and forgets it.
//   In:  r3 {+8 the memory, +12 what belongs to it}
//   Out: r3 = 0, or what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82317420, fiber_holder_release, {
    const uint32_t holder = ctx.r3.u32, memory = Load32(holder + 8);
    uint32_t result = memory;
    // Forget the address as soon as the memory is gone, so that it can't be given back twice
    if (memory != 0)
    {
        result = Call(ctx, base, DeleteFiber, memory);
        Store32(holder + 8, 0);
    }
    if (Load32(holder + 12) != 0)
        Store32(holder + 12, 0);
    return result;
})

// Prepares the chip for pictures that lie flat on the screen.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8217EC80, device_begin_flat_drawing, {
    // Say for both places that something has changed, or the choice below would be skipped
    Call(ctx, base, depth_target_choose, surfaces::kDepthStencil);
    Store8(kTargetsAreSplit, 1);
    Call(ctx, base, render_target_choose, 0u, surfaces::kAccumLDR);
    Store8(kTargetsAreSplit, 1);
    Call(ctx, base, render_target_choose, 1u, surfaces::kAccumHDR);
    Call(ctx, base, renderer_rechoose_targets);
    return Call(ctx, base, device_set_high_precision_blend_all);
})

// The end of a network message of the kind 41.
//   In:  r3 message; r4 bit 0: give its memory back too
//   Out: r3 the message
// (name unconfirmed)
H3_REPLACE_INT(822518F8, message_41_destroy, { return DestroyMessage(ctx, base, ctx.r3.u32, ctx.r4.u32, 41); })

// The end of a network message of the kind 22.
//   In:  r3 message; r4 bit 0: give its memory back too
//   Out: r3 the message
// (name unconfirmed)
H3_REPLACE_INT(82260B00, message_22_destroy, { return DestroyMessage(ctx, base, ctx.r3.u32, ctx.r4.u32, 22); })

// Gets an item ready to be held in a character's hand: it is seen, and moves along. The opposite of item_put_away.
//   In:  r3 item {+353 0 on its own, 1 in a hand, 2 put away}
//   Out: r3 is what the last function leaves
// (name after what it does)
H3_REPLACE_INT(8235CE28, item_take_in_hand, {
    const uint32_t object = ctx.r3.u32;
    // 1 = in a hand. Let it move again, and show it
    Store8(Data(ctx, object) + 353, 1);
    Call(ctx, base, object_set_frozen, object, 0u);
    return Call(ctx, base, object_set_hidden, object, 0u);
})

// Chooses the picture that is drawn into, and notes whether it is of one certain form.
//   In:  r3 picture
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(824504F8, device_set_depth_target, {
    const uint32_t picture = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t description = frame.Address(0);  // its first word is the form: how each dot is stored
    // Ask the picture how it is made
    Call(ctx, base, D3DSurface_GetDesc, picture, description);
    // Shaders have to read this one form differently, so note whether it is that
    Store8(kDepthIsReversed, Load32(description) == 0x1A220197 ? 1 : 0);
    return Call(ctx, base, device_set_depth_surface, Load32(kDevice), picture);
})

// Switches off a test that hides what lies behind something else, if it is on.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8245BF50, device_end_hidden_test, {
    // Only when it is on
    if (Load32(kBlendWay) != 0)
    {
        Store32(kBlendWay, 0);
        Call(ctx, base, device_set_blend_enable, Load32(kDevice), 0u);
    }
    // The rest is done in any case
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 2u);
    return Call(ctx, base, rasterizer_set_depth_mode, 0u);
})

// Stops a sound of the display on a player's screen.
//   In:  r3 which player; r4 which of the display's parts
//   Out: r3 = -1, or what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82474C00, hud_part_stop_sound, {
    // Each player has a block of 9,264 bytes for the display, with the parts one after the other in it
    const uint32_t part = TlsSlot(ctx, tls::kFirstPersonWeapons) + ctx.r3.u32 * 9264 + ctx.r4.u32 * 4540 + 48;
    uint32_t result = Load32(part + 4524);
    // Stop it, and forget both numbers that belong to it
    if (result != kNone)
    {
        result = Call(ctx, base, sound_fade_out, result);
        Store32(part + 4524, kNone);
        Store32(part + 4528, kNone);
    }
    return result;
})

// A unit is deleted: takes everything out of its hands, and drops its weapons.
//   In:  r3 unit
//   Out: r3 is what the last function leaves
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(820D8120, unit_delete, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    Store8(data + 606, 0xFF);  // the next one in each hand
    Store8(data + 607, 0xFF);
    Store8(data + 602, 0xFF);  // the one now
    Store8(data + 603, 0xFF);
    // Now drop the weapons themselves, and stop picking one up if it was just doing that
    Call(ctx, base, unit_drop_all_weapons, object);
    return Call(ctx, base, unit_cancel_weapon_pickup, object);
})

// Makes sure that a file's data is there, for what this thread does now.
//   In:  r3 {+8 which, +12 the data, +20 which thread}
//   Out: r3 the data, or 0
// (name unconfirmed)
H3_REPLACE_INT(82142210, resource_holder_get_data, {
    const uint32_t holder = ctx.r3.u32;
    // It isn't loaded (yet)
    if (!True(Call(ctx, base, resource_holder_try_lock, Load32(holder + 8))))
        return 0;
    const uint32_t data = Load32(holder + 12);
    // Note who uses it, so that it isn't thrown out of memory now
    Store32(holder + 20, TlsSlot(ctx, tls::kThreadIndex));
    return data;
})

// Ends a group of sounds: marks that, stops them, and marks that this is done.
//   In:  r3 the group, 20 bytes each: +4 bits
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821FA140, sound_group_end, {
    const uint32_t group = ctx.r3.u32, bits = Element(Load32(kPendingSounds), group, 20) + 4;
    // First the marks that it ends, because stopping the sounds asks for them
    Store16(bits, Load16(bits) | 0x18);
    const uint32_t result = Call(ctx, base, sound_group_play_event, group, 2u);
    // Read the bits again: stopping the sounds may have changed them
    Store16(bits, Load16(bits) | 1);
    return result;
})

// Gives a lock its name and puts it at the front of the list of all locks.
//   In:  r3 lock {+0 name, +4 the one before it, +8 the one after it}; r4 name
//   Out: r3 the lock
// (name unconfirmed)
H3_REPLACE_INT(82260548, named_lock_add_to_list, {
    const uint32_t lock = ctx.r3.u32, name = ctx.r4.u32;
    Call(ctx, base, sub_8260C530, kLockListLock);  // the list has a lock itself
    // In front of the first one: nothing before it, and the old first one behind it
    Store32(lock, name);
    const uint32_t first = Load32(kLockList);
    Store32(lock + 4, 0);
    Store32(lock + 8, first);
    // The old first one has to know that something is in front of it now
    if (first != 0)
        Store32(first + 4, lock);
    Store32(kLockList, lock);
    Call(ctx, base, sub_8260C540, kLockListLock, 1u);
    return lock;
})

// Takes a lock with a name, and waits for it if another thread holds it.
//   In:  r3 lock: +12 the console's own lock, +40 which thread holds it
//   Out: r3 this thread
// (name unconfirmed)
H3_REPLACE_INT(822605B0, named_lock_take, {
    const uint32_t lock = ctx.r3.u32, inner = lock + 12;
    // Try it first: mostly the lock is free, and then this is all
    if (Call(ctx, base, __imp__RtlTryEnterCriticalSection, inner) == 0)
    {
        Call(ctx, base, __imp__KeTlsGetValue, Load32(kThreadWaits));  // nobody uses the answer
        Call(ctx, base, __imp__RtlEnterCriticalSection, inner);
    }
    const uint32_t thread = Call(ctx, base, get_current_thread_id_wrapper);
    // Note who has it
    Store64(lock + 40, thread);
    return thread;
})

// Lets go of what an object holds on to.
//   In:  r3 object: +1022 of its data says where the part for that is: +14 whether it holds on, +20 what
//   Out: r3 is what the called function leaves, or the object
// (name unconfirmed)
H3_REPLACE_INT(823531B0, object_let_go, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), part = data + uint32_t(Short(data + 1022));
    // Is there anything to let go of?
    const uint32_t held = Load32(part + 20);
    const uint32_t result = held == kNone ? object : Call(ctx, base, unit_drop_line, object, held);
    // Whatever it was, it doesn't hold on any more
    Store8(part + 14, 0);
    return result;
})

// The end of a part of the menu.
//   In:  r3 the part; r4 bit 0: give its memory back too
//   Out: r3 the part
// (name unconfirmed)
H3_REPLACE_INT(824A8838, widget_destroy, {
    const uint32_t widget = ctx.r3.u32, how = ctx.r4.u32;
    Store32(widget, 0x8204E940);  // its functions are now those of the simplest kind
    // End what every part of the menu has
    Call(ctx, base, menu_delete_parts, widget);
    // Parts of the menu get their memory from the system's store, so it goes back there
    if ((how & 1) != 0)
        Call(ctx, base, RtlFreeHeap, Call(ctx, base, library_global_get), 0u, widget);
    return widget;
})

// Puts numbers and words into a text of at most 255 letters, as printf does.
//   In:  r3 where to put it, 256 bytes; r4 the text with places for them; r5 and all others are what goes there
//   Out: r3 the text
// (name unconfirmed)
H3_REPLACE_INT(82082308, text_print_256, {
    const uint32_t text = ctx.r3.u32, form = ctx.r4.u32, list = StoreArgumentList(ctx, 2);
    // 255 letters at most, so that one place is left for the end of the text
    Call(ctx, base, text_format_values, text, 255u, form, list);
    Store8(text + 255, 0);  // the end, also if it was too long
    return text;
})

// Shows or takes away the picture of the loading screen when that has changed.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8208F578, loading_picture_update, {
    uint32_t result = ctx.r3.u32;
    // It isn't used now
    if (Load8(kNetworkCanBeUsed) == 0)
        return result;
    // Should it be there? Only do something when that isn't the same as before
    const uint32_t show = Call(ctx, base, network_cable_is_in);
    if (Load8(kNetworkCanBeUsed + 2) != (show & 0xFF))
    {
        Store8(kNetworkCanBeUsed + 2, show);
        if (True(show))
            Call(ctx, base, network_begin);
        else
            Call(ctx, base, network_end);
    }
    // Let it move on
    return Call(ctx, base, online_signin_update);
})

// Ends everything that a particle system makes, at each of its places, one after the other.
//   In:  r3 the particle system: +64 its first place, +68 the last one
//   Out: r3 is what the last function leaves, or the particle system
// (name unconfirmed)
H3_REPLACE_INT(8214B438, particle_system_end_places, {
    const uint32_t system = ctx.r3.u32;
    uint32_t place = Load32(system + 64), result = system;
    // Empty the system's list first: ending a place must not find it there again
    Store32(system + 64, kNone);
    Store32(system + 68, kNone);
    while (place != kNone)
    {
        // Read which one is next before this one is gone
        const uint32_t next = Load32(TlsElement(ctx, tls::kParticleLocations, place, 96) + 16);
        result = Call(ctx, base, particle_system_end, place);
        place = next;
    }
    return result;
})
