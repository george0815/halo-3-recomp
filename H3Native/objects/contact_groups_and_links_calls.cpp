// How things touch and hold each other: groups of contacts are renewed, joined and measured, a body is held at a point of another one
// (somebody who hangs at a vehicle, what a gravity gun carries), and a thing breaks into its connected pieces.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820E83C0, vector3d_clamp_length);
H3_GAME_FUNCTION(820EB010, physics_body_part_get_angular_velocity);
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(820EC098, physics_body_part_add_velocity);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F1B10, physics_body_get_mass);
H3_GAME_FUNCTION(820F26B0, quaternion_get_axis_angle);
H3_GAME_FUNCTION(820F2DF0, matrix3x3_multiply);
H3_GAME_FUNCTION(820F2FC0, real_matrix3x3_transpose);
H3_GAME_FUNCTION(820F3050, matrix3x3_transform_vector);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(821134B0, impact_update);
H3_GAME_FUNCTION(821153F8, point_lift_out_of_ground);
H3_GAME_FUNCTION(821159A0, body_count_impacts);
H3_GAME_FUNCTION(821B9E60, value_list_append);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821ECF88, matrix3x3_transform_vector_transposed);
H3_GAME_FUNCTION(82248478, impact_delete);
H3_GAME_FUNCTION(82249278, contact_effect_matches);
H3_GAME_FUNCTION(822494B0, impact_lose_contact);
H3_GAME_FUNCTION(82249588, contact_make_directions);
H3_GAME_FUNCTION(822503E8, node_region_count);
H3_GAME_FUNCTION(82250408, byte_table_get);
H3_GAME_FUNCTION(82250B60, physics_list_delete);
H3_GAME_FUNCTION(822523E8, phantom_affects_body);
H3_GAME_FUNCTION(82252C58, body_pull_to_link);
H3_GAME_FUNCTION(82254928, body_update_part_and_neighbors);
H3_GAME_FUNCTION(82255D70, body_forget_impacts);
H3_GAME_FUNCTION(82257690, broken_pieces_collect);
H3_GAME_FUNCTION(8225DD88, speed_change_to_stop_at);
H3_GAME_FUNCTION(82318D78, object_add_speed);
H3_GAME_FUNCTION(8233C5D0, object_damage_constraint_is_set);
H3_GAME_FUNCTION(8233C698, object_region_is_destroyed);
H3_GAME_FUNCTION(8263B5A0, havok_body_is_awake);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

                                              // .., +44 the object, +48 the other one, .., +112 direction, +124 place, ..}
    constexpr uint32_t kNoDirection = 0x8203AA90, kThousandth = 0x8203AA78;

    // A body, 144 bytes {.., +8 its object, .., +16 its list of groups, .., +32 its parts, 72 bytes each, +36 how many, ..}
    uint32_t Body(uint32_t handle) { return Element(Load32(kPhysicsBodies), handle, 144); }
    uint32_t BodyOf(const PPCContext& ctx, uint32_t object) { return Body(Load32(Data(ctx, object) + 160)); }

    // A walk through all contacts of an object: {(byte) a mode, +4 the object, +8 (16 bits) which part, +10 which contact}
    void BeginContacts(PPCContext& ctx, uint8_t* base, uint32_t walk, uint32_t object, uint32_t mode)
    {
        Store32(walk + 4, object);
        Store16(walk + 8, 0);
        Store16(walk + 10, 0xFFFF);
        Store8(walk, mode);
        Call(ctx, base, object_contact_iterator_next, walk);
    }
    bool HasContact(PPCContext& ctx, uint8_t* base,
        uint32_t walk) { return True(Call(ctx, base, object_contact_iterator_is_valid, walk)); }
    // {.., +4 its group, .., +24 place, +36 direction, .., +65 and +66 (bytes) which parts}
    uint32_t Contact(const PPCContext& ctx, uint32_t walk)
    {
        const uint32_t parts = Load32(BodyOf(ctx, Load32(walk + 4)) + 32);
        return Load32(parts + uint32_t(Short(walk + 8)) * 72) + uint32_t(Short(walk + 10)) * 68;
    }

    using namespace h3::native::cseries::vectors;

    // Three products added up. The console rounds after each step, so the order counts
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }
    Vector Scaled(const Vector& v, double by) { return {Single(v.x * by), Single(v.y * by), Single(v.z * by)}; }
    Vector Difference(const Vector& a, const Vector& b) { return {Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; }

    // The game's own: gives a vector in memory the length 1, and says how long it was
    double Normalize(PPCContext& ctx, uint8_t* base, uint32_t vector)
    {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    }
}

// Before the contacts of a step are collected: each group begins empty.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82247FF0, contact_groups_begin_step, {
    GuestFrame frame(ctx, base, 64);
    // From now on contacts are collected
    Store8(TlsSlot(ctx, tls::kImpactGlobals) + 132, 1);
    const uint32_t entryAt = frame.Address(0), search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kImpacts));
    while (true)
    {
        const uint32_t group = Call(ctx, base, data_iterator_next, search);
        Store32(entryAt, group);
        if (group == 0)
            break;
        // The list that the body has of its groups is made new, too
        if (const uint32_t body = Load32(Data(ctx, Load32(group + 44)) + 160); body != kNone)
            Call(ctx, base, body_forget_impacts, Body(body));
        if (const uint32_t kind = Load32(group + 4); kind != 3 && kind != 0)
            Store16(group + 12, 0);
    }
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kImpactLists));
})

// After that: gives each group to its body's list. Groups of objects without a body are thrown away.
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(822480D8, contact_groups_end_step, {
    GuestFrame frame(ctx, base, 48);
    // All contacts of this step are there
    Store8(TlsSlot(ctx, tls::kImpactGlobals) + 132, 0);
    const uint32_t entryAt = frame.Address(0), search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kImpacts));
    while (true)
    {
        const uint32_t group = Call(ctx, base, data_iterator_next, search);
        Store32(entryAt, group);
        // That was the last group
        if (group == 0)
            return 0;
        if (const uint32_t body = Load32(Data(ctx, Load32(group + 44)) + 160); body != kNone)
            Call(ctx, base, value_list_append, Body(body), Load32(search + 4));
        else
            Call(ctx, base, impact_delete, Load32(search + 4));
    }
})

// Joins groups of contacts of the same body that are near each other: the one that is worth more takes the contacts of the other.
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82248B70, contact_groups_join, {
    constexpr uint32_t kNearSquared = 0x82000A10;  // 2.25: up to 1.5 far away
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    // Does it already have sounds or effects?
    const auto IsUsed = [](uint32_t group) {
        for (const uint32_t at : {56, 64, 72, 76, 80})
            if (Load32(group + at) != kNone)
                return true;
        return false;
    };
    const uint32_t walk = frame.Address(0), entryAt = frame.Address(16), search = frame.Address(20), message = frame.Address(32);
    BeginTableSearch(search, TlsSlot(ctx, tls::kImpacts));
    while (true)
    {
        const uint32_t group = Call(ctx, base, data_iterator_next, search);
        Store32(entryAt, group);
        if (group == 0)
            return 0;
        const uint32_t handle = Load32(search + 4), bodyHandle = Load32(Data(ctx, Load32(group + 44)) + 160);
        const bool isUsed = IsUsed(group);
        // Things without a body have no list of groups
        if (bodyHandle == kNone)
            continue;
        const uint32_t body = Body(bodyHandle);
        bool hasMore = false;
        // Takes the contacts of one other group
        const auto Join = [&](uint32_t otherHandle) {
            const uint32_t other = TlsElement(ctx, tls::kImpacts, otherHandle, 180);
            const bool otherIsUsed = IsUsed(other);
            // An empty one, or one that is worth more than this
            if (Load16(other + 12) == 0 || !(Real(group + 28) > Real(other + 28)))
                return;
            const Vector way = Difference(ReadVector(other + 124), ReadVector(group + 124));
            if (!(Sum(way.y, way.y, way.z, way.z, way.x, way.x) < Real(kNearSquared)) || (!isUsed && otherIsUsed))
                return;
            bool tookSome = false;
            for (BeginContacts(ctx, base, walk, Load32(body + 8), 0); HasContact(ctx, base, walk); Call(ctx, base,
                object_contact_iterator_next, walk))
            {
                const uint32_t contact = Contact(ctx, walk);
                if (Load32(contact + 4) != otherHandle)
                    continue;
                // The same as when a new contact is told {(byte) .., +1 (byte) which kind, .., +4 the object, +8 its part, ..,
                // +16 the other one, +20 its part, .., +28 place, +40 direction, ..}
                Store32(message + 4, Load32(other + 44));
                Store16(message + 12, Load16(other + 52));
                Store16(message + 24, Load16(other + 54));
                Store32(message + 16, Load32(other + 48));
                Store8(message + 1, 1);
                Store8(message, 0);
                Store16(message + 2, 0);
                Store32(message + 20, uint32_t(Byte(contact + 66)));
                Store32(message + 8, uint32_t(Byte(contact + 65)));
                Copy(message + 28, contact + 24, 12);
                Copy(message + 40, contact + 36, 12);
                Store32(message + 52, kNone);
                Store8(message + 56, 0);
                Store8(message + 57, 0);
                Store16(message + 58, 0);
                Store16(message + 60, 0xFFFF);
                Store16(message + 62, 0xFFFF);
                if (!True(Call(ctx, base, contact_effect_matches, group, message, 1u)))
                    continue;
                // It fits: it leaves the other group and comes into this one
                Call(ctx, base, impact_lose_contact, other, otherHandle, 1u);
                Store16(group + 12, Load16(group + 12) + 1);
                hasMore = tookSome = true;
                Store32(contact + 4, handle);
            }
            if (tookSome && Load16(other + 12) != 0)
                Call(ctx, base, impact_update, other, otherHandle);
        };
        for (uint32_t i = 0; int32_t(i) < int32_t(Call(ctx, base, body_count_impacts, body)); ++i)
            if (const uint32_t other = Load32(TlsElement(ctx, tls::kImpactLists, Load32(body + 16), 136) + 4 + i * 4); other != handle)
                Join(other);
        if (hasMore)
            Call(ctx, base, impact_update, group, handle);
    }
})

// Measures a group of contacts: the smallest rectangle around all of them, for the dust and the sparks there.
//   In:  r3 the group; r4 its handle; r5 which part of the body; r7 where to put the middle; r8 and r10 where to put the directions of both
//        sides; r9 where to put the direction out of the surface; on the stack: where to put half of how long both sides are
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82249718, contact_group_measure, {
    constexpr uint32_t kLargest = 0x82021694, kLowest = 0x82022024, kHalfHere = 0x82022DC0;
    const uint32_t group = ctx.r3.u32, handle = ctx.r4.u32, part = ctx.r5.u32, middle = ctx.r7.u32, sideU = ctx.r8.u32;
    const uint32_t normal = ctx.r9.u32, sideV = ctx.r10.u32, halfU = Load32(ctx.r1.u32 + 84), halfV = Load32(ctx.r1.u32 + 92);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    const uint32_t walk = frame.Address(0), flat = frame.Address(16), offset = frame.Address(32);
    const uint32_t other = frame.Address(48), first = frame.Address(96);
    // What the group knows already: its direction and its middle
    Copy(normal, group + 112, 12);
    Copy(middle, group + 124, 12);
    const double zero = Real(kZero), half = Real(kHalfHere);
    const auto FromMany = [&] {
        // The contacts in two different coordinate systems: one for each object. The smaller rectangle wins
        struct Range
        {
            double least, most;
            void Add(double value)
            {
                if (!(most > value))
                    most = value;
                if (least > value)
                    least = value;
            }
            double Size() const { return Single(most - least); }
            double Middle(double half) const { return Single(Single(most + least) * half); }
        };
        const Range nothing{Real(kLargest), Real(kLowest)};
        Range u = nothing, v = nothing, otherU = nothing, otherV = nothing;
        const uint32_t object = Load32(group + 44), body = BodyOf(ctx, object), otherObject = Load32(group + 48);
        const bool hasOther = otherObject != kNone;
        Call(ctx, base, contact_make_directions, group, object, first);
        if (hasOther)
            Call(ctx, base, contact_make_directions, group, Load32(group + 48), other);
        for (BeginContacts(ctx, base, walk, Load32(body + 8), 1); HasContact(ctx, base, walk); Call(ctx, base, object_contact_iterator_next,
            walk))
        {
            const uint32_t contact = Contact(ctx, walk);
            if (Load32(contact + 4) != handle)
                continue;
            WriteVector(offset, Difference(ReadVector(contact + 24), ReadVector(middle)));
            Call(ctx, base, matrix3x3_transform_vector_transposed, first, offset, flat);
            u.Add(Real(flat));
            v.Add(Real(flat + 4));
            // How it looks from the other object
            if (!hasOther)
                continue;
            Call(ctx, base, matrix3x3_transform_vector, other, offset, flat);
            otherU.Add(Real(flat));
            otherV.Add(Real(flat + 4));
        }
        uint32_t axes = first;
        if (hasOther && !(Single(v.Size() * u.Size()) > Single(otherU.Size() * otherV.Size())))
        {
            axes = other;
            u = otherU;
            v = otherV;
        }
        // Half of both lengths, and both directions
        StoreFloat(halfV, Single(v.Size() * half));
        StoreFloat(halfU, Single(u.Size() * half));
        Copy(sideU, axes, 12);
        Copy(sideV, axes + 12, 12);
        // From the old middle to the rectangle's
        const auto Move = [&](uint32_t side, double by) {
            for (uint32_t axis = 0; axis < 12; axis += 4)
                StoreFloat(middle + axis, Single(Real(side + axis) * by + Real(middle + axis)));
        };
        Move(sideU, u.Middle(half));
        Move(sideV, v.Middle(half));
    };
    if (Load16(group + 176) != 0xFFFF)
    {
        // It belongs to a fixed place of the body (a wheel)
        Call(ctx, base, body_part_get_place, BodyOf(ctx, Load32(group + 44)), part, first);
        StoreFloat(halfU, zero);
        Copy(middle, first + 40, 12);
        Copy(sideU, first + 4, 12);
        Copy(normal, first + 28, 12);
        Copy(sideV, first + 16, 12);
        StoreFloat(halfV, zero);
    }
    // Several contacts
    else if (Short(group + 12) > 1)
        FromMany();
    else
    {
        // Only one contact: a point. Both sides are any two at right angles
        StoreFloat(halfV, zero);
        const Vector n = ReadVector(normal);
        StoreFloat(halfU, zero);
        const double noX = Single(n.x * zero), noY = Single(n.y * zero), noZ = Single(n.z * zero);
        WriteVector(sideU, {Single(n.y - noZ), Single(noZ - n.x), Single(n.x * zero - noY)});
        if (Normalize(ctx, base, sideU) < Real(kThousandth))
        {
            WriteVector(sideU, {Single(n.y * zero - noZ), Single(n.z - noX), Single(noX - n.y)});
            Normalize(ctx, base, sideU);
        }
        WriteVector(sideV, Cross(ReadVector(normal), ReadVector(sideU)));
        Normalize(ctx, base, sideV);
    }
    return Call(ctx, base, point_lift_out_of_ground, middle, offset);
})

// A contact between two parts has ended: counts down in the object's list of who it touches, and takes the entry out at 0.
//   In:  r3 the object {.., +128 the list {the entries, 12 bytes each {(byte) a kind, +1 and +2 the parts, +4 the other object, +8 how
//        many}, +4 how many}}; r4 its own body; r5 its part; r7 the other side of the contact; r8 the kind
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82252758, touching_list_remove, {
    const uint32_t object = ctx.r3.u32, ownBody = ctx.r4.u32, ownPart = ctx.r5.u32, side = ctx.r7.u32, kind = ctx.r8.u32;
    const uint32_t listAt = object + 128;
    GuestFrame frame(ctx, base, 32);
    // Who is it? The ground and the object itself aren't in the list
    const uint32_t body = Call(ctx, base, havok_body_get_object, side), part = Call(ctx, base, havok_body_get_index, side);
    const uint32_t list = body == kNone || body == ownBody ? 0 : Load32(listAt);
    if (list == 0)
        return ctx.r3.u32;
    const uint32_t other = Load32(Body(body) + 8);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list + 4)); ++i)
    {
        const uint32_t entry = Load32(list) + i * 12;
        // The entry for the same parts of both
        if (Load32(entry + 4) != other || uint32_t(Byte(entry + 2)) != ownPart || uint32_t(Byte(entry + 1)) != part ||
            uint32_t(Byte(entry)) != kind)
            continue;
        const uint32_t left = Load32(entry + 8) - 1;
        Store32(entry + 8, left);
        if (left == 0)
        {
            // The last one takes its place
            const uint32_t last = Load32(list + 4) - 1;
            Store32(list + 4, last);
            Copy(entry, Load32(list) + last * 12, 12);
        }
        break;
    }
    // An empty list isn't kept
    if (Load32(list + 4) == 0)
    {
        if (const uint32_t empty = Load32(listAt); empty != 0)
            Call(ctx, base, physics_list_delete, empty);
        Store32(listAt, 0);
    }
    return ctx.r3.u32;
})

// Pulls a body to a point of another one, as a spring with a limit: straight to the point, sideways to the point's direction, along it, and
// also how it turns.
//   In:  r3 the object; r4 (byte) 1: also if it rests, unless it is alive; r5 the link {(byte) which kind, +1 and +2 which parts of the
//        bodies, or -1, +4 the other object}; r6 (byte) 1: the other way round, for both to be pulled; r7 where to put the strongest force;
//        r8 (byte) where to put 1 if anything pulls; r9 (byte) where to put 1 if it is held; r10 (byte) where to put 1 if the pulled one isn't free
//   Out: r3 (byte) 1: it is held
// (name unconfirmed)
H3_REPLACE_INT(82252C58, body_pull_to_link, {
    // The settings' bits
    constexpr uint32_t kIsSoft = 1 << 1, kNoWeight = 1 << 2, kTurnIsLimited = 1 << 26, kIsLimited = 1 << 25, kBothSides = 1 << 28;
    constexpr uint32_t kOnlySecond = 1 << 29, kOnlyIfHeld = 1 << 30, kPushesAway = 1u << 31;
    // An object's bits
    constexpr uint32_t kCanMove = 1 << 9, kIsHeld = 1 << 16, kWasHeld = 1 << 15, kIsAlive = 1 << 17;
    constexpr uint32_t kLives = 4099, kPerson = 1, kCreature = 0x800;
    constexpr uint32_t kUp = 0x8203AAE4, kMinusOne = 0x82032938, kFarAway = 0x82000994;  // (the last one: 10000)
    const uint32_t stack = ctx.r1.u32, object = ctx.r3.u32, alsoResting = ctx.r4.u32, link = ctx.r5.u32, forceAt = ctx.r7.u32;
    const uint32_t pullsAt = ctx.r8.u32, isHeldAt = ctx.r9.u32, isStuckAt = ctx.r10.u32;
    const bool isSecond = True(ctx.r6.u32);
    // The original leaves these on the stack; so do we
    Store32(stack + 60, pullsAt);
    Store32(stack + 52, forceAt);
    Store32(stack + 20, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 656);
    const uint32_t data = Data(ctx, object), ownBody = Load32(data + 160), ownBodyAt = Body(ownBody);
    const bool mayPull = True(alsoResting) && (Load32(data + 172) & kIsAlive) == 0;
    const uint32_t other = Load32(link + 4);
    Store8(isHeldAt, 0);
    Store8(isStuckAt, 0);
    if (other == kNone)
        return 0;
    const uint32_t otherBody = Load32(Data(ctx, other) + 160), kind = uint32_t(Byte(link));
    if (otherBody == kNone || !True(Call(ctx, base, phantom_affects_body, ownBody, otherBody, kind)))
        return 0;
    // How this kind of link pulls {bits, .., +8 and +12 names of places, .., +24 .. +36 straight to the point, +40, +44 sideways, +48, +52
    // along, .., +84 .. +92 turning}
    const uint32_t physics = TagData(Load32(TagData(Load32(TagData(Load32(data)) + 64)) + 60));
    const uint32_t settings = Load32(physics + 56) + uint32_t(Short(Load32(physics + 104) + kind * 12 + 8)) * 104;
    // The one that is pulled, and the one that it is pulled to
    const uint32_t pulled = isSecond ? object : other, holder = isSecond ? other : object;
    const uint32_t holderPart = uint32_t(Byte(link + (isSecond ? 1 : 2))), part = uint32_t(Byte(link + (isSecond ? 2 : 1)));
    const uint32_t holderBody = BodyOf(ctx, holder), pulledData = Data(ctx, pulled), body = Body(Load32(pulledData + 160));
    const uint32_t bitsAt = pulledData + 172;
    uint32_t result = 0;
    if ((Load32(settings) & kBothSides) != 0 && !isSecond && Load8(link + 2) != 0xFF && Load8(link + 1) != 0xFF)
    {
        const uint32_t held = frame.Address(53);
        result = Call(ctx, base, body_pull_to_link, object, alsoResting, link, 1u, forceAt, pullsAt, held, frame.Address(52));
        Store8(isHeldAt, Load8(isHeldAt) | Load8(held));
    }
    Store8(isStuckAt, (Load32(bitsAt) & kCanMove) == 0 ? 1 : 0);
    if ((Load32(settings) & kOnlyIfHeld) == 0 || (Load32(bitsAt) & (kIsHeld | kWasHeld)) != 0)
    {
        Store8(isHeldAt, 1);
        Store32(bitsAt, Load32(bitsAt) | kIsHeld);
    }
    if ((Load32(bitsAt) & (kIsHeld | kWasHeld)) == 0)
        return result;
    if (part != kNone && (int32_t(part) < 0 || int32_t(part) >= int32_t(Load32(body + 36))))
        return result;
    if (!isSecond && (Load32(settings) & kOnlySecond) != 0)
        return result;

    const bool isSoft = (Load32(settings) & kIsSoft) != 0, noWeight = !isSecond && (Load32(settings) & kNoWeight) != 0;
    // A body that rests needs no pull, until something wakes it
    const auto IsAwake = [&] {
        const uint32_t solid = Load32(Load32(ownBodyAt + 32) + uint32_t(Byte(link + 2)) * 72 + 64), motion = Load8(solid + 168);
        const bool moves = motion != 7 && motion != 6;
        return (moves && Load8(Call(ctx, base, havok_body_is_awake, frame.Address(52), solid)) != 0) || mayPull;
    };
    const bool isAwake = IsAwake();
    if ((Load32(bitsAt) & kCanMove) != 0 && !isAwake)
        return 1;

    // Where and how the point stands {.., +56 {scale, +4 forward, .., +40 place}}
    const uint32_t point = frame.Address(144), stands = frame.Address(200), pointAt = stands + 40, change = frame.Address(56);
    const uint32_t speedAt = frame.Address(72), turningAt = frame.Address(88), holderAt = frame.Address(112), bodyAt = frame.Address(128);
    const uint32_t way = frame.Address(40), strongest = frame.Address(32);
    const uint32_t bits = Load32(settings);
    Copy(change, kNoDirection, 12);
    const uint32_t type = ShiftBit(Load8(ObjectEntry(ctx, pulled) + 3));
    if ((Call(ctx, base, object_markers_get, object, Load32(settings + 8), point, 1u, 0u) & 0xFFFF) == 0)
        Call(ctx, base, object_get_world_matrix, object, stands);
    if ((type & kLives) != 0)
        Store32(Data(ctx, pulled) + 1012, Load32(TlsSlot(ctx, kGameTime) + 12));
    if ((type & kPerson) != 0)
        Store16(Data(ctx, pulled) + 1096, Load16(Data(ctx, pulled) + 1096) | 4);
    else if ((type & kCreature) != 0)
        Store16(Data(ctx, pulled) + 364, Load16(Data(ctx, pulled) + 364) | 64);
    // How both move now, as a whole or one part of them
    if (part == kNone)
    {
        Call(ctx, base, object_get_velocities, pulled, speedAt, turningAt);
        Call(ctx, base, object_get_center_of_mass, pulled, bodyAt);
    }
    else
    {
        Call(ctx, base, body_get_center, body, part, bodyAt);
        Call(ctx, base, physics_body_part_get_angular_velocity, body, part, turningAt);
        Call(ctx, base, physics_body_part_get_velocity, body, part, speedAt);
    }
    if (holderPart == kNone)
        Call(ctx, base, object_get_center_of_mass, holder, holderAt);
    else
        Call(ctx, base, body_get_center, holderBody, holderPart, holderAt);
    const uint32_t from = isSecond ? pointAt : bodyAt, to = isSecond ? holderAt : pointAt;
    const double zero = Real(kZero), one = Real(kOne), little = Real(kThousandth);
    const Vector speed = ReadVector(speedAt);
    const auto Step = [&] { return Real(TlsSlot(ctx, kGameTime) + 8); };

    // How much a spring changes the speed in one direction. It also says how strong it was
    struct Spring
    {
        double distance, most, along, force, rest, soft;
        uint32_t isLimited;
    };
    const auto Pull = [&](const Spring& spring) {
        double weight = one;
        if (part != kNone)
        {
            Call(ctx, base, physics_body_get_mass, body, part);
            weight = ctx.f1.f64;
        }
        Store8(frame.Address(15), spring.isLimited);  // the last two arguments
        Store32(frame.Address(20), strongest);
        ctx.f1.f64 = weight;
        ctx.f2.f64 = spring.distance;
        ctx.f3.f64 = spring.most;
        ctx.f4.f64 = spring.along;
        ctx.f5.f64 = spring.force;
        ctx.f6.f64 = spring.rest;
        ctx.f7.f64 = spring.soft;
        Call(ctx, base, speed_change_to_stop_at, 1u, isSoft ? 1u : 0u);
        return ctx.f1.f64;
    };
    const auto NoteForce = [&] {
        if (!(Real(forceAt) > Real(strongest)))
            StoreFloat(forceAt, Real(strongest));
        else
            StoreFloat(forceAt, Real(forceAt));
        Store8(pullsAt, 1);
    };
    const auto Size = [](const Vector& v) { return Single(std::sqrt(Sum(v.z, v.z, v.x, v.x, v.y, v.y))); };
    const auto Without = [](double value) { return value < Real(kZero) ? ppc::Neg(value) : value; };
    const uint32_t isLimited = (bits & kIsLimited) != 0 ? 1 : 0;

    // 1. Straight to the point
    if (Real(settings + 32) != zero && Real(settings + 36) != zero)
    {
        WriteVector(speedAt, Difference(ReadVector(to), ReadVector(from)));
        Copy(way, speedAt, 12);
        const double distance = Normalize(ctx, base, way);
        if (distance == zero)
            Copy(way, kUp, 12);
        const Vector d = ReadVector(way);
        const double along = Sum(d.y, speed.y, speed.x, d.x, d.z, speed.z);
        const double pull = Pull({distance, Real(settings + 32), along, Real(settings + 36), Real(settings + 28), Real(settings + 24),
                                  isLimited});
        Vector push = Scaled(d, pull);
        const double most = Single(Real(settings + 32) * Step());
        if (!noWeight && pull < most)
        {
            // What is left of the force carries the weight
            const double left = Single(most - pull), weight = Single(Real(TlsSlot(ctx, tls::kPhysicsConstants)) * Step());
            push.z = Single((weight < left ? weight : left) + push.z);
        }
        if (!(Single(distance - Real(settings + 28)) < zero))
        {
            // Also stops it from moving sideways, but not harder than allowed
            Vector aside = Difference(speed, Scaled(d, along));
            const double size = Size(aside);
            if (Without(size) > little)
            {
                if (size > most)
                    aside = Scaled(aside, Single(one - Single(Single(size - Without(most)) / size)));
                push = Difference(push, aside);
            }
            NoteForce();
        }
        const Vector before = ReadVector(change);
        WriteVector(change, {Single(before.x + push.x), Single(before.y + push.y), Single(before.z + push.z)});
    }

    // 2. To the line through the point
    const Vector axis = ReadVector(stands + 4);
    if (Real(settings + 40) != zero && Real(settings + 44) != zero)
    {
        const Vector d = Difference(ReadVector(to), ReadVector(from));
        WriteVector(way, Difference(d, Scaled(axis, Sum(axis.y, d.y, axis.z, d.z, axis.x, d.x))));
        const double distance = Normalize(ctx, base, way);
        if (distance != zero)
        {
            const Vector n = ReadVector(way);
            const double along = Sum(n.y, speed.y, n.x, speed.x, n.z, speed.z);
            const double pull = Pull({distance, Real(settings + 40), along, Real(settings + 44), Real(settings + 28), Real(settings + 24),
                                      isLimited});
            Vector push = Scaled(n, pull);
            if (!(Single(distance - Real(settings + 28)) < zero))
            {
                const double onLine = Sum(axis.y, speed.y, axis.x, speed.x, axis.z, speed.z);
                Vector aside = Difference(Difference(speed, Scaled(axis, onLine)), Scaled(n, along));
                const double size = Size(aside);
                if (Without(size) > little)
                {
                    const double most = Real(settings + 40), step = Step();
                    if (size > Single(most * step))
                        aside = Scaled(aside, Single(one - Single(Single(-(Without(most) * step - size)) / size)));
                    push = Difference(push, aside);
                }
                NoteForce();
            }
            const Vector before = ReadVector(change);
            WriteVector(change, {Single(push.x + before.x), Single(push.y + before.y), Single(push.z + before.z)});
        }
    }

    // 3. Along that line, always
    if (double most = Real(settings + 48); most != zero && Real(settings + 52) != zero)
    {
        const double onLine = Sum(axis.y, speed.y, axis.x, speed.x, axis.z, speed.z);
        if ((bits & kPushesAway) != 0)
        {
            const Vector d = Difference(ReadVector(to), ReadVector(from));
            if (Sum(axis.y, d.y, axis.z, d.z, axis.x, d.x) > zero)
                most = Single(most * Real(kMinusOne));
        }
        const double pull = Pull({Real(kFarAway), most, onLine, Real(settings + 52), Real(settings + 28), Real(settings + 24), isLimited});
        const Vector push = Scaled(axis, pull), before = ReadVector(change);
        WriteVector(change, {Single(push.x + before.x), Single(push.y + before.y), Single(push.z + before.z)});
        NoteForce();
    }
    if (noWeight)
        StoreFloat(change + 8, Single(Step() * Real(TlsSlot(ctx, tls::kPhysicsConstants)) + Real(change + 8)));
    if (part == kNone)
    {
        Call(ctx, base, object_add_speed, pulled, kNone, 0u, change, 0u);
        return 1;
    }
    Call(ctx, base, physics_body_part_add_velocity, body, part, change);

    // 4. Turning, if the part may turn
    if ((Load8(Load32(body + 32) + part * 72 + 68) & 2) != 0)
        return 1;
    if (const uint32_t name = Load32(settings + 12); name != 1)
        Call(ctx, base, object_markers_get, object, name, point, 1u, 0u);
    const Vector turning = ReadVector(turningAt);
    Copy(speedAt, kNoDirection, 12);
    Vector turn = ReadVector(speedAt);
    if (Real(settings + 88) != zero && Real(settings + 92) != zero)
    {
        // How far and around which axis it has to turn, to stand as the point does
        const uint32_t now = frame.Address(256), rotation = frame.Address(320), angleAt = strongest;
        Call(ctx, base, body_part_get_place, body, part, now);
        Call(ctx, base, real_matrix3x3_transpose, now + 4, now + 4);
        Call(ctx, base, matrix3x3_multiply, stands + 4, now + 4, rotation);
        Call(ctx, base, matrix3x3_to_quaternion, rotation, holderAt);
        Call(ctx, base, quaternion_get_axis_angle, holderAt, angleAt, way);
        if (Normalize(ctx, base, way) == zero)
        {
            Copy(way, turningAt, 12);
            Normalize(ctx, base, way);
        }
        const Vector around = ReadVector(way);
        const double along = Sum(turning.z, around.z, turning.y, around.y, around.x, turning.x);
        const uint32_t turnIsLimited = (bits & kTurnIsLimited) != 0 ? 1 : 0;
        // (the angle is read before the same place takes the force)
        const double pull = Pull({Real(angleAt), Real(settings + 88), along, Real(settings + 92), zero, Real(settings + 84),
                                  turnIsLimited});
        const Vector push = Scaled(around, pull);
        WriteVector(way, Difference(turning, Scaled(around, along)));
        ctx.f1.f64 = Single(Step() * Real(settings + 88));
        Call(ctx, base, vector3d_clamp_length, way);
        const Vector aside = Scaled(ReadVector(way), Real(kMinusOne));
        turn = {Single(aside.x + push.x), Single(aside.y + push.y), Single(aside.z + push.z)};
        NoteForce();
    }
    WriteVector(turningAt, {Single(turn.x + turning.x), Single(turn.y + turning.y), Single(turn.z + turning.z)});
    Call(ctx, base, body_part_push, body, part, turningAt);
    return 1;
})

// Goes through all parts of a body, from its first one on, and then those that don't hang on it.
//   In:  r3 the body
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82254858, body_update_all_parts, {
    const uint32_t body = ctx.r3.u32, count = body + 36;
    GuestFrame frame(ctx, base, 48);
    const uint32_t done = frame.Address(0);  // one bit for each part; the called function sets them, also for the parts below
    Store64(done, 0);
    if (const int32_t root = Byte(body + 12); root >= 0 && root < int32_t(Load32(count)))
        Call(ctx, base, body_update_part_and_neighbors, body, uint32_t(root), done);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(count)); ++i)
        if ((Load32(done + (i >> 5) * 4) & ShiftBit(i & 31)) == 0)
            Call(ctx, base, body_update_part_and_neighbors, body, i, done);
    return ctx.r3.u32;
})

// A thing breaks: collects all pieces that still hang together with one group of its parts, and goes on with the groups next to it.
//   In:  r3 the object's part of the physics {.., +4 bits, +8 the object}; r4 its model {.., +72 how it can break}; r5 for each piece (byte)
//          what holds it; r6 which links still hold (one bit for each); r7 the groups, 68 bytes each {+4 (bytes) pieces, .., +68 how many}; r8 passed
//          on; r10 which group, or -1: those of the thing itself; on the stack: where to put the pieces, how many there are already, one that is
//          passed on, which groups were visited, and (byte) where to put 1 if the pieces hold on to the thing itself
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82257690, broken_pieces_collect, {
    constexpr uint32_t kGroupSize = 68, kOwnPieces = 17412, kOwnCount = 17476, kPieceSize = 176, kLinkSize = 28;
    constexpr uint32_t kIsAlive = 1 << 17, kHasBrokenLook = 32, kUsesLook = 0x2000, kUsesLookDead = 0x4000;
    constexpr uint32_t kIsLoose = 6, kIsFixed = 7;
    const uint32_t stack = ctx.r1.u32, body = ctx.r3.u32, model = ctx.r4.u32, holding = ctx.r5.u32, intactLinks = ctx.r6.u32;
    const uint32_t groups = ctx.r7.u32, passedOn = ctx.r8.u32, group = ctx.r10.u32;
    const uint32_t list = Load32(stack + 84), countAt = Load32(stack + 92), alsoPassedOn = Load32(stack + 100);
    const uint32_t visited = Load32(stack + 108), holdsOnAt = Load32(stack + 116);
    // The original leaves these on the stack; so do we
    Store32(stack + 44, intactLinks);
    Store32(stack + 60, passedOn);
    GuestFrame frame(ctx, base, 192);
    const uint32_t object = Load32(body + 8);
    // Bit 17: the object lives (see kIsAlive)
    const bool isDead = (Load32(Data(ctx, object) + 172) & kIsAlive) == 0;
    const auto CountOf = [&](uint32_t which) { return int32_t(Load32(groups + which * kGroupSize + kGroupSize)); };
    // A group without pieces
    if ((group == kNone ? int32_t(Load32(groups + kOwnCount)) : CountOf(group)) <= 0)
        return ctx.r3.u32;
    for (uint32_t i = 0; int32_t(i) < int32_t(Call(ctx, base, node_region_count, groups, group)); ++i)
    {
        uint32_t piece = uint32_t(Byte(group == kNone ? groups + kOwnPieces + i : groups + group * kGroupSize + 4 + i));
        // Some pieces look different once they are broken off {.., +24 (16 bits) bits, .., +28 (16 bits) the other piece}
        const uint32_t breaking = Load32(model + 72), pieceAt = Load32(breaking + 92) + piece * kPieceSize;
        bool usesLook = false;
        if ((Load16(pieceAt + 24) & kHasBrokenLook) != 0)
            if (const int32_t look = Short(pieceAt + 28); look >= 0 && look < int32_t(Load32(breaking + 88)))
            {
                usesLook = true;
                if (isDead)
                    piece = uint32_t(look);
            }
        Store8(list + Load32(countAt), piece);
        Store32(countAt, Load32(countAt) + 1);
        if (usesLook && isDead)
            Store32(body + 4, Load32(body + 4) | kUsesLookDead);
        if (usesLook)
            Store32(body + 4, Load32(body + 4) | kUsesLook);
    }
    const auto Has = [](uint32_t bits, uint32_t which) {
        return (Load32(bits + uint32_t(int32_t(which) >> 5) * 4) & ShiftBit(which & 31)) != 0;
    };
    if (group != kNone)
    {
        const uint32_t word = visited + uint32_t(int32_t(group) >> 5) * 4;
        Store32(word, ShiftBit(group & 31) | Load32(word));
    }
    // The links {.., +4 and +6 (16 bits) both groups, +8 how many joints, +12 the joints, 36 bytes each
    // {(16 bits) a part, +2 a kind of damage}}
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(Load32(model + 72) + 76)); ++i)
    {
        const uint32_t link = Load32(Load32(model + 72) + 80) + i * kLinkSize;
        const uint32_t one = uint32_t(Short(link + 4)), two = uint32_t(Short(link + 6));
        if (!Has(intactLinks, i) || (one != group && two != group))
            continue;
        const uint32_t next = one == group ? two : one;
        uint32_t nextPiece = kNone;
        if (next != kNone && CountOf(next) > 0)
        {
            nextPiece = uint32_t(Byte(groups + next * kGroupSize + 4));
            if (nextPiece != kNone && (Load8(holding + nextPiece) == kIsLoose || Has(visited, next)))
                continue;
        }
        // Does at least one joint still hold?
        const auto HasJoint = [&] {
            const int32_t count = int32_t(Load32(link + 8));
            for (int32_t j = 0; j < count; ++j)
            {
                const uint32_t joint = Load32(link + 12) + uint32_t(j) * 36;
                const uint32_t part = uint32_t(Short(joint)), damage = uint32_t(Short(joint + 2));
                if (!True(Call(ctx, base, object_region_is_destroyed, object, part, damage)) &&
                    !True(Call(ctx, base, object_damage_constraint_is_set, object, part, damage)))
                    return true;
            }
            return false;
        };
        bool holds = true;
        if (next == kNone)
            holds = HasJoint();
        else if (CountOf(next) > 0)
        {
            if (Load32(link + 8) != 0)
                holds = HasJoint();
            else if (Load8(holding + Call(ctx, base, byte_table_get, groups, group, 0u)) == kIsFixed ||
                     Load8(holding + uint32_t(Byte(groups + next * kGroupSize + 4))) == kIsFixed)
                holds = false;
        }
        if (!holds)
            continue;
        if (next == kNone)
            Store8(holdsOnAt, 1);
        else if (nextPiece != kNone)
        {
            Store32(frame.Address(36), holdsOnAt);  // the last five arguments
            Store32(frame.Address(28), visited);
            Store32(frame.Address(20), alsoPassedOn);
            Store32(frame.Address(12), countAt);
            Store32(frame.Address(4), list);
            Call(ctx, base, broken_pieces_collect, body, model, holding, intactLinks, groups, passedOn, group, next);
        }
    }
    return ctx.r3.u32;
})
