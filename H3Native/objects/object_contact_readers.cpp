// Contacts, decals' neighbours, sprites, sound permutations, a vehicle's
// turn (docs/ROADMAP.md 6.3 readers; addresses 820F-8257). Decompiled with
// H3_REPLACE_INT / _FLOAT (replace.h). Callees are called (guest_call.h),
// their outputs in a GuestFrame. Names are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

PPC_EXTERN_FUNC(sub_82081228);  // atan2
PPC_EXTERN_FUNC(sub_8209BC18);
PPC_EXTERN_FUNC(sub_8209FB10);
PPC_EXTERN_FUNC(sub_820AE5E0);
PPC_EXTERN_FUNC(sub_821071C8);  // objects_collide_fully
PPC_EXTERN_FUNC(sub_82113D78);
PPC_EXTERN_FUNC(sub_82143A28);  // fmod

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
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }


    constexpr uint32_t kZero = 0x8202251C;  // lis -32254 + 9500

    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    constexpr uint32_t kActorSize = 2700;
    constexpr uint32_t kOne = 0x820221FC;       // lis -32254 + 8700
    constexpr uint32_t kUnitKinds = 4099;
    constexpr uint32_t kHierarchies = 0x828C425C;  // lis -32116 + 16988

    uint32_t ArrayElement(uint32_t array, uint32_t handle)
    {
        return Element(array, handle, Load32(array + 36));
    }

    // The squared distance of two points, summed the original's way.
    double DistanceSquared(uint32_t a, uint32_t b)
    {
        double x = Single(Real(a) - Real(b)), y = Single(Real(a + 4) - Real(b + 4)), z = Single(Real(a + 8) - Real(b + 8));
        return Single(y * y + Single(x * x + Single(z * z)));
    }

    // Two pairs, in either order.
    bool SamePair(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
    {
        return (a == c && b == d) || (a == d && b == c);
    }

    struct ContactKey
    {
        uint32_t objects[2];
        uint32_t materials[2];  // as s16
        bool terrain;
        uint32_t region;
        uint32_t kind;
    };

    bool SameContact(const ContactKey& a, const ContactKey& b)
    {
        bool materials = SamePair(a.materials[0], a.materials[1], b.materials[0], b.materials[1]);
        if (a.terrain || b.terrain)
            return a.terrain && b.terrain && materials;
        return materials && SamePair(a.objects[0], a.objects[1], b.objects[0], b.objects[1]) && a.region == b.region
            && a.kind == b.kind;
    }
}

// particle_definition_get(r3 {definitions, two arrays}, r4 u16 index) -> the
// element (88 bytes) of the definition's (+12, count +8), then of the first
// array's (+60 count, +68), then of the second's past its size (+32), or 0.
H3_REPLACE_INT(8221C388, particle_definition_get, {
    uint32_t tables = ctx.r3.u32, definition = Load32(tables), built = Load32(definition + 8);
    uint32_t index = ctx.r4.u32 & 0xFFFF;
    if (int32_t(index) < int32_t(built))
        return Load32(definition + 12) + index * 88;
    uint32_t array = Load32(Load32(tables + 4)), rest = index - built;
    if (int32_t(rest) >= 0 && int32_t(rest) < int32_t(Load32(array + 60)))
        return Load32(array + 68) + (rest & 0xFFFF) * 88;
    rest = index - (Load32(array + 32) + built);
    array = Load32(Load32(tables + 8));
    if (int32_t(rest) >= 0 && int32_t(rest) < int32_t(Load32(array + 60)))
        return Load32(array + 68) + (rest & 0xFFFF) * 88;
    return 0;
})

// clump_has_closer_actor(r3 actor, f1 distance) -> bool: another actor of
// its clump (TLS 160, 264 bytes: +32, next +112), active (u8 +7 0), with
// the same target prop (+1196) nearer than that (+52), in behavior 25.
H3_REPLACE_INT(82570A10, clump_has_closer_actor, {
    ppc::FlushModeOff flushModeOff(ctx);
    double distance = ctx.f1.f64;
    uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize), closer = 0;
    if (Load32(data + 1196) == kNone || Load32(data + 108) == kNone)
        return 0;
    uint32_t prop = Load32(TlsElement(ctx, 104, Load32(data + 1196), 60) + 12);
    uint32_t handle = Load32(TlsElement(ctx, 160, Load32(data + 108), 264) + 32);
    for (uint32_t steps = 0, next = 0; handle != kNone; handle = next, steps++)
    {
        if (steps > 0x4000)
            return std::nullopt;
        uint32_t other = TlsElement(ctx, tls::kActors, handle, kActorSize);
        next = Load32(other + 112);
        if (other == data || Load8(other + 7) != 0 || Load32(other + 1196) == kNone)
            continue;
        uint32_t reference = TlsElement(ctx, 104, Load32(other + 1196), 60);
        if (Load32(reference + 12) != prop || (Call(ctx, base, sub_820AE5E0, handle, 25u) & 0xFFFF) == 0xFFFF)
            continue;
        if (Real(reference + 52) < distance)
            closer = 1;
    }
    return closer;
})

// weapon_is_dual_wielded(r3 weapon) -> bool: its unit (+16) has weapons in
// both hands (s8 +602, +603), one of them this.
H3_REPLACE_INT(82100748, weapon_is_dual_wielded, {
    uint32_t weapon = ctx.r3.u32, unit = Load32(Data(ctx, weapon) + 16);
    if (unit == kNone)
        return 0;
    uint32_t data = Data(ctx, unit);
    if ((objects::ShiftBit(uint32_t(int32_t(int8_t(Load8(data + 154))))) & kUnitKinds) == 0)
        return 0;
    int32_t right = int8_t(Load8(data + 602)), left = int8_t(Load8(data + 603));
    if (right == -1 || left == -1)
        return 0;
    return Load32(data + uint32_t(right + 152) * 4) == weapon || Load32(data + uint32_t(left + 152) * 4) == weapon
        ? 1u : 0u;
})

// contact_keys_match(r3, r4 objects, r5, r6 the other's, r7, r8 s16
// materials, r9, r10 the other's, sp: u8 +103, +111 on terrain, +116, +124
// regions, +84, +92 kinds) -> bool: SameContact.
H3_REPLACE_INT(82249388, contact_keys_match, {
    auto material = [](uint32_t value) { return uint32_t(int32_t(int16_t(uint16_t(value)))); };
    uint32_t frame = ctx.r1.u32;
    ContactKey a{{ctx.r3.u32, ctx.r4.u32}, {material(ctx.r7.u32), material(ctx.r8.u32)}, Load8(frame + 103) != 0,
        Load32(frame + 116), Load32(frame + 84)};
    ContactKey b{{ctx.r5.u32, ctx.r6.u32}, {material(ctx.r9.u32), material(ctx.r10.u32)}, Load8(frame + 111) != 0,
        Load32(frame + 124), Load32(frame + 92)};
    return SameContact(a, b) ? 1u : 0u;
})

// contact_effect_matches(r3 effect, r4 contact, r5 near too) -> bool: of
// the contact's kind (u8 +1, +4), between the same, near where the effect
// was if asked (sub_82113D78), and of objects that collide (not kind 3).
H3_REPLACE_INT(82249278, contact_effect_matches, {
    uint32_t effect = ctx.r3.u32, contact = ctx.r4.u32, kind = Load8(contact + 1);
    bool near = (ctx.r5.u32 & 0xFF) != 0;
    if (kind != Load32(effect + 4))
        return 0;
    auto material = [](uint32_t address) { return uint32_t(Short(address)); };
    ContactKey a{{Load32(effect + 44), Load32(effect + 48)}, {material(effect + 52), material(effect + 54)},
        Load8(effect + 18) != 0, material(effect + 176), uint32_t(int32_t(int8_t(Load8(effect + 17))))};
    ContactKey b{{Load32(contact + 4), Load32(contact + 16)}, {material(contact + 12), material(contact + 24)},
        Load8(contact + 56) != 0, material(contact + 60), Load32(contact + 52)};
    if (!SameContact(a, b))
        return 0;
    if (near)
    {
        GuestFrame buffer(ctx, base, 64);
        uint32_t place = Call(ctx, base, sub_82113D78, effect + 124, effect + 112, contact + 28, contact + 40,
            buffer.Address(0));
        if ((place & 0xFF) == 0)
            return 0;
    }
    if (kind == 3)
        return 1;
    uint32_t collide = Call(ctx, base, sub_821071C8, b.objects[0], b.objects[1], contact + 28, contact + 40);
    return (collide & 0xFF) != 0 ? 1u : 0u;
})

// update_phase_choose(r3 current or NONE, r4 period, f1 its own cost) -> the
// phase (of the period) with the least average cost over the last 30 ticks
// (TLS 432: +512), its own cost taken off the current one; or NONE.
H3_REPLACE_INT(82330758, update_phase_choose, {
    ppc::FlushModeOff flushModeOff(ctx);
    int32_t current = ctx.r3.s32, period = ctx.r4.s32;
    if (period <= 0)
        return kNone;
    int32_t start = current != -1 ? current : period - int32_t(Load32(objects::TlsSlot(ctx, 188) + 12)) % period;
    uint32_t costs = objects::TlsSlot(ctx, 432) + 512, result = kNone;
    double least = Real(0x82021694);  // lis -32254 + 5780
    for (int32_t i = 0; i < period; i++)
    {
        int32_t phase = (i + start) % period;
        if (phase >= 30)
            continue;
        if (phase < 0)
            return std::nullopt;
        double sum = 0.0;
        double own = phase == current ? ctx.f1.f64 : 0.0;
        int32_t count = 0;
        for (int32_t tick = phase; tick < 30; tick += period, count++)
            sum = Single(Single(Real(costs + uint32_t(tick) * 4) - own) + sum);
        double average = Single(sum / double(count));
        if (average < least)
        {
            least = average;
            result = uint32_t(phase);
        }
    }
    return result;
})

// sprite_scale_get(r3 record, r4 index, f1 size) -> f1: the size over the
// pixels the sprite (of the sequence s16 +12 of the index's 64 bytes) is
// wide in its bitmap (+16), less its border; or 0.0.
H3_REPLACE_FLOAT(82367D40, sprite_scale_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t record = ctx.r3.u32, tag = Load32(record + 16);
    if (tag == kNone)
        return 0.0f;
    uint32_t bitmap = objects::RawTagAddress(tag);
    int32_t sequence = Short(Load32(record + 68) + ctx.r4.u32 * 64 + 12);
    if (sequence < 0 || sequence >= int32_t(Load32(bitmap + 84)))
        return 0.0f;
    uint32_t sprites = Load32(bitmap + 88) + uint32_t(sequence) * 64;
    if (Load32(sprites + 52) == 0)
        return 0.0f;
    uint32_t sprite = Load32(sprites + 56);
    int32_t index = Short(sprite);
    if (bitmap == 0 || index < 0 || index >= int32_t(Load32(bitmap + 96)))
        return 0.0f;
    uint32_t image = Load32(bitmap + 100) + uint32_t(index) * 48;
    if (image == 0)
        return 0.0f;
    double wide = Single(Real(sprite + 12) - Real(sprite + 8));
    double border = Single(double(Short(bitmap + 6)) * Real(0x820242D8));  // lis -32254 + 17112
    double pixels = Single(Single(wide * double(Short(image + 4)) - border) - Real(kOne));
    return pixels > Real(kZero) ? float(Single(ctx.f1.f64 / pixels)) : 0.0f;
})

// sound_permutation_envelope_get(r3 sound tag, r4 s16 pitch range, r5 s16
// permutation, r6 s16 step) -> f1: the byte of its envelope at the step
// (kept in it), scaled; or 0.0.
H3_REPLACE_FLOAT(821F66E0, sound_permutation_envelope_get, {
    uint32_t tables = Load32(0x827E3640), definition = objects::RawTagAddress(ctx.r3.u32);
    auto word = [](uint32_t value) { return int32_t(int16_t(uint16_t(value))); };
    int32_t permutation = word(ctx.r5.u32), step = word(ctx.r6.u32);
    if (permutation < 0)
        return 0.0f;
    uint32_t range = Load32(Load32(tables + 64) + uint32_t(Short(definition + 6) + word(ctx.r4.u32)) * 12 + 8);
    uint32_t count = Load8(0x827E3644) != 0 ? range >> 26 : range >> 20 & 0x3F;
    if (permutation >= int32_t(count))
        return 0.0f;
    uint32_t first = uint32_t(int32_t(range << 12) >> 12);
    int32_t which = int8_t(Load8(Load32(tables + 76) + (first + uint32_t(permutation)) * 16 + 15));
    uint32_t extra = Load32(Load32(tables + 176) + uint32_t(Short(definition + 18) * 12) + 4);
    uint32_t envelope = Load32(extra + 24) + uint32_t(which) * 16;
    int32_t length = int32_t(Load32(envelope + 4));
    if (length <= 0)
        return 0.0f;
    step = step > 0 ? step : 0;
    step = step < length - 1 ? step : length - 1;
    double value = Load8(Load32(envelope) + Load32(extra + 12) + uint32_t(step));
    return float(Single(value * Real(0x82039294)));  // lis -32252 - 28012
})

// biped_crouch_step_get(r3 biped) -> f1: how far its crouch (+880) moves
// this tick (TLS 188 +8) at its definition's (+880) or its actor's style's
// (TLS 148: +284) speed: down (flag 0x400000 of +372) to 1.0, else up to 0.
H3_REPLACE_FLOAT(8236E968, biped_crouch_step_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = Data(ctx, ctx.r3.u32), actor = Load32(data + 364);
    double speed = Real(objects::RawTagAddress(Load32(data)) + 880), one = Real(kOne);
    if (actor != kNone)
    {
        uint32_t actorData = TlsElement(ctx, tls::kActors, actor, kActorSize), style = Load32(actorData + 2688);
        if (style != kNone && Load8(actorData + 7) == 0)
            if (double own = Real(TlsElement(ctx, 148, style, 392) + 284); own > Real(kZero))
                speed = own;
    }
    double crouch = Real(data + 880), step = Single(Real(objects::TlsSlot(ctx, 188) + 8) * speed);
    double left = Single(one - crouch);
    if ((Load32(data + 372) >> 22 & 1) != 0)
        step = step < left ? step : left;
    else
        step = -(step < crouch ? step : crouch);
    if (Load8(data + 1218) == 6 && (Load32(data + 1224) >> 4 & 1) != 0)
        step = left > one ? one : left;
    return float(step);
})

// biped_turn_direction_get(r3 biped) -> 0 to 3: the quarter its wanted
// movement (+496, +500) points to, 0 while it is small or it may not
// (flag 8 of u16 +1096, flag 0x800 of +392).
H3_REPLACE_INT(82373F00, biped_turn_direction_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = Data(ctx, ctx.r3.u32);
    if ((Load16(data + 1096) & 8) == 0 || (Load32(data + 392) & 0x800) != 0)
        return 0;
    double across = Real(data + 496), along = Real(data + 500);
    // lis -32254 + 11028, + 9932
    if (!(std::fabs(across) > Real(0x82022B14)) && !(std::fabs(along) > Real(0x820226CC)))
        return 0;
    constexpr uint32_t kAngles = 0x820587AC;  // lis -32250 - 30804
    ctx.f1.f64 = along;
    ctx.f2.f64 = across;
    Call(ctx, base, sub_82081228);
    ctx.f1.f64 = Single(Single(ctx.f1.f64) + Real(kAngles + 16));
    uint64_t turn = uint64_t(Load32(kAngles + 20)) << 32 | Load32(kAngles + 24);
    std::memcpy(&ctx.f2.f64, &turn, sizeof(turn));
    Call(ctx, base, sub_82143A28);
    double angle = Single(ctx.f1.f64), limit = Real(kAngles + 12);
    if (!(angle < limit) && !(angle > Real(kAngles + 8)))
        return 3;
    if (angle < Real(kAngles + 4) || angle > Real(kAngles))
        return 0;
    return !(angle < Real(kZero)) && !(angle > limit) ? 1u : 2u;
})

// objects_collide_fully(r3, r4 objects) -> bool: neither is a biped or a
// creature (types 0, 11) whose hierarchy (+160) lacks flag 0x100.
H3_REPLACE_INT(821071C8, objects_collide_fully, {
    auto collides = [&](uint32_t object) {
        if (object == kNone || (objects::ShiftBit(Load8(Header(ctx, object) + 3)) & 2049) == 0)
            return true;
        return (Load32(Element(Load32(kHierarchies), Load32(Data(ctx, object) + 160), 144) + 4) & 0x100) != 0;
    };
    return collides(ctx.r3.u32) && collides(ctx.r4.u32) ? 1u : 0u;
})

// decal_has_room(r3 record, r4 point) -> bool: fewer of its definition's
// (+4) decals (TLS 436: point +64) are within the reach (+32 twice, less
// +8) than it allows (+4, 0 any).
H3_REPLACE_INT(8222FF00, decal_has_room, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t definition = objects::RawTagAddress(Load32(ctx.r3.u32 + 4)), point = ctx.r4.u32;
    uint32_t decals = objects::TlsSlot(ctx, 436), handle = kNone;
    double most = double(float(double(Load32(definition + 4)))), near = 0.0;
    if (!(most > Real(kZero)))
        return 1;
    double reach = Single(Single(Real(definition + 32) - Real(definition + 8)) + Real(definition + 32));
    while ((handle = h3::native::cseries::DataNextHandle(decals, handle)) != kNone)
    {
        uint32_t decal = ArrayElement(decals, handle);
        if (objects::RawTagAddress(Load32(decal + 4)) != definition)
            continue;
        if (!(DistanceSquared(decal + 64, point) > Single(reach * reach)))
            near += 1.0;
    }
    return near < most ? 1u : 0u;
})

// structure_instance_contains(r3 tables, r4 index, r5 flags, r6 point) ->
// bool: the instance (120 bytes) may be tested, the point is in its sphere
// (+64), and sub_8209BC18 finds nothing of its definition (184 bytes: +20)
// there.
H3_REPLACE_INT(8228A790, structure_instance_contains, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t tables = ctx.r3.u32, index = ctx.r4.u32, flags = ctx.r5.u32, point = ctx.r6.u32;
    uint32_t instance = Load32(Load32(tables + 4) + 436) + index * 120, own = Load16(instance + 54);
    uint32_t definition = Load32(Load32(tables + 8) + 16) + uint32_t(Short(instance + 52) * 184);
    if ((own & 2) != 0 || ((flags & 0x400) != 0 && (own & 4) != 0) || int32_t(Load32(definition + 80)) <= 0)
        return 0;
    if (uint32_t built = Load32(tables + 16); (flags & 0x40) != 0 && built != 0)
        if (int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(built + 84))
            || Load16(Load32(built + 88) + index * 4) == 0xFFFF)
            return 0;
    if (DistanceSquared(instance + 64, point) > Single(Real(instance + 76) * Real(instance + 76)))
        return 0;
    GuestFrame buffer(ctx, base, 32);
    Call(ctx, base, sub_8209FB10, instance, point, buffer.Address(0));
    return Call(ctx, base, sub_8209BC18, definition + 20, 0u, buffer.Address(0)) == kNone ? 1u : 0u;
})
