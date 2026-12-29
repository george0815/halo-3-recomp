// Medium-sized functions from many places: lists that several threads share, what is told to the graphics chip, animations,
// particles, and what objects hold.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "objects/shared_lock.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace simulation = h3::native::simulation;  // how this console works together with others

// The console's: take a whole list at once, and locks
PPC_EXTERN_FUNC(__imp__InterlockedFlushSList);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
PPC_EXTERN_FUNC(__imp__KfReleaseSpinLock);
PPC_EXTERN_FUNC(__imp__KfAcquireSpinLock);

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82084AF0, game_is_interrupted);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82086FF0, format_get_element_sizes);
H3_GAME_FUNCTION(82090958, simulation_is_ready);
H3_GAME_FUNCTION(820928B0, controllers_get_active_mask);
H3_GAME_FUNCTION(8209BB88, level_find_leaf_of_point);
H3_GAME_FUNCTION(8209E788, structure_bsp_leaf_get_cluster_reference);
H3_GAME_FUNCTION(820A39F0, game_tick);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820BBEE0, actor_set_flags_1720_2616);
H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(820D5140, actor_find_command_script);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E5580, equipment_get_remaining_charges);
H3_GAME_FUNCTION(8210FF88, light_make_shadow_views);
H3_GAME_FUNCTION(82113B00, object_pair_find_parts);
H3_GAME_FUNCTION(821145A8, impact_show);
H3_GAME_FUNCTION(8211AE50, place_choice_note_situation);
H3_GAME_FUNCTION(8211BBC8, actor_find_firing_places);
H3_GAME_FUNCTION(8211C3E0, place_choice_find_best);
H3_GAME_FUNCTION(82120E88, object_update_node_functions);
H3_GAME_FUNCTION(82145CA0, graphics_resource_lock);
H3_GAME_FUNCTION(82146298, place_effect_new);
H3_GAME_FUNCTION(82147D38, device_send_command_lists);
H3_GAME_FUNCTION(8214BCF0, effect_inputs_update);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214CE50, device_set_color_write_mask_1);
H3_GAME_FUNCTION(8214D5B0, device_set_pixel_shader);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82154818, view_begin_collecting_rooms);
H3_GAME_FUNCTION(82159F78, draw_list_add_object);
H3_GAME_FUNCTION(82161398, texture_locate_image);
H3_GAME_FUNCTION(82162750, render_state_clear_pending);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168618, depth_target_choose);
H3_GAME_FUNCTION(821689E8, device_set_depth_test_enable);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216F878, device_set_depth_write_enable);
H3_GAME_FUNCTION(8216F898, device_set_depth_function);
H3_GAME_FUNCTION(8216FD28, rasterizer_set_alpha_to_coverage);
H3_GAME_FUNCTION(82170958, device_reset_drawing_modes);
H3_GAME_FUNCTION(82170A18, draw_groups_of_view);
H3_GAME_FUNCTION(82172B88, render_reset_debug_state);
H3_GAME_FUNCTION(82172C48, render_parts_do_marked);
H3_GAME_FUNCTION(82179550, device_set_loop_constants);
H3_GAME_FUNCTION(8217A188, device_set_pixel_constants);
H3_GAME_FUNCTION(8217F118, textures_clear_all);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(8218E800, rectangle2d_scale);
H3_GAME_FUNCTION(8218FF60, screen_area_draw_color);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219F488, noted_events_close);
H3_GAME_FUNCTION(8219F5D8, game_state_write_at_40);
H3_GAME_FUNCTION(8219F660, game_state_read_at_40);
H3_GAME_FUNCTION(821A0320, interface_files_load_again);
H3_GAME_FUNCTION(821AEB68, system_memory_allocate);
H3_GAME_FUNCTION(821E61C0, tables_delete_marked);
H3_GAME_FUNCTION(821F7568, controller_set_player);
H3_GAME_FUNCTION(821F7750, local_player_set_unit);
H3_GAME_FUNCTION(821F7BB0, counted_datum_release);
H3_GAME_FUNCTION(821FA018, object_sound_may_go_on);
H3_GAME_FUNCTION(821FA1A8, sound_group_play_event);
H3_GAME_FUNCTION(8221D6C0, block_unload_resources);
H3_GAME_FUNCTION(82249E28, timed_value_raise);
H3_GAME_FUNCTION(8225EEB8, physics_shape_get_group);
H3_GAME_FUNCTION(822605B0, named_lock_take);
H3_GAME_FUNCTION(8228DBC0, list11_remove);
H3_GAME_FUNCTION(822B5558, particle_system_delete);
H3_GAME_FUNCTION(822B6698, effect_event_append_part);
H3_GAME_FUNCTION(8231ACF8, object_wake_physics);
H3_GAME_FUNCTION(8231E6B0, object_update_sphere_and_place);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(823282F0, unit_cancel_weapon_pickup);
H3_GAME_FUNCTION(8232A060, unit_lose_item);
H3_GAME_FUNCTION(8232A6B0, unit_action_counter_advance);
H3_GAME_FUNCTION(823476E8, unit_begin_dead_movement);
H3_GAME_FUNCTION(8234EBA0, weapon_barrel_fire);
H3_GAME_FUNCTION(82352538, sound_get_duration_ticks);
H3_GAME_FUNCTION(823531B0, object_let_go);
H3_GAME_FUNCTION(8235C440, item_set_owner);
H3_GAME_FUNCTION(8235CDA0, item_put_away);
H3_GAME_FUNCTION(82388D68, motor_dead_set_airborne);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(82459200, screen_draw_over);
H3_GAME_FUNCTION(824613F0, decal_delete);
H3_GAME_FUNCTION(82469638, drawing_parts_tell);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(82488B10, screen_update_aspect_scale);
H3_GAME_FUNCTION(824FBA58, command_script_order_begin);
H3_GAME_FUNCTION(8251B420, vehicle_count_seats_for_ai);
H3_GAME_FUNCTION(8254AA10, squad_group_note);
H3_GAME_FUNCTION(82564E60, actor_say);
H3_GAME_FUNCTION(8257F340, render_list_marks_update);
H3_GAME_FUNCTION(825826A8, XMemAlloc);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
PPC_EXTERN_FUNC(sub_825A3A10);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
PPC_EXTERN_FUNC(sub_825A5C20);
PPC_EXTERN_FUNC(sub_825A5C50);
PPC_EXTERN_FUNC(sub_82625A48);  // hkGroupFilter__vf0_at16

namespace
{
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    namespace shaders = h3::native::shaders;  // the game's own shaders
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    namespace vertex_types = h3::native::vertex_types;  // what is known about each corner
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    // Which bits does a shader need? Each of its passes says so
    uint32_t ShaderNeeds(uint32_t shader)
    {
        if (shader == 0)
            return 0;
        const uint32_t passes = TagData(Load32(shader + 16));  // {how many, address}
        uint32_t needs = 0;
        for (int32_t i = 0; i < int32_t(Load32(passes)); ++i)
            needs |= Load32(Load32(passes + 4) + 336 + uint32_t(i) * 380);
        return needs;
    }

    // Changes one bit in a list of bits, 32 in each word
    void SetBit(uint32_t bits, uint32_t which, bool on)
    {
        const uint32_t word = bits + (which >> 5) * 4, bit = 1u << (which & 31);
        Store32(word, on ? Load32(word) | bit : Load32(word) & ~bit);
    }

    // Creates a light for a time, which is not in the map. The description is in the big room on the stack
    uint32_t AddLight(PPCContext& ctx, uint8_t* base, const GuestFrame& frame, uint32_t material, uint32_t kind, uint32_t bits,
                      uint32_t from, uint32_t cluster, uint32_t position)
    {
        constexpr uint32_t kDrawing = kViewNotes + 0x30E70;  // the address of what is drawn in this picture
        const uint32_t list = frame.Address(32), drawing = Load32(kDrawing);
        Store16(frame.Address(6), material);
        Store32(frame.Address(20), Load32(drawing + 0x2FC48));
        Store32(frame.Address(12), Load32(drawing + 0x2FC44));
        Store32(list, frame.Address(48));  // where there is room for it
        return Call(ctx, base, view_begin_collecting_rooms, list, kind, bits, from, cluster, position, Load32(drawing + 0x2FC44),
                    Load32(drawing + 0x2FC6C));
    }
}

// Gets memory for one of the console's libraries. While a level is loaded, one kind of it comes from a piece that was set apart.
//   In:  r3 how many bytes; r4 what for: the second byte says who asks
//   Out: r3 the memory, or 0
// (name unconfirmed)
H3_REPLACE_INT(821988A8, library_memory_get, {
    constexpr uint32_t kSound = 130;
    const uint32_t size = ctx.r3.u32, what = ctx.r4.u32, who = what >> 16 & 0xFF;
    Store32(ctx.r1.u32 + 28, what);  // where the caller has left room for it
    // The sound library has a store of its own
    if (who == kSound)
        return Call(ctx, base, system_memory_allocate, size, what);
    // Nothing was set apart, or it is for somebody else: the usual store
    if (Load8(kSetApartIsOn) == 0 || Load32(kSetApartIsOn + 4) != who)
        return Call(ctx, base, XMemAlloc, size, what);
    // 16 bytes in each step
    const uint32_t start = Load32(kSetApartIsOn + 8), place = (Load32(kSetApartIsOn + 16) + start + 15) & ~15u, used = place - start + size;
    // It doesn't fit any more
    if (int32_t(used) > int32_t(Load32(kSetApartIsOn + 12)))
        return 0;
    Store32(kSetApartIsOn + 16, used);
    return place;
})

// Hears from the other threads which buttons were pressed or let go, in the order in which it happened.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82080000, button_messages_receive, {
    constexpr uint32_t kFree = kButtonMessages + 8, kPressed = 0xF9A0;
    uint32_t message = Call(ctx, base, __imp__InterlockedFlushSList, kButtonMessages), result = message;
    // The newest one is the first: turn the list around
    uint32_t oldest = 0;
    while (message != 0)
    {
        const uint32_t next = Load32(message);
        Store32(message, oldest);
        oldest = message;
        message = next;
    }
    for (message = oldest; message != 0;)  // {next one, +4 pressed, +6 which button}
    {
        // One bit for each button: set while it is held down
        const uint32_t bits = TlsSlot(ctx, tls::kGameEngineGlobals) + kPressed, bit = ShiftBit(uint32_t(Byte(message + 6)));
        Store8(bits, Load16(message + 4) != 0 ? Load8(bits) | bit : Load8(bits) & ~bit);
        const uint32_t next = Load32(message);
        result = Call(ctx, base, InterlockedPushEntrySList, kFree, message);
        message = next;
    }
    return result;
})

// Changes bits of a thing that several threads use, while nobody else may.
//   In:  r3 the thing: +156 the bits; r4 which ones to clear; r5 which ones to set
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821393F8, shared_bits_change, {
    const uint32_t bits = ctx.r3.u32 + 156, clear = ctx.r4.u32, set = ctx.r5.u32;
    // Reading, changing and writing back are three steps. Without the lock another thread could come in between
    const uint32_t result = TakeSharedLock(ctx, base);
    Store8(bits, (Load8(bits) & ~clear) | set);
    return GiveSharedLockBack(ctx, base, result);
})

// Finds out where in memory a part of a texture is, and how it lies there.
//   In:  r3 texture; r4 to r6 which part; r7 where to put the address; r8 how far one line is from the next; r9 is passed on; r10
//        where it begins
//   Out: r3 where the part begins, counted from the texture's own memory
// (name unconfirmed)
H3_REPLACE_INT(8216B840, texture_locate_part, {
    const uint32_t texture = ctx.r3.u32, part = ctx.r4.u32, level = ctx.r5.u32, side = ctx.r6.u32, addressOut = ctx.r7.u32,
                   lineOut = ctx.r8.u32, passed = ctx.r9.u32, startOut = ctx.r10.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t depth = frame.Address(32), rows = frame.Address(36), more = frame.Address(40), size = frame.Address(44);
    // The rest of the values goes on the stack
    Store32(frame.Address(4), more);
    Store32(frame.Address(20), addressOut);
    Store32(frame.Address(12), depth);
    // How large is one point of the picture, how many lines are there, and where does the part begin?
    Call(ctx, base, texture_locate_image, texture, part, level, lineOut, passed, rows, startOut, size);
    // The format (the lowest six bits) says how many bytes one point takes
    Call(ctx, base, format_get_element_sizes, Load32(texture + 32) & 63, size, depth);
    Store32(lineOut, Load32(lineOut) * Load32(depth));
    // The chip mixes the lines of a picture in memory, so the real place has to be worked out
    const uint32_t height = Load32(rows);
    Store32(frame.Address(4), 0x02000000);
    const uint32_t start = Call(ctx, base, graphics_resource_lock, texture, 14u, level, Load32(texture + 32) & ~0xFFFu,
                                Load32(texture + 48) & ~0xFFFu, Load32(addressOut) - Load32(startOut), height, side);
    Store32(addressOut, start + Load32(startOut));
    return start;
})

// Gives the graphics chip a list of bones, and tells it how many there are.
//   In:  r3 the bones; r4 how many
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82179480, device_set_bones, {
    const uint32_t bones = ctx.r3.u32, count = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t numbers = frame.Address(32);
    // Four whole numbers for the first kind of shaders
    Store32(numbers, count);
    Store32(numbers + 4, 0);
    Store32(numbers + 8, 5);
    Store32(numbers + 12, 0);
    const uint32_t result = Call(ctx, base, device_set_loop_constants, Load32(kDevice), 0u, numbers, 1u);
    // The same as a real number, for the other kind of shaders
    const uint32_t device = Load32(kDevice);
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(device + 6288 + i, ToReal(count));
    // This row of numbers must be sent again
    Store64(device + 8, Load64(device + 8) | uint64_t(1) << 59);
    // Without bones that is all
    if (int32_t(count) <= 0)
        return result;
    // Which registers change is one number of 64 bits: 21 groups of them
    return Call(ctx, base, [](PPCContext& ctx, uint8_t* base) {
        ctx.r7.u64 = uint64_t(0x1FFFFF) << 39;
        device_set_pixel_constants(ctx, base);
    }, Load32(kDevice), 18u, bones, 80u);
})

// Begins the question "was anything of what follows drawn?".
//   In:  r3 device: +12040 64 bits: which questions are open, +12048 a stack of them (one byte each), +12113 how many; r4 which
//        question; r5 bit 0: another way of counting
//   Out: r3 where the next command goes
// (name unconfirmed)
H3_REPLACE_INT(8218F138, device_begin_question, {
    const uint32_t device = ctx.r3.u32, question = ctx.r4.u32, how = ctx.r5.u32, number = question & 63;
    // Both numbers in the form that the chip's register wants
    const uint32_t both = ((how << 6 & 0x40) | number) << 1 | 1, depth = Load8(device + 12113) + 1 & 0xFF;
    // Put it on the stack: a question can be asked inside another one
    Store8(device + 12113, depth);
    Store8(device + 12048 + depth, how << 6 | question);
    uint32_t place = CommandPlace(ctx, base, device);
    Store32(device + 10672, both);
    Store32(place + 4, 0x2293);  // the register that says where to count
    Store32(place + 8, both);
    place += 8;
    Store64(device + 24, Load64(device + 24) & ~(uint64_t(1) << 35));  // it needn't be written again
    // Is this one new? Then its counter begins at 0
    const uint64_t bit = (question & 0x7F) < 64 ? uint64_t(1) << (question & 0x7F) : 0, open = Load64(device + 12040);
    if ((open & bit) == 0)
    {
        Store32(place + 4, 0xC0002300);  // "which question", one word follows
        Store32(place + 8, number);
        place += 8;
        Store64(device + 12040, Load64(device + 12040) | bit);
    }
    // All commands are written
    Store32(device + 48, place);
    return Load32(device + 48) - ((open & bit) == 0 ? 8 : 0);
})

// The script function cs_jump: the character that runs this script jumps.
//   In:  r3 which function of the scripts; r4 the script's thread; r5 = 1 it is called for the first time.
//        The arguments are two real numbers: how high, and how fast forward
//   Out: r3 is what the last function leaves, or 0 = the arguments aren't ready
H3_REPLACE_INT(822CC9B0, script_cs_jump, {
    const uint32_t threadId = ctx.r4.u32, arguments = ScriptArguments(ctx, base, ctx.r3.u32, threadId, ctx.r5.u32);
    // The arguments aren't ready: the thread works them out first, and then comes back here
    if (arguments == 0)
        return 0;
    // Which character runs this script, and may the script give it orders?
    const uint32_t thread = TlsElement(ctx, tls::kScriptThreads, threadId, 1316);
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(thread + 32));
    if (actor != kNone)
        if (const uint32_t order = Call(ctx, base, actor_find_command_script, actor, threadId, 0u); order != kNone)
        {
            const double first = Real(arguments), second = Real(arguments + 4);
            // Order number 10 is "jump"
            const uint32_t goal = Call(ctx, base, command_script_order_begin, order, 10u, 1u);
            StoreFloat(goal + 4, first);
            StoreFloat(goal + 8, second);
            Store32(thread + 8, uint32_t(-3));
        }
    // The script goes on when the character has done it (-3), or at once if there is nobody to order
    return Call(ctx, base, hs_thread_return, threadId, 0u);
})

// Lets go of the object that this one hangs on. Both stay where they are.
//   In:  r3 object: +8 of its data the next one that hangs there too, +12 the first one that hangs on it, +16 what it hangs on
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8231B7E0, object_let_go_of_parent, {
    const uint32_t object = ctx.r3.u32, entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    const uint32_t parent = Data(ctx, Load32(data + 16));
    // Everything may hang on something else. The outermost one has to work out its size again
    uint32_t outermost = kNone;
    for (uint32_t at = object; at != kNone; at = Load32(Data(ctx, at) + 16))
        outermost = at;
    // Take it out of the list
    for (uint32_t link = parent + 12; Load32(link) != kNone;)
    {
        const uint32_t at = Load32(link), next = Data(ctx, at) + 8;
        if (at == object)
        {
            Store32(link, Load32(next));
            Store32(next, kNone);
            break;
        }
        link = next;
    }
    // Now note everywhere that it hangs on nothing
    Store8(entry + 2, Load8(entry + 2) & 0x7F);
    Store32(data + 16, kNone);
    Store8(data + 20, 0xFF);
    Store32(data + 172, Load32(data + 172) & ~0x10u);
    // The outermost one has become smaller
    return Call(ctx, base, object_update_sphere_and_place, outermost);
})

// Fires all barrels of a weapon that have a mark for it, and one more in any case.
//   In:  r3 weapon; r4 shots whose way is known already, from another console; r5 how many of those; r6 (byte) 1 if another console decided that
//        it fires; r7 the barrel that fires in any case, or -1
//   Out: r3 is what the last function leaves, or the weapon
// (name unconfirmed)
H3_REPLACE_INT(82349888, weapon_fire_marked_barrels, {
    const uint32_t weapon = ctx.r3.u32, shots = ctx.r4.u32, shotCount = ctx.r5.u32, isFromOthers = ctx.r6.u32, always = ctx.r7.u32;
    const uint32_t data = Data(ctx, weapon), definition = TagData(Load32(data));
    constexpr uint32_t kShallFire = 2;
    uint32_t result = weapon;
    for (int32_t i = 0; i < int32_t(Load32(definition + 1116)); ++i)
    {
        // The bits of this barrel
        const uint32_t barrel = data + 440 + uint32_t(i) * 52;
        if (uint32_t(i) != always && (Load16(barrel) & kShallFire) == 0)
            continue;
        // Fire, and take the mark away, so that it doesn't fire twice
        result = Call(ctx, base, weapon_barrel_fire, weapon, uint32_t(int32_t(int16_t(i))), shots, shotCount, isFromOthers);
        Store16(barrel, Load16(barrel) & ~kShallFire);
    }
    // No barrel waits for this any more
    Store16(data + 372, Load16(data + 372) & ~1u);
    return result;
})

// Goes on with all sounds that belong to objects, and ends those whose time is over.
//   In:  nothing
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8212A0B8, object_sounds_update, {
    GuestFrame frame(ctx, base, 64);
    const uint32_t search = frame.Address(4), handle = search + 4;
    BeginTableSearch(search, Load32(kPendingSounds));
    for (uint32_t entry; (entry = Call(ctx, base, data_iterator_next, search)) != 0;)
    {
        const uint32_t sound = Load32(handle);
        // Not over yet? Then ask whether it should be now
        if ((Load16(entry + 4) & 1) == 0)
        {
            if (True(Call(ctx, base, object_sound_may_go_on, sound)))
                Call(ctx, base, sound_group_play_event, sound, 1u);
            continue;
        }
        // It is over: let go of the sound first, then of the entry itself
        const uint32_t data = Element(Load32(kPendingSounds), sound, 20) + 8;
        if (Load32(data) != kNone)
        {
            Call(ctx, base, counted_datum_release, Load32(data));
            Store32(data, kNone);
        }
        Call(ctx, base, datum_delete, Load32(kPendingSounds), sound);
    }
    return 0;
})

// Tells how large the picture is, and how large the part is that a television surely shows.
//   In:  r3 where to put the first, or 0; r5 where to put the second, or 0: {top, left, bottom, right}, two bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218E730, screen_get_areas, {
    const uint32_t whole = ctx.r3.u32, sure = ctx.r5.u32, area = Load32(kViewNow) + 52;
    if (whole != 0)
        for (uint32_t i = 0; i < 8; i += 2)
            Store16(whole + i, Load16(area + i));
    // The second one isn't wanted
    if (sure == 0)
        return whole;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t scale = frame.Address(0);
    // How much the picture is stretched. Turn that around (1 / it), and make the area smaller by that much
    Call(ctx, base, screen_update_aspect_scale);
    const double one = Real(kOne);
    Store64(scale, Load64(kPictureScale));
    StoreFloat(scale, Single(one / Real(kPictureScale)));
    StoreFloat(scale + 4, Single(one / Real(scale + 4)));
    for (uint32_t i = 0; i < 8; i += 2)
        Store16(sure + i, Load16(area + i));
    return Call(ctx, base, rectangle2d_scale, sure, scale);
})

// Looks after the game's file of fonts (font_package.bin): opens it again if that was asked for, or if reading it has failed.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821A0A10, font_file_update, {
    // The file of fonts {in use, +1 it was asked for, +3 broken, +8 how often it failed, .., +336 and +340 it is being read}
    // Nothing to do, unless it is being read or is broken
    if (!((Load32(kFonts + 340) != 0 && Load32(kFonts + 336) != 0) || Load8(kFonts + 3) != 0))
        return ctx.r3.u32;
    // It was asked for
    if (Load8(kFonts + 1) != 0)
    {
        if (Call(ctx, base, game_state_read_at_40) != kNone)
        {
            Call(ctx, base, game_state_write_at_40, kNone);
            Call(ctx, base, noted_events_close);
        }
        Store8(kFonts + 1, 0);
    }
    // It counts how often in a row this was needed. Three times means that the file is broken
    uint32_t times = Load32(kFonts + 8);
    if (int32_t(times) >= 3)
    {
        if (Load8(kFonts + 3) == 0)
            Store8(kFonts + 3, 1);
        Call(ctx, base, game_stop_for_bad_disc);
        times = 0;  // the called function leaves 0 where the number was. (It doesn't come back if there is something to do)
    }
    Store32(kFonts + 8, times + 1);
    return Call(ctx, base, interface_files_load_again);
})

// Drops the thing that a character holds in the second hand.
//   In:  r3 character: +640 of its data that thing
//   Out: r3 is what the last function leaves, or the character
// (name unconfirmed)
H3_REPLACE_INT(82328220, unit_drop_second_weapon, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), held = Load32(data + 640);
    // Nothing there, or it isn't ours to decide
    if (held == kNone || Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return object;
    // It is only about to be taken, or it can't be dropped: then just stop taking it
    if (Call(ctx, base, equipment_get_remaining_charges, held) == 0)
        return Call(ctx, base, unit_cancel_weapon_pickup, object);
    const uint32_t heldData = Data(ctx, held);
    Call(ctx, base, unit_lose_item, object, held, 0u);
    // It lies in the world on its own again
    if ((Load32(heldData + 172) & 0x80) == 0)
        Call(ctx, base, object_wake_physics, held);
    Store32(data + 640, kNone);
    Store32(data + 644, kNone);
    return Call(ctx, base, object_changed, object, 0x10000000u);  // tell the other players' consoles
})

// Gives a character a weapon, or takes one away.
//   In:  r3 character: +608 of its data the four weapons, +624 since when; r4 which of the four; r5 the weapon, or -1; r6 how the
//        old one is taken away, 4 = it is gone already
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8232A728, unit_set_weapon, {
    const uint32_t object = ctx.r3.u32, weapon = ctx.r5.u32, how = ctx.r6.u32, data = Data(ctx, object);
    const uint32_t which = uint32_t(int32_t(int16_t(ctx.r4.u32))), place = data + 608 + which * 4;
    // Take the new one out of the world, and put it in its place. It is new here, so "since when" is 0
    if (weapon == kNone)
    {
        // Empty the place first, so that the weapon isn't there any more when others look
        const uint32_t old = Load32(place);
        Store32(place, kNone);
        if (how != 4)
            Call(ctx, base, unit_lose_item, object, old, how);
    }
    else
    {
        Call(ctx, base, item_set_owner, weapon, object);
        Call(ctx, base, item_put_away, weapon);
        Store32(place, weapon);
        Store32(place + 16, 0);
    }
    Call(ctx, base, object_changed, object, ShiftBit(which + 22) | ShiftBit(which + 18));  // tell the other players' consoles
    // The display and the animations have to know as well
    return Call(ctx, base, unit_action_counter_advance, object);
})

// A character dies, or is stunned so that it falls like a dead one.
//   In:  r3 character: +358 where the motor's part of its data is
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82386F90, motor_dead_enter, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), state = data + uint32_t(Short(data + 358));
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12), bits = data + 1096;
    // Everything as in the first moment
    Store32(state + 8, 0);
    Store16(state + 4, 0);
    Store8(state + 24, 0);
    Store8(state + 12, 0);
    Store8(state + 13, 127);
    Store8(state + 14, 0xFF);
    // Since now
    Store32(state + 28, now);
    Store32(state + 16, kNone);
    Store32(state + 20, kNone);
    // End what the face shows, unless it is of the kind that stays
    if (Load8(data + 1218) != 3)
        Call(ctx, base, unit_begin_dead_movement, object);
    constexpr uint32_t kStandsUp = 0x1000;
    // It was just standing up: finish that at once
    if ((Load16(bits) & kStandsUp) != 0)
    {
        Call(ctx, base, motor_dead_set_airborne, object);
        Store16(bits, Load16(bits) & ~kStandsUp);
    }
    return 1;
})

// Teaches the graphics chip again how far away everything is. For speed the chip remembers a rough depth for each small square;
// that is lost when the depths come back from the normal memory. This draws over everything without changing it, to fill it again.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82448910, device_refill_rough_depth, {
    constexpr uint32_t kNoArea = 0x8273A160;  // stands for: nothing was drawn (16 bytes)
    // it only copies: no color is written
    Call(ctx, base, device_choose_own_shader, shaders::kCopy, vertex_types::kScreen, 0u, entry_points::kDefault);
    // Forget which area was used last
    Copy(kLastMaterial, kNoArea, 16);
    // Compare depths, but change neither them nor the colors
    Call(ctx, base, device_set_pixel_shader, Load32(kDevice), 0u);
    Call(ctx, base, device_set_depth_test_enable, Load32(kDevice), 1u);
    Call(ctx, base, device_set_depth_write_enable, Load32(kDevice), 1u);
    Call(ctx, base, device_set_depth_function, Load32(kDevice), 0u);
    Call(ctx, base, sub_825A5C20, Load32(kDevice), 0u);
    Call(ctx, base, sub_825A5C50, Load32(kDevice), 1u);
    // The rough depths are written now. Draw over the whole picture, and put that back to automatic (2)
    Call(ctx, base, screen_draw_over);
    Call(ctx, base, sub_825A5C20, Load32(kDevice), 2u);
    return Call(ctx, base, sub_825A5C50, Load32(kDevice), 2u);
})

// Draws a model that hangs on nothing: works out where it is, and which light it gets.
//   In:  r3 view: +688 what it sees, +4048 in which cluster the camera is; r4 the model's light; r5 is passed on
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8245C9B0, view_add_light, {
    const uint32_t view = ctx.r3.u32, passed = ctx.r5.u32, light = TlsElement(ctx, tls::kLights, ctx.r4.u32, 228);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 200400);
    // Where is it, and in which part of the map (cluster)?
    Call(ctx, base, light_make_shadow_views, light + 164, light + 176, passed, view + 688, view + 4048);
    ctx.f1.f64 = Real(light + 32);  // how far it reaches
    AddLight(ctx, base, frame, Load16(light + 64), 1, 0, view + 688, uint32_t(Short(view + 4048)), light + 20);
    return Call(ctx, base, render_list_marks_update);
})

// Tells the graphics chip to jump to another list of commands. While it counts, it does so at once, otherwise later.
//   In:  r3 device: +11000 how many it has counted, +11004 a lock; r4 where the next command goes; r5 the other list; r6 how
//        long it is; r7 how many commands that is; r8 where to note what the chip must read anew
//   Out: r3 where the next command goes
// (name unconfirmed)
H3_REPLACE_INT(82147C60, device_call_list, {
    const uint32_t device = ctx.r3.u32, list = ctx.r5.u32, length = ctx.r6.u32, commands = ctx.r7.u32, changed = ctx.r8.u32;
    const uint32_t counter = device + 11000, lock = device + 11004;
    uint32_t place = ctx.r4.u32;
    bool done = false;
    GuestFrame frame(ctx, base, 96);
    // Look without the lock first: mostly nothing is being counted, and a lock costs time
    if (Load32(counter) != 0)
    {
        const uint32_t level = Call(ctx, base, __imp__KfAcquireSpinLock, lock);
        if (Load32(counter) != 0)  // it may have changed in the meantime
        {
            const uint32_t start = place;
            // The jump itself: how long the other list is, and where
            Store32(place + 4, length | 0x81000000);
            Store32(place + 8, list);
            Store32(place + 12, 0xC0000000);
            place += 16;
            Call(ctx, base, sub_825A3A10, changed, start, place);
            done = true;
            Store32(counter, Load32(counter) + commands);
        }
        Call(ctx, base, __imp__KfReleaseSpinLock, lock, level);
    }
    if (!done)
    {
        // The usual way: hand the jump to a function that puts it where it belongs
        const uint32_t jump = frame.Address(0);
        Store32(jump + 4, list);
        Store32(counter, Load32(counter) + commands);
        Store32(jump, (length & 0x00FFFFFF) | 0x81000000);
        Call(ctx, base, device_send_command_lists, device, jump, 1u);
    }
    return place;
})

// Chooses another shader for what is drawn next, and notes what must be worked out again because of that.
//   In:  r3 state: {the shader, .., +52 what is up to date, +56 what is needed}; r4 the new shader, or 0
//   Out: r3 is what the called function leaves, or the state
// (name unconfirmed)
H3_REPLACE_INT(8214BC18, draw_state_set_shader, {
    const uint32_t state = ctx.r3.u32, shader = ctx.r4.u32, old = Load32(state);
    if (shader == old)
        return state;
    // What the old shader needed isn't needed any more, but what others need stays
    const uint32_t others = Load32(state + 56) & ~ShaderNeeds(old);
    Store32(state, shader);
    // These four things depend on the shader, so they aren't up to date now
    Store32(state + 52, Load32(state + 52) & ~0x1C4u);
    Store32(state + 56, others | ShaderNeeds(shader));
    return Call(ctx, base, effect_inputs_update, state, 966u);
})

// Makes the graphics chip forget which textures and pictures were chosen.
//   In:  r3 = 1 also where it draws to
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82184910, device_forget_choices, {
    const bool all = True(ctx.r3.u32);
    Call(ctx, base, textures_clear_all);
    // All four pictures that can be drawn into at the same time, and the one for how far away things are
    if (all)
    {
        for (uint32_t i = 0; i < 4; ++i)
            Call(ctx, base, render_target_choose, i, surfaces::kNone);
        Call(ctx, base, depth_target_choose, surfaces::kNone);
    }
    // Let the chip keep its settings again
    if (Load32(kBlendWay) != 0)
    {
        const uint32_t device = Load32(kDevice);
        Store32(kBlendWay, 0);
        Call(ctx, base, device_set_blend_enable, device, 0u);
    }
    // Everything else as it was at the beginning
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
    Call(ctx, base, device_set_rectangle, 0u);
    Call(ctx, base, rasterizer_set_depth_mode, 2u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    return Call(ctx, base, rasterizer_set_alpha_to_coverage, 0u);
})

// Takes one contact away from an impact (two things that touch each other, at one or more places). When it was the last one, the sound and the
// sparks of the impact are brought up to date once more: they were made less than three ticks ago, or never.
//   In:  r3 impact: {.., +4 its state, .., +12 how many contacts (u16), .., +20 the tick when something was shown last, or kNone, +24 what kind of
//        thing touches, +28 how strong it is}; r4 its handle; r5 = 1 not to show anything
//   Out: r3 is what the last function leaves, or the impact
// (name unconfirmed)
H3_REPLACE_INT(822494B0, impact_lose_contact, {
    const uint32_t impact = ctx.r3.u32, handle = ctx.r4.u32, last = Load32(impact + 20), left = impact + 12;
    const int32_t kind = Byte(impact + 24);
    uint32_t result = impact;
    // Only the last one that is left, in the right state, and of the first two kinds
    const bool wanted = !True(ctx.r5.u32) && Load16(left) == 1 && Load32(impact + 4) == 1 && kind >= 0 && kind <= 1;
    // At least three ticks after the last one
    if (wanted && (last == kNone || int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - last) > 2))
    {
        GuestFrame frame(ctx, base, 32);
        const uint32_t second = frame.Address(0), first = frame.Address(4);
        Call(ctx, base, object_pair_find_parts, impact, handle, first, second);
        ctx.f1.f64 = Real(impact + 28);
        Call(ctx, base, timed_value_raise, impact);
        result = Call(ctx, base, impact_show, impact, handle, Load32(first), Load32(second));
    }
    Store16(left, Load16(left) - 1);  // it counts down in any case
    return result;
})

// Asks whether two things in the physics may touch each other. Some parts of characters never do.
//   In:  r3 where to put the answer, one byte; r4 to r7 the two things and the rules: +12 of r6 is its kind, +31 bits; r8 which
//        part: the upper bits say of what
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82262488, bodies_may_touch, {
    const uint32_t out = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, rules = ctx.r7.u32, part = ctx.r8.u32;
    constexpr uint32_t kHasParts = 30;
    const bool hasParts = Load32(c + 12) == kHasParts;
    GuestFrame frame(ctx, base, 32);
    bool never = false;
    // Rule 1: parts of the same kind only touch each other. Kind 5 touches all
    if (hasParts && (Load8(c + 31) & 1) != 0 && (part & 0xE0000000) == 0x20000000)
        if (const uint32_t kind = part >> 16 & 0x1FFF; kind != 5)
            never = Call(ctx, base, physics_shape_get_group, Load32(b + 32) & 31) != kind;
    // Rule 2: this one touches nothing
    if (!never && hasParts)
        never = (Load8(c + 31) & 2) != 0;
    // Only if no rule forbids it: ask the usual way
    const bool may = !never && Load8(Call(ctx, base, sub_82625A48, frame.Address(0), a, b, c, rules, part)) != 0;
    Store8(out, may ? 1 : 0);
    return out;
})

// Takes an entry of a table out of everything that knows it, but keeps the entry.
//   In:  r3 what keeps it: {the table, .., +28 and +36 a bit for each entry, +52 who must know}; r4 the entry; r5 = 1 tell them
//   Out: r3 is what the called function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(822AC9D0, tracked_entry_reset, {
    const uint32_t keeper = ctx.r3.u32, handle = ctx.r4.u32, which = handle & 0xFFFF;
    uint32_t result = keeper;
    const uint32_t entry = Element(Load32(keeper), handle, 20);
    // Tell first, while the entry still knows everything
    if (True(ctx.r5.u32))
        result = Call(ctx, base, block_unload_resources, Load32(Load32(keeper + 52)), handle);
    // It isn't in use any more
    Store8(entry + 2, Load8(entry + 2) & ~1u);
    // Read the state and set it back to 0
    const uint32_t state = Element(Load32(keeper), handle, 20) + 3;
    const int32_t before = int32_t(Load8(state));
    Store8(state, 0);
    // The higher the state was, the more lists know it
    if (before >= 4)
        SetBit(Load32(keeper + 36), which, false);
    if (before >= 3)
        SetBit(Load32(keeper + 28), which, false);
    Store32(entry + 12, 0);
    Store32(entry + 16, 0);
    return result;
})

// Ends a system of particles, with everything that belongs to it and all that come after it.
//   In:  r3 the system: +4 the next one, +8 its picture, +12 its first particle
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822B5558, particle_system_delete, {
    const uint32_t handle = ctx.r3.u32, system = TlsElement(ctx, tls::kContrailsSecond, handle, 76);
    for (uint32_t particle = Load32(system + 12); particle != kNone;)
    {
        const uint32_t table = TlsSlot(ctx, tls::kContrailProfiles), next = Load32(Element(table, particle, 76) + 4);
        Call(ctx, base, datum_delete, table, particle);
        particle = next;
    }
    // Its picture, if it has one
    if (const uint32_t picture = Load32(system + 8); picture != kNone)
    {
        const uint32_t entry = TlsElement(ctx, tls::kContrailGpu, picture, 16);
        Call(ctx, base, decal_delete, Load32(entry + 8), 1u);
        Store16(entry + 12, 0);
        Store32(entry + 8, kNone);
        Store16(entry + 14, 0);
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kContrailGpu), picture);
    }
    // The one after it does the same for all that follow
    if (const uint32_t next = Load32(system + 4); next != kNone)
        Call(ctx, base, particle_system_delete, next);
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kContrailsSecond), handle);
})

// Makes an object larger or smaller.
//   In:  r3 object: +144 of its data how large; f1 how large it shall be; f2 how long that takes; r6 = 1 work out where its parts
//        are at once
//   Out: r3 is what the last function leaves, or the object
// (name unconfirmed)
H3_REPLACE_INT(82318B88, object_set_scale, {
    const uint32_t object = ctx.r3.u32;
    const double scale = ctx.f1.f64;
    const bool atOnce = True(ctx.r6.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    // A size of 0 or less makes no sense
    if (object == kNone || !(scale > Real(kZero)))
        return object;
    const uint32_t data = Data(ctx, object);
    const double before = Real(data + 144);
    StoreFloat(data + 144, scale);
    ctx.f1.f64 = ctx.f2.f64;
    // Does it take some time?
    const uint32_t result = Call(ctx, base, object_update_node_functions, object);
    if (True(result))
    {
        // It gets there slowly: what is still missing is measured in the new size now
        const uint32_t missing = data + uint32_t(Short(data + 308)) + 16;
        const double ratio = Single(before / scale);
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(missing + i, Single(Real(missing + i) * ratio));
    }
    return atOnce ? Call(ctx, base, object_place_with_children, object) : result;
})

// Chooses the pictures for the effect with which Cortana or the Gravemind appear on the player's display.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82488618, cortana_effect_choose_textures, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t texture = frame.Address(0), unused = frame.Address(4);
    // The first two textures are pictures that the game has drawn itself
    Call(ctx, base, texture_choose_surface, 0u, surfaces::kCortanaEffectMuaHaha);
    Call(ctx, base, texture_choose_surface, 1u, surfaces::kAlbedo);
    Call(ctx, base, device_set_texture_clamp, 1u, 3u, 3u, 3u);
    // The third one comes from the display's definition (chud globals): the Gravemind's pattern
    const uint32_t picture = Load32(Load32(kDisplaySettings) + 236);
    if (picture == kNone)
        return picture;
    Store32(texture, kNone);
    Call(ctx, base, bitmap_get_image_texture, picture, 0u, texture, unused, 0u);
    Call(ctx, base, device_set_texture_clamp, 2u, 0u, 0u, 0u);
    const uint32_t result = Call(ctx, base, device_choose_texture, 2u, texture);
    // Repeat it at its edges. Only tell the chip if that isn't so yet
    if (Load32(kSamplerSettings + 8) == 2)
        return result;
    Store32(kSamplerSettings + 8, 2);
    return Call(ctx, base, texture_set_filter_mode, Load32(kDevice), 2u, 2u, 2u);
})

// Notes a group of AI characters and all groups that it belongs to.
//   In:  r3 group; r4 the list, one bit for each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254AA10, squad_group_note, {
    const uint32_t handle = ctx.r3.u32, list = ctx.r4.u32, which = handle & 0xFFFF;
    const uint32_t noted = TlsElement(ctx, tls::kSquadGroups, handle, 36) + 21;
    const uint32_t word = list + uint32_t(int32_t(handle) >> 5) * 4, bit = 1u << (handle & 31);
    // It was already here
    if (Load8(noted) != 0 || (Load32(word) & bit) != 0)
        return handle;
    // The group that this one belongs to is in the map's data
    const uint32_t above = uint32_t(Short(Load32(Load32(kScenario) + 900) + which * 40 + 32));
    uint32_t result = above;
    // Mark it before going up: if two groups belonged to each other, this would never end
    Store8(noted, 1);
    if (above != kNone && Load8(TlsElement(ctx, tls::kSquadGroups, above, 36) + 21) == 0)
        result = Call(ctx, base, squad_group_note, above, list);
    // Now this one's own bit
    Store32(word, Load32(word) | bit);
    return result;
})

// Lets the game go on by several ticks. Stops early when it was paused or something is loaded.
//   In:  r3 how many ticks; r4 how much time is left over: a real number
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(820A3918, game_run_ticks, {
    const int32_t count = int32_t(ctx.r3.u32);
    const uint32_t over = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t result = ctx.r3.u32;
    int32_t done = 0;
    for (; done < count; ++done)
    {
        // May the game go on? Both can also change during a tick, so ask before each one
        if (True(result = Call(ctx, base, game_is_interrupted)) || True(result = Call(ctx, base, simulation_is_ready)))
            break;
        result = Call(ctx, base, game_tick);
    }
    // All of them happened
    if (done >= count)
        return result;
    // The time of those that didn't happen is gone
    const double none = Real(kZero);
    if (done == 0)
    {
        StoreFloat(over, none);
        return result;
    }
    // How long are the missing ticks? Take that off what is left over, but never go below 0
    const double missed = Single(Single(double(count - done)) * Real(TlsSlot(ctx, kGameTime) + 8));
    const double left = Single(Real(over) - missed);
    StoreFloat(over, left > none ? left : none);
    return result;
})

// Gives several pieces of memory of the same size back to a store.
//   In:  r3 the store; r4 a list of the pieces; r5 how many; r6 how large each is
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821044D8, memory_pool_return_many, {
    const uint32_t store = ctx.r3.u32, pieces = ctx.r4.u32, size = ctx.r6.u32, lock = store + 0x384D50;
    const int32_t count = int32_t(ctx.r5.u32);
    // Take the lock once for all of them
    Call(ctx, base, named_lock_take, lock);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t piece = Load32(pieces + uint32_t(i) * 4);
        // Pieces of about the same size are in one list. Up to 512 bytes, a table says in which
        const uint32_t kind = int32_t(size) > 512 ? Load32(store + (uint32_t(int32_t(size - 1) >> 10) + 818) * 4)
                                                  : uint32_t(Byte(store + size + 2756));
        const uint32_t used = store + (kind + 832) * 4, free = store + (kind + 0xE1373) * 4, first = store + (kind + 655) * 4;
        const uint32_t nowUsed = Load32(used) - 1, nowFree = Load32(free) + 1, next = Load32(first);
        // One less is used, one more is free, and it is the first of the free ones now
        Store32(used, nowUsed);
        Store32(free, nowFree);
        Store32(piece, next);
        Store32(first, piece);
    }
    Store64(lock + 40, ~uint64_t(0));  // nobody has it
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, lock + 12);
})

// Chooses where an AI character should stand: collects all places and compares them.
//   In:  r3 character; r4 what it wants; r5 to r7 are passed on; r8 where to put whether it had to do without one
//   Out: r3 the place, or none
// (name unconfirmed)
H3_REPLACE_INT(8211AD78, actor_choose_position, {
    constexpr uint32_t kNoPosition = 0x8272D274, kMost = 512;
    const uint32_t actor = ctx.r3.u32, wish = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, c = ctx.r7.u32, out = ctx.r8.u32;
    const uint32_t data = Actor(ctx, actor);
    // Not without one, so far
    Store8(out, 0);
    // This character never looks for a place
    if (Load8(data + 7) != 0)
        return Load32(kNoPosition);
    GuestFrame frame(ctx, base, 69696);
    const uint32_t places = frame.Address(0);
    // Bring up to date what it knows, and what it wants
    Call(ctx, base, actor_update_own_location, actor);
    Call(ctx, base, place_choice_note_situation, actor, wish);
    // Remember that it has looked for one
    if (Load8(data + 831) != 0)
        Store8(data + 1445, 1);
    // Collect up to 512 places, then choose the best
    const uint32_t count = Call(ctx, base, actor_find_firing_places, actor, places, kMost, wish);
    return Call(ctx, base, place_choice_find_best, actor, wish, places, count, a, b, c, out);
})

// Creates one of an effect's parts, and puts it at the end of the list of them.
//   In:  r3 the event of the effect: {a number, .., +9 which kind of part, .., +20 the first one}; r4 and r5 are passed on
//   Out: r3 the new part, or -1
// (name unconfirmed)
H3_REPLACE_INT(821461C0, effect_event_add_part, {
    constexpr uint32_t kSize = 44;
    const uint32_t event = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    // Its handle: the number, and which entry of the table it is
    const uint32_t index = uint32_t(int32_t(event - Load32(TlsSlot(ctx, tls::kLightVolumeSystems) + 68)) / int32_t(kSize));
    const uint32_t part = Call(ctx, base, place_effect_new, uint32_t(Load8(event + 9)), index | uint32_t(Load16(event)) << 16, a, b);
    // The table is full
    if (part == kNone)
        return part;
    // It is the first one
    if (Load32(event + 20) == kNone)
    {
        Store32(event + 20, part);
        return part;
    }
    // Behind the first one, or even further back
    const uint32_t next = TlsElement(ctx, tls::kLightVolumes, Load32(event + 20), kSize) + 4;
    if (Load32(next) == kNone)
        Store32(next, part);
    else
        Call(ctx, base, effect_event_append_part, TlsElement(ctx, tls::kLightVolumes, Load32(next), kSize), part);
    return part;
})

// Draws the parts of models in the way that a certain step of the picture needs.
//   In:  r3 which parts
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82170880, parts_draw_step, {
    const uint32_t which = ctx.r3.u32;
    Call(ctx, base, rasterizer_set_depth_mode, 0u);
    // Points that lie behind others needn't be drawn: set the chip up for that
    if (Load8(kSkipsHiddenParts) != 0)
    {
        if (Load32(kBlendWay) != 0)
        {
            const uint32_t device = Load32(kDevice);
            Store32(kBlendWay, 0);
            Call(ctx, base, device_set_blend_enable, device, 0u);
        }
        Call(ctx, base, device_reset_drawing_modes);
    }
    // Compare with what is there, and write colors
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 2u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    Call(ctx, base, device_set_color_write_mask_1, Load32(kDevice), 15u);
    // Turn that switch around for the shaders
    Store8(kRecordsCommands, Load8(0x828C482E) == 0 ? 1 : 0);
    // Now draw them: the first call does most of them, the others what is left
    Call(ctx, base, draw_groups_of_view, 1u, which);
    Call(ctx, base, render_reset_debug_state);
    Call(ctx, base, render_parts_do_marked, 1u);
    return Call(ctx, base, drawing_parts_tell, 1u);
})

// Draws the parts that are seen through others, all at once.
//   In:  r3 how
//   Out: r3 is what the last function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82176110, parts_draw_transparent, {
    constexpr uint32_t kCount = kRenderObjects + 0x1F2A2;
    const uint32_t how = ctx.r3.u32;
    // There are none
    if (Load16(kCount) == 0)
        return how;
    // Each thread has its own commands: {.., -16392 it is drawing, -16388 how often it did}
    const auto Commands = [&] { return kObjectSearches + TlsSlot(ctx, tls::kThreadIndex) * 16392; };
    GuestFrame frame(ctx, base, 96);
    // The rest of the values goes on the stack
    Store32(frame.Address(28), kNone);
    Store8(frame.Address(23), 0);
    Store8(frame.Address(15), 0);
    Store32(frame.Address(4), 0xFFFFFFFF);  // the color: white
    // Say that this thread is drawing, for as long as it is
    const uint32_t commands = Commands(), times = Load32(commands - 16388) + 1;
    Store8(commands - 16392, 1);
    Store32(commands - 16388, times);
    ctx.f1.f64 = Real(0x82000E08);
    Call(ctx, base, draw_list_add_object, Load32(kRenderObjects + 0x1F2A4), kZeroVector, times, how, 1u, 1u, 1u);
    const uint32_t result = Call(ctx, base, render_state_clear_pending);
    Store8(Commands() - 16392, 0);
    return result;
})

// Lets a character play an animation: its whole description is copied.
//   In:  r3 character: +1022 of its data where that begins; r4 the description, 52 bytes: +2 which kind
//   Out: r3 is what the last function leaves, or the character
// (name unconfirmed)
H3_REPLACE_INT(82352658, unit_play_described_animation, {
    const uint32_t object = ctx.r3.u32, wanted = ctx.r4.u32, data = Data(ctx, object);
    const uint32_t state = data + uint32_t(Short(data + 1022));
    constexpr uint32_t kIsDead = 4, kForDead = 15;
    // Who is dead plays only the one animation that is made for that
    if ((Load32(data + 276) & kIsDead) != 0 && Load8(wanted + 2) != kForDead)
        return object;
    if (Byte(state + 14) > 0)
        Call(ctx, base, object_let_go, object);  // end the one before it
    // Copy the description, because the caller's one will be gone soon
    Call(ctx, base, memory_copy, state + 12, wanted, 52u);
    // Begin at its start, and nothing has happened in it yet
    const uint32_t first = Load16(state + 30), second = Load16(state + 28);
    Store16(state + 84, first);
    for (uint32_t i = 76; i < 79; ++i)
        Store8(state + i, 0);
    Store32(state + 88, kNone);
    Store16(state + 82, second);
    // How long does it take?
    const uint32_t length = Call(ctx, base, sound_get_duration_ticks, uint32_t(Byte(wanted + 2)), Load32(state + 24), wanted + 4);
    Store16(state + 80, length);
    return length;
})

// Makes the whole picture darker, as before and after films.
//   In:  r3 view: +288 how much, 0 to 1
//   Out: r3 is what the called function leaves, or the view
// (name unconfirmed)
H3_REPLACE_INT(821913A0, view_draw_fade, {
    const uint32_t view = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    double much = Real(view + 288);
    // Nothing to draw
    if (!(much > Real(kZero)))
        return view;
    // Never more than black
    if (!(much < Real(kOne)))
        much = Real(kOne);
    GuestFrame frame(ctx, base, 48);
    const uint32_t corners = frame.Address(16);  // {across, down}, two bytes each
    const uint32_t color = uint32_t(int32_t(Single(much * Real(0x82000A2C)))) << 24;  // black; 255.0
    // Some screens are drawn at another size
    const bool usual = Load32(Call(ctx, base, video_mode_get) + 12) == 0;
    const uint32_t width = usual ? 640 : Load32(kScreenWidth), height = usual ? 480 : Load32(kScreenWidth + 4);
    // The four corners, one after the other around the picture
    for (uint32_t i = 0; i < 4; ++i)
    {
        Store16(corners + i * 4, i == 1 || i == 2 ? width : 0);
        Store16(corners + i * 4 + 2, i >= 2 ? height : 0);
    }
    return Call(ctx, base, screen_area_draw_color, corners, color);
})

// Begins to write the player's settings to the memory card, if they have changed and nothing else is being written.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E5BF0, settings_save_update, {
    // {.., +880 the work, -1 = none, +884 what to write, .., +1788 it is done, +1792 not now, +1793 something has changed}
    constexpr uint32_t kSave = 0x821E5E18;  // kSave: the function that does the work
    // Not now, or nothing has changed
    if (Load8(kCampaigns + 1792) != 0 || Load8(kCampaigns + 1793) == 0)
        return ctx.r3.u32;
    if (Load32(kCampaigns + 880) != kNone && Load32(kCampaigns + 1788) == 0)
        return ctx.r3.u32;  // the last one isn't finished
    GuestFrame frame(ctx, base, 336);
    // Something else is being written to the memory card: try again the next time
    if (const uint32_t busy = Call(ctx, base, controllers_get_active_mask, frame.Address(0)); True(busy))
        return busy;
    // Put together what is to be written
    Call(ctx, base, tables_delete_marked);
    const uint32_t what = frame.Address(16);
    Store32(what, 0);
    Store32(what + 4, 0);
    Store32(what + 8, kNone);
    Store32(what + 12, kCampaigns + 884);
    // Another thread writes it, because a memory card is slow
    const uint32_t work = Call(ctx, base, file_work_add, 5u, what, 8u, kSave, kCampaigns + 1788, 1u);
    Store32(kCampaigns + 880, work);
    Store8(kCampaigns + 1793, 0);
    return work;
})

// Chooses which player a controller belongs to.
//   In:  r3 which controller; r4 player, or -1
//   Out: r3 is what the last function leaves, or the controller
// (name unconfirmed)
H3_REPLACE_INT(821F7568, controller_set_player, {
    const uint32_t which = ctx.r3.u32, player = ctx.r4.u32, slot = 184 + which * 4;
    const uint32_t old = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + slot);
    // Nothing changes
    if (old == player)
        return which;
    // Take the controller away from whoever has it
    if (player == kNone)
    {
        const uint32_t result = Call(ctx, base, local_player_set_unit, which, kNone);
        const uint32_t mapping = TlsSlot(ctx, tls::kPlayerMappingGlobals), controllers = mapping + 216 + (old & 0xFFFF);
        Store8(controllers, Load8(controllers) & ~ShiftBit(which));
        Store32(mapping + slot, kNone);
        Store16(mapping + 180, Load16(mapping + 180) - 1);
        return result;
    }
    // Now give it to the new player
    const uint32_t data = TlsElement(ctx, kPlayers, player, 880);
    Call(ctx, base, controller_set_player, which, kNone);  // first take it away from the other one
    const uint32_t mapping = TlsSlot(ctx, tls::kPlayerMappingGlobals), controllers = mapping + 216 + (player & 0xFFFF);
    // Note it on both sides: which player it belongs to, and which controllers the player has
    Store32(mapping + slot, player);
    Store8(controllers, ShiftBit(which) | Load8(controllers));
    Store16(mapping + 180, Load16(mapping + 180) + 1);
    return Call(ctx, base, local_player_set_unit, which, Load32(data + 40));
})

// Forgets those of the noted events that are too old.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8228DC28, timed_events_update, {
    constexpr uint32_t kCount = kLoudspeakerQueue + 176, kSeconds = 0x82024264;
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t result = ctx.r3.u32;
    for (int32_t i = 0; i < int32_t(Load32(kCount));)
    {
        const uint32_t event = kLoudspeakerQueue + uint32_t(i) * 16, time = TlsSlot(ctx, kGameTime);
        // This one stays
        if (Load8(event + 12) != 0)
        {
            ++i;
            continue;
        }
        // How many ticks ago was it? Some events get a head start
        const int32_t age = int32_t(Load32(time + 12) - Load32(event + 8) + uint32_t(Short(event + 14)));
        const int32_t most = int32_t(Single(double(Short(time + 4)) * Real(kSeconds) + Real(kHalf)));  // rounded
        // Five seconds is the limit
        if (age < most)
            ++i;
        else
            result = Call(ctx, base, list11_remove, uint32_t(i));  // the ones behind it move up
    }
    return result;
})

// Adds the light that a moving thing gives off.
//   In:  r3 the thing: +720 and +724 how large it is in both directions; r4 its position
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8246A2B0, moving_light_add, {
    const uint32_t thing = ctx.r3.u32, position = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 200368);
    const double x = Real(thing + 720), y = Real(thing + 724);
    // Large enough to cover it in both directions
    const double radius = Single(std::sqrt(Single(x * x + Single(y * y))));
    // In which part of the map (cluster) is it? None, if it is outside
    const uint32_t structure = frame.Address(36);
    const uint32_t surface = Call(ctx, base, level_find_leaf_of_point, position, structure);
    const uint32_t cluster = surface != kNone ? Call(ctx, base, structure_bsp_leaf_get_cluster_reference, Load32(structure), surface)
        : kNone;
    ctx.f1.f64 = radius;
    return AddLight(ctx, base, frame, cluster, 2, 32, 0, 0, position);
})

// An AI character hears that it should get into a vehicle, or out of it.
//   In:  r3 character; r4 vehicle; r5 which place
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82519360, actor_vehicle_changed, {
    constexpr uint32_t kIsVehicle = 1;
    const uint32_t actor = ctx.r3.u32, vehicle = ctx.r4.u32, place = ctx.r5.u32;
    // The AI is switched off, or it isn't a vehicle at all
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0 || Load8(ObjectEntry(ctx, vehicle) + 3) != kIsVehicle)
        return actor;
    const uint32_t data = Actor(ctx, actor);
    // Is it a place that isn't meant for others to come along?
    if (!True(Call(ctx, base, unit_seat_test_flag, vehicle, place, 11u)))
    {
        const uint32_t whole = Call(ctx, base, object_or_carrying_vehicle, vehicle);
        // With more than one place, somebody else may want to come along
        if (int16_t(Call(ctx, base, vehicle_count_seats_for_ai, whole)) > 1)
            Call(ctx, base, actor_say, actor, 58u, whole);
    }
    // Forget what it was doing before: its plans were made for the other situation
    Call(ctx, base, actor_set_flags_1720_2616, actor, 0u);
    const uint32_t result = Call(ctx, base, memory_fill, data + 2140, 0u, 52u);
    Store16(data + 2164, 0xFFFF);
    return result;
})
