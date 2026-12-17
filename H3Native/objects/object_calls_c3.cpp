// Object, effect and interface functions that call others (docs/ROADMAP.md 6.4). Plain
// H3_REPLACE_INT (replace.h) that store directly, in the original's order.
// Names are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8208B288);
PPC_EXTERN_FUNC(sub_8208B4F8);
PPC_EXTERN_FUNC(sub_8208B8E8);
PPC_EXTERN_FUNC(sub_8209D1A0);
PPC_EXTERN_FUNC(sub_820B4560);
PPC_EXTERN_FUNC(sub_820C3C40);
PPC_EXTERN_FUNC(sub_820DD8D8);
PPC_EXTERN_FUNC(sub_820E0ED0);
PPC_EXTERN_FUNC(sub_820EDA90);
PPC_EXTERN_FUNC(sub_820F0D58);
PPC_EXTERN_FUNC(sub_820F0E68);
PPC_EXTERN_FUNC(sub_82151DF0);
PPC_EXTERN_FUNC(sub_82152178);
PPC_EXTERN_FUNC(sub_82152328);
PPC_EXTERN_FUNC(sub_82152610);
PPC_EXTERN_FUNC(sub_8218E800);
PPC_EXTERN_FUNC(sub_82198EF8);
PPC_EXTERN_FUNC(sub_8221D818);
PPC_EXTERN_FUNC(sub_8221FB88);
PPC_EXTERN_FUNC(sub_8221FCC0);
PPC_EXTERN_FUNC(sub_8222D830);
PPC_EXTERN_FUNC(sub_822388A0);
PPC_EXTERN_FUNC(sub_822402A0);
PPC_EXTERN_FUNC(sub_822DFC60);
PPC_EXTERN_FUNC(sub_822FBBA0);
PPC_EXTERN_FUNC(sub_822FC408);
PPC_EXTERN_FUNC(sub_82301B60);
PPC_EXTERN_FUNC(sub_82302918);
PPC_EXTERN_FUNC(sub_8234B158);
PPC_EXTERN_FUNC(sub_823549A8);
PPC_EXTERN_FUNC(sub_82366800);
PPC_EXTERN_FUNC(sub_823FDBD8);
PPC_EXTERN_FUNC(sub_823FE4A8);
PPC_EXTERN_FUNC(sub_82482628);
PPC_EXTERN_FUNC(sub_82482A48);
PPC_EXTERN_FUNC(sub_82488B10);
PPC_EXTERN_FUNC(sub_82491048);
PPC_EXTERN_FUNC(sub_8249BA60);
PPC_EXTERN_FUNC(sub_8249C6E8);
PPC_EXTERN_FUNC(sub_8249D718);
PPC_EXTERN_FUNC(sub_8249EC38);
PPC_EXTERN_FUNC(sub_82501738);
PPC_EXTERN_FUNC(sub_8258DEF0);

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kZero = 0x8202251C;  // lis -32254 + 9500: 0.0
    constexpr uint32_t kOne = 0x820221FC;  // lis -32254 + 8700: 1.0
    constexpr uint32_t kScenario = 0x827CFF08;
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void Store64(uint32_t address, uint64_t value) { h3::GuestRef<uint64_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    // An element of a data array of `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }
    uint32_t Actor(const PPCContext& ctx, uint32_t actor) { return TlsElement(ctx, tls::kActors, actor, 2700); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }
    // The structure bsp tag of a scenario's bsp.
    uint32_t Bsp(uint32_t bsp) { return objects::RawTagAddress(Load32(Load32(Load32(kScenario) + 24) + bsp * 108 + 12)); }
    // The element a handle names, or 0 for NONE, out of range or stale ones.
    uint32_t DataAt(uint32_t array, uint32_t handle)
    {
        if (handle == kNone || int32_t(handle & 0xFFFF) >= int32_t(Load32(array + 56)))
            return 0;
        uint32_t element = Load32(array + 68) + (handle & 0xFFFF) * Load32(array + 36);
        int32_t salt = Short(element);
        return salt != 0 && salt == int32_t(handle) >> 16 ? element : 0;
    }

    // An interface's child (+28 the list's iterator, +40 the next of one) of
    // a kind (+8) and name (+64), the direct ones before theirs.
    uint32_t FindChild(PPCContext& ctx, uint8_t* base, uint32_t parent, uint32_t kind, uint32_t name)
    {
        if (Load32(parent + 8) == kind && Load32(parent + 64) == name)
            return parent;
        for (bool deep : {false, true})
            for (uint32_t child = Call(ctx, base, sub_82482A48, parent + 28), found = 0; child != 0;)
            {
                if (deep)
                    found = FindChild(ctx, base, child, kind, name);
                else if (Load32(child + 8) == kind && Load32(child + 64) == name)
                    found = child;
                child = Call(ctx, base, sub_82482A48, child + 40);
                if (found != 0)
                    return found;
            }
        return 0;
    }
}

// widget_find_child(r3 widget, r4 kind, r5 name) -> it, one of its children,
// or theirs; or 0 (name unconfirmed).
H3_REPLACE_INT(8248BFA0, widget_find_child, {
    return FindChild(ctx, base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
})

// cluster_iterator_next_cluster(r3 iterator {+4 cluster references (s8 bsp, u8
// cluster), +12 index of 4}) -> r3: the next one's bsp, structure and cluster,
// and sub_8222D830 of its first; 0 at the end.
H3_REPLACE_INT(8222D758, cluster_iterator_next_cluster, {
    uint32_t iterator = ctx.r3.u32, index = Load32(iterator + 12);
    if (index >= 4)
        return 0;
    uint32_t reference = Load16(Load32(iterator + 4) + index * 2);
    int32_t bsp = int8_t(uint8_t(reference >> 8));
    if (bsp == -1)
        return 0;
    Store32(iterator + 8, uint32_t(bsp));
    uint32_t structure = Bsp(uint32_t(bsp));
    Store32(iterator + 16, structure);
    uint32_t cluster = Load32(structure + 184) + (reference & 0xFF) * 220;
    Store32(iterator + 20, cluster);
    uint32_t instances = Load32(Load32(iterator + 16) + 744) + uint32_t(Short(cluster + 156)) * 76;
    Store32(iterator + 24, instances);
    uint32_t count = Load32(instances + 52);
    Store32(iterator + 12, index + 1);
    Store32(iterator + 28, count);
    return Call(ctx, base, sub_8222D830, iterator);
})

// effect_set_event(r3 effect (TLS 136), r4 s16 event) -> r3: into its
// location's (+72, TLS 200: 20 bytes) u8 +3, started (flag 1 of u8 +2).
H3_REPLACE_INT(82235650, effect_set_event, {
    uint32_t handle = ctx.r3.u32, event = ctx.r4.u32, effect = DataAt(objects::TlsSlot(ctx, 136), handle);
    int32_t index = int16_t(uint16_t(event));
    if (effect == 0 || index < 0 || index >= int32_t(Load32(objects::RawTagAddress(Load32(effect + 8)) + 44)))
        return handle;
    uint32_t location = TlsElement(ctx, 200, Load32(effect + 72), 20);
    if (int32_t(Load8(location + 3)) != index)
        Store8(location + 2, Load8(location + 2) & 251u);
    Store8(location + 3, event);
    Store8(location + 2, Load8(location + 2) | 1u);
    return Call(ctx, base, sub_822388A0, handle, Load32(effect + 72));
})

// cinematic_objects_mark_resources(r3 scene, r4 shot, r6 resources) -> r3:
// the objects (116 bytes, +64) in the shot (bits +76), by tag (+68) or, with
// flags 1 or 2 (+72), by name.
H3_REPLACE_INT(822413A0, cinematic_objects_mark_resources, {
    uint32_t scene = ctx.r3.u32, shot = objects::ShiftBit(ctx.r4.u32), resources = ctx.r6.u32, result = scene;
    for (int32_t i = 0; i < int32_t(Load32(scene + 60)); i++)
    {
        uint32_t entry = Load32(scene + 64) + uint32_t(i) * 116;
        if ((Load32(entry + 76) & shot) == 0)
            continue;
        if ((Load32(entry + 72) & 3) == 0)
        {
            result = Call(ctx, base, sub_8221FCC0, resources, Load32(entry + 68));
            continue;
        }
        int32_t name = int16_t(uint16_t(Call(ctx, base, sub_82198EF8, Load32(kScenario), entry)));
        uint32_t object = name >= 0 && name < 2048 ? Load32(objects::TlsSlot(ctx, 560) + uint32_t(name) * 4) : kNone;
        result = Call(ctx, base, sub_8221FB88, resources, object);
    }
    return result;
})

// static_heap_initialize() -> r3: a heap in its static buffer (0xC8000
// bytes the first time), aligned to 16.
H3_REPLACE_INT(8225E680, static_heap_initialize, {
    constexpr uint32_t kGlobals = 0x82A430E0;  // lis -32092 + 12512
    constexpr uint32_t kHeap = kGlobals + 0x3AA4A0, kBuffer = kGlobals + 0x3AB9A8;
    if (Load32(kBuffer) == 0)
    {
        Store32(kBuffer + 4, 0xC8000);
        Store32(kBuffer, kGlobals + 0x3AB9B0);
    }
    uint32_t buffer = Load32(kBuffer), size = Load32(kBuffer + 4), padding = (0u - buffer) & 15;
    uint32_t result = Call(ctx, base, sub_822DFC60, kHeap, buffer + padding, size - padding, 0u);
    Store32(kHeap, 0x82002110);  // lis -32256 + 8464: its functions
    Store32(kGlobals + 0x3AB9A0, kHeap);
    return result;
})

// cache_block_move(r3 cache, r4 block, r5 from, r6 to) -> r3: its pages'
// contents and its address and size (+12); sub_8221D818 first when it is
// in use (u8 +3 from 3).
H3_REPLACE_INT(822ACB98, cache_block_move, {
    uint32_t cache = ctx.r3.u32, block = ctx.r4.u32, from = ctx.r5.u32, to = ctx.r6.u32, pages = Load32(cache + 12);
    uint32_t shift = Load32(pages + 60), element = Element(Load32(cache), block, 20), result = cache;
    if (shift > 31)
        return std::nullopt;
    uint32_t size = Load32(Element(Load32(pages + 112), block, 24) + 4) << shift, start = Load32(cache + 16);
    from = start + (from << shift);
    to = start + (to << shift);
    if (Load8(element + 3) >= 3)
        result = Call(ctx, base, sub_8221D818, Load32(Load32(cache + 52)), block, ctx.r5.u32, ctx.r6.u32);
    if (Load8(element + 3) == 3)
        result = Call(ctx, base, sub_8258DEF0, to, from, size);
    Store32(element + 12, to);
    Store32(element + 16, size);
    return result;
})

// gui_model_node_matrix(r3, r4 model, r5 matrix) -> bool: the first
// of its (+12: +20, +24) nodes, over the matrix.
H3_REPLACE_INT(8249B830, gui_model_node_matrix, {
    uint32_t model = ctx.r4.u32, matrix = ctx.r5.u32, animation = Load32(model + 12), first = Load32(animation + 24);
    if (Load32(animation + 20) == 0 || first == 0)
        return 0;
    GuestFrame buffer(ctx, base, 6416 - 80);
    uint32_t local = buffer.Address(0), spec = buffer.Address(64);
    if ((Call(ctx, base, sub_8249BA60, ctx.r3.u32, model, uint32_t(Load16(first)), local) & 0xFF) == 0)
        return 0;
    for (uint32_t i = 52; i < 68; i += 4)
        StoreFloat(spec + i, Real(kZero));
    Store32(spec + 44, kNone);
    Call(ctx, base, sub_8249D718, first, spec);
    uint32_t saved = Load32(model + 16);
    Store32(model + 16, Load32(model + 12));
    Call(ctx, base, sub_8249C6E8, model, local, spec, 0u);
    Store32(model + 16, saved);
    Call(ctx, base, sub_8249EC38, spec, matrix);
    Call(ctx, base, sub_8209D1A0, local, matrix, matrix);
    return 1;
})

// actor_search_priority(r3 actor) -> 3 for one that may board or
// sub_82501738, whose target (+1196, TLS 104) is of kind 1 or 2 (s8 +28) and
// well enough known (high half of +30: 1, or 2 without u8 +822), or 0.
H3_REPLACE_INT(82533278, actor_search_priority, {
    uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    if ((Call(ctx, base, sub_820B4560, actor) & 0xFF) == 0 && (Call(ctx, base, sub_82501738, actor) & 0xFF) == 0)
        return 0;
    uint32_t target = Load32(data + 1196);
    if (target == kNone)
        return 0;
    uint32_t reference = TlsElement(ctx, 104, target, 60);
    if (Byte(reference + 28) < 1 || Byte(reference + 28) > 2 || Byte(reference + 30) >> 4 < (Load8(data + 822) == 0 ? 2 : 1))
        return 0;
    return (Call(ctx, base, sub_820C3C40, target) & 0xFF) == 0 ? 3u : 0u;
})

// animation_channel_process_events(r3 channel, r4 animation, r5, r8 channel
// before or 0, r9 callback, r10 its data, f1, f2 fractions) -> r3:
// sub_82301B60 between the two.
H3_REPLACE_INT(822FB6B8, animation_channel_process_events, {
    uint32_t channel = ctx.r3.u32, animation = ctx.r4.u32, callback = ctx.r9.u32, data = ctx.r10.u32, before = ctx.r8.u32;
    double from = ctx.f1.f64, to = ctx.f2.f64;
    GuestFrame buffer(ctx, base, 144);
    uint32_t blended = buffer.Address(48);
    uint32_t result = Call(ctx, base, sub_822FBBA0, channel, ctx.r5.u32, callback);
    result = Call(ctx, base, sub_82302918, result, before, blended);
    if ((result & 0xFF) == 0)
        blended = 0;
    uint32_t tag = Load32(channel);
    if (callback == 0)
        return result;
    uint32_t frames = Call(ctx, base, sub_822FC408, objects::RawTagAddress(tag), animation);
    ctx.f1.f64 = from;
    Store32(buffer.Address(32), 1);
    Call(ctx, base, sub_820EDA90, frames);
    ctx.f2.f64 = to;
    ctx.f3.f64 = ctx.f4.f64 = Real(kZero);
    Store8(buffer.Address(7), 0);
    return Call(ctx, base, sub_82301B60, tag, animation, callback, 0u, 0u, blended, data, 1u);
})

// unit_check_dual_weapons(r3 unit) -> r3: with two weapons (s8 +602, +603)
// that can't both be held so (sub_8234B158), tells it (sub_823549A8, 47).
H3_REPLACE_INT(8232E278, unit_check_dual_weapons, {
    uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    if (Load8(data + 602) == 255 || Load8(data + 603) == 255)
        return unit;
    uint32_t first = Load32(data + uint32_t(Byte(data + 602) + 152) * 4);
    uint32_t second = Load32(data + uint32_t(Byte(data + 603) + 152) * 4);
    if ((Call(ctx, base, sub_8234B158, first) & 0xFF) != 0)
        if (uint32_t result = Call(ctx, base, sub_8234B158, second); (result & 0xFF) != 0)
            return result;
    return Call(ctx, base, sub_823549A8, unit, 47u);
})

// object_stop_functions(r3 object, r4 s16 kinds, r5 s16 all of them or 0) ->
// r3: sub_820DD8D8 of its (s16 +354) four running ones (28 bytes, flags s16 +24).
H3_REPLACE_INT(82355A60, object_stop_functions, {
    uint32_t object = ctx.r3.u32, data = Data(ctx, object), result = object;
    uint32_t kinds = ctx.r4.u32, functions = data + uint32_t(Short(data + 354));
    int32_t within = int16_t(uint16_t(ctx.r5.u32));
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t function = functions + i * 28;
        if (Load32(function) == kNone || Load32(function + 8) == kNone || Load8(function + 26) == 0)
            continue;
        int32_t flags = Short(function + 24);
        if (int16_t(uint16_t(kinds & uint32_t(flags))) != 0 && (within == 0 || (flags & ~within) == 0))
            result = Call(ctx, base, sub_820DD8D8, object, function, 1u);
    }
    return result;
})

// biped_update_physics_input(r3 input, r4 biped) -> r3: sub_820F0E68 with
// its definition (+884) into the input's +48, and flag 11 of +392 in u8 +58.
H3_REPLACE_INT(82377540, biped_update_physics_input, {
    uint32_t input = ctx.r3.u32, biped = ctx.r4.u32, data = Data(ctx, biped);
    uint32_t definition = Load32(objects::RawTagAddress(Load32(data)) + 884);
    GuestFrame buffer(ctx, base, 96);
    Call(ctx, base, sub_820F0D58, biped, 0u, definition, data);
    Call(ctx, base, sub_82366800, biped);
    ctx.f2.f64 = Real(kZero);
    Store8(buffer.Address(15), Load8(input + 12) == 0 ? 1 : 0);
    Store32(buffer.Address(28), input + 48);
    Store32(buffer.Address(4), 0);
    Store8(buffer.Address(23), 0);
    Store32(buffer.Address(36), 0);
    Store32(buffer.Address(44), 0);
    uint32_t result = Call(ctx, base, sub_820F0E68, biped, data + 96, data + 108, data, biped, definition, definition + 8, 0u);
    Store8(input + 58, Load32(Data(ctx, biped) + 392) >> 11 & 1);
    return result;
})

// biped_update_lean(r3 biped) -> 0: its movement state's (s16 +358) +16, by
// sub_820E0ED0 from the tag's +876, or 0.0 while +1224 counts.
H3_REPLACE_INT(8238A788, biped_update_lean, {
    uint32_t biped = ctx.r3.u32, data = Data(ctx, biped), tag = objects::RawTagAddress(Load32(data));
    uint32_t state = data + uint32_t(Short(data + 358)), time = Load32(data + 1224);
    if (int32_t(time) > 0)
    {
        StoreFloat(state + 16, Real(kZero));
        return 0;
    }
    ctx.f1.f64 = Real((Load32(data + 392) & 8) != 0 ? kZero + 26320 : tag + 876);
    Call(ctx, base, sub_820E0ED0, biped, tag + 1040, data + 400, data + 496, time, state + 16);
    return 0;
})

// user_storage_flush(r3 parameters) -> 1, or r3: what waits (u8
// +19054) to the session's (+0: +0x682F0) observer, once only one is left.
H3_REPLACE_INT(823CBBB0, user_storage_flush, {
    uint32_t state = ctx.r3.u32, session = Load32(state);
    if (Load8(state + 19054) == 0 || session == 0)
        return 1;
    uint32_t user = Load32(session + 0x682F0);
    if (Load8(state + 19053) == 0 && user != kNone
        && (Load32(0x827ADCC8 + 16 + user * 1592) >> 1 & 1) != 0  // lis -32133 - 9016
        && Call(ctx, base, sub_823FE4A8) != 1)
        return 1;
    uint32_t result = Call(ctx, base, sub_823FDBD8, Load32(session + 0x682F0), state);
    Store8(state + 19053, 1);
    Store8(state + 19054, 0);
    return result;
})

// interface_view_begin(r3 view) -> r3: its rectangle (+52) as the window's,
// scaled in a split screen game, its camera (+4, +140) and user (+10688).
H3_REPLACE_INT(8244CDC0, interface_view_begin, {
    constexpr uint32_t kRectangles = 0x8281DA20;  // lis -32126 - 9696
    uint32_t view = ctx.r3.u32, state = objects::TlsSlot(ctx, 184);
    GuestFrame buffer(ctx, base, 64);
    uint32_t window = buffer.Address(0), rectangle = buffer.Address(8);
    Store64(window, ppc::Load64(view + 52));
    if (state != 0 && Load8(state + 5) != 0 && Load8(0x8272CD3F) != 0)  // lis -32141 - 12993
    {
        Call(ctx, base, sub_822402A0, window, buffer.Address(16), rectangle);
        Call(ctx, base, sub_82488B10);
        Store64(rectangle, ppc::Load64(0x8273042C));  // lis -32141 + 1068
        Call(ctx, base, sub_8218E800, window, rectangle);
    }
    uint64_t scaled = ppc::Load64(window), whole = ppc::Load64(view + 52);
    Store64(rectangle, whole);
    ctx.f2.f64 = Real(kOne);
    ctx.f1.f64 = Real(kOne + 800);
    Call(ctx, base, sub_82151DF0, rectangle);
    Store64(kRectangles + 8, whole);
    Call(ctx, base, sub_82152178, window);
    Store64(kRectangles, scaled);
    Call(ctx, base, sub_82152328, view + 4, view + 140);
    return Call(ctx, base, sub_82152610, Load32(view + 10688));
})

// loading_screen_update() -> r3: its progress (0x828C4944) from widget 669 of
// the window of user 255, which opens or closes as sub_8208B4F8 says.
H3_REPLACE_INT(8246F498, loading_screen_update, {
    double progress = Real(kZero);
    if (uint32_t window = Call(ctx, base, sub_8208B288, 255u); window != 0)
        if (uint32_t widget = FindChild(ctx, base, window, 0, 669); widget != 0)
            progress = Real(widget + 112);
    StoreFloat(0x828C4944, progress);  // lis -32116 + 18756
    if ((Call(ctx, base, sub_8208B4F8, 0u) & 0xFF) == 0)
        return Call(ctx, base, sub_8208B8E8, 255u);
    if (uint32_t window = Call(ctx, base, sub_8208B288, 255u); window != 0)
        if (uint32_t found = Call(ctx, base, sub_82482628, 0x83142940u, 4u, window); found != 0)  // lis -31980 + 10560
            return found;
    return Call(ctx, base, sub_82491048, 255u, 0u);
})
