// Objects that a player puts into a changed map, what the display shows when somebody picks something up, the joints of a body that the
// physics move, and what touches a flat piece in space.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82087AF0, tag_get);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820D5BC8, user_first_controller_get);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820FE1F0, quaternion_multiply);
H3_GAME_FUNCTION(821C0D78, physics_model_joint_get);
H3_GAME_FUNCTION(821CE628, forge_make_marker);
H3_GAME_FUNCTION(821CF728, map_variant_place_on_parent);
H3_GAME_FUNCTION(821CFE20, map_variant_find_quota);
H3_GAME_FUNCTION(821D46A0, placement_read_settings_from_object);
H3_GAME_FUNCTION(821F7700, player_controller_iterator_next);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(82227F30, scenario_soft_ceiling_get_enabled);
H3_GAME_FUNCTION(82227FB0, plane_with_ball_is_near);
H3_GAME_FUNCTION(82247E50, property_lists_get_pair);
H3_GAME_FUNCTION(8225A3E8, directions_to_physics);
H3_GAME_FUNCTION(8225D8F8, ball_touches_triangle);
H3_GAME_FUNCTION(8229DF00, teleporter_tell_blocked);
H3_GAME_FUNCTION(8232F3C0, object_is_early_mover);
H3_GAME_FUNCTION(8235A378, player_begin_aim_effect);
H3_GAME_FUNCTION(823AF198, simulation_entity_get_object_of_kind);
H3_GAME_FUNCTION(82472580, chud_note_ammunition);
H3_GAME_FUNCTION(82472658, chud_note_grenade);
H3_GAME_FUNCTION(8247A720, chud_show_pickup_text);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8260A380, havok_memory_free);
PPC_EXTERN_FUNC(sub_82612278);
PPC_EXTERN_FUNC(sub_82677858);
PPC_EXTERN_FUNC(sub_826836B8);
PPC_EXTERN_FUNC(__imp__KeTlsGetValue);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // An object's data begins with the tag of its kind
    uint32_t Definition(uint32_t data) { return TagData(Load32(data)); }

    // The kinds of objects, a number at +154
    enum { kVehicle = 1, kWeapon = 2, kEquipment = 3, kScenery = 6, kCrate = 10 };

    // ---- a changed map ----

    constexpr uint32_t kPlaces = 304, kPlaceSize = 84, kMostPlaces = 640;
    // The bits of a place
    enum : uint32_t { kIsUsed = 1 << 0, kIsPlaced = 1 << 1, kWasDeleted = 1 << 6, kIsOnParent = 1 << 8, kAnyUse = 0x3FF };

    // Can the object be in the list? Not if it is held by somebody
    bool CanBePlaced(PPCContext& ctx, uint8_t* base, uint32_t object)
    {
        const uint32_t data = Data(ctx, object);
        bool isFree = true;
        if (Load32(data + 16) != kNone)
        {
            uint32_t lowest = kNone;
            for (uint32_t holder = object; holder != kNone; holder = Load32(Data(ctx, holder) + 16))
                lowest = holder;
            isFree = True(Call(ctx, base, object_is_early_mover, lowest, 0u));
        }
        const int32_t kind = Byte(data + 154);
        return isFree && (kind == kScenery || kind == kCrate || kind == kVehicle || kind == kWeapon || kind == kEquipment);
    }

    // Finds the first free place for a new object, or takes one more. kNone if there is no room
    uint32_t TakeFreePlace(uint32_t variant)
    {
        for (int32_t place = Short(variant + 250); place < Short(variant + 252); ++place)
        {
            const uint32_t at = variant + kPlaces + uint32_t(place) * kPlaceSize;
            if ((Load16(at) & kAnyUse) == 0 && Load16(at + 2) == 0)
                return uint32_t(place);
        }
        const uint32_t count = SignedShort(variant + 252);
        if (count == kMostPlaces)
            return kNone;
        Store16(variant + 252, count + 1);
        return count;
    }

    // ---- invisible walls ----

    // The parts of the level: one bit for each that is there
    constexpr uint32_t kLoadedParts = 0x828A1ECC, kScenario = 0x827CFF08, kPhysicsMemorySlot = 0x827CE55C;
}

// Gives an object a place in the list of a changed map, and notes there what it is, where it stands and which settings it has. Only
// vehicles, weapons, equipment, scenery and crates can be in the list, and only while they stand free or on something that moves.
//   In:  r3 variant: the changed map {.., +250 (2 bytes) the first place for new objects, +252 (2 bytes) how many places are used, ..,
//          +304 the places, 84 bytes each}
//        r4 object
//        r5 place: which place, or kNone for the first free one
H3_REPLACE_INT(821D1650, map_variant_note_object, {
    const uint32_t variant = ctx.r3.u32, object = ctx.r4.u32, data = Data(ctx, object);
    uint32_t place = ctx.r5.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    // Which place does it get?
    if (CanBePlaced(ctx, base, object))
    {
        // None: note that with the object
        if (place == kNone)
            place = TakeFreePlace(variant);
        else
        {
            if (Short(variant + 252) <= int32_t(place))
                Store16(variant + 252, place + 1);
            // The first places belong to the objects of the level itself
            if (int32_t(place) < Short(variant + 250))
                place = kNone;
        }
    }
    else
        place = kNone;
    if (place == kNone)
    {
        Store16(data + 24, kNone);
        return ctx.r3.u32;
    }

    // {(2 bytes) bits, .., +4 the object, .., +12 which entry says how many there may be, +16 where, +28 its front, +40 its top, ..}
    const uint32_t at = variant + kPlaces + place * kPlaceSize, front = at + 28, top = at + 40;
    const uint32_t bits = Load16(at) | kIsUsed;
    Store32(at + 4, object);
    Store16(at, bits);
    Store32(at + 12, Call(ctx, base, map_variant_find_quota, variant, Load32(data)));
    if ((bits & kWasDeleted) != 0)
        Store16(at, bits & ~kWasDeleted);
    Store16(data + 24, place);
    // Its settings. A client gets them from the host
    if ((Load16(at) & kIsPlaced) == 0 || Load8(TlsSlot(ctx, tls::kGameGlobals) + 20) == simulation::kClient)
        Call(ctx, base, placement_read_settings_from_object, at);
    Call(ctx, base, object_get_orientation, object, front, top);
    // Where it stands and how it is turned: in the level, or on the object that it stands on
    if ((Load16(at) & kIsOnParent) == 0)
    {
        Call(ctx, base, object_get_origin, object, at + 16);
        Call(ctx, base, object_get_orientation, object, front, top);
    }
    else
        Call(ctx, base, map_variant_place_on_parent, variant, place);
    Store16(at, Load16(at) | kIsPlaced);
    return Call(ctx, base, forge_make_marker, place);
})

// Another console tells that somebody has picked something up: shows it on the display of the players here, and plays the sound.
//   In:  r3 event: isn't used
//        r5 things: the shared things; the first is who has picked it up
//        r7 facts: {(2 bytes) 0 a weapon, 1 ammunition, 2 a grenade, 3 equipment, 4 a teleporter is blocked, +4 the tag of the thing, +8
//          (2 bytes) how much}
//   Out: r3 = 0, always
H3_REPLACE_INT(824335A0, unit_pickup_apply, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum { kGetsWeapon = 0, kGetsAmmunition = 1, kGetsGrenade = 2, kGetsEquipment = 3, kIsBlocked = 4 };
    constexpr uint32_t kUnits = 4099, kItemGroup = 0x6974656D, kUsers = 4;  // 'item'
    const uint32_t things = ctx.r5.u32, facts = ctx.r7.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    // Only for a character that a player has
    const uint32_t unit = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), kUnits);
    if (unit == kNone)
        return 0;
    const uint32_t data = Data(ctx, unit), player = Load32(data + 380);
    if (player == kNone)
        return 0;
    const uint32_t kind = SignedShort(facts), search = frame.Address(0);
    Store32(search, player);
    Store32(search + 4, kNone);
    // Is the thing known at this console at all?
    if (kind != kIsBlocked)
        if (const uint32_t tag = Load32(facts + 4); tag == kNone || Call(ctx, base, tag_get, kItemGroup, tag) == 0)
            return 0;

    // Goes through the players at this console to whom it belongs
    const auto ForEachUser = [&](auto function) {
        while (True(Call(ctx, base, player_controller_iterator_next, search)))
            function();
    };
    // A line of text, but only with one or two on the screen
    const auto ShowText = [&] {
        const uint32_t user = Load32(search + 4);
        if (Short(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180) < 2 && user < kUsers)
            Call(ctx, base, chud_show_pickup_text, user, Load32(TagData(Load32(facts + 4)) + 280), 0u);
    };
    const auto PlayEffect = [&](uint32_t who) { Call(ctx, base, player_begin_aim_effect, who, Load32(facts + 4)); };
    switch (kind)
    {
    case kGetsWeapon: ForEachUser(ShowText); break;
    // Ammunition has a sound of its own, and the display counts how much it was
    case kGetsAmmunition:
    {
        constexpr uint32_t kSoundOfAmmunition = 972;
        const uint32_t tag = Load32(facts + 4), definition = TagData(tag);
        if ((ShiftBit(SignedShort(definition)) & (1u << kWeapon)) == 0)
            PlayEffect(player);
        else if (const uint32_t sound = Load32(definition + kSoundOfAmmunition); sound != kNone)
            if (Call(ctx, base, user_first_controller_get, player) != kNone)
            {
                ctx.f1.f64 = Real(kOne);
                Call(ctx, base, sound_play_without_place, sound);
            }
        ForEachUser([&] { Call(ctx, base, chud_note_ammunition, Load32(search + 4), Load32(facts + 4), uint32_t(Load16(facts + 8))); });
        break;
    }
    case kGetsGrenade:
        ForEachUser([&] { Call(ctx, base, chud_note_grenade, Load32(search + 4), Load32(facts + 4)); });
        PlayEffect(Load32(data + 380));
        break;
    case kGetsEquipment:
        ForEachUser(ShowText);
        PlayEffect(Load32(data + 380));
        break;
    case kIsBlocked: Call(ctx, base, teleporter_tell_blocked, player); break;
    default: break;
    }
    return 0;
})

// Tells whether a moving point hits a flat piece with straight edges and a certain thickness, and where.
//   In:  r3 shape: {.., +20 the direction away from it, +32 how high its lower side is, +36 its upper side, +40 (2 bytes) along which
//          axis one looks at it, +42 (byte) from which side, +44 how many corners, +48 the corners, 8 bytes each}
//        r4 position: where the point is
//        r5 move: where it goes
//        r6 shareOut: gets which part of the way is free
//        r7 planeOut: gets the plane
//   Out: r3 = 1 or 0
H3_REPLACE_INT(8229A0D0, point_hits_flat_piece, {
    // for each axis and each side: which two of x, y and z are the ones on the flat piece (2 bytes each)
    constexpr uint32_t kAxes = 0x8203AB30;
    const uint32_t shape = ctx.r3.u32, position = ctx.r4.u32, move = ctx.r5.u32, shareOut = ctx.r6.u32, planeOut = ctx.r7.u32;
    const uint32_t normal = shape + 20;
    ppc::FlushModeOff flushModeOff(ctx);
    // How much of a direction goes away from the piece
    const auto Along = [&](uint32_t vector) {
        const double yz = Single(std::fma(Real(normal + 4), Real(vector + 4), Single(Real(normal + 8) * Real(vector + 8))));
        return Single(std::fma(Real(vector), Real(normal), yz));
    };
    const double along = Along(move), above = Single(Along(position) - Real(shape + 32));
    const double small = Real(kAlmostNothing), one = Real(kOne), zero = Real(kZero);

    // The part of the way that is between the two sides
    double begin = zero, end = one;
    if (std::fabs(along) < small)
    {
        if (above < zero || !(above < Real(shape + 36)))
            return 0;
    }
    else
    {
        const double perWay = Single(one / along);
        const double toLower = -Single(perWay * above), toUpper = -Single(Single(above - Real(shape + 36)) * perWay);
        const bool goesUp = along > zero;
        const double in = goesUp ? toLower : toUpper, out = goesUp ? toUpper : toLower;
        if (in > zero)
            begin = in;
        if (out < one)
            end = out;
        if (begin > end)
            return 0;
    }

    // Now flat: the point and the way as they look from the side
    float flatPosition[3], flatMove[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        flatPosition[i] = float(std::fma(Real(normal + i * 4), -above, Real(position + i * 4)));
        flatMove[i] = float(std::fma(Real(normal + i * 4), -along, Real(move + i * 4)));
    }
    const uint32_t axes = kAxes + (uint32_t(Short(shape + 40)) * 2 + Load8(shape + 42)) * 6;
    const int32_t first = Short(axes), second = Short(axes + 2);
    const double x = flatPosition[first], y = flatPosition[second], moveX = flatMove[first], moveY = flatMove[second];
    // Each edge cuts away what is outside of it
    const uint32_t corners = Load32(shape + 44);
    for (uint32_t i = 0; int32_t(i) < int32_t(corners); ++i)
    {
        const uint32_t corner = shape + 48 + i * 8, next = shape + 48 + (int32_t(i + 1) < int32_t(corners) ? i + 1 : 0) * 8;
        const double cornerX = Real(corner), cornerY = Real(corner + 4);
        const double edgeX = Single(Real(next) - cornerX), edgeY = Single(Real(next + 4) - cornerY);
        const double across = Single(std::fma(edgeY, moveX, -Single(moveY * edgeX)));
        const double outside = Single(std::fma(Single(y - cornerY), edgeX, -Single(edgeY * Single(x - cornerX))));
        if (std::fabs(across) < small)
        {
            if (outside < zero)
                return 0;
            continue;
        }
        const double share = Single(outside / across);
        if (across < zero)
        {
            if (begin < share)
                begin = share;
        }
        else if (end > share)
            end = share;
        if (begin > end)
            return 0;
    }
    StoreFloat(shareOut, begin);
    Copy(planeOut, normal, 12);
    StoreFloat(planeOut + 12, Single(Real(shape + 32) + Real(shape + 36)));
    return 1;
})

// Tells the joints of a body in the physics how the animation wants them to stand now. The body's muscles then pull them there.
//   In:  r3 unit
H3_REPLACE_INT(82389AE8, unit_set_joint_goals, {
    enum { kHinge = 1, kBall = 2 };  // what kind of joint
    constexpr uint32_t kPhysicsBodies = 0x828C425C, kBodySize = 144, kIsActive = 8, kIsThere = 1;
    constexpr uint32_t kMinusOne = 0x82032938, kNoTurn = 0x8203AAC8, kBoneSize = 92, kPartSize = 72, kModelPartSize = 176;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), handle = Load32(data + 160);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448 - 80);
    if (handle == kNone)
        return unit;
    // {.., +4 bits, .., +32 its parts, .., +116 its joints {(byte) bits, +1 (byte) which kind, +2 (byte) which one, .., +8 the joint},
    // +120 how many}
    const uint32_t body = Element(Load32(kPhysicsBodies), handle, kBodySize);
    if ((Load32(body + 4) >> kIsActive & 1) == 0)
        return unit;
    const uint32_t model = TagData(Load32(Definition(data) + 64)), physics = TagData(Load32(model + 60));
    const uint32_t turns = data + SignedShort(data + 312);  // how the animation turns each bone, 32 bytes each
    const double minusOne = Real(kMinusOne);
    // The bone to which a part of the body belongs, or -1
    const auto BoneOf = [&](uint32_t part) {
        const uint32_t its = Load32(body + 32) + part * kPartSize;
        if (int32_t(Load32(its + 16)) <= 0)
            return -1;
        return Short(Load32(physics + 92) + uint32_t(Byte(Load32(its + 12))) * kModelPartSize);
    };

    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(body + 120)); ++i)
    {
        const auto Entry = [&] { return Load32(body + 116) + i * 12; };
        const auto IsThere = [&] { return (Load8(Entry()) & kIsThere) != 0; };
        if (!IsThere())
            continue;
        const int32_t kind = Byte(Entry() + 1), which = Byte(Entry() + 2);
        const uint32_t place = frame.Address(0), firstAt = frame.Address(4), secondAt = frame.Address(8);
        Store16(place, uint32_t(kind));
        Store16(place + 2, uint32_t(which));
        Call(ctx, base, property_lists_get_pair, body, i, firstAt, secondAt);
        const int32_t first = BoneOf(Load32(firstAt)), second = BoneOf(Load32(secondAt));
        if (first == -1 || second == -1)
            continue;

        // How far the second bone is turned away from its normal place
        const uint32_t back = frame.Address(16), turn = frame.Address(32), axes = frame.Address(48);
        Copy(back, Load32(model + 176) + uint32_t(second) * kBoneSize + 24, 16);
        StoreFloat(back + 12, Single(Real(back + 12) * minusOne));
        Call(ctx, base, quaternion_multiply, back, turns + uint32_t(second) * 32, turn);
        Call(ctx, base, matrix3x3_from_quaternion, axes, turn);
        Call(ctx, base, physics_model_joint_get, physics, place);
        if (kind == kHinge)
        {
            // Only an angle
            ctx.f1.f64 = Real(axes + 12);
            ctx.f2.f64 = Real(axes + 16);
            Call(ctx, base, game_atan2);
            const double angle = Single(ctx.f1.f64);
            if (IsThere())
                StoreFloat(Load32(Load32(Entry() + 8) + 12) + 172, angle);
        }
        else if (kind == kBall)
        {
            // The turn the other way round {size, 9 numbers, 3 for the place}
            const uint32_t matrix = frame.Address(96), asPhysics = frame.Address(208), wished = frame.Address(160);
            Call(ctx, base, memory_copy, matrix, kNoTurn, 52u);
            Copy(matrix + 4, axes, 36);
            Call(ctx, base, matrix4x3_inverse, matrix, matrix);
            if (!IsThere())
                continue;
            const uint32_t joint = Load32(Load32(Entry() + 8) + 12), from = (joint + 96) & ~15u;
            Call(ctx, base, directions_to_physics, axes, matrix + 4);
            Copy(wished, from, 48);
            Call(ctx, base, sub_82612278, asPhysics, axes, wished);
            Call(ctx, base, sub_826836B8, joint, asPhysics);
        }
    }
    return ctx.r3.u32;
})

// Tells whether an object touches one of the invisible walls that slow down who flies too high.
//   In:  r3 object
//   Out: r3 = 1 or 0
H3_REPLACE_INT(820F0240, object_touches_soft_ceiling, {
    constexpr uint32_t kPartInfoSize = 108, kRoom = 8192, kIsNotOwned = 0x80000000, kMemoryKind = 21, kThickness = 0x82022518;
    constexpr uint32_t kCeilingSize = 20, kTriangleSize = 68, kSlowsDown = 1, kIsInPhysics = 1 << 7;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 33072 - 80);
    if ((Load32(data + 172) & kIsInPhysics) == 0 || Load32(data + 16) != kNone)
        return 0;
    const uint32_t place = frame.Address(0), distanceAt = frame.Address(12), nearestAt = frame.Address(16), aboveAt = frame.Address(32);
    const uint32_t ball = frame.Address(48), list = frame.Address(64);
    const double least = Real(kThickness), zero = Real(kZero);
    const double radius = Real(data + 44) > least ? Real(data + 44) : least;
    Copy(place, data + 32, 12);

    bool isFound = false;
    int32_t part = -1;
    while (!isFound)
    {
        // The next part of the level that is there
        const uint32_t parts = Load32(kLoadedParts) & (part < 31 ? ~0u << (part + 1) : 0);
        if (parts == 0)
            break;
        part = std::countr_zero(parts);
        const uint32_t tag = Load32(Load32(Load32(kScenario) + 24) + uint32_t(part) * kPartInfoSize + 28);
        const uint32_t walls = tag != kNone ? TagData(tag) : 0;  // {.., +4 how many, +8 for the search, .., +20 the walls}
        if (walls == 0 || Load32(walls + 4) == 0)
            continue;
        // Which triangles are near? {where the list is, +4 how many, +8 how much fits, +12 the list itself}
        Copy(ball, place, 12);
        StoreFloat(ball + 12, radius);
        Store32(list + 4, 0);
        Store32(list + 8, kIsNotOwned | kRoom);
        Store32(list, list + 12);
        Call(ctx, base, sub_82677858, Load32(walls + 8), ball, list);
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list + 4)) && !isFound; ++i)
        {
            // The upper 16 bits say which wall, the lower ones which triangle of it
            const uint32_t found = Load32(Load32(list) + i * 4), wall = Load32(walls + 20) + (found >> 16) * kCeilingSize;
            if (Load16(wall + 4) != kSlowsDown)
                continue;
            const uint32_t triangle = Load32(wall + 12) + (found & 0xFFFF) * kTriangleSize;
            ctx.f1.f64 = radius;
            if (!True(Call(ctx, base, plane_with_ball_is_near, walls, triangle, place, wall, aboveAt)))
                continue;
            if (Call(ctx, base, scenario_soft_ceiling_get_enabled, Load32(wall)) == 0)
                continue;
            if (True(Call(ctx, base, ball_touches_triangle, place, triangle, triangle + 32, triangle + 44, triangle + 56, nearestAt, distanceAt)))
                isFound = Single(Real(distanceAt) - radius) < zero;
        }
        // The list got memory of its own if there were too many
        if (const uint32_t room = Load32(list + 8); (room & kIsNotOwned) == 0)
        {
            const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
            Call(ctx, base, havok_memory_free, memory, Load32(list), room * 4, kMemoryKind);
        }
    }
    return isFound ? 1u : 0u;
})
