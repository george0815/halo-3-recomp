// Small functions that mostly prepare something and then let another function do the work: text, network messages, objects that
// let go of what they hold, and lists.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_objects.h"

#include <cstdint>
#include <optional>

// Functions of the console's own system
PPC_EXTERN_FUNC(__imp__RtlInitializeCriticalSectionAndSpinCount);
PPC_EXTERN_FUNC(__imp__XGetVideoMode);

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209D590, collision_test_between);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820B47C8, prop_is_attached);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(82103460, resources_make_room);
H3_GAME_FUNCTION(82107328, queue_is_full);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82116558, matrix4x3_from_angles);
H3_GAME_FUNCTION(8211FC98, unit_set_emotion);
H3_GAME_FUNCTION(82146870, effect_get_location_progress);
H3_GAME_FUNCTION(8214B810, effect_lights_update_places);
H3_GAME_FUNCTION(8214C918, drawing_table_find_entry);
H3_GAME_FUNCTION(8214CAA8, device_set_render_target_entrance);
H3_GAME_FUNCTION(82153280, player_find_watched_object);
H3_GAME_FUNCTION(82153AC8, view_update_lights);
H3_GAME_FUNCTION(82167A60, device_set_texture);
H3_GAME_FUNCTION(82187780, crt_wide_print);
H3_GAME_FUNCTION(82189498, text_drawer_prepare);
H3_GAME_FUNCTION(821AAF98, string_length_256);
H3_GAME_FUNCTION(821BB9C8, objects_create_physics_bodies);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(822014C0, state_widget_create);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(822058B8, camera_get_collision_bits);
H3_GAME_FUNCTION(82235F80, effect_get_location_matrix);
H3_GAME_FUNCTION(822494B0, impact_lose_contact);
H3_GAME_FUNCTION(8224DAC0, script_arguments_evaluate);
H3_GAME_FUNCTION(82250570, physics_bodies_destroy);
H3_GAME_FUNCTION(82251BE0, body_remove_from_world);
H3_GAME_FUNCTION(82260548, named_lock_add_to_list);
H3_GAME_FUNCTION(822B1610, character_movement_set_way);
H3_GAME_FUNCTION(822B4EE8, particle_systems_delete);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(82321420, shared_list_add_8);
H3_GAME_FUNCTION(8235D0A8, item_set_size_for_holder);
H3_GAME_FUNCTION(824FA568, players_find_in_combat);
H3_GAME_FUNCTION(8252CF50, actor_begin_charge);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825F1758, XGSetVertexBufferHeader);
PPC_EXTERN_FUNC(sub_825F17F0);
H3_GAME_FUNCTION(825F2468, XGOffsetResourceAddress);
PPC_EXTERN_FUNC(sub_8260C448);
H3_GAME_FUNCTION(82620618, havok_shape_dispose);
H3_GAME_FUNCTION(8263AC60, havok_reference_remove);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    using h3::native::Call;
    using h3::native::Whole;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::TlsSlot;
}

// Takes all 26 textures away from the graphics chip, and forgets which ones were chosen.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8217F118, textures_clear_all, {
    // The chip has 26 places for textures; empty them one after the other
    uint32_t result = 0;
    for (uint32_t i = 0; i < 26; ++i)
    {
        // The last value says which texture changes: one bit for each, from the top
        result = Call(ctx, base, device_set_texture, Load32(kDevice), i, 0u, 0x80000000u >> i);
        // Our own note of what is in that place has to agree with the chip
        Store32(kChosenPictures + i * 4, kNone);
    }
    return result;
})

// Prepares the description of a list of corners' numbers for the graphics chip.
//   In:  r3 {+0 what is wanted: {+0, +4, +6 three numbers, +8 how large, +20 where the data is}, +4 where to put it}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82287210, index_buffer_describe, {
    const uint32_t request = ctx.r3.u32, out = Load32(request + 4), wanted = Load32(request), header = out + 8;
    const uint32_t memory = Load32(wanted + 20);
    // First the chip's own description (the header): how large it is and what it is for
    Call(ctx, base, XGSetVertexBufferHeader, Load32(wanted + 8), 4u, 0u, 0u, header);
    // Then where the numbers really are
    Call(ctx, base, XGOffsetResourceAddress, header, memory);
    // Our own note in front of the header: how many there are, and two more numbers the game asks for later
    const uint32_t second = Load16(wanted + 6), first = Load16(wanted + 4), count = Load32(wanted);
    Store32(out + 4, header);
    Store8(out + 1, second);
    Store8(out, first);
    Store16(out + 2, count);
    return 1;
})

// The same for a list that says in which order the corners are used, two bytes for each.
//   In:  r3 {+0 what is wanted: {+0 a number, +4 how large, +16 where the data is}, +4 where to put it}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82287278, vertex_order_describe, {
    const uint32_t request = ctx.r3.u32, wanted = Load32(request), out = Load32(request + 4), header = out + 8;
    const uint32_t bytes = Load32(wanted + 4), memory = Load32(wanted + 16);
    // The chip's own description, and where the data is
    Call(ctx, base, sub_825F17F0, bytes, 4u, 1u, 0u, 0u, header);
    Call(ctx, base, XGOffsetResourceAddress, header, memory);
    // Our own note in front of it
    const uint32_t kind = Load32(wanted);
    Store32(out + 4, header);
    Store8(out, kind);
    // Each one takes two bytes, so there are half as many as bytes
    Store16(out + 2, bytes >> 1);
    return 1;
})

// Deletes an entry of a table together with what it owns.
//   In:  r3 the entry, 48 bytes each: +24 what it owns
//   Out: r3 is what the last function leaves, or the entry
// (name unconfirmed)
H3_REPLACE_INT(822B4948, owner_entry_delete, {
    const uint32_t handle = ctx.r3.u32;
    if (handle == kNone)
        return handle;
    // Forget what it owns first, so that nobody finds it through this entry while it is being deleted
    const uint32_t entry = TlsElement(ctx, tls::kContrailSystems, handle, 48), owned = Load32(entry + 24);
    Store32(entry + 24, kNone);
    if (owned != kNone)
        Call(ctx, base, particle_systems_delete, owned);
    // Now the entry itself can go
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kContrailSystems), handle);
})

// Lets an AI character's face show a feeling, and notes how long.
//   In:  r3 character; r4 which feeling, 0 to 8; r5 how long
//   Out: r3 is what the called function leaves, or the character
// (name unconfirmed)
H3_REPLACE_INT(82521138, actor_show_feeling, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), time = ctx.r5.u32;
    const int32_t feeling = int16_t(ctx.r4.u32);
    // There are only nine feelings
    if (feeling < 0 || feeling >= 9)
        return handle;
    // Two numbers for the face: 1.0 and 0.5 (probably how strong, and how fast it changes)
    ctx.f1.f64 = Real(kOne);
    ctx.f2.f64 = Real(kHalf);
    // The face belongs to the character's body (+20), not to the part that thinks
    const uint32_t result = Call(ctx, base, unit_set_emotion, Load32(actor + 20), uint32_t(feeling));
    Store16(actor + 2310, time);
    return result;
})

// Chooses which of the renderer's pictures is drawn into from now on. One can draw into four at once.
//   In:  r3 which of the four; r4 the picture (surfaces::), 0 = none
//   Out: r3 is what the called function leaves
// (name after what it does)
H3_REPLACE_INT(8214C8A8, render_target_choose, {
    const uint32_t place = ctx.r3.u32, surface = ctx.r4.u32;
    // Note the choice, so that others can ask for it
    Store32(kColorTargets + place * 4, surface);
    // Find the picture (this makes it when it is needed for the first time), then tell the chip
    const uint32_t made = Call(ctx, base, drawing_table_find_entry, kDrawTargets + surface * 80, surface);
    return Call(ctx, base, device_set_render_target_entrance, Load32(kDevice), place, Load32(made));
})

// Puts numbers and words into a text of at most 255 wide letters (2 bytes each), as printf does.
//   In:  r3 where to put it, 512 bytes; r4 the text with places for them; r5 and all others are what goes there
//   Out: r3 the text
// (name unconfirmed)
H3_REPLACE_INT(82187710, wide_text_print_256, {
    const uint32_t text = ctx.r3.u32, form = ctx.r4.u32, list = StoreArgumentList(ctx, 2);
    // 255 letters at most, so that one place is left for the end of the text
    Call(ctx, base, crt_wide_print, text, 255u, kNone, form, list);
    Store16(text + 510, 0);  // the end, also if it was too long
    return text;
})

// Prepares a part of the menu that has three states.
//   In:  r3 the part; r4 is passed on
//   Out: r3 the part
// (name unconfirmed)
H3_REPLACE_INT(82293AA0, three_state_widget_create, {
    const uint32_t widget = ctx.r3.u32;
    // It is a usual part of the menu first; what is special about it comes after that
    Call(ctx, base, state_widget_create, widget, ctx.r4.u32);
    ctx.f1.f64 = Real(kZero);
    Store32(widget, 0x82040E30);  // the address of its functions
    Call(ctx, base, director_set_camera, widget, 3u, 0u, 0u);  // the third is the place of the float above
    // It begins in the first of its three states, and nothing is moving yet
    Store8(widget + 340, 0);
    Store32(widget + 336, 0);
    Store32(widget + 332, 3);
    Store8(widget + 341, 0);
    return widget;
})

// Begins a leap at the enemy, and notes how the actor saw it then.
//   In:  r3 actor; r4 the behavior's state {+70 how it was seen}
//   Out: r3 = whether it can
// (name from the game's own list of behaviors: "melee_leaping_charge")
H3_REPLACE_INT(8252E200, behavior_melee_leaping_charge_begin, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), out = ctx.r4.u32;
    // Nothing to do about it? Then there is nothing to note either
    if (!True(Call(ctx, base, actor_begin_charge, handle, out, 1u)))
        return 0;
    // Remember it, because the character may lose sight of the target while it is still busy with this
    Store8(out + 70, Call(ctx, base, prop_is_attached, Load32(actor + 1196)));
    return 1;
})

// Puts numbers and words at the end of a text of at most 255 letters.
//   In:  r3 the text, 256 bytes; r4 the text with places for them; r5 and all others are what goes there
//   Out: r3 the text
// (name unconfirmed)
H3_REPLACE_INT(82094A58, text_print_more_256, {
    const uint32_t text = ctx.r3.u32, form = ctx.r4.u32, list = StoreArgumentList(ctx, 2);
    // Where does the text end now, and how much room is left behind it?
    const uint32_t length = Call(ctx, base, string_length_256, text);
    const uint32_t end = text + length, room = 256 - length;
    // One place less, for the 0 that ends every text
    Call(ctx, base, text_format_values, end, room - 1, form, list);
    Store8(end + room - 1, 0);
    return text;
})

// The end of an object that shares what it holds with others.
//   In:  r3 object; r4 bit 0: give its memory back too
//   Out: r3 the object
// (name unconfirmed)
H3_REPLACE_INT(821C01C8, shared_holder_destroy, {
    const uint32_t object = ctx.r3.u32, how = ctx.r4.u32;
    // While an object ends, its functions are those of the simpler kind that it is built on
    Store32(object, 0x8200139C);
    // Let go of what it shares. The last one to do so really deletes it
    Call(ctx, base, havok_shape_dispose, object);
    ReleaseSelf(ctx, base, object, how, 37);
    return object;
})

// Prepares a store of memory that several threads use.
//   In:  r3 the store; r4 where its memory is; r5 how much, in whole words
//   Out: r3 the store
// (name unconfirmed)
H3_REPLACE_INT(822DFC60, shared_store_create, {
    const uint32_t store = ctx.r3.u32, memory = ctx.r4.u32, size = ctx.r5.u32, lock = store + 2624;
    constexpr uint32_t kSpins = 4000;  // how often a thread tries again before it goes to sleep; also the lock's name here
    // It is a usual store of memory first
    Call(ctx, base, sub_8260C448, store);
    // Where its memory is and how much; nothing of it is used yet
    Store32(store + 2608, memory);
    Store32(store + 2616, 0);
    Store32(store, 0x82002110);  // the address of its functions
    Store32(store + 2612, size & 0x0FFFFFFC);  // whole words; below 256 MB
    Store32(store + 2620, 0);
    // Threads must take turns, so it gets a lock
    Call(ctx, base, named_lock_add_to_list, lock, kSpins);
    Call(ctx, base, __imp__RtlInitializeCriticalSectionAndSpinCount, lock + 12, kSpins);
    Store64(lock + 40, ~0ull);  // nobody holds it
    return store;
})

// Tells how large the picture on the television is. Asks the console only once.
//   In:  nothing
//   Out: r3 the console's description, 48 bytes
// (name unconfirmed)
H3_REPLACE_INT(824470D0, video_mode_get, {
    // The answer can't change while the game runs, so the first one is kept
    if (Load8(kMustAskVideoMode) == 0)
        return kVideoMode;
    // The console only fills in what it knows: begin with zeros
    Call(ctx, base, large_memset, kVideoMode, 0u, 48u);
    Call(ctx, base, __imp__XGetVideoMode, kVideoMode);
    Store8(kMustAskVideoMode, 0);
    return kVideoMode;
})

// Makes another of the lists for drawing the current one.
//   In:  r3 which one; r4 how it is used
//   Out: r3 is what the second function leaves
// (name unconfirmed)
H3_REPLACE_INT(82153208, draw_list_make_current, {
    constexpr uint32_t kCurrent = 0x828C48D4, kSaved = 0x828C48C4;           // which one, and what each one had
    const uint32_t list = ctx.r3.u32;
    // Finish the list that is current now, then get the new one ready
    Call(ctx, base, player_find_watched_object, ctx.r4.u32);
    const uint32_t result = Call(ctx, base, view_update_lights, list);
    // Put away what belongs to the old list, and take out what the new one had when it was used last
    const uint32_t before = Load32(kCurrent), data = Load32(kDrawListData);
    Store32(kCurrent, list);
    Store32(kDrawListData, 0);
    Store32(kSaved + before * 4, data);
    Store32(kDrawListBits, Load32(kSaved + list * 4));
    return result;
})

// Prepares a helper that writes texts on the screen, or only finds out how much room they need.
//   In:  r3 the writer {+8 which letters, +12 how high they are, +104 the part of the screen, +256 where the room goes, +260 a
//        size,
//        +264 four numbers for a color}
//   Out: r3 the writer
// (name unconfirmed)
H3_REPLACE_INT(82189420, text_writer_create, {
    const uint32_t writer = ctx.r3.u32;
    // What every writer has comes first
    Call(ctx, base, text_drawer_prepare, writer);
    // Its usual size and color, until somebody chooses others
    const double one = Real(kOne), zero = Real(kZero), rate = Real(0x820336F0);
    Store32(writer + 256, 0);
    Store32(writer, 0x82001218);  // the address of its functions
    StoreFloat(writer + 260, one);
    StoreFloat(writer + 64, one);
    StoreFloat(writer + 264, zero);
    StoreFloat(writer + 272, zero);
    StoreFloat(writer + 268, rate);
    StoreFloat(writer + 276, rate);
    return writer;
})

// How far along a line does it hit something, as a player sees it?
//   In:  r3 player; r4, r5, r6 and r7 the line and what counts; r8 where to put the distance
//   Out: r3 whether it hits something
// (name unconfirmed)
H3_REPLACE_INT(82205618, player_line_distance, {
    const uint32_t player = ctx.r3.u32, from = ctx.r4.u32, to = ctx.r5.u32, what = ctx.r6.u32, except = ctx.r7.u32;
    const uint32_t out = ctx.r8.u32;
    GuestFrame frame(ctx, base, 160);
    const uint32_t hit = frame.Address(0);  // +4 the distance, +32 which material
    // No material yet
    Store16(hit + 32, 0xFFFF);
    // What a player's line can hit: two words of flags in one register
    Call(ctx, base, camera_get_collision_bits, player);
    const Whole flags{ctx.r3.u64};
    if (!True(Call(ctx, base, collision_test_between, flags, from, to, what, except, hit)))
        return 0;
    // The caller only wants to know how far, not what was hit
    StoreFloat(out, Real(hit + 4));
    return 1;
})

// Finds out in which part of the map something is.
//   In:  r3 {.., +32 where to put the part}
//   Out: r3 whether it is in one
// (name unconfirmed)
H3_REPLACE_INT(82236068, thing_find_map_part, {
    const uint32_t thing = ctx.r3.u32, part = thing + 32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t locationMatrix = Call(ctx, base, effect_get_location_matrix, thing, frame.Address(0));  // +40 its position
    // Without a position it can't be anywhere in the map
    if (locationMatrix == 0)
        Store32(part, kNone);
    else
        Call(ctx, base, cluster_reference_from_point, part, locationMatrix + 40);
    // The first byte says which part; -1 means none
    return Byte(part) != -1 ? 1 : 0;
})

// Forgets what was noted about an object: at once if this is the game's main thread, else the main thread does it later.
//   In:  r3 object
//   Out: r3 is what the called function answers, or the object
// (name unconfirmed)
H3_REPLACE_INT(823174D0, object_forget_note, {
    const uint32_t object = ctx.r3.u32;
    // Only the main thread may change the notes
    if (TlsSlot(ctx, tls::kDrawState) != 0)
    {
        Store32(TlsSlot(ctx, tls::kObjectRenderData) + (object & 0xFFFF) * 4, kNone);
        return object;
    }
    GuestFrame frame(ctx, base, 16);
    // Any other thread writes a message, which the main thread reads later
    const uint32_t job = frame.Address(0);  // {object, two numbers}
    Store32(job, object);
    Store16(job + 4, 0);
    Store16(job + 6, 0);
    return Call(ctx, base, shared_list_add_8, TlsSlot(ctx, tls::kObjectMessages), job);
})

// Lets go of everything in a list of shared things, one after the other.
//   In:  r3 list: +8 the things, +12 how many, +20 the current one
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82107350, shared_list_clear, {
    const uint32_t list = ctx.r3.u32, current = list + 20;
    // Always take the next one until there are none left
    uint32_t atEnd;
    while (!True(atEnd = Call(ctx, base, queue_is_full, list)))
    {
        const uint32_t next = Load32(current) + 1, things = Load32(list + 8);
        // Move on before letting go, because that can call back into this list
        Store32(current, next);
        Call(ctx, base, havok_reference_remove, Load32(things + next * 4));
    }
    // Empty, and in front of the first one again
    Store32(current, kNone);
    Store32(list + 12, 0);
    return atEnd;
})

// Turns three angles into the directions "forward" and "up".
//   In:  r3 where to put forward; r4 where to put up; r5 angles {to the side, up, roll}
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8219D2E8, angles_to_forward_and_up, {
    const uint32_t forward = ctx.r3.u32, up = ctx.r4.u32, angles = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t matrix = frame.Address(0);  // {size, forward, left, up, position}
    // Turn the angles into a matrix, which has the two directions in it as its first and third row
    ctx.f3.f64 = Real(angles + 8);
    ctx.f2.f64 = Real(angles + 4);
    ctx.f1.f64 = Real(angles);
    const uint32_t result = Call(ctx, base, matrix4x3_from_angles, matrix);
    // +4 is the first row, +28 the third; the second (left) isn't needed
    Copy(forward, matrix + 4, 12);
    Copy(up, matrix + 28, 12);
    return result;
})

// Puts numbers and words into a text of wide letters (2 bytes each), as printf does.
//   In:  r3 where to put it; r4 how many letters have room; r5 the text with places for them; r6 and all others are what goes
//        there
//   Out: r3 how many letters it has now
// (name unconfirmed)
H3_REPLACE_INT(821AB178, wide_text_print, {
    const uint32_t text = ctx.r3.u32, room = ctx.r4.u32, form = ctx.r5.u32, list = StoreArgumentList(ctx, 3);
    // One letter less than there is room for: the end needs a place, too
    const uint32_t length = Call(ctx, base, crt_wide_print, text, room - 1, kNone, form, list);
    // The end, also if the text was too long
    Store16(text + room * 2 - 2, 0);
    return length;
})

// Makes the bodies of an object and of all that is attached to it anew, while nothing else may change the memory of the physics.
//   In:  r3 object
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821BB950, object_and_attached_create_bodies, {
    const uint32_t object = ctx.r3.u32;
    // Make room for them first
    Call(ctx, base, resources_make_room);
    Call(ctx, base, objects_create_physics_bodies, object, object);
    // Whoever had to wait for this can go on
    if (Load8(kPhysicsMustWait) != 0 && Load8(kPhysicsIsBusy) == 0)
    {
        Store8(kPhysicsIsBusy, 0);
        Store8(kPhysicsMustWait, 0);
    }
    return Call(ctx, base, resources_make_room);
})

// Deletes the bodies that an object has in the physics simulation.
//   In:  r3 object: +160 of its data which bodies
//   Out: r3 is what the last function leaves, or the object
// (name unconfirmed)
H3_REPLACE_INT(821BBC08, object_delete_physics_bodies, {
    // Does it have any at all?
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), bodies = Load32(data + 160);
    if (bodies == kNone)
        return object;
    // First the bodies themselves, then their entry in the table
    Call(ctx, base, physics_bodies_destroy, Element(Load32(kPhysicsBodies), bodies, 144));
    const uint32_t result = Call(ctx, base, datum_delete, Load32(kPhysicsBodies), bodies);
    // The object doesn't know them any more
    Store32(data + 160, kNone);
    return result;
})

// The script function ai_dialogue_enable: AI characters may talk, or have to be quiet.
//   In:  r3 which function of the scripts; r4 the script's thread; r5 = 1 it is called for the first time.
//        The argument is one byte: 1 = they may talk
//   Out: r3 is what the last function leaves, or 0 = the arguments aren't ready
H3_REPLACE_INT(822C4718, script_ai_dialogue_enable, {
    constexpr uint32_t kFunctions = 0x8273E758;  // the table of all script functions: +12 how many arguments, +14 their types
    // Functions are known by their number: find the description
    const uint32_t threadId = ctx.r4.u32, function = Load32(kFunctions + uint32_t(int16_t(ctx.r3.u32)) * 4);
    // Work out the argument
    const uint32_t argument = Call(ctx, base, script_arguments_evaluate, threadId, uint32_t(Load16(function + 12)), function + 14,
        ctx.r5.u32);
    if (argument == 0)
        return 0;
    // Note it with the state of all AI characters
    const uint32_t value = Load8(argument);
    Store8(TlsSlot(ctx, tls::kAiGlobals) + 32, value);
    return Call(ctx, base, hs_thread_return, threadId, 0u);
})

// Changes a character's way of moving to that of the dead (way 3), and lets the unit forget what it did before.
//   In:  r3 the character's handle
//   Out: r3 = 1 if the unit could end what it did, else 0
// (name unconfirmed)
H3_REPLACE_INT(823476E8, unit_begin_dead_movement, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    // From now on the body moves as the dead do
    Call(ctx, base, character_movement_set_way, data + 1216, 3u);
    const uint32_t hasEnded = Call(ctx, base, unit_state_ask_at_28, object);
    // Only if the unit could end what it did: clear two bytes of the way of moving (+20 and +21)
    if (True(hasEnded))
    {
        Store8(data + 1237, 0);
        Store8(data + 1236, 0);
    }
    return hasEnded;
})

// Moves a "light volume" (a beam of light that can be seen in the air) on by some time.
//   In:  r3 the light volume: +4 effect, +8 which, +10 a number, +24 bits, +28 position; f1 how much time
//   Out: r3 = 0 it is over, 1 it has just begun, more: it goes on
// (name unconfirmed)
H3_REPLACE_INT(821467F0, light_volume_system_update_place, {
    const uint32_t part = ctx.r3.u32, bits = part + 24;
    // Move it by that time. With no time nothing moves, but it is still asked how far it is
    if (ctx.f1.f64 > Real(kZero))
        Call(ctx, base, effect_lights_update_places, part);
    // How far is it?
    const uint32_t state =
        Call(ctx, base, effect_get_location_progress, Load32(part + 4), uint32_t(Load8(part + 8)), uint32_t(Load16(part + 10)), part + 28);
    const uint32_t now = Load16(bits);
    // Over: set bits 1 and 2. Just begun: take those two away again. Going on: take away bit 0, "it is new"
    if (state == 0)
        Store16(bits, now | 6);
    else
        Store16(bits, state == 1 ? now & 0xFFF9 : now & 0xFFFE);
    return state;
})

// Empties an entry in the list of objects that are drawn in a frame, before it is filled in (see object_collect_for_drawing).
//   In:  r3 entry {88 bytes; +76 the object, +84 bits: how it is drawn}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(821706B0, draw_entry_clear, {
    const uint32_t entry = ctx.r3.u32;
    // No object, nothing special about it
    Store8(entry + 84, 0);
    Store32(entry + 76, kNone);
    Store32(entry + 80, 0);
    Store32(entry + 72, 0);
    Store16(entry + 64, 0xFFFF);
    // This number is the only one that begins at 1
    Store16(entry + 62, 1);
    Store32(entry, 0);
    Call(ctx, base, memory_fill, entry + 13, 0u, 16u);  // these two set bytes to 0
    Call(ctx, base, memory_fill, entry + 30, 0u, 32u);
    Store32(entry + 4, kNone);
    Store8(entry + 12, 0);
    Store32(entry + 8, kNone);
    // The original also clears the data at +72, if there is one. There is none any more: it was set to 0 above
    return 0;
})

// Gives back the memory of two lists.
//   In:  r3 {+0 list of 68 bytes each, +8 how many, +12 list of bytes, +20 how many, +64 in use}. In both numbers bit 31 says
//        that the memory belongs to somebody else
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82259B00, two_lists_release, {
    const uint32_t lists = ctx.r3.u32;
    uint32_t result = lists;
    // Nobody uses them from now on
    Store32(lists + 64, 0);
    // The lower 30 bits say how much. Memory of somebody else isn't ours to give back
    if (const uint32_t bytes = Load32(lists + 20); (bytes & 0x80000000) == 0)
        result = ReleaseMemory(ctx, base, lists + 12, bytes & 0x3FFFFFFF, 21);
    // The same for the other list, with 68 bytes for each entry
    if (const uint32_t count = Load32(lists + 8); (count & 0x80000000) == 0)
        return ReleaseMemory(ctx, base, lists, (count & 0x3FFFFFFF) * 68, 21);
    return result;
})

// The end of an object of the kind 37 that is two things in one (the second begins at +16).
//   In:  r3 object; r4 bit 0: give its memory back too
//   Out: r3 the object
// (name unconfirmed)
H3_REPLACE_INT(8225F618, double_object_destroy, {
    const uint32_t object = ctx.r3.u32, how = ctx.r4.u32;
    // While it ends, both halves get the functions of the simpler kinds that they are built on
    Store32(object == 0 ? 0 : object + 16, 0x820150C8);
    Store32(object, 0x82014854);
    // Bit 0 decides if the memory goes back as well: an object inside another one doesn't own its memory
    ReleaseSelf(ctx, base, object, how, 37);
    return object;
})

// Takes an object's bodies out of the world of the physics simulation. They are put in again when they are needed.
//   In:  r3 object: +160 of its data which bodies, +172 bits
//   Out: r3 is what the called function leaves, or the object
// (name unconfirmed)
H3_REPLACE_INT(8231AC78, object_remove_bodies_from_world, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), bodies = Load32(data + 160);
    uint32_t result = object;
    // An object without bodies isn't in the world
    if (bodies != kNone)
        result = Call(ctx, base, body_remove_from_world, Element(Load32(kPhysicsBodies), bodies, 144));
    // The mark that they are in the world goes in any case
    Store32(data + 172, Load32(data + 172) & ~0x80u);
    return result;
})

// Takes an entry out of a list and ends what it stands for. The last one moves to its place.
//   In:  r3 list {the entries, 68 bytes each: +4 what it stands for; how many}; r4 which one
//   Out: r3 where it was
// (name unconfirmed)
H3_REPLACE_INT(82106EF8, entry_list_remove, {
    const uint32_t list = ctx.r3.u32, place = ctx.r4.u32 * 68, entry = Load32(list) + place;
    // Does it stand for something that still exists? End that first
    if (const uint32_t thing = Load32(entry + 4); thing != kNone)
    {
        Call(ctx, base, impact_lose_contact, TlsElement(ctx, tls::kImpacts, thing, 180), thing, 0u);
        Store32(entry + 4, kNone);
    }
    // The order doesn't matter in this list, so the last one can fill the gap. That is faster than moving them all
    const uint32_t entries = Load32(list), last = Load32(list + 4) - 1;
    Store32(list + 4, last);
    return Call(ctx, base, memory_copy, entries + place, entries + last * 68, 68u);
})

// The end of a list with 48 bytes for each entry.
//   In:  r3 list: +16 the entries, +24 how many (bit 31: the memory belongs to somebody else)
//   Out: r3 is what the called function leaves, or the list
// (name unconfirmed)
H3_REPLACE_INT(82259F50, list_48_destroy, {
    const uint32_t list = ctx.r3.u32;
    uint32_t result = list;
    // Its functions are those of the kind below it while it ends
    Store32(list, 0x820405C4);
    // Give back the memory, if it is ours
    if (const uint32_t count = Load32(list + 24); (count & 0x80000000) == 0)
        result = ReleaseMemory(ctx, base, list + 16, (count & 0x3FFFFFFF) * 48, 21);
    Store32(list, 0x82014E3C);  // its functions are now those of the simplest kind
    return result;
})

// Lets a character take another object into its hand, as its kind does.
//   In:  r3 character; r4 the other object
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82351508, unit_take_into_hand, {
    const uint32_t object = ctx.r3.u32, other = ctx.r4.u32, data = Data(ctx, object);
    const uint32_t place = Load32(TagData(Load32(data)) + 1276);  // the name of the hand in its model
    if (Load32(data + 16) != kNone)
        Call(ctx, base, objects_detach, object);  // it hangs on something: let go first
    // Say what it is doing now, then hang the other object on the hand
    Store8(data + 353, 3);
    return Call(ctx, base, object_attach_to_marker, other, place, object, 40u);
})

// A new item (a weapon, a piece of equipment): it lies or flies on its own, and nobody has thrown it.
//   In:  r3 object
//   Out: r3 = 1
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(8235C168, item_new, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    // It flies
    Store32(data + 4, Load32(data + 4) | 0x1000);
    // Forget who threw it, and two more objects that belong to the old flight
    Store32(data + 356, kNone);
    Store32(data + 364, kNone);
    Store32(data + 368, kNone);
    Store32(data + 360, Load32(TlsSlot(ctx, kGameTime) + 12));  // since when
    // From now on it is moved as something that flies by itself
    Call(ctx, base, item_set_size_for_holder, object, kNone);
    return 1;
})

// Makes a character heavy, or not any more (what that changes isn't known).
//   In:  r3 biped; r4 the wish: +12 whether
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(82397518, motor_task_biped_force_heavy_begin, {
    const uint32_t object = ctx.r3.u32, on = Load8(ctx.r4.u32 + 12), data = Data(ctx, object);
    // Where the bits are depends on the object's kind: +358 says how far behind its data
    const uint32_t bits = data + uint32_t(Short(data + 358)) + 4;
    const uint32_t now = Load16(bits);
    // Only when it changes: telling everybody about it costs time
    if (on != (now >> 2 & 1))
    {
        Store16(bits, on != 0 ? now | 4 : now & ~4u);
        // The object has to look different now
        Call(ctx, base, object_restart_body, object, 0u);
    }
    return 1;
})

// Finds a character that fights with a player now.
//   In:  r3 where to put its object
//   Out: r3 whether there is one
// (name unconfirmed)
H3_REPLACE_INT(824FAAC8, fighting_character_find, {
    const uint32_t out = ctx.r3.u32, character = Call(ctx, base, players_find_in_combat, 0u, 0u, 0u);
    if (character == kNone)
        return 0;
    // The caller wants the body in the world, not the part that thinks
    Store32(out, Load32(Actor(ctx, character) + 20));
    return 1;
})
