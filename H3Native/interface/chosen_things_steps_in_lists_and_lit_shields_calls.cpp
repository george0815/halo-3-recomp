// What the file chooser shows about the lit thing, moving through a menu's list, and shields that light up where they are hit.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "interface/page_parts.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/variables_levels.h"
#include "types/variables_drawing.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8214E7F0, vertex_shader_set_rows);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168C18, device_set_blend_operation);
H3_GAME_FUNCTION(82168C98, device_set_source_blend);
H3_GAME_FUNCTION(82168D18, device_set_destination_blend);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216D528, stencil_choose_way);
H3_GAME_FUNCTION(8216FF90, device_choose_bitmap);
H3_GAME_FUNCTION(82170DE8, stencil_set_marks);
H3_GAME_FUNCTION(8217A670, game_time_get_seconds);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(8220ECA0, shader_set_constants);
H3_GAME_FUNCTION(8245A090, geometry_draw_part);
H3_GAME_FUNCTION(82469D60, mesh_part_set_shader);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(824869E8, widget_give_to_child);
H3_GAME_FUNCTION(82489840, widget_set_visible);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8248C070, widget_find_child_by_type);
H3_GAME_FUNCTION(8248C178, widget_find_before_and_ask);
H3_GAME_FUNCTION(8248C1E8, widget_get_next_line);
H3_GAME_FUNCTION(824E2788, menu_list_count);
H3_GAME_FUNCTION(824E2830, menu_list_get_line);
H3_GAME_FUNCTION(824E2A98, list_widget_get_data);
H3_GAME_FUNCTION(824E2C78, menu_list_get_data_line);
H3_GAME_FUNCTION(824E2D20, list_widget_choose_data_line);
H3_GAME_FUNCTION(824E32E0, list_widget_find_line);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    using namespace h3::native::menu_pages;
    using namespace h3::native::vars;

    // The original's division: by 0 it gives 0
    int32_t Divided(int32_t number, int32_t by) { return by != 0 ? number / by : 0; }

    // One of the functions of the data that a list shows, with one argument
    uint32_t AskData(PPCContext& ctx, uint8_t* base, uint32_t data, uint32_t which, uint32_t line)
    {
        return CallMethod(ctx, base, data, which, line);
    }
}

// Keeps up to date what the window for choosing shows about the lit thing: whether the list is empty and why, and what one can do with
// the thing.
//   In:  r3 screen: the window: {.., +6800 the data}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(824C8320, chooser_update_chosen, {
    enum { kText = 0, kLine = 1, kPicture = 3, kListKind = 7 };                                     // kinds of parts
    enum { kCategories = 254, kThings = 66254, kCanChoose = 66256 };                                 // names of parts
    enum { kListEmpty = 66271, kArrow = 66272, kNoDisk = 66273, kNoItems = 66274 };
    enum { kCanBeSaved = 66313, kIsSaved = 66314, kIsBuiltIn = 66315, kOptions = 66316 };
    const uint32_t screen = ctx.r3.u32;
    GuestFrame frame(ctx, base, 160 - 80);
    const uint32_t value = frame.Address(0), text = frame.Address(4);
    const uint32_t categories = Call(ctx, base, widget_find_child, screen, kListKind, kCategories);
    uint32_t category = 0;
    if (categories != 0)
        category = Call(ctx, base, list_widget_find_line, categories, Call(ctx, base, menu_list_get_data_line, categories));
    const uint32_t things = Call(ctx, base, widget_find_child, screen, kListKind, kThings);
    const auto Data = [&] { return Load32(screen + 6800); };
    if (Data() == 0 || things == 0 || categories == 0)
    {
        ShowPart(ctx, base, screen, kText, kListEmpty, false);
        ShowPart(ctx, base, screen, kPicture, kCanChoose, false);
        if (category != 0)
            ShowPart(ctx, base, category, kLine, kArrow, false);
        return ctx.r3.u32;
    }
    // Asks the data for a text that belongs to a name. Gives whether there is one
    const auto GetText = [&](uint32_t name, uint32_t to) {
        const uint32_t data = Data();
        return True(CallMethod(ctx, base, data, 52, kNone, name, to));
    };

    // Is the list empty? While it still loads, nobody knows
    const auto Ask = [&](uint32_t which) {
        const uint32_t data = Data();
        return CallMethod(ctx, base, data, which);
    };
    const bool isEmpty = !True(Ask(16)) && Ask(20) == 0;
    ShowPart(ctx, base, screen, kText, kListEmpty, isEmpty);
    if (category != 0)
        ShowPart(ctx, base, category, kLine, kArrow, !isEmpty);
    if (isEmpty)
    {
        // Why: there is no hard disk, or simply nothing on it
        const bool hasNoDisk = Load8(kHasStorage) == 0;
        Store32(value, kNone);
        const uint32_t noDisk = GetText(kNoDisk, value) ? Load32(value) : kNone;
        const uint32_t noItems = GetText(kNoItems, value) ? Load32(value) : kNone;
        const uint32_t why = hasNoDisk ? noDisk : noItems;
        Store32(value, why);
        if (why != kNone)
            Call(ctx, base, widget_give_to_child, screen, kListEmpty, why);
    }

    // The lit thing: a built-in one, one that can be saved or is, or one with options
    ShowPart(ctx, base, screen, kPicture, kCanChoose, false);
    if (!True(CallMethod(ctx, base, things, 60)))
        return ctx.r3.u32;
    const uint32_t functions = Load32(Data());
    const uint32_t line = Call(ctx, base, menu_list_get_data_line, things);
    const uint32_t thing = CallIndirect(ctx, base, Load32(functions + 68), Data(), line);
    if (thing == 0)
    {
        // There is none: back to the categories
        const uint32_t entry = Call(ctx, base, menu_list_get_data_line, categories);
        return Call(ctx, base, list_go_to_data_line, screen, categories, entry, 0u, 1u);
    }
    const auto Kind = [&] { return CallMethod(ctx, base, thing, 4); };
    uint32_t what = 0;
    if (Kind() == 0)
    {
        Store32(value, kNone);
        if (!GetText(kIsBuiltIn, value))
            return ctx.r3.u32;
        what = Load32(value);
    }
    else
    {
        uint32_t name = 0;
        if (Kind() == 2)
        {
            Store32(value, 0);
            const uint32_t dataFunctions = Load32(Data());
            const uint32_t savedLine = Call(ctx, base, menu_list_get_data_line, things);
            if (!True(CallIndirect(ctx, base, Load32(dataFunctions + 44), Data(), savedLine, uint32_t(kIsSaved), value)))
                return ctx.r3.u32;
            name = Load32(value) != 0 ? kIsSaved : kCanBeSaved;
        }
        else if (Kind() == 1)
        {
            name = kOptions;
        }
        else
        {
            return ctx.r3.u32;
        }
        Store32(text, kNone);
        if (!GetText(name, text))
            return ctx.r3.u32;
        what = Load32(text);
    }
    if (what == kNone)
        return ctx.r3.u32;
    Call(ctx, base, widget_give_to_child, screen, kOptions, what);
    ShowPart(ctx, base, screen, kPicture, kCanChoose, true);
    return ctx.r3.u32;
})

// Goes to another line in a menu's list, by one line or by a whole page.
//   In:  r3 list: the list on the screen {.., +200 bits, .., +260 how many columns, .., +300 which way it went last}
//        r4 line: the lit line
//        r5 way: 1 the next line, 2 the one before, 3 a page forward, 4 a page back
//   Out: r3 = 1 if it went to another line
H3_REPLACE_INT(824E2118, list_widget_move, {
    enum { kNext = 1, kBefore = 2, kPageForward = 3, kPageBack = 4 };
    enum { kFirst = 24, kAfter = 28, kInFrontOf = 32 };  // the data's functions: its first line, and the ones around a line
    constexpr uint32_t kGoesAround = 1 << 5, kLineKind = 5;
    const uint32_t list = ctx.r3.u32, line = ctx.r4.u32, way = ctx.r5.u32;
    GuestFrame frame(ctx, base, 176 - 80);
    const uint32_t screen = Call(ctx, base, widget_find_own_screen, list), data = Call(ctx, base, list_widget_get_data, list);
    const int32_t places = int32_t(Call(ctx, base, menu_list_count, list, 1u)), columns = int32_t(Load32(list + 260));
    const int32_t rows = columns > 0 ? Divided(places, columns) : 1;
    Store32(list + 300, way);
    // Without data the list has no lines to go to
    if (screen == 0 || data == 0)
        return 0;
    // Which line of the data the lit line shows
    const auto Shown = [&] { return CallMethod(ctx, base, line, 20); };
    // As many lines on, or back, as there are, but not more than `count`
    const auto Walk = [&](uint32_t from, int32_t count, uint32_t which) {
        for (; count > 0 && AskData(ctx, base, data, which, from) != kNone; --count)
            from = AskData(ctx, base, data, which, from);
        return from;
    };
    // How many lines stand above the lit one in the list
    const auto LinesAbove = [&] {
        int32_t above = 0;
        for (uint32_t part = Call(ctx, base, widget_find_child_by_type, list, kLineKind); part != 0 && part != line; ++above)
            part = Call(ctx, base, widget_get_next_line, part, 0u);
        return above;
    };
    const auto WholeColumns = [&](int32_t steps) { return rows > 1 ? steps / rows * rows : steps; };

    uint32_t to = kNone;
    switch (way)
    {
    case kNext:
    {
        const uint32_t functions = Load32(data);
        const uint32_t shown = Shown();
        to = CallIndirect(ctx, base, Load32(functions + kAfter), data, shown);
        if (to == kNone && (Load32(list + 200) & kGoesAround) != 0)
            to = CallMethod(ctx, base, data, kFirst);
        break;
    }
    case kBefore:
    {
        const uint32_t functions = Load32(data);
        const uint32_t shown = Shown();
        to = CallIndirect(ctx, base, Load32(functions + kInFrontOf), data, shown);
        // The last one can only be found by walking there
        if (to == kNone && (Load32(list + 200) & kGoesAround) != 0)
            to = Walk(to, INT32_MAX, kAfter);
        break;
    }
    case kPageForward:
    {
        const bool isLast = Call(ctx, base, widget_get_next_line, line, 1u) == 0;
        const int32_t above = LinesAbove();
        const bool isInLastColumn = columns > 1 && above >= (columns - 1) * rows;
        int32_t steps = 0;
        if (!isLast && !isInLastColumn)
        {
            // Only to the end of what can be seen
            const int32_t used = int32_t(Call(ctx, base, menu_list_count, list, 0u)),
                last = int32_t(Call(ctx, base, menu_list_get_line, list));
            steps = std::min(used, last) - above - 1;
        }
        else
        {
            steps = int32_t(Call(ctx, base, menu_list_count, list, 1u)) - 1;
        }
        steps = WholeColumns(steps);
        to = Walk(Shown(), steps, kAfter);
        break;
    }
    case kPageBack:
    {
        const bool isFirst = Call(ctx, base, widget_find_before_and_ask, line, 1u) == 0;
        int32_t steps = LinesAbove();
        const bool isInFirstColumn = columns > 1 && steps < rows;
        if (isFirst || isInFirstColumn)
            steps = int32_t(Call(ctx, base, menu_list_count, list, 1u)) - 1;
        steps = WholeColumns(steps);
        to = Walk(Shown(), steps, kInFrontOf);
        break;
    }
    default:
        return 0;
    }
    // Is there such a line, and is it another one? Then light it up and roll the list so that it can be seen
    if (to == kNone || to == Shown() || !True(Call(ctx, base, list_widget_choose_data_line, list, to, 0u)))
        return 0;
    Call(ctx, base, list_go_to_data_line, screen, list, to, 1u, 1u);
    return 1;
})

// Draws the light of a shield that was hit over one part of an object's model.
//   In:  r3 lit: how the object is drawn {.., +4 (byte) the number for the stencil, .., +12 what is known about its light: +571 and +572
//          (bytes) how much the shield was hit, +576 four numbers for the shader}
//        r4 instance: which entry of the list of things to draw
//   Out: r3 is a leftover
H3_REPLACE_INT(824696B0, shield_impact_draw_part, {
    constexpr uint32_t kInstances = 16388, kInstanceSize = 28, kFilters = kSamplerSettings, kLinear = 2;
    constexpr uint32_t kFromByte = 0x82039294, kFromByteTimes5 = 0x820585DC;  // 1 / 255 and 5 / 255
    // The numbers for the shader
    enum { kObject = 100, kTimeAndHits = 101, kSpeeds = 102, kFirstFactors = 103, kSecondFactors = 104, kFirstColor = 105, kColors = 6,
        kThickness = 228 };
    const uint32_t lit = ctx.r3.u32, instanceNumber = ctx.r4.u32;
    const uint32_t list = TlsSlot(ctx, tls::kRenderObject);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240 - 80);
    Call(ctx, base, stencil_set_marks, Load8(lit + 4), 0u, 1u, 0u);
    // {.., +4 the model, +8 a bit for each visible piece, +12 (2 bytes) which part, +14 (2 bytes) of which mesh, .., +24 how the shield
    // lights up}
    const uint32_t instance = list + kInstances + instanceNumber * kInstanceSize;
    uint32_t impact = Load32(instance + 24);
    if (impact == 0)
    {
        // It has nothing of its own: the usual one for all
        const uint32_t globals = Load32(Load32(kGameGlobalsTag) + 1272);
        const uint32_t usual = Load32((globals != kNone ? TagData(globals) : 0) + 132);
        if (usual != kNone)
            impact = TagData(usual);
    }
    if (impact != 0)
    {
        const uint32_t geometry = TagData(Load32(Load32(instance + 4) + 4)) + 100, mesh = Load32(geometry + 8) + Load16(instance + 14) * 76;
        Call(ctx, base, mesh_part_set_shader, instance, 0u);
        Call(ctx, base, device_choose_own_shader, h3::native::shaders::kShieldImpact, Load8(mesh + 46), 0u, 0u);

        // Two pictures with patterns, repeated and smooth
        const auto SetPicture = [&](uint32_t slot, uint32_t bitmap) {
            Call(ctx, base, device_choose_bitmap, slot, bitmap, 0u);
            Call(ctx, base, device_set_texture_clamp, slot, 0u, 0u, 0u);
            if (Load32(kFilters + slot * 4) != kLinear)
            {
                const uint32_t device = Load32(kGraphicsDevice);
                Store32(kFilters + slot * 4, kLinear);
                Call(ctx, base, texture_set_filter_mode, device, slot, 2u, kLinear);
            }
        };
        SetPicture(0, Load32(impact + 12));
        SetPicture(1, Load32(impact + 28));

        // The light is added to the picture
        if (Load32(kBlendWay) != 1)
        {
            const uint32_t device = Load32(kGraphicsDevice);
            Store32(kBlendWay, 1);
            Call(ctx, base, device_set_blend_enable, device, 1u);
            Call(ctx, base, device_set_blend_operation, device, 0u);
            Call(ctx, base, device_set_source_blend, device, 1u);
            Call(ctx, base, device_set_destination_blend, device, 1u);
        }

        // Where fewer than four numbers are written, the original sends what happens to be there, and the shader doesn't use it
        const auto Send = [&](uint32_t which, uint32_t numbers) { Call(ctx, base, shader_set_constants, which, 1u, numbers); };
        const uint32_t hits = frame.Address(64), speeds = frame.Address(48), factors = frame.Address(32), color = frame.Address(16);
        const auto LitByte = [&](uint32_t at) { return Single(double(Load8(Load32(lit + 12) + at))); };
        Call(ctx, base, game_time_get_seconds);
        StoreFloat(hits, ctx.f1.f64);
        StoreFloat(hits + 4, Single(LitByte(572) * Real(kFromByte)));
        StoreFloat(hits + 8, Single(LitByte(571) * Real(kFromByteTimes5)));
        Send(kTimeAndHits, hits);
        Send(kObject, Load32(lit + 12) + 576);
        const double zero = Real(kZero);
        StoreFloat(speeds, Real(impact + 36));
        StoreFloat(speeds + 4, Real(impact + 40));
        StoreFloat(speeds + 8, zero);
        StoreFloat(speeds + 12, zero);
        Send(kSpeeds, speeds);
        for (uint32_t i = 0; i < 2; ++i)
        {
            for (uint32_t j = 0; j < 12; j += 4)
                StoreFloat(factors + j, Real(impact + 44 + i * 12 + j));
            Send(kFirstFactors + i, factors);
        }
        // Six colors {red, green, blue, how strong}
        for (uint32_t i = 0; i < kColors; ++i)
        {
            const uint32_t from = impact + 68 + i * 16;
            for (uint32_t j = 0; j < 12; j += 4)
                StoreFloat(color + j, Single(Real(from + j) * Real(from + 12)));
            StoreFloat(color + 12, zero);
            Send(kFirstColor + i, color);
        }
        // How far the light is from the object's surface
        const uint32_t thickness = frame.Address(80);
        StoreFloat(thickness, Real(impact + 32));
        Call(ctx, base, vertex_shader_set_rows, kThickness, 1u, thickness);
        Call(ctx, base, geometry_draw_part, geometry, Load16(instance + 14), Load16(instance + 12), Load32(instance + 8));
    }
    if (Load8(kKeepsStates) == 0)
        return Call(ctx, base, stencil_choose_way, 0u);
    return ctx.r3.u32;
})
