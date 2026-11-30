// HUD widget state selection (which of a widget's states applies, from
// its definition's state block and the HUD's runtime state), decompiled
// (docs/ROADMAP.md 6.3 milestone A; replace.h for the mechanism). Tags are
// read in guest memory the way the originals read them (RawTagAddress, no
// checks). Names are guesses ("name unconfirmed").

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82136D30);  // (r3, r4 state, r5 element, r6, r7 buffer) -> byte (recompiled; writes the buffer)
PPC_EXTERN_FUNC(sub_82135920);  // (r3 hud, r4 state, r5 element; r6) -> byte (recompiled, pure)
PPC_EXTERN_FUNC(sub_82135D90);  // (r3 hud, r4 state, r5 element; r6) -> byte (recompiled, pure)
PPC_EXTERN_FUNC(sub_82135F00);  // (r3 hud, r4 state, r5 element; r6) -> byte (recompiled, pure)

namespace
{
    namespace objects = h3::native::objects;

    // sub_824A3998 (r3 states, r4 index, r5 byte): the 20-byte entry's +16
    // tag datum (-1: 0); its +88 word unless its u16 +0 flags (bits 1 / 2)
    // disagree with the byte (set: needs a flag; clear: needs neither),
    // then -1.
    uint32_t WidgetStateValue(uint32_t states, uint32_t index, bool flagged)
    {
        uint32_t datum = objects::Load32(states + index * 20 + 16);
        if (datum == objects::kNone)
            return 0;
        uint32_t tag = objects::RawTagAddress(datum);
        bool special = (objects::Load16(tag) & 6) != 0;
        if (special != flagged)
            return objects::kNone;
        return objects::Load32(tag + 88);
    }

    // The entry's (+32 count, +36 states) state value at index, or 0
    // without states.
    uint32_t EntryStateValue(uint32_t entry, uint32_t index)
    {
        if (objects::Load32(entry + 32) == 0)
            return 0;
        uint32_t states = objects::Load32(entry + 36);
        if (states == 0)
            return 0;
        return WidgetStateValue(states, index, false);
    }

    // sub_82136268 (r3 entry, r4 kind 0-6, r5 0): kind 0 -1, kind 1..6 the
    // entry's state value at kind - 1 (kind 2 is -1 without states, the
    // others 0).
    uint32_t EntryKindValue(uint32_t entry, uint32_t kind)
    {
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

// hud_widget_choose_state(r3 hud state, r4 widget tag, r5 index, r6
// state index, r8 mode, r9 kind, r10 threshold) -> the mode, possibly
// changed: the widget tag's +0/+4 block (80 bytes) element at r5 holds
// two state blocks (+56 count / +60 84-byte elements, then +72 68-byte
// ones) indexed by r6. Mode 2 with kind 0: 1 when the HUD state's +16
// byte is set and state value 0 is valid, else 4 when state value 3 is;
// mode 2 with kind 1 / 4-6, or mode 0 with kind 1 / 4-6: kind when the
// threshold is below the kind's value (sub_82136268; mode 2 also needs it
// not -1); mode 0 kind 2 / 3: 5 when state value 4 is valid. States with
// +6 bit 3 while the HUD state's +1152 byte is set turn 4 into 2 and 5
// into 0; a resulting 2 is 0 when the state or the element has +6 bit 0
// set (name unconfirmed).
H3_REPLACE_INT(82135FE8, hud_widget_choose_state, {
    uint32_t hud = ctx.r3.u32, widget = ctx.r4.u32;
    int32_t index = int32_t(ctx.r5.u32), stateIndex = int32_t(ctx.r6.u32);
    int32_t mode = int32_t(ctx.r8.u32), threshold = int32_t(ctx.r10.u32);
    uint32_t kind = ctx.r9.u32;
    uint32_t element = 0, state = 0;
    auto finish = [&]() -> uint32_t {
        if (mode != 2)
            return uint32_t(mode);
        if (state != 0 && (objects::Load8(state + 6) & 1))
            return 0;
        if (element != 0 && (objects::Load8(element + 6) & 1))
            return 0;
        return uint32_t(mode);
    };
    if (widget == objects::kNone)
        return finish();
    uint32_t tag = objects::RawTagAddress(widget);
    if (index < 0 || index >= int32_t(objects::Load32(tag)))
        return finish();
    element = objects::Load32(tag + 4) + uint32_t(index) * 80;
    int32_t first = int32_t(objects::Load32(element + 56));
    if (stateIndex < first)
        state = objects::Load32(element + 60) + uint32_t(stateIndex) * 84;
    else
        state = objects::Load32(element + 72) + uint32_t(stateIndex - first) * 68;
    if (state == 0)
        return finish();
    int32_t value = int32_t(EntryKindValue(state, kind));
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
            if (threshold < value && value != -1)
                mode = int32_t(kind);
        }
    }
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

// hud_widget_get_activity(r3 hud state, r4, r5 widget tag, r6 index, r7
// state index, r8, r9 out byte) -> 0, 2, 3 or 6; out = 0, then 1 when
// sub_82135F00 holds. The widget's element / state as in
// hud_widget_choose_state; when either's +8/+12 entry has a u16 +16 or
// +24 set, 6 if sub_82136D30 (into a stack buffer) and sub_82135920 hold;
// else 2 or 3 (sub_82135D90) if sub_82135920 holds. The recompiled
// callees run in a frame as deep as the original's (sub_82135920 reads
// the r6 sub_82136D30 leaves) (name unconfirmed).
H3_REPLACE_STORES(82135740, hud_widget_get_activity, {
    uint32_t hud = ctx.r3.u32, first = ctx.r4.u32, widget = ctx.r5.u32, out = ctx.r9.u32, sixth = ctx.r8.u32;
    int32_t index = int32_t(ctx.r6.u32), stateIndex = int32_t(ctx.r7.u32);
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 1);
    stores.Store8(out, 0);
    if (widget == objects::kNone)
        return 0u;
    uint32_t tag = objects::RawTagAddress(widget);
    if (index < 0 || index >= int32_t(objects::Load32(tag)))
        return 0u;
    uint32_t element = objects::Load32(tag + 4) + uint32_t(index) * 80;
    int32_t count = int32_t(objects::Load32(element + 56));
    uint32_t state = stateIndex < count ? objects::Load32(element + 60) + uint32_t(stateIndex) * 84
                                        : objects::Load32(element + 72) + uint32_t(stateIndex - count) * 68;
    if (state == 0)
        return 0u;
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
    h3::native::GuestFrame frame(ctx, base, 144 - 80);
    uint32_t result;
    if (active)
    {
        if ((h3::native::Call(ctx, base, sub_82136D30, first, state, element, sixth, frame.Address(0)) & 0xFF) == 0)
            return 0u;
        if ((h3::native::Call(ctx, base, sub_82135920, hud, state, element) & 0xFF) == 0)
            return 0u;
        result = 6;
    }
    else
    {
        if ((h3::native::Call(ctx, base, sub_82135920, hud, state, element, sixth, 0) & 0xFF) == 0)
            return 0u;
        result = (h3::native::Call(ctx, base, sub_82135D90, hud, state, element) & 0xFF) ? 3u : 2u;
    }
    if (h3::native::Call(ctx, base, sub_82135F00, hud, state, element) & 0xFF)
        stores.Store8(out, 1);
    return result;
})

#endif
