// Small and medium-sized functions from many places: commands for the graphics chip, parts of the menu, lists that several
// threads share, commands that come over the network, and what objects hold or hang on.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(__imp__InterlockedFlushSList);  // the console's: takes a whole list at once

H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084DD0, io_queue_update);
H3_GAME_FUNCTION(82084FA8, background_work_finish_and_tell);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82088EC0, semaphore_release);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820A4AF0, session_find_player_changes);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AB8A0, hs_thread_return);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820E3120, object_header_block_allocate);
H3_GAME_FUNCTION(820E33D0, data_list_delete_with_references);
H3_GAME_FUNCTION(820F6988, physics_shapes_prepare);
H3_GAME_FUNCTION(820F6DD8, effect_make);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82131060, screen_get_rectangle);
H3_GAME_FUNCTION(821378B8, looping_sound_release);
H3_GAME_FUNCTION(82137FE8, sound_channel_try_release);
H3_GAME_FUNCTION(82146A98, device_save_texture_sharpness);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(82148468, view_set_picture_size);
H3_GAME_FUNCTION(82148518, screen_get_sure_area);
H3_GAME_FUNCTION(82148798, camera_init_from);
H3_GAME_FUNCTION(8214AAA0, particle_chain_delete);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214CE50, device_set_color_write_mask_1);
H3_GAME_FUNCTION(821510E0, text_write_formatted);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82163258, shorts_sort);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(8216EC10, picture_clear);
H3_GAME_FUNCTION(82172B88, render_reset_debug_state);
H3_GAME_FUNCTION(821753B0, models_draw_step);
H3_GAME_FUNCTION(8217A6C0, device_write_registers);
H3_GAME_FUNCTION(82187790, crt_errno_address);
H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(82189B28, text_read_piece);
H3_GAME_FUNCTION(8218E8C0, lock_37_take);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(8219F408, stored_settings_release);
H3_GAME_FUNCTION(8219FBD0, stored_settings_write_if_changed);
H3_GAME_FUNCTION(821A0A10, font_file_update);
H3_GAME_FUNCTION(821F1260, font_load_wanted_letters);
H3_GAME_FUNCTION(821F2208, font_block_update);
H3_GAME_FUNCTION(82259CD8, direction_fields_set);
H3_GAME_FUNCTION(822FA310, sound_channel_update);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(8231FBA0, object_update_lights);
H3_GAME_FUNCTION(8232A060, unit_lose_item);
H3_GAME_FUNCTION(8232A6B0, unit_action_counter_advance);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(823330C0, level_shape_free);
H3_GAME_FUNCTION(823454E0, biped_teleported);
H3_GAME_FUNCTION(82354898, object_get_outermost_vehicle);
H3_GAME_FUNCTION(823AFB60, game_event_send_to_others);
H3_GAME_FUNCTION(82489570, widget_create);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825932B0, invalid_parameter);
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A8160, device_reset_drawing_modes_helper);
H3_GAME_FUNCTION(82620A10, havok_mopp_shape_construct);
H3_GAME_FUNCTION(8263B708, havok_body_wake);
PPC_EXTERN_FUNC(sub_8263D538);
PPC_EXTERN_FUNC(sub_82645520);

namespace
{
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

    // The address by which the graphics chip knows a piece of memory. The program has several views of the same memory, and one
    // of them is shifted by 4096 bytes
    uint32_t ChipAddress(uint32_t address) { return (((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF); }

    // Sorts what is drawn in this step by what it needs, so that the chip has to change less in between
    void SortDrawnParts(PPCContext& ctx, uint8_t* base)
    {
        constexpr uint32_t kCompare = 0x824498D0;  // the function that says which one comes first
        const uint32_t first = Load32(kDrawingSteps + 30864 + Load32(kDrawingSteps + 30860) * 4), count = Load16(kSortedParts + 1032) - first;
        if (count >= 2)
            Call(ctx, base, shorts_sort, kSortedParts + first * 2, count, kCompare, Load32(kSortedParts + 1036));
    }

    // Draws them. Then forgets which textures were chosen
    uint32_t DrawParts(PPCContext& ctx, uint8_t* base, uint32_t how)
    {
        Store8(kRecordsCommands, Load8(0x828C482E) == 0 ? 1 : 0);
        Call(ctx, base, models_draw_step, how, 3u);
        return Call(ctx, base, render_reset_debug_state);
    }
}

// Writes down what was noted while the game was running, and tells whether somebody waits for that.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82081500, noted_events_write, {
    constexpr uint32_t kEvents = 152;
    GuestFrame frame(ctx, base, 48);
    const uint32_t holds = frame.Address(0);  // whether the lock was taken here
    // Take the lock, unless this thread has it already: then whoever took it gives it back, not this function
    Store8(holds, 0);
    if (TlsSlot(ctx, tls::kPreferences) == 0)
    {
        Call(ctx, base, lock_take, 57u);
        Store8(holds, 1);
        Store32(Load32(ctx.r13.u32) + kEvents, kSharedGameState);
    }
    // Something was noted: write it down
    if (Load8(TlsSlot(ctx, tls::kPreferences) + 1) != 0)
        Call(ctx, base, stored_settings_write_if_changed);
    const uint32_t waits = TlsSlot(ctx, tls::kPreferences) + 0x5A00C;  // {how many, whether that is new}
    // Say it only once for each time that somebody begins to wait
    if (Load8(waits + 4) != 0 && Load32(waits) != 0)
    {
        Store8(kGameWasSaved, 1);
        Store8(waits + 4, 0);
    }
    // Gives the lock back, if it was taken above
    return Call(ctx, base, stored_settings_release, holds);
})

// Once a frame: collects the reads that are finished, and the page (of a texture, for example) that a worker thread
// has unpacked. The game waits for this one page before it asks for the next.
//   In:  r3 state: +0x8B564 the worker's job {its number, or -1, +4 we have seen that it is done, +8 the worker is done}
//   Out: r3 is what the called function leaves, or that job
// (name unconfirmed)
H3_REPLACE_INT(82084D28, loading_update, {
    const uint32_t state = ctx.r3.u32, job = state + 0x8B564;
    // Collect the finished reads first
    Call(ctx, base, io_queue_update, kFileQueue, 0u);
    // Has the worker finished its page since the last frame?
    if (Load8(job + 4) == 0 && Load32(job) != kNone && Load32(job + 8) != 0)
        Store8(job + 4, 1);
    // There is no job, or it isn't done yet
    if (Load32(job) == kNone || Load8(job + 4) == 0)
        return job;
    // Close it, and mark the page as loaded or failed
    return Call(ctx, base, background_work_finish_and_tell, job, state + 0x8B31C);
})

// Takes a thing out of what keeps all models.
//   In:  r3 the thing
//   Out: r3 is what the called function leaves, or the thing
// (name unconfirmed)
H3_REPLACE_INT(82106E50, geometry_remove, {
    const uint32_t thing = ctx.r3.u32;
    // All of them are being thrown away anyway
    if (Load8(kPhysicsWorld + 85) != 0)
        return thing;
    GuestFrame frame(ctx, base, 32);
    const uint32_t geometry = Load32(kHavokWorld);
    // One less. The mark says that this comes from here while the other function is busy
    Store32(kPhysicsWorld + 68, Load32(kPhysicsWorld + 68) - 1);
    Store8(kPhysicsIsWorking, 1);
    const uint32_t result = Call(ctx, base, sub_8263D538, frame.Address(0), geometry, thing);
    Store8(kPhysicsIsWorking, 0);
    // Whoever had to wait for this can go on
    if (Load8(kPhysicsMustWait) != 0 && Load8(kPhysicsWorld + 83) == 0)
    {
        Store8(kPhysicsWorld + 83, 0);
        Store8(kPhysicsMustWait, 0);
    }
    return result;
})

// Goes on with all sounds that change their loudness, and notes whether one of them must be heard clearly.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82137F40, sound_classes_update, {
    // {.., +40 the classes, 32 bytes each: {kind and number, bits}, .., +6312 how many, +6317 one must be heard}
    constexpr uint32_t kOneIsClear = kSoundVoices + 6317;
    const int32_t count = int32_t(Load32(kSoundVoices + 6312));
    uint32_t result = ctx.r3.u32;
    // Not known yet; the loop finds out
    Store8(kOneIsClear, 0);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = kSoundVoices + 40 + uint32_t(i) * 32, bits = entry + 2;
        // The upper four bits say which kind of entry it is. Kind 1 changes from tick to tick
        if ((Load16(entry) & 0xF000) == 0x1000)
            result = Call(ctx, base, sound_channel_try_release, entry, 0u);
        // Its loudness is on its way to another value
        if ((Load16(bits) & 4) != 0)
            result = Call(ctx, base, sound_channel_update, entry);
        // One is enough
        Store8(kOneIsClear, Load8(kOneIsClear) != 0 || (Load16(bits) & 1) != 0 ? 1 : 0);
    }
    return result;
})

// Lets one more thread go on that waits for a certain signal, and counts that.
//   In:  r3 which signal
//   Out: r3 how many could go on before
// (name unconfirmed)
H3_REPLACE_INT(82141DF8, signal_release, {
    constexpr uint32_t kSettings = 0x8274B3EC;  // 16 bytes each: +0 whether all threads count together
    const uint32_t which = ctx.r3.u32, signal = kLocks + which * 48;
    GuestFrame frame(ctx, base, 48);
    const uint32_t before = frame.Address(0);
    // If it goes wrong, the answer is "none"
    Store32(before, 0);
    if (Call(ctx, base, semaphore_release, Load32(signal + 2220), 1u, before) != 0)
    {
        // Some signals count for all threads together (the first place), others for each thread on its own
        const uint32_t thread = Load8(kSettings + which * 16) != 0 ? 0 : TlsSlot(ctx, tls::kThreadIndex);
        const uint32_t counter = signal + 2212 + (thread + 3) * 4;
        // One thread less has to wait. Never below 0
        const int32_t left = int32_t(Load32(counter)) - 1;
        Store32(counter, left > 0 ? uint32_t(left) : 0);
    }
    return Load32(before);
})

// Ends an effect's list of particles, and gives everything back that belongs to it.
//   In:  r3 list: +2 how many, +8 the first one, +16 what it belongs to
//   Out: r3 how many places it had
// (name unconfirmed)
H3_REPLACE_INT(8214A9F8, particle_list_delete, {
    const uint32_t list = ctx.r3.u32;
    // Read which one is next before this one is gone
    for (uint32_t particle = Load32(list + 8); particle != kNone;)
    {
        const uint32_t table = TlsSlot(ctx, tls::kParticles), next = Load32(Element(table, particle, 124) + 4);
        Call(ctx, base, datum_delete, table, particle);
        particle = next;
    }
    // The list is empty now, but what it belongs to still has places for its particles: give those back as well
    const uint32_t owner = TlsElement(ctx, tls::kParticleGpu, Load32(list + 16), 24);
    Store16(list + 2, 0);
    Store32(list + 8, kNone);
    const uint32_t places = Load16(owner + 20);
    Call(ctx, base, particle_chain_delete, Load32(owner + 16), 1u);
    Store32(owner + 16, kNone);
    Store16(owner + 20, 0);
    return places;
})

// Goes on with loading parts of the file of fonts (font_package.bin): up to eight blocks of it are in the memory.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821A0278, font_blocks_update, {
    uint32_t result = ctx.r3.u32;
    // Not in use, or stopped
    if (Load8(kFonts) == 0 || Load8(kFonts + 2) != 0)
        return result;
    Call(ctx, base, font_file_update);
    result = Call(ctx, base, font_load_wanted_letters);
    // The blocks aren't ready. It may also have been stopped just now
    if (Load32(kFontBlocks) == 0 || Load8(kFonts + 2) != 0)
        return result;
    GuestFrame frame(ctx, base, 48);
    const uint32_t holds = frame.Address(0);
    Call(ctx, base, lock_37_take, holds);  // take the lock
    Store32(kFontBlocks + 4, Load32(kFontBlocks + 4) + 1);
    // Each block has 32,768 bytes of the file, and 32 for what is known about it
    for (uint32_t i = 0; i < 8; ++i)
        Call(ctx, base, font_block_update, 0u, kFontBlocks + 8 + i * 32800);
    return Call(ctx, base, font_lock_release, holds);  // give it back
})

// Prepares a shape for the physics that consists of triangles.
//   In:  r3 shape: +44 a second shape in it, +72 the triangles {how many, address}; r4 a number that comes with it
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82262EB0, triangle_shape_initialize, {
    const uint32_t shape = ctx.r3.u32, number = ctx.r4.u32, inner = shape + 44;
    // First the triangles themselves
    const uint32_t result = Call(ctx, base, physics_shapes_prepare, shape + 72);
    // Without any triangle there is no shape
    if (int32_t(Load32(shape + 72)) <= 0)
        return result;
    // The first word of each shape is the address of its functions, +4 and +6 how many use it and how large it is
    // 128 bytes large, and nobody uses it yet
    Store32(shape + 8, 0);
    Store32(shape, 0x820406A8);
    Store32(shape + 16, 0x820011B8);
    Store32(shape + 12, 2);
    Store16(shape + 6, 128);
    Store16(shape + 4, 0);
    // The second shape stands for the same triangles in another way; it gets the first one and the address of the triangles
    const uint32_t made = Call(ctx, base, havok_mopp_shape_construct, inner, shape, Load32(shape + 76));
    Store16(inner + 6, 128);
    Store32(inner + 8, 0);
    Store16(inner + 4, 0);
    Store32(inner, 0x82001408);
    // The number says later which thing in the game this shape belongs to
    Store32(shape + 36, number);
    return made;
})

// Carries out the commands from the network that wait, up to 64.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(820A4A40, network_events_apply, {
    constexpr uint32_t kMost = 64, kSize = 328;
    GuestFrame frame(ctx, base, 21040);
    const uint32_t count = frame.Address(0), events = frame.Address(16);
    Store32(count, 0);
    for (uint32_t i = 0; i < kMost; ++i)
    {
        // Empty: no data, and about no objects
        const uint32_t event = events + i * kSize;
        Call(ctx, base, memory_fill, event + 40, 0u, 200u);
        Call(ctx, base, memory_fill, event + 240, 0u, 72u);
        Store32(event + 276, kNone);
        Store32(event + 272, kNone);
    }
    // Fetch those that wait, then carry them out in the order in which they came
    uint32_t result = Call(ctx, base, session_find_player_changes, Load32(kSimulationWatcher), count, kMost, events);
    const int32_t waiting = int32_t(Load32(count));
    for (int32_t i = 0; i < waiting; ++i)
        result = Call(ctx, base, game_event_send_to_others, events + uint32_t(i) * kSize);
    return result;
})

// Notes how large the picture is, for a view of the game: the whole of it, and the part that a television surely shows.
//   In:  r3 view: +48 and +56 what is used, +68 the whole {top, left, bottom, right}, +76 the sure part, +84 the television
//   Out: r3 a leftover, which nobody uses: the lower end of the sure part
// (name unconfirmed)
H3_REPLACE_INT(82148468, view_set_picture_size, {
    const uint32_t view = ctx.r3.u32, whole = view + 68;
    const uint32_t width = Load32(kScreenWidth), height = Load32(kScreenWidth + 4);
    // The whole picture begins at the top left, at 0
    Store16(whole + 6, width);
    Store16(whole, 0);
    Store16(whole + 2, 0);
    Store16(whole + 4, height);
    // Old televisions hide the edges of the picture, so nothing important may be there: ask for the part that is safe
    Call(ctx, base, screen_get_sure_area, view + 76);
    Call(ctx, base, screen_get_rectangle, view + 84);
    for (uint32_t i = 0; i < 16; i += 2)  // both parts, two bytes for each number
        Store16(view + 48 + i, Load16(whole + i));
    return Load16(view + 80);
})

// Puts the constants of a shader into the commands for the graphics chip: the chip reads them from memory itself.
//   In:  r3 device; r4 the shader: +20 where its list is; r5 where the constants are
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214FA18, device_load_shader_constants, {
    const uint32_t device = ctx.r3.u32, shader = ctx.r4.u32, constants = ctx.r5.u32, start = Load32(shader + 20);
    uint32_t result = device;
    // The shader has no constants of its own
    if (start == 0)
        return result;
    // The list has a head of 20 bytes; the word at +16 says how long it is
    const uint32_t list = shader + start, end = list + 20 + Load32(list + 16);
    // 8 bytes each: {the first constant, how many, where they are}
    for (uint32_t entry = list + 20; entry < end; entry += 8)
    {
        const uint32_t first = Load16(entry), count = Load16(entry + 2);
        // An entry without constants ends the list
        if (count == 0)
            break;
        // The game's address of the constants, and room in the commands
        const uint32_t address = Load32(entry + 4) + constants, place = CommandPlace(ctx, base, device);
        Store32(place + 4, 0xC0022F00);  // "load constants", three words follow
        Store32(place + 8, ChipAddress(address));
        // The chip counts single numbers, the list counts groups of four
        Store32(place + 12, first << 2);
        Store32(place + 16, count);
        Store32(device + 48, place + 16);
        result = place + 16;
    }
    return result;
})

// Puts numbers and words into a text: checks what it gets, and lets another function do the work.
//   In:  r3 where to put the text; r4 how many letters have room; r5 the text with places for them; r6 which language's rules; r7
//        the list of what goes there
//   Out: r3 how many letters it has, or -1
// (name unconfirmed)
H3_REPLACE_INT(82151030, text_print_checked, {
    constexpr uint32_t kWriter = 0x82151200, kBadArgument = 22, kTooLong = 34;
    const uint32_t text = ctx.r3.u32, room = ctx.r4.u32, form = ctx.r5.u32, rules = ctx.r6.u32, list = ctx.r7.u32;
    // Without a text, a place for it, or room there is nothing to do: that is a mistake of whoever calls this
    uint32_t mistake = kBadArgument;
    if (form != 0 && text != 0 && room != 0)
    {
        const int32_t length = int32_t(Call(ctx, base, text_write_formatted, kWriter, text, room, form, rules, list));
        // It went wrong: leave an empty text, not half of one
        if (length < 0)
            Store8(text, 0);
        // -2 means that there wasn't enough room. Everything else is the answer
        if (length != -2)
            return uint32_t(length);
        mistake = kTooLong;
    }
    Store32(Call(ctx, base, crt_errno_address), mistake);  // where this thread notes its last mistake
    // Tell the program that it called this wrongly
    Call(ctx, base, invalid_parameter, 0u, 0u, 0u, 0u, 0u);
    return kNone;
})

// The script function ai_activity_abort: the characters of a group end what they do to pass the time.
//   In:  r3 which function of the scripts; r4 the script's thread; r5 = 1 it is called for the first time.
//        The argument is the group
//   Out: r3 is what the last function leaves, or 0 = the arguments aren't ready
H3_REPLACE_INT(822C70E8, script_ai_activity_abort, {
    const uint32_t threadId = ctx.r4.u32, arguments = ScriptArguments(ctx, base, ctx.r3.u32, threadId, ctx.r5.u32);
    // The arguments aren't ready: the thread works them out first, and then comes back here
    if (arguments == 0)
        return 0;
    GuestFrame frame(ctx, base, 112);
    const uint32_t search = frame.Address(0);  // +0 the character that was found
    // Go through all characters of the group
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), search);
    while (Call(ctx, base, squad_actors_iterator_next, search) != 0)
    {
        const uint32_t actor = Actor(ctx, Load32(search));
        // -1 = nothing
        Store16(actor + 1352, 0xFFFF);
        Store16(actor + 1354, 0xFFFF);
        Store16(actor + 1356, 0xFFFF);
    }
    // The script goes on
    return Call(ctx, base, hs_thread_return, threadId, 0u);
})

// Takes an object out of the map, so that nothing can find or hit it any more. It still exists.
//   In:  r3 object; r4 whether to take its places in the clusters away too
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8231ABC8, object_disconnect_from_map, {
    const uint32_t object = ctx.r3.u32, entry = ObjectEntry(ctx, object), data = Load32(entry + 12), bits = data + 4;
    const bool places = True(ctx.r4.u32);
    constexpr uint32_t kMoves = 0x200, kIsInMap = 0x100;  // things that move are in another list than those that don't
    // What hangs on it has to go as well
    Call(ctx, base, object_update_lights, object, 1u, 0u, 0u, 0u);
    // Take it out of the list that it is in
    const uint32_t list = Load32(ctx.r13.u32) + ((Load32(bits) & kMoves) != 0 ? 12 : 24);
    uint32_t result = Call(ctx, base, data_list_delete_with_references, list, object, data + 80);
    // Now note at both places that it isn't in the map
    Store32(bits, Load32(bits) & ~kIsInMap);
    Store8(entry + 2, Load8(entry + 2) & ~0x40u);
    // Things that move are also noted in every part of the map (cluster) that they touch
    if ((Load32(bits) & kMoves) != 0 && places)
        result = Call(ctx, base, level_shape_free, object);
    return result;
})

// Prepares a part of the menu that shows a text.
//   In:  r3 the part: +200 three texts, +212 how it looks
//   Out: r3 the part
// (name unconfirmed)
H3_REPLACE_INT(824E6438, text_widget_create, {
    const uint32_t widget = ctx.r3.u32, look = widget + 212;
    // It is a usual part of the menu first
    Call(ctx, base, widget_create, widget, 1u);
    Store32(widget, 0x82056258);  // the address of its functions
    // No texts yet, and nothing special about how it looks: -1 = not chosen, 0 = none
    for (uint32_t i = 200; i < 212; i += 4)
        Store32(widget + i, kNone);
    for (uint32_t i = 0; i < 32; i += 4)
        Store32(look + i, 0);
    for (uint32_t i = 48; i < 60; i += 4)
        Store32(look + i, kNone);
    for (uint32_t i = 60; i < 76; i += 4)
        Store32(look + i, 0);
    return widget;
})

// Is the way free from a point into a direction?
//   In:  f1 how far; r4 the point; r5 direction; r7 where to put how far it is free (0 to 1), or 0
//   Out: r3 = 1 nothing is in the way
// (name unconfirmed)
H3_REPLACE_INT(82569028, path_is_free, {
    const uint32_t from = ctx.r4.u32, direction = ctx.r5.u32, out = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t way = frame.Address(0), hit = frame.Address(16);  // `hit` = {.., +4 how far, .., +32 which material}
    // A way of that length in that direction
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(way + i, Single(Real(direction + i) * ctx.f1.f64));
    // No material yet
    Store16(hit + 32, 0xFFFF);
    // Look for the first thing in the way
    double free = Real(kOne);
    Call(ctx, base, [](PPCContext& ctx, uint8_t* base) {
        ctx.r3.u64 = Load64(kLineTestWay);  // the only value that needs a whole register
        collision_test_vector(ctx, base);
    }, 0u, 0u, from, way, kNone, kNone, kNone, hit);
    const bool isFree = !True(ctx.r3.u32);
    // Something is there: how much of the way is free, from 0 to 1?
    if (!isFree)
        free = Real(hit + 4);
    if (out != 0)
        StoreFloat(out, free);
    return isFree ? 1 : 0;
})

// Tells the graphics chip for all 26 textures how sharp those shall be that are seen from the side, and forgets the bones.
//   In:  nothing
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821469E0, textures_set_sharpness, {
    constexpr uint32_t kFilter = 0x8273A278, kSharpness = 0x8273A27C, kBones = 0x8281DC00, kBoneCount = 0x8281DACC;
    // One number for all textures
    Call(ctx, base, device_save_texture_sharpness, Load32(kDevice), Load32(kSharpness));
    // And two bits in each texture's own register, but only if the setting is one that the chip knows
    if (Load32(kFilter) <= 3)
        for (uint32_t i = 0; i < 26; ++i)
        {
            const uint32_t device = Load32(kDevice), texture = device + 1172 + i * 24, changed = device + 28;
            Store32(texture, (Load32(texture) & ~0x18u) | (Load32(kFilter) << 3 & 0x18));
            // One bit for each texture, from the top: this one's registers must be written again
            Store32(changed, Load32(changed) | 0x80000000u >> i);
        }
    // The bones belonged to the model that was drawn before
    Store32(kBones, 0);
    Store32(kBoneCount, 0);
    return 1;
})

// Takes all four weapons away that a character carries.
//   In:  r3 character: +608 of its data the four weapons
//   Out: r3 is what the last function leaves, or the character
// (name unconfirmed)
H3_REPLACE_INT(82328738, unit_drop_all_weapons, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    uint32_t result = object;
    for (uint32_t i = 0; i < 4; ++i)
    {
        if (Load32(data + 608 + i * 4) == kNone)
            continue;
        // Forget it before it is let go, so that the character doesn't carry it any more when others look. Its data is looked up
        // again each time, because letting go of a weapon could move it
        const uint32_t place = Data(ctx, object) + 608 + i * 4, weapon = Load32(place);
        Store32(place, kNone);
        Call(ctx, base, unit_lose_item, object, weapon, 1u);
        Call(ctx, base, object_changed, object, ShiftBit(i + 22) | ShiftBit(i + 18));  // tell the other players' consoles
        result = Call(ctx, base, unit_action_counter_advance, object);
    }
    return result;
})

// A new biped: a character on two legs.
//   In:  r3 biped; r4 is passed on; r5 where to note that it couldn't be prepared
//   Out: r3 = 1
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(82345248, biped_new, {
    const uint32_t object = ctx.r3.u32, failed = ctx.r5.u32, data = Data(ctx, object);
    // How it stands, walks and aims
    Call(ctx, base, biped_teleported);  // gets the same values
    // Nobody and nothing yet
    Store32(data + 1708, kNone);
    Store16(data + 1712, 0xFFFF);
    Store8(data + 1715, 0);
    // Only when this console decides what happens (4 and 5): room for 40 more bytes of its data
    const uint32_t mode = uint32_t(Byte(TlsSlot(ctx, kGame) + 20));
    if (mode - 4 <= 1 && !True(Call(ctx, base, object_header_block_allocate, object, 1344u, 40u, 2u)))
        Store8(failed, 1);
    return 1;
})

// Lets all bodies of an object in the physics find out again what they may touch.
//   In:  r3 the bodies: +4 bits, +32 list (72 bytes each: +64 the body), +36 how many; r4 whether to do that now
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(820E2EC0, bodies_refresh_filter, {
    const uint32_t bodies = ctx.r3.u32;
    const bool now = True(ctx.r4.u32);
    uint32_t result = bodies;
    // They aren't in the physics now
    if ((Load32(bodies + 4) & 8) == 0)
        return result;
    for (int32_t i = 0; i < int32_t(Load32(bodies + 36)); ++i)
    {
        const uint32_t body = Load32(Load32(bodies + 32) + uint32_t(i) * 72 + 64);
        // What it may touch has changed
        result = Call(ctx, base, havok_body_wake, body);
        // It will find out by itself when it moves the next time
        if (!now)
            continue;
        const uint32_t world = Load32(kHavokWorld);
        result = world;  // the original leaves it in r3 for the bodies that it skips
        if (world == 0)
            continue;
        if (Load8(body + 168) == 7)
            continue;  // it can't move
        // Forget two numbers of its filter, tell the world about its group, and add it again (names of these calls unknown)
        const uint32_t group = Load32(body + 144);
        Store16(body + 170, 0);
        Store16(body + 172, 0);
        Call(ctx, base, sub_82645520, world, group);
        const uint32_t numbers = Load32(kHavokWorld) + 733;
        result = Call(ctx, base, direction_fields_set, body + 160, uint32_t(Load8(numbers)), uint32_t(Load8(numbers + 1)),
                      uint32_t(Load8(numbers + 2)));
    }
    return result;
})

// Empties the lists of what is seen in this picture.
//   In:  nothing
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821493C0, visible_lists_clear, {
    constexpr uint32_t kLastCount = kRenderObjects + 0x1FABC;
    // First what was noted for each entry; only as many as were used, which is faster than clearing all
    const uint32_t result = Call(ctx, base, memory_fill, kRenderObjects + 0x1F2BC, 0u, uint32_t(Load16(kLastCount)) * 4);
    // How many are in each of the lists
    for (const uint32_t count : {0x2u, 0x3006u, 0x1640Au, 0x1940Eu, 0x1DC12u, 0x1F1D6u, 0x1F2A2u, 0x1FABCu, 0x1FABEu})
        Store16(kRenderObjects + count, 0);
    // None is chosen
    Store32(kRenderListLevel, kNone);
    return result;
})

// Writes values for the graphics chip's registers into its commands, in several parts if there isn't enough room for all.
//   In:  r3 device: +48 where the next command goes, +52 where the room ends; r4 where the next command goes; r5 the first
//        register; r6 one word before the values; r7 how many; r8 how many must stay together
//   Out: r3 where the next command goes
// (name unconfirmed)
H3_REPLACE_INT(8217A6C0, device_write_registers, {
    const uint32_t device = ctx.r3.u32, together = ctx.r8.u32;
    uint32_t place = ctx.r4.u32, reg = ctx.r5.u32, values = ctx.r6.u32, left = ctx.r7.u32;
    while (true)
    {
        // One word of the room is for the command itself
        const int32_t room = (int32_t(Load32(device + 52) - place) >> 2) - 1;
        // Values that belong together mustn't be cut apart: how many whole groups have room?
        const int32_t groups = together == 0 ? 0 : room / int32_t(together);
        if (groups > 0)
        {
            // Write as many as have room, or all that are left
            uint32_t count = uint32_t(groups) * together;
            if (count >= left)
                count = left;
            left -= count;
            place += 4;
            // The command: how many registers, less one, and which is the first
            Store32(place, (count - 1) << 16 | reg);
            for (uint32_t i = 0; i < count; ++i)
            {
                values += 4;
                place += 4;
                Store32(place, Load32(values));
            }
            reg += count;
        }
        // All are written
        if (left == 0)
            return place;
        // Send off what is there, and go on in a new piece of memory
        Store32(device + 48, place);
        Call(ctx, base, device_begin_command_part, device);  // more room
        place = Load32(device + 48);
    }
})

// Draws the parts of models whose light was worked out before.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8217A778, parts_draw_lit, {
    GuestFrame frame(ctx, base, 16);  // not used, but a function below draws with leftovers of the stack: they must stay the same
    // Those that look the same one after the other, because every change costs the chip time
    SortDrawnParts(ctx, base);
    // How the chip shall draw them
    Call(ctx, base, rasterizer_set_depth_mode, 1u);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 2u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    return DrawParts(ctx, base, 3);
})

// Creates an effect where an object is.
//   In:  r3 object: +192 of its data the position; r4 a number for the effect; r5 and r6 what it hangs on, -1 = nothing; r7 the
//        effect's description, which is filled in here; r8 = 1 it belongs to a player
//   Out: r3 is what the called function answers
// (name unconfirmed)
H3_REPLACE_INT(82342588, effect_create_at_object, {
    const uint32_t object = ctx.r3.u32, number = ctx.r4.u32, on = ctx.r5.u32, part = ctx.r6.u32, effect = ctx.r7.u32;
    const bool belongsToPlayer = ctx.r8.u32 == 1;
    GuestFrame frame(ctx, base, 16);  // not used, but a new effect keeps leftovers of the stack: they must stay the same
    // Where it is and what it is
    Store32(effect + 4, number);
    Copy(effect + 12, Data(ctx, object) + 192, 12);
    // Bit 2 = it belongs to a player
    Store32(effect, belongsToPlayer ? Load32(effect) | 4 : Load32(effect) & ~4u);
    // It hangs on something and moves with it. Bit 0 says so
    if (on != kNone)
    {
        Store32(effect + 8, on);
        Store16(effect + 32, part);
        Store32(effect, Load32(effect) | 1);
    }
    return Call(ctx, base, effect_make, effect);
})

// Prepares what is needed to draw a text.
//   In:  r3 the text's style: +8 which font, +12 the font itself, +20 how large, +28 color; r4 and r5 two numbers; r6 where to put
//        it, 76 bytes
//   Out: r3 whether there is such a font
// (name unconfirmed)
H3_REPLACE_INT(82189CA0, text_drawing_initialize, {
    const uint32_t style = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, out = ctx.r6.u32;
    // Begin with zeros
    Call(ctx, base, memory_fill, out, 0u, 76u);
    // Where the text goes; both the place where it begins and the one where it is now
    Store32(out + 4, second);
    Store32(out + 24, first);
    Store32(out + 28, first);
    Copy(out + 32, style + 28, 16);  // the text's color {opacity, red, green, blue}
    Copy(out + 48, 0x8203AC90, 16);  // its shadow's
    // Letters are as wide as they are high
    const uint32_t size = Load32(style + 20);
    Store32(out + 64, size);
    Store32(out + 68, size);
    // Look the font up, and keep it in the style for the next time
    const uint32_t font = Call(ctx, base, font_get, Load32(style + 8));
    Store32(style + 12, font);
    return font != 0 ? 1 : 0;
})

// Begins a view of the menu: the whole picture, nothing drawn yet.
//   In:  r3 view: +4 the camera, +72 its area, +664 the picture that is drawn into; r5 that picture
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8218F918, menu_view_begin, {
    const uint32_t view = ctx.r3.u32, picture = ctx.r5.u32, camera = view + 4;
    // The whole picture, and the camera for flat things
    Store32(view + 664, picture);
    Call(ctx, base, view_set_picture_size, camera);
    Call(ctx, base, camera_init_from, camera, 0u);
    GuestFrame frame(ctx, base, 64);
    const uint32_t area = frame.Address(0), again = frame.Address(8);
    const uint64_t whole = Load64(view + 72);  // {top, left, bottom, right}, two bytes each
    const double zero = Real(kZero);
    // Draw everywhere in it (the area), with nothing hidden in front or behind (from 0 to 1)
    Store32(kTargetsShare, 0);
    Store64(again, whole);
    Store64(area, whole);
    ctx.f2.f64 = Real(kOne);
    ctx.f1.f64 = zero;
    Call(ctx, base, render_set_view_part, area);
    Store64(kDrawnArea + 8, whole);
    uint32_t result = Call(ctx, base, device_set_rectangle, again);
    Store64(kDrawnArea, whole);
    // Draw into this view's picture, unless that is so already
    if (const uint32_t wanted = Load32(view + 664); Load32(kColorTargets) != wanted)
    {
        Call(ctx, base, render_target_choose, 0u, wanted);
        ctx.f1.f64 = zero;
        result = Call(ctx, base, picture_clear, 15u, 0u);  // empties it; the third is the float's place
    }
    return result;
})

// Hears what the other threads have sent about sounds, in the order in which it was sent.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821FAD80, sound_messages_receive, {
    // Take the whole list at once. Other threads can go on sending meanwhile
    uint32_t message = Call(ctx, base, __imp__InterlockedFlushSList, kSoundsSent), result = message;
    // The newest one is the first: turn the list around
    uint32_t oldest = 0;
    while (message != 0)
    {
        const uint32_t next = Load32(message);
        Store32(message, oldest);
        oldest = message;
        message = next;
    }
    GuestFrame frame(ctx, base, 64);
    const uint32_t values = frame.Address(0);
    // Now in the right order
    for (message = oldest; message != 0;)
    {
        // A message is {the next one, what it is about, .., two values}
        Store32(values, Load32(message + 4));
        Store32(values + 8, Load32(message + 12));
        Store32(values + 4, Load32(message + 16));
        Call(ctx, base, looping_sound_release, kSoundVoices, values);
        // Read which one is next before this one goes back to the free ones
        const uint32_t next = Load32(message);
        result = Call(ctx, base, InterlockedPushEntrySList, kSoundMessagesFree, message);
        message = next;
    }
    return result;
})

// The script function random_range: a random number between two others.
//   In:  r3 which function of the scripts; r4 the script's thread; r5 = 1 it is called for the first time.
//        The arguments are the two numbers
//   Out: r3 is what the last function leaves, or 0 = the arguments aren't ready
H3_REPLACE_INT(822BFB80, script_random_range, {
    const uint32_t threadId = ctx.r4.u32, arguments = ScriptArguments(ctx, base, ctx.r3.u32, threadId, ctx.r5.u32);
    // The arguments aren't ready: the thread works them out first, and then comes back here
    if (arguments == 0)
        return 0;
    const int32_t least = Short(arguments), most = Short(arguments + 4);
    // 0 to 65535, from the random numbers that are the same on every console and in every replay
    const uint32_t chance = NextRandom(TlsSlot(ctx, kRandomSeed)) >> 16;
    // Stretch that over the range. `most` itself never comes out
    const uint32_t number = (uint32_t(most - least) * chance >> 16) + uint32_t(least);
    return Call(ctx, base, hs_thread_return, threadId, number << 16);  // the answer is a short number, which lies in the upper half
})

// The script function biped_force_ground_fitting_on: a character's feet always follow the ground, or only when needed.
//   In:  r3 which function of the scripts; r4 the script's thread; r5 = 1 it is called for the first time.
//        The arguments are {the character, on}
//   Out: r3 is what the last function leaves, or 0 = the arguments aren't ready
H3_REPLACE_INT(822DDE50, script_biped_force_ground_fitting_on, {
    const uint32_t threadId = ctx.r4.u32, arguments = ScriptArguments(ctx, base, ctx.r3.u32, threadId, ctx.r5.u32);
    // The arguments aren't ready: the thread works them out first, and then comes back here
    if (arguments == 0)
        return 0;
    // Does the object exist, and is it a character?
    if (const uint32_t object = Load32(arguments); object != kNone)
        if (const uint32_t entry = ObjectEntry(ctx, object); Load8(entry + 3) == 0)  // type 0: a character
        {
            const uint32_t bits = Load32(entry + 12) + 1096;
            Store16(bits, Load8(arguments + 4) != 0 ? Load16(bits) | 0x2000 : Load16(bits) & ~0x2000u);
        }
    // The script goes on, also if there was nothing to switch
    return Call(ctx, base, hs_thread_return, threadId, 0u);
})

// Puts an object into another one's hand or on its back.
//   In:  r3 object; r4 the other one; r5 the name of the place in its model, or 0; r6 the place in the object's own model
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8235CE88, object_put_on_other, {
    const uint32_t object = ctx.r3.u32, other = ctx.r4.u32, place = ctx.r5.u32, own = ctx.r6.u32, data = Data(ctx, object);
    uint32_t result = object;
    if (Load32(data + 16) != kNone)
        result = Call(ctx, base, objects_detach, object);  // it hangs on something: let go first
    // Say what it is doing now
    Store8(data + 353, 1);
    // Hang it on the other one
    if (place != 0)
        result = Call(ctx, base, object_attach_to_marker, other, place, object, own);
    // Some characters hide what they carry
    if ((Load32(TagData(Load32(Data(ctx, other))) + 248) & 0x20) != 0)
        result = Call(ctx, base, object_set_hidden, object, 1u);
    return result;
})

// Takes an entry out of a chain of particles.
//   In:  r3 the entry, 20 bytes each {.., +4 the one before it, +8 the one after it}; r4 whether to delete all after it too
//   Out: r3 is what the last function leaves, or the entry
// (name unconfirmed)
H3_REPLACE_INT(8214AAA0, particle_chain_delete, {
    const uint32_t handle = ctx.r3.u32;
    const bool all = True(ctx.r4.u32);
    // The end of the chain
    if (handle == kNone)
        return handle;
    const uint32_t entry = TlsElement(ctx, tls::kParticleGpuRows, handle, 20);
    // Join the ones before and after it with each other
    if (const uint32_t before = Load32(entry + 4); before != kNone)
        Store32(TlsElement(ctx, tls::kParticleGpuRows, before, 20) + 8, Load32(entry + 8));
    if (const uint32_t after = Load32(entry + 8); after != kNone)
        Store32(TlsElement(ctx, tls::kParticleGpuRows, after, 20) + 4, Load32(entry + 4));
    // The function calls itself for the one after it, which does the same, up to the end of the chain
    if (all)
        Call(ctx, base, particle_chain_delete, Load32(entry + 8), 1u);
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kParticleGpuRows), handle);
})

// Tells the graphics chip to read a piece of memory anew, because the program has changed it, and to wait until that is done.
//   In:  r3 device; r4 address; r5 how many bytes
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8214DD20, device_forget_memory, {
    const uint32_t device = ctx.r3.u32, address = ChipAddress(ctx.r4.u32), size = ctx.r5.u32;
    // Room for eleven words of commands
    uint32_t place = CommandPlace(ctx, base, device);
    // Whole blocks of 4096 bytes
    const uint32_t first = address & ~0xFFFu, length = ((address + size + 0xFFF) & ~0xFFFu) - first;
    constexpr uint32_t kStatus = 0x0A31;  // the register that says whether it is done: its top bit
    for (const uint32_t word : {
             kStatus, 0x03000200u,             // everything that the chip has read before
             0x00010A2Fu, length, first,       // two registers: how much and where
             0xC0043C00u, 3u, kStatus,         // "wait until this register ...
             0u, 0x80000000u, 8u})             // ... & 0x80000000 is 0", and look every 8 rounds
    {
        place += 4;
        Store32(place, word);
    }
    Store32(device + 48, place);
    return 0;
})

// Writes those registers of the graphics chip that have changed into its commands.
//   In:  r3 device; r4 64 bits: which ones have changed, the first one on top; r5 the first register; r6 all values
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214FC08, device_write_changed_registers, {
    const uint32_t device = ctx.r3.u32;
    uint64_t changed = ctx.r4.u64;
    uint32_t reg = ctx.r5.u32, value = ctx.r6.u32 - 4, place = Load32(device + 48), result = device;
    do
    {
        // Skip those that haven't changed. How many follow that have?
        const int same = std::countl_zero(changed);
        reg += uint32_t(same);
        value += uint32_t(same) * 4;
        changed = same < 64 ? changed << same : 0;
        const int count = std::countl_one(changed);
        // Not enough room? The other function writes them in several parts, and may begin a new block with another end (+52)
        if (place + uint32_t(count) * 4 >= Load32(device + 52))
            place = result = Call(ctx, base, device_write_registers, device, place, reg, value, uint32_t(count), 1u);
        else
        {
            // The command (how many registers, less one, and which is the first), then the values
            Store32(place + 4, uint32_t(count - 1) << 16 | reg);
            Copy(place + 8, value + 4, uint32_t(count) * 4);
            place += 4 + uint32_t(count) * 4;
        }
        // Go on behind them
        reg += uint32_t(count);
        value += uint32_t(count) * 4;
        changed = count < 64 ? changed << count : 0;
    } while (changed != 0);
    Store32(device + 48, place);
    return result;
})

// Prepares the graphics chip's edge smoothing as this game wants it.
//   In:  nothing
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82170958, device_reset_drawing_modes, {
    const uint32_t device = Load32(kDevice), modes = device + 10560, kind = device + 10580, changed = device + 20;
    // Set four of the bits, clear all others that the game doesn't use
    Store32(modes, ((Load32(modes) | 0x33) & ~0xCu) & 0x000100FF);
    // The lowest three bits: 4
    Store32(kind, (Load32(kind) & ~7u) | 4);
    Store32(changed, Load32(changed) | 0x108);  // these two must be written again
    return Call(ctx, base, device_reset_drawing_modes_helper, device, 0u);
})

// Reads a text into a list of what is in it: letters, buttons, commands.
//   In:  r3 the text; r5 the list, 4 bytes each; r6 how many have room; r7 where to put how many bytes were read, or 0
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82189A68, text_parse_all, {
    constexpr uint32_t kRules = 0x820330B8;
    uint32_t out = ctx.r5.u32;
    int32_t room = int32_t(ctx.r6.u32);
    const uint32_t readOut = ctx.r7.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t text = frame.Address(0), found = frame.Address(4), bytes = frame.Address(8), several = frame.Address(16);
    uint32_t read = 0, result = ctx.r3.u32;
    Store32(text, result);  // moves on with each call
    // Letter by letter: one place of the text can also stand for several entries, such as the name of a button
    while (room > 0)
    {
        result = Call(ctx, base, text_read_piece, Load32(text), kRules, text, bytes, several, 8u, found);
        const int32_t count = int32_t(Load32(found));
        // The usual case is one entry, which is the answer itself
        Store32(out, result);
        if (count >= room)
        {
            Store32(out, 0);  // no more room: the end
            break;
        }
        read += Load32(bytes);
        // Several: they are in their own list
        if (count > 1)
            result = Call(ctx, base, memory_copy, out, several, 32u);
        if (Load32(out) == 0)
            break;  // the text's end
        room -= count;
        out += uint32_t(count) * 4;
    }
    // Tell how far it got, if somebody wants to know
    if (readOut != 0)
        Store32(readOut, read);
    return result;
})

// Ends the innermost question "was anything of this drawn?", and goes back to the one around it.
//   In:  r3 device: +12040 64 bits: which questions are open, +12048 a stack of them (one byte each), +12113 how many; r4 bit 0:
//        the chip needn't be told
//   Out: r3 is what the called function leaves, or the device
// (name unconfirmed)
H3_REPLACE_INT(8218F208, device_end_question, {
    const uint32_t device = ctx.r3.u32, depth = device + 12113, open = device + 12040, stack = device + 12048;
    const uint32_t count = Load8(depth), question = Load8(stack + count) & 63;
    uint32_t result = device;
    // One question less is open
    Store8(depth, count - 1);
    // Tell the chip that this one is over
    if ((ctx.r4.u32 & 1) == 0)
    {
        const uint32_t place = Load32(device + 48);
        // Make room first if there isn't enough
        const uint32_t to = place > Load32(device + 56) ? (result = Call(ctx, base, device_begin_command_part, device)) : place;
        Store32(to + 4, 0xC0002300);  // "which question", one word follows
        Store32(to + 8, 0x100 | question);
        // It isn't open any more
        const uint64_t others = Load64(open) & ~(uint64_t(1) << question);
        Store32(device + 48, to + 8);
        Store64(open, others);
    }
    // Which one counts now: the one around it, if there is one
    const uint32_t now = Load8(depth), current = device + 10672;
    Store32(current, now != 0 ? 1 | (uint32_t(Load8(stack + now)) << 1 & 0xFE) : question << 1);
    Store32(device + 24, Load32(device + 24) | 8);  // this register must be written again
    return result;
})

// Finds the first place in a vehicle where a driver can sit.
//   In:  r3 object; r4 where to put the vehicle, or 0
//   Out: r3 which place, or -1
// (name unconfirmed)
H3_REPLACE_INT(823548E8, vehicle_find_driver_seat, {
    const uint32_t out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 816);
    const uint32_t count = frame.Address(0), seats = frame.Address(16);  // 12 bytes each: {vehicle, which, its description}
    // Which vehicle is it, and which seats does it have?
    Store16(count, 0);
    const uint32_t vehicle = Call(ctx, base, object_get_outermost_vehicle, ctx.r3.u32);
    Call(ctx, base, vehicle_list_seats, vehicle, seats, count, 64u, 0u);
    // The first one with the mark for a driver is the answer
    uint32_t which = kNone, whose = kNone;
    for (int32_t i = 0; i < Short(count); ++i)
        if ((Load32(Load32(seats + uint32_t(i) * 12 + 8)) & 4) != 0)  // bit 2: for a driver
        {
            which = uint32_t(i);
            whose = Load32(seats + uint32_t(i) * 12);
            break;
        }
    // A seat can also belong to something that is mounted on the vehicle, so say whose it is
    if (out != 0)
        Store32(out, whose);
    return which;
})

// Prepares a part of the menu that shows a picture.
//   In:  r3 the part: +200 three texts, +212 how it looks
//   Out: r3 the part
// (name unconfirmed)
H3_REPLACE_INT(824E4CB0, picture_widget_create, {
    const uint32_t widget = ctx.r3.u32, look = widget + 212;
    // It is a usual part of the menu first
    Call(ctx, base, widget_create, widget, 0u);
    Store32(widget, 0x820561C0);  // the address of its functions
    // No texts yet, and nothing special about how it looks: -1 = not chosen, 0 = none
    for (uint32_t i = 200; i < 212; i += 4)
        Store32(widget + i, kNone);
    for (uint32_t i = 0; i < 32; i += 4)
        Store32(look + i, 0);
    Store32(look + 48, kNone);
    for (uint32_t i = 52; i < 80; i += 4)
        Store32(look + i, 0);
    return widget;
})

// Draws the parts of models that are lit while they are drawn.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821752E8, parts_draw_unlit, {
    GuestFrame frame(ctx, base, 16);  // not used, but a function below draws with leftovers of the stack: they must stay the same
    // How the chip shall draw them
    Call(ctx, base, rasterizer_set_depth_mode, 0u);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 2u);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);
    Call(ctx, base, device_set_color_write_mask_1, Load32(kDevice), 15u);
    // Those that look the same one after the other, because every change costs the chip time
    SortDrawnParts(ctx, base);
    return DrawParts(ctx, base, 1);
})
