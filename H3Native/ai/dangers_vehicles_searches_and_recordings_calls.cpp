// Dangerous places for AI characters, vehicles they get into, their search for an enemy, and units that follow a recording.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820A1AD0, object_is_upended);
H3_GAME_FUNCTION(820A8828, unit_control_apply);
H3_GAME_FUNCTION(820B5580, actor_can_board_vehicle);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D2588, actor_get_search_properties);
H3_GAME_FUNCTION(820F1820, object_involves_player);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(8223AEB0, effect_location_next);
H3_GAME_FUNCTION(8223AFA0, effect_get_node_matrix);
H3_GAME_FUNCTION(823272C8, unit_update_held_flags);
H3_GAME_FUNCTION(82354338, vehicle_hover);
H3_GAME_FUNCTION(825059D8, weighted_point_add);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);  // actor_set_firing_target
H3_GAME_FUNCTION(8251B4B8, object_count_variables);
H3_GAME_FUNCTION(8251B568, vehicle_get_size_class);
H3_GAME_FUNCTION(82553698, actor_prop_acknowledge);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    namespace behaviors = h3::native::behaviors;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    // Bipeds (0), vehicles (1) and creatures (12): the kinds of objects that can move about by themselves
    bool IsUnitKind(uint32_t kind) { return ((1u << (kind & 31)) & 0x1003) != 0; }
}

// Collects the places of all effects that AI characters must stay away from (fire, for example), for path_avoid_obstacles.
//   In:  r3 the list {(short) how many, +4 each: 20 bytes {how often, +4 where, +16 radius}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820D0228, effects_collect_dangerous_places, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kEffectSize = 156, kAnyView = 3;
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t point = frame.Address(0), matrix = frame.Address(16);  // {scale, +4 forward, +16 left, +28 up, +40 where}
    const uint32_t tags = Load32(kTagAddresses);
    // The objects that belong to units don't count: the characters look after those themselves
    const auto BelongsToUnit = [&](uint32_t object) {
        const uint32_t data = Data(ctx, object);
        if (IsUnitKind(Load8(data + 154)))
            return true;
        const uint32_t parent = Load32(data + 16);
        return parent != kNone && IsUnitKind(Load8(Data(ctx, parent) + 154));
    };
    // Where a place of an effect is now. If it hangs on a part of an object, it turns and moves with that
    const auto FindPoint = [&](uint32_t effect, uint32_t place) {
        const uint32_t node = Load16(place + 2);
        if (node == 0xFFFF)
        {
            Copy(point, place + 52, 12);
            return;
        }
        Call(ctx, base, effect_get_node_matrix, effect, node, matrix);
        const double scale = Real(matrix);
        const double left = Single(Real(place + 56) * scale), up = Single(Real(place + 60) * scale);
        const double forward = Single(scale * Real(place + 52));
        double turned[3];
        for (uint32_t axis = 0; axis < 3; ++axis)
        {
            const uint32_t column = matrix + axis * 4;
            const double sum = Single(Real(column + 28) * up + Single(left * Real(column + 16)));
            turned[axis] = Single(Single(forward * Real(column + 4) + sum) + Real(column + 40));
        }
        for (uint32_t axis = 0; axis < 3; ++axis)
            StoreFloat(point + axis * 4, turned[axis]);
    };
    // One of the lists of places of an effect: adds each place, with the radius from the effect's tag
    const auto AddPlaces = [&](uint32_t effect, uint32_t first, uint32_t radiusAt) {
        if (first == kNone)
            return;
        for (uint32_t next = first;;)
        {
            const uint32_t handle = Call(ctx, base, effect_location_next, effect, next, kAnyView);
            if (handle == kNone)  // there is no next one
                return;
            const uint32_t place = Load32(TlsSlot(ctx, tls::kEffectLocations) + 68) + ((handle << 6) & 0x3FFFC0);
            next = Load32(place + 8);
            FindPoint(effect, place);
            ctx.f1.f64 = Real(radiusAt);
            Call(ctx, base, weighted_point_add, list, point);
        }
    };

    uint32_t effect = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kEffects), kNone);
    while (effect != kNone)
    {
        // {.., +4 bits, +8 its tag, .., +48 the object that it belongs to, .., +92 lists of places}; the tag: {bits, .., +28 radius, +32 how many
        // lists}
        const uint32_t data = TlsElement(ctx, tls::kEffects, effect, kEffectSize);
        const uint32_t tag = Load32(tags + ((Load32(data + 8) << 3) & 0x7FFF8) + 4);
        if ((Load32(tag) >> 9 & 1) == 0)
            return ctx.r3.u32;  // the original stops at the first harmless effect
        const uint32_t object = Load32(data + 48);
        const bool isOver = (Load32(data + 4) >> 1 & 1) != 0;
        if (!isOver && Real(tag + 28) != Real(kZero) && (object == kNone || !BelongsToUnit(object)))
            for (int32_t i = 0; i < int32_t(Load32(tag + 32)); ++i)
                AddPlaces(data, Load32(data + 92 + uint32_t(i) * 4), tag + 28);
        // The next one that is in use
        const uint32_t effects = TlsSlot(ctx, tls::kEffects), index = Call(ctx, base, data_next_index, effects, (effect + 1) & 0xFFFF);
        effect = index == kNone ? kNone : uint32_t(Load16(Element(effects, index, Load32(effects + 36)))) << 16 | index;
    }
    return ctx.r3.u32;
})

// Lets an AI character think of getting into a vehicle: takes the nearest one that it knows and may use. Those of its own squad count as half as far.
//   In:  r3 the character {.., +32 (short) its kind, .., +48 its squad or -1, .., +100 what it knows, .., +1360 which vehicle it is after, or -1,
//        +1372 (short) bits, .., +2688 where it sits, or -1}
//   Out: r3 = -1: it never begins a behavior by itself
H3_REPLACE_INT(820D1DB8, impulse_vehicle_enter, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kActorSize = 2700, kSquadSize = 176, kPropSize = 60, kFarthest = 0x82022BBC;  // 15
    constexpr uint32_t kIsVehicle = 4, kKeepsItsVehicles = 0x800;
    const uint32_t actor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t data = TlsElement(ctx, kActors, actor, kActorSize);
    // Not while a script commands it, or while it is on its way to a vehicle already
    if (Load32(data + 2688) != kNone || (Load32(data + 1360) != kNone && (Load16(data + 1372) & 2) == 0))
        return kNone;
    const uint32_t squad = Load32(data + 48);
    const bool takesFromOthers = squad != kNone && (Load16(TlsElement(ctx, tls::kSquads, squad, kSquadSize) + 2) & kKeepsItsVehicles) != 0;
    uint32_t best = kNone;
    double nearest = Real(kFarthest);
    // Go through everything that it knows
    for (uint32_t next = Load32(data + 100); next != kNone;)
    {
        const uint32_t known = TlsElement(ctx, kProps, next, kPropSize);
        next = Load32(known + 36);
        const int32_t awareness = int8_t(Load8(known + 28));
        // Only vehicles that it is aware of
        if (Load8(known + 2) != kIsVehicle || awareness < 1 || awareness > 2)
            continue;
        const uint32_t vehicle = Load32(known + 16), vehicleData = Data(ctx, vehicle);
        bool isWanted = false;
        // One that belongs to a squad, if its squad may take those
        if (takesFromOthers && Load32(vehicleData + 1280) != kNone)
        {
            const uint32_t tag = Load32(Load32(kTagAddresses) + ((Load32(vehicleData) << 3) & 0x7FFF8) + 4);
            isWanted = (Load32(tag + 780) >> 9 & 1) == 0;
        }
        if (!isWanted && True(Call(ctx, base, object_is_upended, vehicle)) && vehicle != Load32(data + 1360))
        {
            // One that lies there, with just one seat that isn't taken by this kind of character
            const int32_t taken = int16_t(Call(ctx, base, object_count_variables, vehicle, uint32_t(int32_t(Short(data + 32)))));
            if (taken > 0)
                isWanted = int16_t(Call(ctx, base, vehicle_get_size_class, vehicle)) - taken == 1;
        }
        if (!isWanted || !True(Call(ctx, base, actor_can_board_vehicle, actor, vehicle, 0u, 1u)))
            continue;
        const double part = Load32(vehicleData + 1280) == Load32(data + 48) ? Real(kHalf) : Real(kOne);
        const double distance = Single(Real(known + 52) * part);
        if (distance < nearest)
        {
            best = vehicle;
            nearest = distance;
        }
    }
    if (best != kNone)
        Call(ctx, base, actor_set_vehicle_to_enter, actor, best, 0u);
    return kNone;
})

// Looks whether an AI character that searches for an enemy goes on with it.
//   In:  r3 the character {.., +822 (bool) may search, .., +1196 whom it searches for, or -1}; r4 the behavior's values {.., +36 (short) for how
//        long, .., +40 since when, ..}
//   Out: r3 = kNone if the search is over, behaviors::kGoOn to go on, or behaviors::kPostsearch (what follows a search) to begin that one
// (name unconfirmed)
H3_REPLACE_INT(820D23E0, behavior_search_check, {
    constexpr uint32_t kActorSize = 2700, kPropSize = 60, kTrackingSize = 256, kSawIt = 0x10, kSearchesOn = 4;
    constexpr uint32_t kBehaviorSize = 12;
    constexpr uint32_t kNext = behaviors::kPostsearch;
    const uint32_t actor = ctx.r3.u32, values = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t properties = Call(ctx, base, actor_get_search_properties, actor), data = TlsElement(ctx, kActors, actor, kActorSize);
    // It may search, and knows for whom; and it doesn't see that one at the moment
    if (Load8(data + 822) == 0)
        return behaviors::kIsOver;
    const uint32_t enemy = Load32(data + 1196);
    if (enemy == kNone)
        return behaviors::kIsOver;
    const bool searchesOn = properties != 0 && (Load32(properties) & kSearchesOn) != 0;
    const uint32_t known = TlsElement(ctx, kProps, enemy, kPropSize);
    if (int8_t(Load8(known + 28)) < 3)
        return behaviors::kIsOver;
    uint32_t result = behaviors::kIsOver, state = 0;
    // Has it seen the enemy again, or searched for long enough?
    if (const uint32_t tracking = Load32(known + 20); tracking != kNone)
    {
        state = TlsElement(ctx, kTrackings, tracking, kTrackingSize) + 116;
        if ((Load16(state) & kSawIt) == 0)
        {
            const int32_t until = Short(values + 36) + int32_t(Load32(values + 40)), now = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12));
            if (until < now && !searchesOn)
                Call(ctx, base, actor_prop_acknowledge, actor, enemy, 1u);
            else
                result = behaviors::kGoOn;
        }
    }
    // Once it has seen the enemy it does something else, if that is allowed at the moment
    if ((Load16(state) & kSawIt) == 0)
        return result;
    const uint32_t behavior = Load32(kBehaviorTable + kNext * kBehaviorSize), needed = Load32(kBehaviorMask);
    const bool isAllowed = (Load32(kBehaviorsAllowed + kNext / 32 * 4) >> (kNext % 32) & 1) != 0;
    if (Load32(behavior + 8) != Load32(kBehaviorRound) && (Load32(behavior + 4) & needed) == needed && isAllowed)
        return kNext;
    return result;
})

// Lets the units that follow a recording (in a film sequence, for example) do what it says for this step of the game, and sets them free at its end.
//   In:  nothing. The recordings that are played {.., +4 the unit, +8 (short) how many steps are left, +10 (short) bits: 1 is over, 4 .. 0x10 what to
//        do then, +12 how many steps are done, +16 .., +20 what the unit shall do, .., +144 where it is in the recording, .., +156 (short) its
//        format}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(820D3D40, recordings_step, {
    constexpr uint32_t kFormats = 0x82745B40, kUnitBits = 372, kIsLedBit = 0x00200000;
    enum : uint32_t
    {
        kIsOver = 1,
        kStaysActive = 4,
        kIsRemoved = 8,
        kHovers = 0x10
    };
    GuestFrame frame(ctx, base, 96);
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kRecordedAnimations));

    // Does the unit still exist?
    const auto IsThere = [&](uint32_t unit) {
        const uint32_t objects = TlsSlot(ctx, tls::kObjects), index = unit & 0xFFFF;
        if (unit == kNone || int32_t(index) >= int32_t(Load32(objects + 56)))
            return false;
        const uint32_t entry = Element(objects, index, Load32(objects + 36));
        const int32_t salt = Short(entry);
        return salt != 0 && salt == int32_t(unit) >> 16 && IsUnitKind(Load8(entry + 3)) && Load32(entry + 12) != 0;
    };
    // Go through all entries of the table that are in use
    while (const uint32_t recording = Call(ctx, base, data_iterator_next, search))
    {
        const uint32_t unitAt = recording + 4, bitsAt = recording + 10, control = recording + 20;
        if (IsThere(Load32(unitAt)))
        {
            // The format's own function reads the next step, and the unit does what that says
            if ((Load16(bitsAt) & kIsOver) == 0)
            {
                Store16(recording + 8, Load16(recording + 8) - 1);
                const uint32_t format = Load32(kFormats + uint32_t(int32_t(Short(recording + 156))) * 4);
                const bool goesOn = True(CallIndirect(ctx, base, Load32(format + 4), recording + 144, control, recording + 12, recording + 16));
                Store32(recording + 12, Load32(recording + 12) + 1);
                Call(ctx, base, unit_control_apply, Load32(unitAt), control);
                const uint32_t bits = Load16(bitsAt);
                Store16(bitsAt, goesOn ? bits & ~uint32_t(kIsOver) : bits | kIsOver);
                continue;
            }
            // It is over: the unit is free again
            const uint32_t bits = Load16(bitsAt), data = Data(ctx, Load32(unitAt));
            Store32(data + kUnitBits, (bits & kStaysActive) != 0 ? Load32(data + kUnitBits) | 1 : Load32(data + kUnitBits) & ~1u);
            const uint32_t sameData = Data(ctx, Load32(unitAt));
            Store32(sameData + kUnitBits, Load32(sameData + kUnitBits) & ~kIsLedBit);
            Call(ctx, base, unit_update_held_flags, Load32(unitAt), 0u);
            if (const uint32_t unit = Load32(unitAt); (Load16(bitsAt) & kIsRemoved) != 0 && unit != kNone)
            {
                if (!True(Call(ctx, base, object_involves_player, unit)))
                    Call(ctx, base, object_delete, unit);
            }
            if ((Load16(bitsAt) & kHovers) != 0)
                Call(ctx, base, vehicle_hover, Load32(unitAt), 1u);
        }
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kRecordedAnimations), Load32(search + 4));
    }
    return 0;
})
