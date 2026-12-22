// Which look an element of a menu or of the display has now: normal, chosen, just coming, just going...
//
// An element's definition has a list of looks; each has its own animation.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82136D30);  // player_get_descriptor_value: (r3, r4 state, r5 element, r6, r7 buffer) -> byte
PPC_EXTERN_FUNC(sub_82135920);  // (r3 hud, r4 state, r5 element; r6) -> byte
PPC_EXTERN_FUNC(sub_82135D90);  // widget_flags_any: (r3 hud, r4 state, r5 element; r6) -> byte
PPC_EXTERN_FUNC(sub_82135F00);  // team_allows_either: (r3 hud, r4 state, r5 element; r6) -> byte

namespace
{
    namespace objects = h3::native::objects;

    // The value for a state of an element of the display, or -1 when it is for the other case (flagged or not)
    uint32_t WidgetStateValue(uint32_t states, uint32_t index, bool flagged)
    {
        // There is no animation for this look
        uint32_t datum = objects::Load32(states + index * 20 + 16);
        if (datum == objects::kNone)
            return 0;
        uint32_t tag = objects::RawTagAddress(datum);
        // Is it of the kind that was asked for?
        bool special = (objects::Load16(tag) & 6) != 0;
        if (special != flagged)
            return objects::kNone;
        // How long it takes
        return objects::Load32(tag + 88);
    }

    // The entry's (+32 count, +36 states) state value at index, or 0 without states.
    uint32_t EntryStateValue(uint32_t entry, uint32_t index)
    {
        if (objects::Load32(entry + 32) == 0)
            return 0;
        uint32_t states = objects::Load32(entry + 36);
        if (states == 0)
            return 0;
        return WidgetStateValue(states, index, false);
    }

    // sub_82136268 (r3 entry, r4 kind 0-6, r5 0): kind 0 -1, kind 1..6 the entry's state value at kind - 1 (kind 2 is
    // -1 without states, the others 0).
    uint32_t EntryKindValue(uint32_t entry, uint32_t kind)
    {
        // There are only these
        if (kind > 6)
            return 0;
        if (kind == 0)
            return objects::kNone;
        uint32_t states = objects::Load32(entry + 32) != 0 ? objects::Load32(entry + 36) : 0;
        if (states == 0)
            return kind == 2 ? objects::kNone : 0u;
        return WidgetStateValue(states, kind - 1, false);
    }
}

// Chooses the animation for an element.
//   In:  r3 menu {+16 and +1152 flags}; r4 definition; r5 group; r6 element; r8 what it does now; r9 what is wanted;
//        r10 for how long already
//   Out: r3 = what it does next
// (name unconfirmed)
H3_REPLACE_INT(82135FE8, hud_widget_choose_state, {
    uint32_t hud = ctx.r3.u32, widget = ctx.r4.u32;
    int32_t index = int32_t(ctx.r5.u32), stateIndex = int32_t(ctx.r6.u32);
    int32_t mode = int32_t(ctx.r8.u32), threshold = int32_t(ctx.r10.u32);
    uint32_t kind = ctx.r9.u32;
    uint32_t element = 0, state = 0;
    // 2 = just be there; some elements don't have that
    auto finish = [&]() -> uint32_t {
        // Everything but 2 is given out as it is
        if (mode != 2)
            return uint32_t(mode);
        // The state or the element can say that it isn't to be there
        if (state != 0 && (objects::Load8(state + 6) & 1))
            return 0;
        if (element != 0 && (objects::Load8(element + 6) & 1))
            return 0;
        return uint32_t(mode);
    };
    if (widget == objects::kNone)
        return finish();
    // Find the widget's definition, and the element in it
    uint32_t tag = objects::RawTagAddress(widget);
    if (index < 0 || index >= int32_t(objects::Load32(tag)))
        return finish();
    // The group; it has two lists, the numbers of the second go on where the first ends
    element = objects::Load32(tag + 4) + uint32_t(index) * 80;
    int32_t first = int32_t(objects::Load32(element + 56));
    if (stateIndex < first)
        state = objects::Load32(element + 60) + uint32_t(stateIndex) * 84;
    else
        state = objects::Load32(element + 72) + uint32_t(stateIndex - first) * 68;
    if (state == 0)
        return finish();
    // How long does the animation take that is wanted?
    int32_t value = int32_t(EntryKindValue(state, kind));
    // It is just there. If it is chosen: does it have an animation for that?
    if (mode == 2)
    {
        if (kind == 0)
        {
            if (objects::Load8(hud + 16) != 0 && EntryStateValue(state, 0) != 0)
                mode = 1;
            else if (EntryStateValue(state, 3) != 0)
                mode = 4;
        }
        else if (kind == 1 || (kind >= 4 && kind <= 6))
        {
            // Not done yet: go on with it
            if (threshold < value && value != -1)
                mode = int32_t(kind);
        }
    }
    // It isn't there: only the ones that make it come or go
    else if (mode == 0)
    {
        if (kind == 2 || kind == 3)
        {
            if (EntryStateValue(state, 4) != 0)
                mode = 5;
        }
        else if (kind == 1 || (kind >= 4 && kind <= 6))
        {
            if (threshold < value)
                mode = int32_t(kind);
        }
    }
    // Some leave animations out while a flag is set
    if ((objects::Load8(state + 6) & 8) && objects::Load8(hud + 1152) != 0)
    {
        if (mode == 4)
        {
            mode = 2;
            // Straight to the mode 2 checks.
            return finish();
        }
        if (mode == 5)
            return 0u;
    }
    return finish();
})

// Gives whether an element can be used now, and how.
//   In:  r3 menu; r4 player; r5 definition; r6 group; r7 element; r8 passed on; r9 where to put a flag
//   Out: r3 = 0 no, 2, 3 or 6
// (name unconfirmed)
H3_REPLACE_STORES(82135740, hud_widget_get_activity, {
    uint32_t hud = ctx.r3.u32, first = ctx.r4.u32, widget = ctx.r5.u32, out = ctx.r9.u32, sixth = ctx.r8.u32;
    int32_t index = int32_t(ctx.r6.u32), stateIndex = int32_t(ctx.r7.u32);
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 1);
    // Not known yet
    stores.Store8(out, 0);
    if (widget == objects::kNone)
        return 0u;
    // Find the widget's definition, and check that the number is in its list
    uint32_t tag = objects::RawTagAddress(widget);
    if (index < 0 || index >= int32_t(objects::Load32(tag)))
        return 0u;
    // The group, and the element in one of its two lists
    uint32_t element = objects::Load32(tag + 4) + uint32_t(index) * 80;
    int32_t count = int32_t(objects::Load32(element + 56));
    uint32_t state = stateIndex < count ? objects::Load32(element + 60) + uint32_t(stateIndex) * 84
                                        : objects::Load32(element + 72) + uint32_t(stateIndex - count) * 68;
    if (state == 0)
        return 0u;
    // Does it show something about the player? The element can say so, or its group
    uint32_t own = objects::Load32(state + 8) != 0 ? objects::Load32(state + 12) : 0;
    uint32_t inherited = objects::Load32(element + 8) != 0 ? objects::Load32(element + 12) : 0;
    bool active = false;
    for (uint32_t entry : { inherited, own })
        if (entry != 0 && (objects::Load16(entry + 16) != 0 || objects::Load16(entry + 24) != 0))
        {
            active = true;
            break;
        }
    // The original's frame: 144 bytes, its buffer at r1 + 80.
    // The functions that are called want a buffer on the stack, just as deep as the original's
    h3::native::GuestFrame frame(ctx, base, 144 - 80);
    uint32_t result;
    if (active)
    {
        // Each of these questions can say that the widget isn't to be drawn at all
        if ((h3::native::Call(ctx, base, sub_82136D30, first, state, element, sixth, frame.Address(0)) & 0xFF) == 0)
            return 0u;
        if ((h3::native::Call(ctx, base, sub_82135920, hud, state, element) & 0xFF) == 0)
            return 0u;
        result = 6;
    }
    // The other kind of widget: only the second question, and then which of two answers fits
    else
    {
        if ((h3::native::Call(ctx, base, sub_82135920, hud, state, element, sixth, 0) & 0xFF) == 0)
            return 0u;
        result = (h3::native::Call(ctx, base, sub_82135D90, hud, state, element) & 0xFF) ? 3u : 2u;
    }
    // One more question, only for the flag that the caller gets
    if (h3::native::Call(ctx, base, sub_82135F00, hud, state, element) & 0xFF)
        stores.Store8(out, 1);
    return result;
})

#endif
