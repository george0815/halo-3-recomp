// Medium-sized functions from many places: lists that several threads share, what is told to the graphics chip, animations,
// particles, and what objects hold.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "objects/shared_lock.h"
#include "replace.h"
#include "types/graphics_names.h"

#include <cmath>
#include <cstdint>
#include <optional>

// The console's: take a whole list at once, and locks
PPC_EXTERN_FUNC(__imp__InterlockedFlushSList);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
PPC_EXTERN_FUNC(__imp__KfReleaseSpinLock);
PPC_EXTERN_FUNC(__imp__KfAcquireSpinLock);

PPC_EXTERN_FUNC(sub_82084740);  // data_iterator_next
PPC_EXTERN_FUNC(sub_82084AF0);
PPC_EXTERN_FUNC(sub_82085528);  // datum_delete
PPC_EXTERN_FUNC(sub_82086FF0);  // format_get_element_sizes
PPC_EXTERN_FUNC(sub_82090958);
PPC_EXTERN_FUNC(sub_820928B0);  // controllers_get_active_mask
PPC_EXTERN_FUNC(sub_8209BB88);
PPC_EXTERN_FUNC(sub_8209E788);  // structure_bsp_leaf_get_cluster_reference
PPC_EXTERN_FUNC(sub_820A39F0);
PPC_EXTERN_FUNC(sub_820A8988);  // object_changed
PPC_EXTERN_FUNC(sub_820AB8A0);  // hs_thread_return
PPC_EXTERN_FUNC(sub_820AE098);  // object_or_carrying_vehicle
PPC_EXTERN_FUNC(sub_820B33D8);
PPC_EXTERN_FUNC(sub_820BBEE0);  // actor_set_flags_1720_2616
PPC_EXTERN_FUNC(sub_820D4C50);  // ai_handle_get_actor
PPC_EXTERN_FUNC(sub_820D5140);  // actor_find_command_script
PPC_EXTERN_FUNC(sub_820E3258);
PPC_EXTERN_FUNC(sub_820E5580);  // equipment_get_remaining_charges
PPC_EXTERN_FUNC(sub_8210FF88);
PPC_EXTERN_FUNC(sub_82113B00);
PPC_EXTERN_FUNC(sub_821145A8);
PPC_EXTERN_FUNC(sub_8211AE50);
PPC_EXTERN_FUNC(sub_8211BBC8);
PPC_EXTERN_FUNC(sub_8211C3E0);
PPC_EXTERN_FUNC(sub_82120E88);  // object_update_node_functions
PPC_EXTERN_FUNC(sub_82145CA0);
PPC_EXTERN_FUNC(sub_82146298);
PPC_EXTERN_FUNC(sub_82147D38);
PPC_EXTERN_FUNC(sub_8214BCF0);  // effect_inputs_update
PPC_EXTERN_FUNC(sub_8214C8A8);
PPC_EXTERN_FUNC(sub_8214CE18);  // device_set_color_write_mask_0
PPC_EXTERN_FUNC(sub_8214CE50);  // device_set_color_write_mask_1
PPC_EXTERN_FUNC(sub_8214D5B0);
PPC_EXTERN_FUNC(sub_82152178);
PPC_EXTERN_FUNC(sub_82154818);
PPC_EXTERN_FUNC(sub_82159F78);
PPC_EXTERN_FUNC(sub_82161398);
PPC_EXTERN_FUNC(sub_82162750);  // render_state_clear_pending
PPC_EXTERN_FUNC(sub_821677A0);  // bitmap_get_image_texture
PPC_EXTERN_FUNC(sub_82167948);
PPC_EXTERN_FUNC(sub_82167BE0);  // device_set_texture_clamp
PPC_EXTERN_FUNC(sub_82168258);
PPC_EXTERN_FUNC(sub_82168618);
PPC_EXTERN_FUNC(sub_821689E8);  // device_set_depth_test_enable
PPC_EXTERN_FUNC(sub_82168B98);  // device_set_blend_enable
PPC_EXTERN_FUNC(sub_8216D438);
PPC_EXTERN_FUNC(sub_8216F878);  // device_set_depth_write_enable
PPC_EXTERN_FUNC(sub_8216F898);  // device_set_depth_function
PPC_EXTERN_FUNC(sub_8216FD28);
PPC_EXTERN_FUNC(sub_82170958);
PPC_EXTERN_FUNC(sub_82170A18);
PPC_EXTERN_FUNC(sub_82172B88);  // render_reset_debug_state
PPC_EXTERN_FUNC(sub_82172C48);
PPC_EXTERN_FUNC(sub_82179550);  // device_set_loop_constants
PPC_EXTERN_FUNC(sub_8217A188);
PPC_EXTERN_FUNC(sub_8217F118);
PPC_EXTERN_FUNC(sub_8217FD48);
PPC_EXTERN_FUNC(sub_8218E800);  // rectangle2d_scale
PPC_EXTERN_FUNC(sub_8218FF60);
PPC_EXTERN_FUNC(sub_82195E88);
PPC_EXTERN_FUNC(sub_8219EC48);
PPC_EXTERN_FUNC(sub_8219F488);
PPC_EXTERN_FUNC(sub_8219F5D8);
PPC_EXTERN_FUNC(sub_8219F660);
PPC_EXTERN_FUNC(sub_821A0320);
PPC_EXTERN_FUNC(sub_821AEB68);
PPC_EXTERN_FUNC(sub_821E61C0);
PPC_EXTERN_FUNC(sub_821F7568);
PPC_EXTERN_FUNC(sub_821F7750);
PPC_EXTERN_FUNC(sub_821F7BB0);  // counted_datum_release
PPC_EXTERN_FUNC(sub_821FA018);
PPC_EXTERN_FUNC(sub_821FA1A8);
PPC_EXTERN_FUNC(sub_8221D6C0);
PPC_EXTERN_FUNC(sub_82249E28);  // timed_value_raise
PPC_EXTERN_FUNC(sub_8225EEB8);
PPC_EXTERN_FUNC(sub_822605B0);
PPC_EXTERN_FUNC(sub_8228DBC0);
PPC_EXTERN_FUNC(sub_822B5558);
PPC_EXTERN_FUNC(sub_822B6698);
PPC_EXTERN_FUNC(sub_8231ACF8);  // object_wake_physics
PPC_EXTERN_FUNC(sub_8231E6B0);
PPC_EXTERN_FUNC(sub_82327B38);  // unit_seat_test_flag
PPC_EXTERN_FUNC(sub_823282F0);
PPC_EXTERN_FUNC(sub_8232A060);
PPC_EXTERN_FUNC(sub_8232A6B0);  // unit_action_counter_advance
PPC_EXTERN_FUNC(sub_823476E8);
PPC_EXTERN_FUNC(sub_8234EBA0);
PPC_EXTERN_FUNC(sub_82352538);  // sound_get_duration_ticks
PPC_EXTERN_FUNC(sub_823531B0);
PPC_EXTERN_FUNC(sub_8235C440);
PPC_EXTERN_FUNC(sub_8235CDA0);
PPC_EXTERN_FUNC(sub_82388D68);
PPC_EXTERN_FUNC(sub_824470D0);
PPC_EXTERN_FUNC(sub_82459200);
PPC_EXTERN_FUNC(sub_824613F0);  // decal_delete
PPC_EXTERN_FUNC(sub_82469638);
PPC_EXTERN_FUNC(sub_8246B000);
PPC_EXTERN_FUNC(sub_82488B10);  // screen_update_aspect_scale
PPC_EXTERN_FUNC(sub_824FBA58);  // command_script_order_begin
PPC_EXTERN_FUNC(sub_8251B420);
PPC_EXTERN_FUNC(sub_8254AA10);
PPC_EXTERN_FUNC(sub_82564E60);
PPC_EXTERN_FUNC(sub_8257F340);  // table_shared_flags_update
PPC_EXTERN_FUNC(sub_825826A8);
PPC_EXTERN_FUNC(sub_8258E090);
PPC_EXTERN_FUNC(sub_8258E5C0);
PPC_EXTERN_FUNC(sub_8259F9E0);
PPC_EXTERN_FUNC(sub_825A3A10);
PPC_EXTERN_FUNC(sub_825A4E88);
PPC_EXTERN_FUNC(sub_825A5C20);
PPC_EXTERN_FUNC(sub_825A5C50);
PPC_EXTERN_FUNC(sub_82625A48);

namespace
{
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    namespace shaders = h3::native::shaders;  // the game's own shaders
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    namespace vertex_types = h3::native::vertex_types;  // what is known about each corner
    using namespace h3::native::objects::call_helpers;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kScenario = 0x827CFF08;   // the address of the map's own data
    constexpr uint32_t kNoStatesKept = 0x8281DAB8;  // set while the chip may keep something that must be told anew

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
        constexpr uint32_t kDrawing = 0x829E7EA0 + 0x30E70;  // the address of what is drawn in this picture
        const uint32_t list = frame.Address(32), drawing = Load32(kDrawing);
        Store16(frame.Address(6), material);
        Store32(frame.Address(20), Load32(drawing + 0x2FC48));
        Store32(frame.Address(12), Load32(drawing + 0x2FC44));
        Store32(list, frame.Address(48));  // where there is room for it
        return Call(ctx, base, sub_82154818, list, kind, bits, from, cluster, position, Load32(drawing + 0x2FC44),
                    Load32(drawing + 0x2FC6C));
    }
}

// Gets memory for one of the console's libraries. While a level is loaded, one kind of it comes from a piece that was set apart.
//   In:  r3 how many bytes; r4 what for: the second byte says who asks
//   Out: r3 the memory, or 0
// (name unconfirmed)
H3_REPLACE_INT(821988A8, library_memory_get, {
    constexpr uint32_t kApart = 0x828A1EB8;  // {in use, .., +4 for whom, +8 where, +12 how much, +16 how much is used}
    constexpr uint32_t kSound = 130;
    const uint32_t size = ctx.r3.u32, what = ctx.r4.u32, who = what >> 16 & 0xFF;
    Store32(ctx.r1.u32 + 28, what);  // where the caller has left room for it
    // The sound library has a store of its own
    if (who == kSound)
        return Call(ctx, base, sub_821AEB68, size, what);
    // Nothing was set apart, or it is for somebody else: the usual store
    if (Load8(kApart) == 0 || Load32(kApart + 4) != who)
        return Call(ctx, base, sub_825826A8, size, what);
    // 16 bytes in each step
    const uint32_t start = Load32(kApart + 8), place = (Load32(kApart + 16) + start + 15) & ~15u, used = place - start + size;
    // It doesn't fit any more
    if (int32_t(used) > int32_t(Load32(kApart + 12)))
        return 0;
    Store32(kApart + 16, used);
    return place;
})

// Hears from the other threads which buttons were pressed or let go, in the order in which it happened.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82080000, button_messages_receive, {
    constexpr uint32_t kSent = 0x829E7480, kFree = kSent + 8, kButtons = 100, kPressed = 0xF9A0;
    uint32_t message = Call(ctx, base, __imp__InterlockedFlushSList, kSent), result = message;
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
        const uint32_t bits = TlsSlot(ctx, kButtons) + kPressed, bit = ShiftBit(uint32_t(Byte(message + 6)));
        Store8(bits, Load16(message + 4) != 0 ? Load8(bits) | bit : Load8(bits) & ~bit);
        const uint32_t next = Load32(message);
        result = Call(ctx, base, sub_8259F9E0, kFree, message);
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
    Call(ctx, base, sub_82161398, texture, part, level, lineOut, passed, rows, startOut, size);
    // The format (the lowest six bits) says how many bytes one point takes
    Call(ctx, base, sub_82086FF0, Load32(texture + 32) & 63, size, depth);
    Store32(lineOut, Load32(lineOut) * Load32(depth));
    // The chip mixes the lines of a picture in memory, so the real place has to be worked out
    const uint32_t height = Load32(rows);
    Store32(frame.Address(4), 0x02000000);
    const uint32_t start = Call(ctx, base, sub_82145CA0, texture, 14u, level, Load32(texture + 32) & ~0xFFFu,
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
    const uint32_t result = Call(ctx, base, sub_82179550, Load32(kDevice), 0u, numbers, 1u);
    // The same as a real number, for the other kind of shaders
    const uint32_t device = Load32(kDevice);
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(device + 6288 + i, Single(double(int32_t(count))));
    // This row of numbers must be sent again
    Store64(device + 8, Load64(device + 8) | uint64_t(1) << 59);
    // Without bones that is all
    if (int32_t(count) <= 0)
        return result;
    // Which registers change is one number of 64 bits: 21 groups of them
    return Call(ctx, base, [](PPCContext& ctx, uint8_t* base) {
        ctx.r7.u64 = uint64_t(0x1FFFFF) << 39;
        sub_8217A188(ctx, base);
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
    constexpr uint32_t kScriptThreads = 108;
    const uint32_t threadId = ctx.r4.u32, arguments = ScriptArguments(ctx, base, ctx.r3.u32, threadId, ctx.r5.u32);
    // The arguments aren't ready: the thread works them out first, and then comes back here
    if (arguments == 0)
        return 0;
    // Which character runs this script, and may the script give it orders?
    const uint32_t thread = TlsElement(ctx, kScriptThreads, threadId, 1316);
    const uint32_t actor = Call(ctx, base, sub_820D4C50, Load32(thread + 32));
    if (actor != kNone)
        if (const uint32_t order = Call(ctx, base, sub_820D5140, actor, threadId, 0u); order != kNone)
        {
            const double first = Real(arguments), second = Real(arguments + 4);
            // Order number 10 is "jump"
            const uint32_t goal = Call(ctx, base, sub_824FBA58, order, 10u, 1u);
            StoreFloat(goal + 4, first);
            StoreFloat(goal + 8, second);
            Store32(thread + 8, uint32_t(-3));
        }
    // The script goes on when the character has done it (-3), or at once if there is nobody to order
    return Call(ctx, base, sub_820AB8A0, threadId, 0u);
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
    return Call(ctx, base, sub_8231E6B0, outermost);
})

// Lets all parts of an object break that were hit hard enough, except for one.
//   In:  r3 object; r4 to r6 who did it and how; r7 the part that isn't meant
//   Out: r3 is what the last function leaves, or the object
// (name unconfirmed)
H3_REPLACE_INT(82349888, object_break_parts, {
    const uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, except = ctx.r7.u32;
    const uint32_t data = Data(ctx, object), definition = TagData(Load32(data));
    constexpr uint32_t kShallBreak = 2;
    uint32_t result = object;
    for (int32_t i = 0; i < int32_t(Load32(definition + 1116)); ++i)
    {
        const uint32_t part = data + 440 + uint32_t(i) * 52;
        // Not this one, or it wasn't hit hard enough
        if (uint32_t(i) == except || (Load16(part) & kShallBreak) == 0)
            continue;
        // Break it, and take the mark away, so that it doesn't break twice
        result = Call(ctx, base, sub_8234EBA0, object, uint32_t(int32_t(int16_t(i))), a, b, c);
        Store16(part, Load16(part) & ~kShallBreak);
    }
    // No part waits for this any more
    Store16(data + 372, Load16(data + 372) & ~1u);
    return result;
})

// Goes on with all sounds that belong to objects, and ends those whose time is over.
//   In:  nothing
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8212A0B8, object_sounds_update, {
    constexpr uint32_t kSounds = 0x827E3654;  // the address of the table: {.., +4 bit 0: it is over, +8 its data}, 20 bytes each
    GuestFrame frame(ctx, base, 64);
    const uint32_t search = frame.Address(4), handle = search + 4;
    BeginTableSearch(search, Load32(kSounds));
    for (uint32_t entry; (entry = Call(ctx, base, sub_82084740, search)) != 0;)
    {
        const uint32_t sound = Load32(handle);
        // Not over yet? Then ask whether it should be now
        if ((Load16(entry + 4) & 1) == 0)
        {
            if (True(Call(ctx, base, sub_821FA018, sound)))
                Call(ctx, base, sub_821FA1A8, sound, 1u);
            continue;
        }
        // It is over: let go of the sound first, then of the entry itself
        const uint32_t data = Element(Load32(kSounds), sound, 20) + 8;
        if (Load32(data) != kNone)
        {
            Call(ctx, base, sub_821F7BB0, Load32(data));
            Store32(data, kNone);
        }
        Call(ctx, base, sub_82085528, Load32(kSounds), sound);
    }
    return 0;
})

// Tells how large the picture is, and how large the part is that a television surely shows.
//   In:  r3 where to put the first, or 0; r5 where to put the second, or 0: {top, left, bottom, right}, two bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218E730, screen_get_areas, {
    constexpr uint32_t kScreen = 0x828C46DC, kStretch = 0x8273042C;  // {across, down}
    const uint32_t whole = ctx.r3.u32, sure = ctx.r5.u32, area = Load32(kScreen) + 52;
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
    Call(ctx, base, sub_82488B10);
    const double one = Real(kOne);
    Store64(scale, Load64(kStretch));
    StoreFloat(scale, Single(one / Real(kStretch)));
    StoreFloat(scale + 4, Single(one / Real(scale + 4)));
    for (uint32_t i = 0; i < 8; i += 2)
        Store16(sure + i, Load16(area + i));
    return Call(ctx, base, sub_8218E800, sure, scale);
})

// Looks after the game's file of fonts (font_package.bin): opens it again if that was asked for, or if reading it has failed.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821A0A10, font_file_update, {
    // The file of fonts {in use, +1 it was asked for, +3 broken, +8 how often it failed, .., +336 and +340 it is being read}
    constexpr uint32_t kState = 0x8293DDF0;
    // Nothing to do, unless it is being read or is broken
    if (!((Load32(kState + 340) != 0 && Load32(kState + 336) != 0) || Load8(kState + 3) != 0))
        return ctx.r3.u32;
    // It was asked for
    if (Load8(kState + 1) != 0)
    {
        if (Call(ctx, base, sub_8219F660) != kNone)
        {
            Call(ctx, base, sub_8219F5D8, kNone);
            Call(ctx, base, sub_8219F488);
        }
        Store8(kState + 1, 0);
    }
    // It counts how often in a row this was needed. Three times means that the file is broken
    uint32_t times = Load32(kState + 8);
    if (int32_t(times) >= 3)
    {
        if (Load8(kState + 3) == 0)
            Store8(kState + 3, 1);
        Call(ctx, base, sub_8246B000);
        times = 0;  // the called function leaves 0 where the number was. (It doesn't come back if there is something to do)
    }
    Store32(kState + 8, times + 1);
    return Call(ctx, base, sub_821A0320);
})

// Drops the thing that a character holds in the second hand.
//   In:  r3 character: +640 of its data that thing
//   Out: r3 is what the last function leaves, or the character
// (name unconfirmed)
H3_REPLACE_INT(82328220, unit_drop_second_weapon, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), held = Load32(data + 640);
    constexpr uint32_t kIsClient = 4;  // another console decides what happens
    // Nothing there, or it isn't ours to decide
    if (held == kNone || Load8(TlsSlot(ctx, kGame) + 20) == kIsClient)
        return object;
    // It is only about to be taken, or it can't be dropped: then just stop taking it
    if (Call(ctx, base, sub_820E5580, held) == 0)
        return Call(ctx, base, sub_823282F0, object);
    const uint32_t heldData = Data(ctx, held);
    Call(ctx, base, sub_8232A060, object, held, 0u);
    // It lies in the world on its own again
    if ((Load32(heldData + 172) & 0x80) == 0)
        Call(ctx, base, sub_8231ACF8, held);
    Store32(data + 640, kNone);
    Store32(data + 644, kNone);
    return Call(ctx, base, sub_820A8988, object, 0x10000000u);  // tell the other players' consoles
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
    if (weapon != kNone)
    {
        Call(ctx, base, sub_8235C440, weapon, object);
        Call(ctx, base, sub_8235CDA0, weapon);
        Store32(place, weapon);
        Store32(place + 16, 0);
    }
    else
    {
        // Empty the place first, so that the weapon isn't there any more when others look
        const uint32_t old = Load32(place);
        Store32(place, kNone);
        if (how != 4)
            Call(ctx, base, sub_8232A060, object, old, how);
    }
    Call(ctx, base, sub_820A8988, object, ShiftBit(which + 22) | ShiftBit(which + 18));  // tell the other players' consoles
    // The display and the animations have to know as well
    return Call(ctx, base, sub_8232A6B0, object);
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
        Call(ctx, base, sub_823476E8, object);
    constexpr uint32_t kStandsUp = 0x1000;
    // It was just standing up: finish that at once
    if ((Load16(bits) & kStandsUp) != 0)
    {
        Call(ctx, base, sub_82388D68, object);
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
    constexpr uint32_t kLastArea = 0x830F5D20, kNoArea = 0x8273A160;  // 16 bytes each
    Call(ctx, base, sub_8216D438, shaders::kCopy, vertex_types::kScreen, 0u, entry_points::kDefault);  // it only copies: no color is written
    // Forget which area was used last
    Copy(kLastArea, kNoArea, 16);
    // Compare depths, but change neither them nor the colors
    Call(ctx, base, sub_8214D5B0, Load32(kDevice), 0u);
    Call(ctx, base, sub_821689E8, Load32(kDevice), 1u);
    Call(ctx, base, sub_8216F878, Load32(kDevice), 1u);
    Call(ctx, base, sub_8216F898, Load32(kDevice), 0u);
    Call(ctx, base, sub_825A5C20, Load32(kDevice), 0u);
    Call(ctx, base, sub_825A5C50, Load32(kDevice), 1u);
    // The rough depths are written now. Draw over the whole picture, and put that back to automatic (2)
    Call(ctx, base, sub_82459200);
    Call(ctx, base, sub_825A5C20, Load32(kDevice), 2u);
    return Call(ctx, base, sub_825A5C50, Load32(kDevice), 2u);
})

// Draws a model that hangs on nothing: works out where it is, and which light it gets.
//   In:  r3 view: +688 what it sees, +4048 in which cluster the camera is; r4 the model's light; r5 is passed on
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8245C9B0, view_add_light, {
    constexpr uint32_t kLights = 232;
    const uint32_t view = ctx.r3.u32, passed = ctx.r5.u32, light = TlsElement(ctx, kLights, ctx.r4.u32, 228);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 200400);
    // Where is it, and in which part of the map (cluster)?
    Call(ctx, base, sub_8210FF88, light + 164, light + 176, passed, view + 688, view + 4048);
    ctx.f1.f64 = Real(light + 32);  // how far it reaches
    AddLight(ctx, base, frame, Load16(light + 64), 1, 0, view + 688, uint32_t(Short(view + 4048)), light + 20);
    return Call(ctx, base, sub_8257F340);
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
        Call(ctx, base, sub_82147D38, device, jump, 1u);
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
    return Call(ctx, base, sub_8214BCF0, state, 966u);
})

// Makes the graphics chip forget which textures and pictures were chosen.
//   In:  r3 = 1 also where it draws to
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82184910, device_forget_choices, {
    const bool all = True(ctx.r3.u32);
    Call(ctx, base, sub_8217F118, 0xFFFFu);
    // All four pictures that can be drawn into at the same time, and the one for how far away things are
    if (all)
    {
        for (uint32_t i = 0; i < 4; ++i)
            Call(ctx, base, sub_8214C8A8, i, surfaces::kNone);
        Call(ctx, base, sub_82168618, surfaces::kNone);
    }
    // Let the chip keep its settings again
    if (Load32(kNoStatesKept) != 0)
    {
        const uint32_t device = Load32(kDevice);
        Store32(kNoStatesKept, 0);
        Call(ctx, base, sub_82168B98, device, 0u);
    }
    // Everything else as it was at the beginning
    Call(ctx, base, sub_825A4E88, Load32(kDevice), 0u);
    Call(ctx, base, sub_82152178, 0u);
    Call(ctx, base, sub_82168258, 2u);
    Call(ctx, base, sub_8214CE18, Load32(kDevice), 15u);
    return Call(ctx, base, sub_8216FD28, 0u, 0u);
})

// Lets an effect give off one more particle, if it is time.
//   In:  r3 emitter: +4 its state, +12 how many are left, +20 when it gave off the last one, -1 = never, +24 its kind, +28 how far;
//        r4 is passed on; r5 = 1 not now
//   Out: r3 is what the last function leaves, or the emitter
// (name unconfirmed)
H3_REPLACE_INT(822494B0, emitter_update, {
    const uint32_t emitter = ctx.r3.u32, passed = ctx.r4.u32, last = Load32(emitter + 20), left = emitter + 12;
    const int32_t kind = Byte(emitter + 24);
    uint32_t result = emitter;
    // Only the last one that is left, in the right state, and of the first two kinds
    const bool wanted = !True(ctx.r5.u32) && Load16(left) == 1 && Load32(emitter + 4) == 1 && kind >= 0 && kind <= 1;
    // At least three ticks after the last one
    if (wanted && (last == kNone || int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - last) > 2))
    {
        GuestFrame frame(ctx, base, 32);
        const uint32_t second = frame.Address(0), first = frame.Address(4);
        Call(ctx, base, sub_82113B00, emitter, passed, first, second);
        ctx.f1.f64 = Real(emitter + 28);
        Call(ctx, base, sub_82249E28, emitter);
        result = Call(ctx, base, sub_821145A8, emitter, passed, Load32(first), Load32(second));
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
            never = Call(ctx, base, sub_8225EEB8, Load32(b + 32) & 31) != kind;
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
        result = Call(ctx, base, sub_8221D6C0, Load32(Load32(keeper + 52)), handle);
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
    constexpr uint32_t kSystems = 528, kParticles = 596, kPictures = 516;
    const uint32_t handle = ctx.r3.u32, system = TlsElement(ctx, kSystems, handle, 76);
    for (uint32_t particle = Load32(system + 12); particle != kNone;)
    {
        const uint32_t table = TlsSlot(ctx, kParticles), next = Load32(Element(table, particle, 76) + 4);
        Call(ctx, base, sub_82085528, table, particle);
        particle = next;
    }
    // Its picture, if it has one
    if (const uint32_t picture = Load32(system + 8); picture != kNone)
    {
        const uint32_t entry = TlsElement(ctx, kPictures, picture, 16);
        Call(ctx, base, sub_824613F0, Load32(entry + 8), 1u);
        Store16(entry + 12, 0);
        Store32(entry + 8, kNone);
        Store16(entry + 14, 0);
        Call(ctx, base, sub_82085528, TlsSlot(ctx, kPictures), picture);
    }
    // The one after it does the same for all that follow
    if (const uint32_t next = Load32(system + 4); next != kNone)
        Call(ctx, base, sub_822B5558, next);
    return Call(ctx, base, sub_82085528, TlsSlot(ctx, kSystems), handle);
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
    const uint32_t result = Call(ctx, base, sub_82120E88, object);
    if (True(result))
    {
        // It gets there slowly: what is still missing is measured in the new size now
        const uint32_t missing = data + uint32_t(Short(data + 308)) + 16;
        const double ratio = Single(before / scale);
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(missing + i, Single(Real(missing + i) * ratio));
    }
    return atOnce ? Call(ctx, base, sub_820E3258, object) : result;
})

// Chooses the pictures for the effect with which Cortana or the Gravemind appear on the player's display.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82488618, cortana_effect_choose_textures, {
    constexpr uint32_t kSettings = 0x828C48DC, kStates = 0x827C6178;
    GuestFrame frame(ctx, base, 16);
    const uint32_t texture = frame.Address(0), unused = frame.Address(4);
    // The first two textures are pictures that the game has drawn itself
    Call(ctx, base, sub_8217FD48, 0u, surfaces::kCortanaEffectMuaHaha);
    Call(ctx, base, sub_8217FD48, 1u, surfaces::kAlbedo);
    Call(ctx, base, sub_82167BE0, 1u, 3u, 3u, 3u);
    // The third one comes from the display's definition (chud globals): the Gravemind's pattern
    const uint32_t picture = Load32(Load32(kSettings) + 236);
    if (picture == kNone)
        return picture;
    Store32(texture, kNone);
    Call(ctx, base, sub_821677A0, picture, 0u, texture, unused, 0u);
    Call(ctx, base, sub_82167BE0, 2u, 0u, 0u, 0u);
    const uint32_t result = Call(ctx, base, sub_82167948, 2u, texture);
    // Repeat it at its edges. Only tell the chip if that isn't so yet
    if (Load32(kStates + 8) == 2)
        return result;
    Store32(kStates + 8, 2);
    return Call(ctx, base, sub_82195E88, Load32(kDevice), 2u, 2u, 2u);
})

// Notes a group of AI characters and all groups that it belongs to.
//   In:  r3 group; r4 the list, one bit for each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254AA10, squad_group_note, {
    constexpr uint32_t kGroups = 324;  // 36 bytes each: +21 it was noted
    const uint32_t handle = ctx.r3.u32, list = ctx.r4.u32, which = handle & 0xFFFF;
    const uint32_t noted = TlsElement(ctx, kGroups, handle, 36) + 21;
    const uint32_t word = list + uint32_t(int32_t(handle) >> 5) * 4, bit = 1u << (handle & 31);
    // It was already here
    if (Load8(noted) != 0 || (Load32(word) & bit) != 0)
        return handle;
    // The group that this one belongs to is in the map's data
    const uint32_t above = uint32_t(Short(Load32(Load32(kScenario) + 900) + which * 40 + 32));
    uint32_t result = above;
    // Mark it before going up: if two groups belonged to each other, this would never end
    Store8(noted, 1);
    if (above != kNone && Load8(TlsElement(ctx, kGroups, above, 36) + 21) == 0)
        result = Call(ctx, base, sub_8254AA10, above, list);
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
        if (True(result = Call(ctx, base, sub_82084AF0)) || True(result = Call(ctx, base, sub_82090958)))
            break;
        result = Call(ctx, base, sub_820A39F0);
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
    Call(ctx, base, sub_822605B0, lock);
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
    Call(ctx, base, sub_820B33D8, actor);
    Call(ctx, base, sub_8211AE50, actor, wish);
    // Remember that it has looked for one
    if (Load8(data + 831) != 0)
        Store8(data + 1445, 1);
    // Collect up to 512 places, then choose the best
    const uint32_t count = Call(ctx, base, sub_8211BBC8, actor, places, kMost, wish);
    return Call(ctx, base, sub_8211C3E0, actor, wish, places, count, a, b, c, out);
})

// Creates one of an effect's parts, and puts it at the end of the list of them.
//   In:  r3 the event of the effect: {a number, .., +9 which kind of part, .., +20 the first one}; r4 and r5 are passed on
//   Out: r3 the new part, or -1
// (name unconfirmed)
H3_REPLACE_INT(821461C0, effect_event_add_part, {
    constexpr uint32_t kEvents = 400, kParts = 500, kSize = 44;
    const uint32_t event = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    // Its handle: the number, and which entry of the table it is
    const uint32_t index = uint32_t(int32_t(event - Load32(TlsSlot(ctx, kEvents) + 68)) / int32_t(kSize));
    const uint32_t part = Call(ctx, base, sub_82146298, uint32_t(Load8(event + 9)), index | uint32_t(Load16(event)) << 16, a, b);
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
    const uint32_t next = TlsElement(ctx, kParts, Load32(event + 20), kSize) + 4;
    if (Load32(next) == kNone)
        Store32(next, part);
    else
        Call(ctx, base, sub_822B6698, TlsElement(ctx, kParts, Load32(next), kSize), part);
    return part;
})

// Draws the parts of models in the way that a certain step of the picture needs.
//   In:  r3 which parts
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82170880, parts_draw_step, {
    constexpr uint32_t kCanSkip = 0x8272CB03, kModes = 0x830F5D70;
    const uint32_t which = ctx.r3.u32;
    Call(ctx, base, sub_82168258, 0u);
    // Points that lie behind others needn't be drawn: set the chip up for that
    if (Load8(kCanSkip) != 0)
    {
        if (Load32(kNoStatesKept) != 0)
        {
            const uint32_t device = Load32(kDevice);
            Store32(kNoStatesKept, 0);
            Call(ctx, base, sub_82168B98, device, 0u);
        }
        Call(ctx, base, sub_82170958, kModes);
    }
    // Compare with what is there, and write colors
    Call(ctx, base, sub_825A4E88, Load32(kDevice), 2u);
    Call(ctx, base, sub_8214CE18, Load32(kDevice), 15u);
    Call(ctx, base, sub_8214CE50, Load32(kDevice), 15u);
    // Turn that switch around for the shaders
    Store8(0x828C482F, Load8(0x828C482E) == 0 ? 1 : 0);
    // Now draw them: the first call does most of them, the others what is left
    Call(ctx, base, sub_82170A18, 1u, which);
    Call(ctx, base, sub_82172B88);
    Call(ctx, base, sub_82172C48, 1u);
    return Call(ctx, base, sub_82469638, 1u);
})

// Draws the parts that are seen through others, all at once.
//   In:  r3 how
//   Out: r3 is what the last function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82176110, parts_draw_transparent, {
    constexpr uint32_t kLists = 0x82761558, kCount = kLists + 0x1F2A2;
    const uint32_t how = ctx.r3.u32;
    // There are none
    if (Load16(kCount) == 0)
        return how;
    // Each thread has its own commands: {.., -16392 it is drawing, -16388 how often it did}
    const auto Commands = [&] { return 0x827F4310 + TlsSlot(ctx, 116) * 16392; };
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
    Call(ctx, base, sub_82159F78, Load32(kLists + 0x1F2A4), kZeroVector, times, how, 1u, 1u, 1u, kNone);
    const uint32_t result = Call(ctx, base, sub_82162750);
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
        Call(ctx, base, sub_823531B0, object);  // end the one before it
    // Copy the description, because the caller's one will be gone soon
    Call(ctx, base, sub_8258E090, state + 12, wanted, 52u);
    // Begin at its start, and nothing has happened in it yet
    const uint32_t first = Load16(state + 30), second = Load16(state + 28);
    Store16(state + 84, first);
    for (uint32_t i = 76; i < 79; ++i)
        Store8(state + i, 0);
    Store32(state + 88, kNone);
    Store16(state + 82, second);
    // How long does it take?
    const uint32_t length = Call(ctx, base, sub_82352538, uint32_t(Byte(wanted + 2)), Load32(state + 24), wanted + 4);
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
    constexpr uint32_t kSize = 0x8273A248;
    const bool usual = Load32(Call(ctx, base, sub_824470D0) + 12) == 0;
    const uint32_t width = usual ? 640 : Load32(kSize), height = usual ? 480 : Load32(kSize + 4);
    // The four corners, one after the other around the picture
    for (uint32_t i = 0; i < 4; ++i)
    {
        Store16(corners + i * 4, i == 1 || i == 2 ? width : 0);
        Store16(corners + i * 4 + 2, i >= 2 ? height : 0);
    }
    return Call(ctx, base, sub_8218FF60, corners, color, 0u, 0u, 0u);
})

// Begins to write the player's settings to the memory card, if they have changed and nothing else is being written.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821E5BF0, settings_save_update, {
    // {.., +880 the work, -1 = none, +884 what to write, .., +1788 it is done, +1792 not now, +1793 something has changed}
    constexpr uint32_t kSettings = 0x8296E058, kSave = 0x821E5E18;  // kSave: the function that does the work
    // Not now, or nothing has changed
    if (Load8(kSettings + 1792) != 0 || Load8(kSettings + 1793) == 0)
        return ctx.r3.u32;
    if (Load32(kSettings + 880) != kNone && Load32(kSettings + 1788) == 0)
        return ctx.r3.u32;  // the last one isn't finished
    GuestFrame frame(ctx, base, 336);
    // Something else is being written to the memory card: try again the next time
    if (const uint32_t busy = Call(ctx, base, sub_820928B0, frame.Address(0)); True(busy))
        return busy;
    // Put together what is to be written
    Call(ctx, base, sub_821E61C0);
    const uint32_t what = frame.Address(16);
    Store32(what, 0);
    Store32(what + 4, 0);
    Store32(what + 8, kNone);
    Store32(what + 12, kSettings + 884);
    // Another thread writes it, because a memory card is slow
    const uint32_t work = Call(ctx, base, sub_8219EC48, 5u, what, 8u, kSave, kSettings + 1788, 1u);
    Store32(kSettings + 880, work);
    Store8(kSettings + 1793, 0);
    return work;
})

// Chooses which player a controller belongs to.
//   In:  r3 which controller; r4 player, or -1
//   Out: r3 is what the last function leaves, or the controller
// (name unconfirmed)
H3_REPLACE_INT(821F7568, controller_set_player, {
    constexpr uint32_t kMapping = 216;  // {.., +180 how many belong to somebody, +184 to whom each, +216 each player's controllers}
    const uint32_t which = ctx.r3.u32, player = ctx.r4.u32, slot = 184 + which * 4;
    const uint32_t old = Load32(TlsSlot(ctx, kMapping) + slot);
    // Nothing changes
    if (old == player)
        return which;
    // Take the controller away from whoever has it
    if (player == kNone)
    {
        const uint32_t result = Call(ctx, base, sub_821F7750, which, kNone);
        const uint32_t mapping = TlsSlot(ctx, kMapping), controllers = mapping + 216 + (old & 0xFFFF);
        Store8(controllers, Load8(controllers) & ~ShiftBit(which));
        Store32(mapping + slot, kNone);
        Store16(mapping + 180, Load16(mapping + 180) - 1);
        return result;
    }
    // Now give it to the new player
    const uint32_t data = TlsElement(ctx, kPlayers, player, 880);
    Call(ctx, base, sub_821F7568, which, kNone);  // first take it away from the other one
    const uint32_t mapping = TlsSlot(ctx, kMapping), controllers = mapping + 216 + (player & 0xFFFF);
    // Note it on both sides: which player it belongs to, and which controllers the player has
    Store32(mapping + slot, player);
    Store8(controllers, ShiftBit(which) | Load8(controllers));
    Store16(mapping + 180, Load16(mapping + 180) + 1);
    return Call(ctx, base, sub_821F7750, which, Load32(data + 40));
})

// Forgets those of the noted events that are too old.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8228DC28, timed_events_update, {
    constexpr uint32_t kEvents = 0x827F1958, kCount = kEvents + 176, kSeconds = 0x82024264;  // {.., +8 since when, +12 it stays, +14 more time}
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t result = ctx.r3.u32;
    for (int32_t i = 0; i < int32_t(Load32(kCount));)
    {
        const uint32_t event = kEvents + uint32_t(i) * 16, time = TlsSlot(ctx, kGameTime);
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
            result = Call(ctx, base, sub_8228DBC0, uint32_t(i));  // the ones behind it move up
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
    const uint32_t surface = Call(ctx, base, sub_8209BB88, position, structure);
    const uint32_t cluster = surface != kNone ? Call(ctx, base, sub_8209E788, Load32(structure), surface) : kNone;
    ctx.f1.f64 = radius;
    return AddLight(ctx, base, frame, cluster, 2, 32, 0, 0, position);
})

// An AI character hears that it should get into a vehicle, or out of it.
//   In:  r3 character; r4 vehicle; r5 which place
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82519360, actor_vehicle_changed, {
    constexpr uint32_t kAiState = 112, kIsVehicle = 1;
    const uint32_t actor = ctx.r3.u32, vehicle = ctx.r4.u32, place = ctx.r5.u32;
    // The AI is switched off, or it isn't a vehicle at all
    if (Load8(TlsSlot(ctx, kAiState) + 1) == 0 || Load8(ObjectEntry(ctx, vehicle) + 3) != kIsVehicle)
        return actor;
    const uint32_t data = Actor(ctx, actor);
    // Is it a place that isn't meant for others to come along?
    if (!True(Call(ctx, base, sub_82327B38, vehicle, place, 11u)))
    {
        const uint32_t whole = Call(ctx, base, sub_820AE098, vehicle);
        // With more than one place, somebody else may want to come along
        if (int16_t(Call(ctx, base, sub_8251B420, whole, 0u)) > 1)
            Call(ctx, base, sub_82564E60, actor, 58u, whole, 0u);
    }
    // Forget what it was doing before: its plans were made for the other situation
    Call(ctx, base, sub_820BBEE0, actor, 0u);
    const uint32_t result = Call(ctx, base, sub_8258E5C0, data + 2140, 0u, 52u);
    Store16(data + 2164, 0xFFFF);
    return result;
})
