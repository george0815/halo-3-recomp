// Small functions for drawing: settings of the graphics chip, the game's state for other threads, particles, numbers that change with
// time, and the shape of the television's picture.
//
// They only read, or call other functions of the game in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp of f1
H3_GAME_FUNCTION(820EA4F8, function_evaluate);
H3_GAME_FUNCTION(820F9610, game_log);  // log of f1
H3_GAME_FUNCTION(8212AC48, user_find_watching_screen);
H3_GAME_FUNCTION(82142468, thread_notes_clear);
H3_GAME_FUNCTION(8214CAB0, device_set_render_target);
H3_GAME_FUNCTION(8214CF40, device_set_vertex_buffer);
H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(8214EAB8, device_draw_vertices);
H3_GAME_FUNCTION(82152218, device_enable_scissor);
H3_GAME_FUNCTION(82152228, device_set_scissor);
H3_GAME_FUNCTION(8219F3B0, shared_state_begin_reading);  // takes the game state's lock, if this thread doesn't have it
H3_GAME_FUNCTION(8219F408, stored_settings_release);  // gives it back
H3_GAME_FUNCTION(82232AB0, shared_list_clear_256);
H3_GAME_FUNCTION(823213C8, shared_list_clear_2048);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Gives where the display's thread keeps something of the game's state, or 0 when nothing is shared yet or the game's own thread asks for it
    uint32_t SharedState(PPCContext& ctx, uint8_t* base, uint32_t at)
    {
        constexpr uint32_t kGameThread = 3;
        if (Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == kGameThread)
            return 0;
        GuestFrame frame(ctx, base, 32);
        const uint32_t guard = frame.Address(0);
        Call(ctx, base, shared_state_begin_reading, guard);
        const uint32_t state = Load32(TlsSlot(ctx, tls::kPreferences) + at);
        Call(ctx, base, stored_settings_release, guard);
        return state;
    }

    // The place of a kind of vertex buffer among the chip's 96, which have three numbers each, and the bit that says that it has changed
    uint32_t VertexPlace(uint32_t buffer)
    {
        constexpr uint32_t kSlots = 0x82024F38, kPlaces = 0x82024F14;
        return Load32(kPlaces + Load32(kSlots + Load8(buffer) * 4) * 4);
    }
    Whole VertexBit(uint32_t place) { return Whole{ uint64_t(1) << 63 >> ((95 - place) / 3 + 32) }; }
}

// How strongly does this kind of light effect count?
//   In:  r3 {.., +1 (byte) its kind, 1 to 5}
//   Out: f1 = 0.5 to 2; 1 for all others
// (name unconfirmed)
H3_REPLACE_FLOAT(820F0748, effect_kind_get_strength, {
    // (kind 3 is the usual one)
    switch (Load8(ctx.r3.u32 + 1))
    {
    case 1:
        return 0.5f;
    case 2:
        return 0.75f;
    case 4:
        return 1.5f;
    case 5:
        return 2.0f;
    default:
        return 1.0f;
    }
})

// Finds something in a sorted list: looks in the middle, then in the middle of the right half, and so on.
//   In:  r3 what is looked for; r4 the list; r5 how many; r6 how large one is; r7 the function that compares (0: the same, less than 0: it
//        must be further to the front)
//   Out: r3 = which one, or -1
// (name unconfirmed)
H3_REPLACE_INT(820F58A8, sorted_list_find, {
    const uint32_t wanted = ctx.r3.u32, list = ctx.r4.u32, size = ctx.r6.u32, compare = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t from = list;
    for (int32_t count = int32_t(ctx.r5.u32); count != 0;)
    {
        const uint32_t middle = from + uint32_t(count >> 1) * size;
        const int32_t order = int32_t(CallIndirect(ctx, base, compare, wanted, middle, 0u));
        if (order == 0)
            return Divide(middle - list, size);
        if (order > 0)
        {
            // It comes after this one
            from = middle + size;
            --count;
        }
        count >>= 1;
    }
    return kNone;
})

// Gives the running game's kind of rules (such as Slayer or Capture the Flag) and its numbers.
//   Out: r3 = their address, or 0 when no such game runs
// (name unconfirmed)
H3_REPLACE_INT(820F6048, game_engine_get_state, {
    const uint32_t rules = TlsSlot(ctx, tls::kGameEngineGlobals);
    if (EngineOfMatch(ctx) == 0)
        return 0;
    return rules + 0xFEA8;
})

// Gives what other threads may read of the game's state at place 56, or 0 when the game's own thread asks.
//   Out: r3 = the value
// (name unconfirmed)
H3_REPLACE_INT(82119CD8, game_state_read_at_56, { return SharedState(ctx, base, 56); })

// The same for place 60.
//   Out: r3 = the value
// (name unconfirmed)
H3_REPLACE_INT(82119D60, game_state_read_at_60, { return SharedState(ctx, base, 60); })

// Tells whether subtitles are shown, as the player has chosen it for this console (place 0x2C170 of the settings).
//   Out: r3 = the number of the choice, 0 to 2
// (name unconfirmed)
H3_REPLACE_INT(82191288, stored_settings_get_subtitles, { return SharedState(ctx, base, 0x2C170); })

// Gives the entry of a list for a kind of thing. There are two; when the second is missing, the first is used for all.
//   In:  r3 {.., +1052 how many, +1056 the list (32 bytes each)}; r4 the kind, 0 to 4
//   Out: r3 = its address, or 0 when the list is empty
// (name unconfirmed)
H3_REPLACE_INT(8211A000, definition_get_entry_for_kind, {
    constexpr uint32_t kUsesSecond = 1u << 1 | 1u << 3 | 1u << 4;
    const uint32_t kind = ctx.r4.u32, list = ctx.r3.u32, wanted = kind <= 4 ? kUsesSecond >> kind & 1 : 0;
    const int32_t count = int32_t(Load32(list + 1052));
    if (count <= 0)
        return 0;
    return Load32(list + 1056) + (int32_t(wanted) < count ? wanted * 32 : 0);
})

// Puts something into a table in which it can be found quickly by its key.
//   In:  r3 the table {.., +32 how many lists, .., +40 how large the content is, +44 the function that makes a number of a key, .., +60
//        free entries, +64 the lists}; r4 the key; r5 the content
//   Out: r3 = 1, or 0 when the table is full
// (name unconfirmed)
H3_REPLACE_INT(8211C330, hash_table_add, {
    const uint32_t table = ctx.r3.u32, key = ctx.r4.u32, content = ctx.r5.u32;
    // No free entry is left
    if (Load32(table + 60) == 0)
        return 0;
    GuestFrame frame(ctx, base, 48);
    const uint32_t number = CallIndirect(ctx, base, Load32(table + 44), key, key);
    // Take the first free entry {key, its number, the next entry, +12 the content}, and put it in front of the right list
    const uint32_t entry = Load32(table + 60), lists = Load32(table + 32), list = table + 64 + RemainderUnsigned(number, lists) * 4;
    Store32(table + 60, Load32(entry + 8));
    Store32(entry, key);
    Store32(entry + 4, number);
    Call(ctx, base, memory_copy, entry + 12, content, Load32(table + 40));
    Store32(entry + 8, Load32(list));
    Store32(list, entry);
    return 1;
})

// Closes the window that belongs to a menu's controller, if there is one.
//   In:  r3 the menu {.., +320 which controller}
//   Out: r3 = 1 if there was one
// (name unconfirmed)
H3_REPLACE_INT(8212ABB8, menu_close_for_controller, {
    constexpr uint32_t kClose = 192;
    GuestFrame frame(ctx, base, 16);
    // Whose controller is it, and which window do they look at?
    const uint32_t which = Call(ctx, base, signed_in_user_find, Load32(ctx.r3.u32 + 320));
    if (which == kNone)
        return 0;
    const uint32_t window = Call(ctx, base, user_find_watching_screen, Load32(kControllerUsers + which * 4));
    if (window == 0)
        return 0;
    CallMethod(ctx, base, window, kClose, 0u, 1u);
    return 1;
})

// Is the list of a network game's players in state 1 or 2?
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(821310E0, network_players_are_known, {
    const uint32_t state = Load32(kVoices + 16);
    return Load8(kVoices + 953) != 0 && (state == 1 || state == 2) ? 1 : 0;
})

// Empties the lists of decals and of what the ground is covered with, for a new level.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82142420, decal_lists_clear, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, shared_list_clear_2048, TlsSlot(ctx, tls::kObjectMessages));
    Call(ctx, base, thread_notes_clear, 0u);
    return Call(ctx, base, shared_list_clear_256, TlsSlot(ctx, tls::kDecalMessages));
})

// Gives the running part of an effect for one of its emitters.
//   In:  r3 the effect {.., +8 its tag, .., +72 its first part}; r4 which emitter
//   Out: r3 = the part's address. All emitters share the first one, unless the tag says that each has its own
// (name unconfirmed)
H3_REPLACE_INT(82142B10, effect_get_part, {
    constexpr uint32_t kPartSize = 20;  // the first is a slot: parts {.., +8 the next one, ..}
    const uint32_t effect = ctx.r3.u32;
    uint32_t part = TlsElement(ctx, tls::kEffectEvents, Load32(effect + 72), kPartSize);
    if ((Load32(TagData(Load32(effect + 8))) & 2) != 0)
        for (int32_t left = int32_t(ctx.r4.u32); left > 0; --left)
            part = TlsElement(ctx, tls::kEffectEvents, Load32(part + 8), kPartSize);
    return part;
})

// Which things does a material need that aren't in its own data? Puts the answers of all its parts together.
//   In:  r3 what is drawn {.., +120 the material {.., +16 its tag, .., +76 how many parts, +80 the parts (752 bytes each)}, or 0}
//   Out: r3 = one bit for each thing
// (name unconfirmed)
H3_REPLACE_INT(82142C68, material_get_needs, {
    constexpr uint32_t kPartSize = 752;
    const uint32_t material = Load32(ctx.r3.u32 + 120);
    // (nothing is needed)
    if (material == 0)
        return 0;
    const uint32_t tag = Load32(material + 16);
    // What the tag itself asks for, and then each part
    uint32_t needs = Load32((tag != kNone ? TagData(tag) : 0) + 368);
    const int32_t parts = int32_t(Load32(material + 76));
    for (int32_t i = 0; i < parts; ++i)
        needs |= Load32(Load32(material + 80) + uint32_t(i) * kPartSize + 712);
    return needs;
})

// Gives a number of an effect's tag that can change, for example with the time or by chance.
//   In:  r3 the description {(byte) which value goes in, (byte) which one says how much by chance, (byte) 1: add another value, 2: multiply
//        by it, (byte) which one, +4 the function, .., +24 the number when it never changes, +28 (byte) bits}; r4 the values
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_FLOAT(82143DF0, effect_property_get, {
    constexpr uint32_t kNeverChanges = 0x20, kAdd = 1, kMultiply = 2;
    const uint32_t property = ctx.r3.u32, values = ctx.r4.u32;
    // A fixed number
    if ((Load8(property + 28) & kNeverChanges) != 0)
        return Real(property + 24);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Put the values into the function
    ctx.f2.f64 = Real(values + Load8(property + 1) * 4);
    ctx.f1.f64 = Real(values + Load8(property) * 4);
    Call(ctx, base, function_evaluate, property + 4);
    const double number = ctx.f1.f64, other = Real(values + Load8(property + 3) * 4);
    // A second value can be mixed in
    switch (Load8(property + 2))
    {
    case kAdd:
        return Single(other + number);
    case kMultiply:
        return Single(other * number);
    default:
        return number;
    }
})

// Gives the next entry of a list with 256 places that is in use.
//   In:  r3 the list {how many, .., +20996 a short for each: -1 not in use}; r4 the entry before, or -1 for the first
//   Out: r3 = which one, or -1 at the end
// (name unconfirmed)
H3_REPLACE_INT(82147430, visible_list_next, {
    const uint32_t list = ctx.r3.u32;
    uint32_t which = ctx.r4.u32;
    // (empty)
    if (Load32(list) == 0)
        return kNone;
    while (which != 255)
        if (++which; Short(list + 20996 + which * 2) != -1)
            return which;
    return kNone;
})

// How wide is the television's picture, compared with its height?
//   Out: f1 = 16:9 or 4:3
// (name unconfirmed)
H3_REPLACE_FLOAT(82149370, video_get_aspect_ratio, {
    GuestFrame frame(ctx, base, 16);
    const bool isWide = Load32(Call(ctx, base, video_mode_get) + 12) != 0;
    return isWide ? 16.0f / 9.0f : 4.0f / 3.0f;
})

// Another entrance to device_set_render_target.
//   In:  r3 the graphics device; r4 which of the four; r5 the picture, or 0 for none
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214CAA8, device_set_render_target_entrance, {
    return Call(ctx, base, device_set_render_target, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
})

// Lets the graphics chip read vertices from a buffer of the game.
//   In:  r3 {(byte) which kind of vertices, (byte) how large one is, +4 the chip's buffer}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8214CEC0, vertex_buffer_use, {
    const uint32_t buffer = ctx.r3.u32, place = VertexPlace(buffer);
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, device_set_vertex_buffer, Load32(kDevice), place, Load32(buffer + 4), 0u, uint32_t(Load8(buffer + 1)),
        VertexBit(place));
    return 1;
})

// Lets the graphics chip forget such a buffer.
//   In:  r3 {(byte) which kind of vertices, ..}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82150210, vertex_buffer_stop_using, {
    const uint32_t place = VertexPlace(ctx.r3.u32);
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, device_set_vertex_buffer, Load32(kDevice), place, 0u, 0u, 0u, VertexBit(place));
    return 1;
})

// Where does the graphics chip find the data of a buffer or a picture?
//   In:  r3 {the lowest four bits: which kind (1 vertices, 3 a picture), .., +24, +32, +48 addresses}
//   Out: r3 = the address as the chip counts
// (name unconfirmed)
H3_REPLACE_INT(8214D878, resource_get_chip_address, {
    constexpr uint32_t kVertices = 1, kPicture = 3, kPage = ~0xFFFu;
    const uint32_t resource = ctx.r3.u32;
    switch (Load32(resource) & 15)
    {
    case kVertices:
        return ChipPlace(Load32(resource + 24) & ~3u);
    case kPicture:
    {
        // The full picture; or if there is none, its smaller copies
        const uint32_t full = Load32(resource + 32) & kPage;
        return ChipPlace(full != 0 ? full : Load32(resource + 48) & kPage);
    }
    default:
        return ChipPlace(Load32(resource + 24));
    }
})

// Sets rows of numbers for the shaders that move corners.
//   In:  r3 the first row; r4 how many; r5 the numbers, four in each row
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214E7F0, vertex_shader_set_rows, {
    const uint32_t first = ctx.r3.u32, count = ctx.r4.u32, numbers = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    // One bit for each group of four rows says that it has changed: all bits from the first group to the last one
    const uint32_t firstGroup = first / 4, groups = (first + count - 1) / 4 - firstGroup;
    const uint64_t changed = groups > 63 ? ~uint64_t(0) : uint64_t(int64_t(uint64_t(1) << 63) >> groups);
    return Call(ctx, base, device_set_constants, Load32(kDevice), first, numbers, count, Whole{ changed >> firstGroup });
})

// Draws triangles, lines or points from the buffers that are chosen now.
//   In:  r3 which shape the corners form (as the game counts); r4 the first corner; r5 how many shapes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214E9B8, draw_shapes, {
    constexpr uint32_t kChipShapes = 0x827372D8;  // for each of the game's shapes the chip's number
    constexpr uint32_t kCorners = 0x82001D00;     // for each of those {how many corners each shape needs, how many more in all}
    const uint32_t shape = ctx.r3.u32, first = ctx.r4.u32, count = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, device_change_block, Load32(kDevice), 0u);
    const uint32_t chipShape = Load32(kChipShapes + shape * 4), corners = kCorners + chipShape * 8;
    return Call(ctx, base, device_draw_vertices, Load32(kDevice), chipShape, first, Load32(corners) * count + Load32(corners + 4));
})

// Lets the graphics chip draw only inside of a rectangle.
//   In:  r3 the rectangle, four shorts {top, left, bottom, right}, or 0: draw everywhere
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82152178, device_set_rectangle, {
    const uint32_t rectangle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (rectangle == 0)
        return Call(ctx, base, device_enable_scissor, Load32(kDevice), 0u);
    const uint32_t numbers = frame.Address(0);  // {left, top, right, bottom}
    Store32(numbers, uint32_t(Short(rectangle + 2)));
    Store32(numbers + 4, uint32_t(Short(rectangle)));
    Store32(numbers + 8, uint32_t(Short(rectangle + 6)));
    Store32(numbers + 12, uint32_t(Short(rectangle + 4)));
    Call(ctx, base, device_enable_scissor, Load32(kDevice), 1u);
    return Call(ctx, base, device_set_scissor, Load32(kDevice), numbers);
})

// Gives the object that a scene (a film inside of the game) is about, if it is still there.
//   Out: r3 = the object, or -1
// (name unconfirmed)
H3_REPLACE_INT(82153458, cinematic_get_object, {
    constexpr uint32_t kShowsObject = 4, kTypes = 4099;  // a slot {(byte) one runs, +2 (short) state, .., +60 object}
    GuestFrame frame(ctx, base, 16);
    const uint32_t cinematic = TlsSlot(ctx, tls::kScriptedCamera);
    if (Load8(cinematic) == 0 || Load16(cinematic + 2) != kShowsObject)
        return kNone;
    const uint32_t object = Load32(cinematic + 60);
    return Call(ctx, base, object_try_and_get_and_verify_type, object, kTypes) != 0 ? object : kNone;
})

// How much larger must things look, so that details are chosen as on a full screen? With a split screen everything is smaller.
//   Out: f1 = the factor, more than 0.001
// (name unconfirmed)
H3_REPLACE_FLOAT(82153B90, view_get_detail_scale, {
    // The view {.., +48 how far it is zoomed, +52 to +58 (shorts) its rectangle, .., +120 (byte) it is split, .., +132, +136}
    constexpr uint32_t kLeast = 0x8203AA78;  // 0.001
    const uint32_t view = Load32(kViewNow);
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t wide = Short(view + 56) - Short(view + 52), high = Short(view + 58) - Short(view + 54);
    const auto Parts = [](uint32_t all, int32_t by) { return by == 0 ? 0 : int32_t(Load32(all)) / by; };
    const int32_t parts = Parts(kScreenWidth + 4, wide) + Parts(kScreenWidth, high);
    double scale = Single(Single(Single(double(parts)) * Real(view + 48)) * Real(kHalf));
    if (Load8(view + 120) != 0)
        scale = Single(Single(Single(Real(view + 136) + Real(view + 132)) * scale) * Real(kHalf));
    return scale > Real(kLeast) ? scale : Real(kLeast);
})

// Does something that is drawn need to be sorted by its distance, as one can see through it?
//   In:  r3 {.., +64 a texture or -1, .., +88 (short) how many, .., +91 (byte) bits}
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8215B4A0, drawn_thing_needs_sorting, {
    const uint32_t thing = ctx.r3.u32;
    return (Load8(thing + 91) & 3) != 0 || Short(thing + 88) > 0 || Load32(thing + 64) != kNone ? 1 : 0;
})

// Mixes two brightnesses as the eye sees them: in steps that multiply (1, 2, 4, 8) and not in steps that add.
//   In:  f1, f2 the brightnesses; f3 how much of the second one
//   Out: f1 = the mix. When they are very different it is the middle of both
// (name unconfirmed)
H3_REPLACE_FLOAT(8215BE20, brightness_mix, {
    constexpr uint32_t kVeryDifferent = 0x82024264;  // 5
    const double second = ctx.f2.f64, part = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, game_log);
    const double logFirst = Single(ctx.f1.f64);
    // The logarithms: for them, "twice as bright" is always the same step
    ctx.f1.f64 = second;
    Call(ctx, base, game_log);
    const double logSecond = Single(ctx.f1.f64);
    if (std::fabs(Single(logFirst - logSecond)) < Real(kVeryDifferent))
        // Mix these, and turn the result back into a brightness
        ctx.f1.f64 = Single(Single(Real(kOne) - part) * logFirst + Single(logSecond * part));
    else
        ctx.f1.f64 = Single(Single(logSecond + logFirst) * Real(kHalf));
    Call(ctx, base, game_exp);
    return Single(ctx.f1.f64);
})
