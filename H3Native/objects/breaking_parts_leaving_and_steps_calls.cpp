// Functions for what happens when a part of an object breaks, for leaving vehicles, marks on the ground, objects that turn into others,
// and steps of characters.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D9970, object_place_outside_of_walls);
H3_GAME_FUNCTION(820DB528, animation_state_initialize);
H3_GAME_FUNCTION(820DC038, motor_state_find_task);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820DD7A8, motor_slot_begin);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E83C0, vector3d_clamp_length);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F6A10, impact_make_effect_places);
H3_GAME_FUNCTION(820F6D30, effect_new_data_initialize);
H3_GAME_FUNCTION(820F6DD8, effect_make);
H3_GAME_FUNCTION(820F82A8, quaternion_from_vectors);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(820FBBD0, line_find_water);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FD160, sound_play_impulse);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(821031D8, unit_child_iterator_next);
H3_GAME_FUNCTION(8210AB90, biped_get_collision_pill);
H3_GAME_FUNCTION(8210EBD8, biped_get_tick_velocities);
H3_GAME_FUNCTION(82120570, object_list_get_next);
H3_GAME_FUNCTION(82120E88, object_update_node_functions);
H3_GAME_FUNCTION(82122330, biped_foot_touches_ground);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(8223B560, effect_system_set_scales);
H3_GAME_FUNCTION(82263118, damage_part_add_parts_below);
H3_GAME_FUNCTION(8228E4C8, animation_play_mixed);
H3_GAME_FUNCTION(8228FF10, animation_start_by_name);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(8231C050, object_compute_node_mask);
H3_GAME_FUNCTION(8231C1B0, object_change_regions);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(82336398, object_destroy_or_kill);
H3_GAME_FUNCTION(8233A4E0, object_begin_effect);
H3_GAME_FUNCTION(8233A668, object_do_damage_at_marker);
H3_GAME_FUNCTION(8233A848, object_break_attached_parts);
H3_GAME_FUNCTION(8233B3A8, damage_choose_effect_by_chance);
H3_GAME_FUNCTION(8233B5C8, damage_choose_all_effects);
H3_GAME_FUNCTION(8233BFA8, vehicle_find_passengers);
H3_GAME_FUNCTION(823432E0, projectile_detonate);
H3_GAME_FUNCTION(82344840, object_get_material_effects);
H3_GAME_FUNCTION(82345970, object_place_near);
H3_GAME_FUNCTION(8234A978, weapon_kill_trigger);
H3_GAME_FUNCTION(8234A9D8, weapon_damage_trigger);
H3_GAME_FUNCTION(8234BA40, object_get_model_source);
H3_GAME_FUNCTION(82357110, unit_leave_seat);
H3_GAME_FUNCTION(82357FC0, object_apply_animation_request);
H3_GAME_FUNCTION(8235CF48, item_begin_detonation);
H3_GAME_FUNCTION(8235F948, giant_leg_was_damaged);
H3_GAME_FUNCTION(82362740, animation_blend_seconds_get);
H3_GAME_FUNCTION(82389EA0, motor_dead_is_airborne);
H3_GAME_FUNCTION(823AAFC0, object_tell_damage_answer);
H3_GAME_FUNCTION(82526F60, swarm_creature_was_attacked);
H3_GAME_FUNCTION(8255DD08, flock_member_died);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::ShiftBit;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kForward = 0x8203AACC, kUp = 0x8203AAE4;  // directions: 1, 0, 0 and 0, 0, 1
    constexpr uint32_t kIsDead = 4;              // +276 of a unit
    constexpr uint32_t kCampaign = 1; // game: +16 kind, +20 (byte) how it runs
    // Types of objects, one bit each
    constexpr uint32_t kBiped = 1, kWeapon = 4, kEquipment = 8, kProjectile = 32, kGiant = 4096, kUnitTypes = 4099;

    // The type of an object, as a bit
    uint32_t TypeBit(const PPCContext& ctx, uint32_t object) { return h3::native::objects::ShiftBit(Load8(ObjectEntry(ctx, object) + 3)); }
    uint32_t TypeBitOfData(uint32_t data) { return h3::native::objects::ShiftBit(Load8(data + 154)); }

    // Is something running in one of a unit's motor slots {+0 task, .., +8 state, .., +26 (byte) in use}?
    bool IsMotorSlotUsed(uint32_t slot) { return Load32(slot) != kNone && Load32(slot + 8) != kNone && Load8(slot + 26) != 0; }

    // Begins to go through the units that sit in a vehicle: a cursor {vehicle, +4 unit, +8 (2 bytes) its seat, +12 where to go on}
    void BeginPassengers(uint32_t cursor, uint32_t vehicle, uint32_t data)
    {
        Store32(cursor, vehicle);
        Store32(cursor + 4, kNone);
        Store16(cursor + 8, 0xFFFF);
        Store32(cursor + 12, Load32(data + 12));
    }

    // Clears a request to an object (52 bytes) and says what it is about
    void BeginRequest(uint32_t request, uint32_t what)
    {
        for (uint32_t k = 4; k < 52; k += 4)
            Store32(request + k, 0);
        Store32(request, what);
    }

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Does all that a model's definition asks for when one of its parts gets so much damage: another look, effects, hidden passengers,
// an explosion, or the end of the object.
//   In:  r3 the model's damage {.., +17 (byte), .., +200 its parts (68 bytes each), .., +244 how many names, +248 those (20 bytes each)};
//        r4 object; r5 the damage; r6 passed on; r7 which part; r8 which of the part's answers (136 bytes each); r9 what the caller has to
//        do afterwards {.., +44 and +46 (2 bytes) parts, one bit each, +48 settings, .., +56 (byte)}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8233A980, damage_part_answer, {
    constexpr uint32_t kPartSize = 68, kAnswerSize = 136, kSeatSize = 228;
    // Settings of an answer. Bits 1 to 4 are, in the tag's words: "inhibits melee attack", "inhibits weapon attack", "inhibits walking" and
    // "forces drop weapon"
    enum Setting : uint32_t {
        kKills = 1u << 0, kInhibits = 1u << 1, kDestroys = 1u << 7, kKillsAttached = 1u << 19, kKillsInCampaign = 1u << 16, kNotesHeavy = 1u << 22,
        kGiantFalls = 1u << 25, kGoesOffInCampaign = 1u << 26, kGiantStops = 1u << 28, kGoesOff = 1u << 17,
        kKillsTrigger1 = 1u << 5, kKillsTrigger2 = 1u << 6, kDamagesTrigger1 = 1u << 8, kDamagesTrigger2 = 1u << 9,
    };
    const uint32_t model = ctx.r3.u32, object = ctx.r4.u32, damage = ctx.r5.u32, where = ctx.r6.u32, partIndex = ctx.r7.u32, answerIndex = ctx.r8.u32;
    const uint32_t outcome = ctx.r9.u32;
    const uint32_t part = Load32(model + 200) + partIndex * kPartSize, answer = Load32(part + 16) + answerIndex * kAnswerSize;
    const uint32_t data = Data(ctx, object), definition = TagOf(Load32(data)), settings = Load32(answer + 8);
    const bool isUnit = (TypeBitOfData(data) & kUnitTypes) != 0;
    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    GuestFrame frame(ctx, base, 304);
    const uint32_t cursor = frame.Address(0), request = frame.Address(16), noOutcome = frame.Address(80);

    // Many of the calls below may move the object's data to another place. The original looks up where it is now for who sits in it, for its
    // bodies and for a giant's bits; for everything else it uses the place from the beginning
    uint32_t result = ctx.r3.u32;
    if (!IsClient() && Load32(data + 208) != kNone)
    {
        Call(ctx, base, object_tell_damage_answer, object, partIndex, answerIndex, 0u);
        Call(ctx, base, object_changed, object, 256u);
        result = Call(ctx, base, object_changed, object, 512u);
    }

    // Two parts of the model that change their look {.., +4 (2 bytes) to which, +6 (2 bytes) which part}
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t change = answer + 64 + i * 8;
        if (Load16(change + 6) == 0xFFFF || Load16(change + 4) == 0xFFFF)
            continue;
        if (Load8(outcome + 56) == 0)
            Call(ctx, base, object_set_fixed_in_physics, object, 0u);  // it may move now
        result = Call(ctx, base, object_change_regions, object, uint32_t(Short(change + 6)), uint32_t(Short(change + 4)), 0u);
        if (!isUnit || Short(change + 4) < 3)
            continue;
        // It is broken: who sat there can be seen now
        BeginPassengers(cursor, object, Data(ctx, object));
        while ((result = Call(ctx, base, unit_child_iterator_next, cursor)) != 0)
        {
            const int32_t seat = Short(cursor + 8);
            if (seat == -1)
                continue;
            const uint32_t seatData = Load32(definition + 676) + uint32_t(seat) * kSeatSize;
            if ((Load32(seatData) >> 19 & 1) != 0 && int32_t(Load32(seatData + 224)) == Short(change + 6))
                Call(ctx, base, object_set_hidden, Load32(cursor + 4), 0u);
        }
    }

    // Bodies of the model that don't count any more
    if (const int32_t bodies = Short(answer + 80); bodies != -1 && (Load32(Data(ctx, object) + 4) >> 11 & 1) != 0)
    {
        const uint32_t dataNow = Data(ctx, object), without = frame.Address(0);
        const uint32_t bits = dataNow + uint32_t(Short(dataNow + 320)) + uint32_t(Short(dataNow + 318)) - 16;
        Store64(without, 0);
        Call(ctx, base, damage_part_add_parts_below, Load32(definition + 64), uint32_t(bodies), without);
        Store32(without, ~Load32(without));
        Store32(without + 4, ~Load32(without + 4));
        Store32(bits, Load32(bits) & Load32(without));
        Store32(bits + 4, Load32(bits + 4) & Load32(without + 4));
        result = Call(ctx, base, object_compute_node_mask, object);
    }

    // Effects, and damage to others
    result = Load32(answer + 28);
    if (result != kNone)
        Call(ctx, base, object_begin_effect, result, object, damage, Load32(answer + 88), settings >> 20 & 1, settings >> 27 & 1);
    result = Load32(answer + 44);
    if (result != kNone)
        result = Call(ctx, base, object_begin_effect, result, object, damage, Load32(answer + 88), settings >> 20 & 1, 0u);
    if (!IsClient())
    {
        result = Load32(answer + 60);
        if (result != kNone)
            result = Call(ctx, base, object_do_damage_at_marker, result, object, damage, Load32(answer + 92),
                uint32_t(Load8(model + 17)) << 2 & 0xFF);
    }

    // Settings 1 to 4 go to the object as bits 0 to 3
    for (uint32_t i = 0; i < 4; ++i)
        if ((settings & kInhibits << i) != 0)
            Store8(data + 21, Load8(data + 21) | 1u << i);
    if ((settings & kNotesHeavy) != 0)
        Store32(outcome + 48, Load32(outcome + 48) | 512);

    // A trigger of its weapon can break or get damage: of the one in its hand, or of the object when it is a weapon itself. "shift" is the bit
    // for the first trigger; without it, it is the second one
    const auto ForWeapon = [&](uint32_t anyOf, h3::native::GuestFunction function, uint32_t shift) {
        if ((settings & anyOf) == 0)
            return;
        const uint32_t type = TypeBit(ctx, object), whichTrigger = ~settings >> shift & 1;
        uint32_t weapon = kNone;
        if ((type & kUnitTypes) != 0)
        {
            const uint32_t unit = Data(ctx, object);
            const int32_t hand = Byte(unit + 602);
            if (hand == -1)
                return;
            weapon = Load32(unit + 608 + uint32_t(hand) * 4);
            result = weapon;
        }
        else if ((type & kWeapon) != 0)
            weapon = object;
        if (weapon != kNone)
            result = Call(ctx, base, function, weapon, whichTrigger);
    };
    ForWeapon(kKillsTrigger1 | kKillsTrigger2, weapon_kill_trigger, 5);
    ForWeapon(kDamagesTrigger1 | kDamagesTrigger2, weapon_damage_trigger, 8);

    // Things that can be picked up make their effect, and what flies goes off
    if ((settings & kGoesOff) != 0 || ((settings & kGoesOffInCampaign) != 0 && Load32(TlsSlot(ctx, kGame) + 16) == kCampaign))
    {
        const uint32_t type = TypeBit(ctx, object);
        if ((type & (kWeapon | kEquipment)) != 0)
            result = Call(ctx, base, item_begin_detonation, object);
        else if ((type & kProjectile) != 0)
        {
            ctx.f1.f64 = Real(kZero);
            result = Call(ctx, base, projectile_detonate, object, kNone);
        }
    }
    // The end of the object. Some vehicles stay as long as somebody sits in them
    if ((settings & (kKills | kKillsInCampaign)) != 0 && !IsClient())
    {
        const bool always = (settings & kKills) != 0;
        const bool staysIfUsed = always ? (Load32(part + 4) & 4) != 0 : Load32(TlsSlot(ctx, kGame) + 16) == kCampaign;
        if (staysIfUsed)
            result = Call(ctx, base, vehicle_find_passengers, object, always ? 0u : 1u, 0u, kNone, 0u, 0u);
        if (!staysIfUsed || !True(result))
            result = Call(ctx, base, object_destroy_or_kill, object, 0u, damage, outcome, 1u, where);
    }
    if ((settings & kDestroys) != 0)
    {
        if (IsClient())
            result = Call(ctx, base, object_set_hidden, object, 1u);
        else
            Store32(outcome + 48, Load32(outcome + 48) | 4);
    }
    if ((settings & kKillsAttached) != 0)
        for (result = Load32(data + 12); result != kNone;)
        {
            const uint32_t attached = Data(ctx, result);
            if ((Load32(attached + 4) >> 26 & 1) != 0)
            {
                for (uint32_t k = 0; k < 60; k += 4)
                    Store32(noOutcome + k, 0);
                Call(ctx, base, object_destroy_or_kill, result, 0u, damage, noOutcome, 1u, where);
            }
            result = Load32(attached + 8);
        }

    // A name: either one of the model's own parts, which the caller breaks afterwards, or parts that are found by it
    if (const uint32_t name = Load32(answer + 4); name != 0 && name != kNone)
    {
        const uint32_t kind = Load16(answer + 2);
        const int32_t count = int32_t(Load32(model + 244));
        int32_t found = 0;
        while (found < count && Load32(Load32(model + 248) + 4 + uint32_t(found) * 20) != name)
            ++found;
        const bool isSecond = kind >= 3;
        const uint32_t bits = outcome + (isSecond ? 46 : 44);
        if (found < count)
        {
            if (kind != 0)
                Store16(bits, Load16(bits) | (found < 32 ? 1u << found : 0));
        }
        else if (kind != 0)
            result = Call(ctx, base, kind == 1 || kind == 3 ? damage_choose_effect_by_chance : damage_choose_all_effects, model, answer,
                Load16(data + (isSecond ? 238 : 236)), bits);
    }

    // Who sits in a certain seat is told to get out
    if (const uint32_t seatName = Load32(answer + 120); seatName != 0 && seatName != kNone && isUnit)
    {
        constexpr uint32_t kGetOut = 20;
        const int32_t count = int32_t(Load32(definition + 672));
        int32_t seat = 0;
        while (seat < count && Load32(Load32(definition + 676) + 4 + uint32_t(seat) * kSeatSize) != seatName)
            ++seat;
        if (seat != count)
        {
            BeginPassengers(cursor, object, Data(ctx, object));
            while ((result = Call(ctx, base, unit_child_iterator_next, cursor)) != 0)
                if (Short(cursor + 8) == seat)
                {
                    BeginRequest(request, kGetOut);
                    Call(ctx, base, object_submit_action, Load32(cursor + 4), request);
                }
        }
    }
    if (const uint32_t last = Load32(answer + 128); last != kNone && last != 0)
        result = Call(ctx, base, object_break_attached_parts, object, last);
    if ((settings & kGiantFalls) != 0 && (TypeBit(ctx, object) & kGiant) != 0)
        result = Call(ctx, base, giant_leg_was_damaged, object);
    if ((settings & kGiantStops) != 0 && (TypeBit(ctx, object) & kGiant) != 0)
    {
        const uint32_t giantBits = Data(ctx, object) + 13756;
        Store32(giantBits, ((Load32(giantBits) | 1) & ~4u) | 8);
    }
    return result;
})

// Leaves marks and effects on the ground under an object that hits it, as the ground's material asks for.
//   In:  r3 object; r4 a place under it
//   Out: r3 = 1, or 0 when there is no ground
// (name unconfirmed)
H3_REPLACE_INT(82340400, object_make_ground_effects, {
    constexpr uint32_t kKind = 17;  // which kind of effect
    constexpr uint32_t kDirections = 7;
    const uint32_t object = ctx.r3.u32, target = ctx.r4.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 592);
    const uint32_t way = frame.Address(0), partAt = frame.Address(12), hit = frame.Address(16);  // {place, +12 the ground's direction, ..}
    const uint32_t mark = frame.Address(80), record = frame.Address(128), marks = frame.Address(240), effects = frame.Address(252);
    const uint32_t directions = frame.Address(272);
    Store16(hit + 36, 0xFFFF);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(way + k, Single(Real(target + k) - Real(data + 84 + k)));
    }
    if (!True(Call(ctx, base, line_find_water, data + 84, way, hit)))
        return 0;
    const uint32_t definition = TagOf(Load32(data));
    {
        // The object's movement along the ground: without the part that goes into it
        ppc::FlushModeOff flushModeOff(ctx);
        const uint32_t moving = data + 120, normal = hit + 12;
        double into = Single(Real(moving + 8) * Real(normal + 8));
        into = Single(Real(moving + 4) * Real(normal + 4) + into);
        into = Single(Real(moving) * Real(normal) + into);
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(way + k, Single(Real(moving + k) - Single(into * Real(normal + k))));
    }
    Copy(hit + 52, way, 12);
    ctx.r9.u64 = marks;
    Call(ctx, base, object_get_material_effects, object, hit, definition, kKind, Load16(Load32(kGameGlobalsTag) + 1344), 0u);

    // Three effects ..
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t effect = Load32(effects + i * 4);
        if (effect == kNone)
            continue;
        Store32(record, 0);
        Call(ctx, base, impact_make_effect_places, hit, data + 96, hit + 12, directions);
        Call(ctx, base, effect_new_data_initialize, record);
        Copy(record + 76, kOne, 4);
        Copy(record + 80, kZero, 4);
        Store32(record + 44, kDirections);
        Store32(record + 40, directions);
        Store32(record + 104, 0);
        Store8(record + 24, uint32_t(Load8(definition + 424)) << 2);
        Store32(record + 4, effect);
        Store32(record, Load32(record) & ~4u);
        Copy(record + 12, Data(ctx, object) + 192, 12);  // whose it is; asked again, as an effect may move the object in memory
        Call(ctx, base, effect_make, record);
    }

    // .. and three marks. A mark: {place, +12 how it is turned, +28 how it moves, +40 which part of the map}
    // The place on the ground, read before the calls below (they may write over it)
    const uint32_t groundX = Load32(hit), groundY = Load32(hit + 4), groundZ = Load32(hit + 8);
    bool knowsPart = false;
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t tag = Load32(marks + i * 4);
        if (tag == kNone)
            continue;
        if (!knowsPart)
            Call(ctx, base, cluster_reference_from_point, partAt, hit);
        knowsPart = true;
        Store32(mark, groundX);
        Store32(mark + 4, groundY);
        Store32(mark + 8, groundZ);
        Copy(way, data + 96, 12);
        {
            ppc::FlushModeOff flushModeOff(ctx);
            const double x = Real(way), y = Real(way + 4), z = Real(way + 8);
            const double length = Single(std::sqrt(Single(x * x + Single(y * y + Single(z * z)))));
            if (std::fabs(length) < Real(kAlmostNothing))
                Copy(way, kForward, 12);
            else
            {
                const double inverse = Single(Real(kOne) / length);
                StoreFloat(way, Single(inverse * x));
                StoreFloat(way + 4, Single(y * inverse));
                StoreFloat(way + 8, Single(z * inverse));
            }
        }
        Call(ctx, base, quaternion_from_vectors, mark + 12, kForward, way);
        Store32(mark + 40, Load32(partAt));
        Copy(mark + 28, kZeroVector, 12);
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, sound_start_at_place, tag, mark);
    }
    return 1;
})

// Puts a character upright and at a free place near the vehicle that it leaves. If there is none, it comes out on top of the vehicle.
//   In:  r3 the character; r4 the vehicle, or NONE
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82345FC8, unit_place_beside_vehicle, {
    constexpr uint32_t kTwo = 0x820242D8, kHeight = 0x8203AA78;
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32, forward = Data(ctx, unit) + 96;
    GuestFrame frame(ctx, base, 176);
    const uint32_t radiusAt = frame.Address(16), lengthAt = frame.Address(20), place = frame.Address(24), middle = frame.Address(40);
    // Only turned to the side, not up or down
    Copy(forward + 8, kZero, 4);
    Call(ctx, base, vector3d_normalize, forward);
    if (ctx.f1.f64 == Real(kZero))
        Copy(forward, kForward, 12);
    Copy(forward + 12, kUp, 12);

    // First try as if the vehicle weren't there, then with it
    uint32_t result = kNone;
    bool isPlaced = false;
    for (uint32_t i = vehicle == kNone ? 1 : 0; i < 2 && !isPlaced; ++i)
    {
        const uint32_t ignored = i == 0 ? vehicle : kNone;
        Call(ctx, base, biped_get_collision_pill, unit, middle, lengthAt, radiusAt);
        {
            ppc::FlushModeOff flushModeOff(ctx);
            // How far it may be moved at most: twice as far as it is wide
            ctx.f2.f64 = Single(Real(radiusAt) * Real(kTwo));
        }
        ctx.f1.f64 = Real(kZero);
        ctx.r10.u64 = 1;
        result = Call(ctx, base, object_place_outside_of_walls, unit, ignored, 0u, 0u, 0u);
        isPlaced = True(result);
        if (isPlaced || vehicle == kNone)
            continue;
        const uint32_t vehicleData = Data(ctx, vehicle);
        // That didn't work: look for a place around the vehicle, as far away as the vehicle is large
        Store8(frame.Address(7), 0);
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(vehicleData + 44);
        Copy(place, vehicleData + 32, 12);
        ctx.r10.u64 = 1;
        result = Call(ctx, base, object_place_near, unit, ignored, 0u, place, 0u);
        isPlaced = True(result);
    }
    if (isPlaced || vehicle == kNone)
        return result;

    // Its middle goes to the middle of the vehicle, a bit higher
    Call(ctx, base, object_get_origin, unit, place);
    Call(ctx, base, object_get_center_of_mass, unit, middle);
    double offset[3];
    {
        ppc::FlushModeOff flushModeOff(ctx);
        for (uint32_t k = 0; k < 3; ++k)
            offset[k] = Single(Real(place + k * 4) - Real(middle + k * 4));
    }
    Call(ctx, base, object_get_center_of_mass, vehicle, middle);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        StoreFloat(place, Single(Real(middle) + offset[0]));
        StoreFloat(place + 4, Single(Real(middle + 4) + offset[1]));
        StoreFloat(place + 8, Single(Single(Real(middle + 8) + offset[2]) + Real(kHeight)));
    }
    return Call(ctx, base, object_move_and_tell, unit, place, 0u, 0u, 0u, 0u);
})

// Is a target near enough, and enough in front, for a blow that jumps at it?
//   In:  r3 the target {(byte) is it seen, .., +4 how far, .., +12, .., +24 the angle to the side, +28 the angle up or down}; r4 (byte)
//        from farther away; r5 (byte) with larger angles
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82347E50, melee_can_reach_target, {
    constexpr uint32_t kFar = 0x8202A254, kNear = 0x82000A78, kLeast = 0x82058698, kPerDistance = 0x82058688;
    constexpr uint32_t kWide = 0x82058694, kSideNear = 0x82058690, kSideFar = 0x82058608, kUpWide = 0x8205868C, kUpUsual = 0x82000974;
    const uint32_t target = ctx.r3.u32;
    const bool isFar = True(ctx.r4.u32), isWide = True(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    const double distance = Real(target + 4) > Real(kZero) ? Real(target + 4) : Real(kZero);
    // Near enough?
    if (!(distance < Real(isFar ? kFar : kNear)))
        return 0;
    // One that isn't seen must at least not be far below or behind (+12, an angle)
    if (Load8(target) == 0 && !(Real(target + 12) > Real(kLeast)))
        return 0;
    // The angle to the side gets smaller with the distance
    const double atNear = Real(isWide ? kWide : kSideNear), atFar = Real(isWide ? kWide : kSideFar), up = Real(isWide ? kUpWide : kUpUsual);
    const double part = Single(distance * Real(kPerDistance));
    const double side = Single(Single(Real(kOne) - part) * atNear + Single(part * atFar));
    const auto IsWithin = [](double angle, double most) { return !(angle < -most) && !(angle > most); };
    return IsWithin(Real(target + 24), side) && IsWithin(Real(target + 28), up) ? 1 : 0;
})

// Starts an effect or a sound of a weapon, whichever a tag is. If the effect runs already it only gets the new strengths.
//   In:  r3 the weapon; r4 the effect that runs, or NONE; r5 the tag, or NONE; f1 and f2 how strong
//   Out: r3 = the effect, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8234E188, weapon_play_effect_or_sound, {
    constexpr uint32_t kEffect = 0x65666665, kSound = 0x736E6421;  // "effe" and "snd!": kinds of tags
    constexpr uint32_t kTagFile = kLevelFile + 12304;              // where the list of all kinds of tags is: {.., +4 those, 16 bytes each}
    const uint32_t weapon = ctx.r3.u32, running = ctx.r4.u32, tag = ctx.r5.u32;
    const double first = ctx.f1.f64, second = ctx.f2.f64;
    if (tag == kNone)
        return kNone;
    GuestFrame frame(ctx, base, 80);
    // Whose weapon is it? A sound belongs to who holds it, an effect to who shows it
    const uint32_t user = Call(ctx, base, object_get_model_source, weapon);
    const uint32_t data = Data(ctx, weapon), holder = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;
    // What is the tag? Its kind is a name of four letters
    const int32_t kind = Short(Load32(kTagAddresses) + uint32_t(int32_t(int16_t(tag))) * 8);
    const uint32_t name = Load32(Load32(Load32(kTagFile) + 4) + uint32_t(kind) * 16);
    ctx.f1.f64 = first;
    if (name == kSound)
        Call(ctx, base, sound_play_impulse, holder, tag, kNone, kZeroVector, kForward);
    if (name != kEffect)
        return kNone;
    ctx.f2.f64 = second;
    ctx.r7.u64 = 1;
    // Does the effect run already? Then it is enough to tell it the new strengths
    if (True(Call(ctx, base, effect_system_set_scales, running, tag)))
        return running;
    ctx.f1.f64 = first;
    ctx.f2.f64 = second;
    ctx.r9.u64 = 0;
    ctx.r10.u64 = 0;
    Store32(frame.Address(4), 1);
    return Call(ctx, base, effect_start_at_object, tag, 0u, 0u, user);
})

// Turns an object into another one, if its definition names one: at the same place, with the same movement.
//   In:  r3 object
//   Out: r3 = the new object, or the old one when nothing changed
// (name unconfirmed)
H3_REPLACE_INT(823516C0, object_turn_into_other, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), other = Load32(TagOf(Load32(data)) + 1180);
    // Only whoever leads the match does that
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient || other == kNone)
        return object;
    GuestFrame frame(ctx, base, 416);
    const uint32_t description = frame.Address(0);
    // Describe the new object
    Store16(description + 340, 0);
    Store8(description + 347, 0);
    Call(ctx, base, object_description_begin, description, other, kNone, 0u);
    // Place, forward, up, how it moves, how it turns
    for (uint32_t i = 0; i < 5; ++i)
        Copy(description + 28 + i * 12, data + 84 + i * 12, 12);
    const uint32_t created = Call(ctx, base, object_new, description);
    // There was no room for it, so the old one stays
    if (created == kNone)
        return object;
    Call(ctx, base, object_delete, object);
    return created;
})

// Lets a unit do something that takes its body somewhere else, and keeps the movement that it had.
//   In:  r3 unit; r4, r5 and r7 passed on; r6 (byte) keep the movement; r8 where to put what was started, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82357610, unit_start_and_keep_movement, {
    constexpr uint32_t kFastest = 0x820242D4;  // 3.0
    const uint32_t unit = ctx.r3.u32, isThrownOut = ctx.r4.u32, drawsAtOnce = ctx.r7.u32, startedAt = ctx.r8.u32;
    const bool keepsMovement = True(ctx.r6.u32);
    GuestFrame frame(ctx, base, 96);
    const uint32_t speed = frame.Address(0), turning = frame.Address(16);
    Copy(speed, kZeroVector, 12);
    Copy(turning, kZeroVector, 12);
    if (startedAt != 0)
        Store32(startedAt, kNone);
    // Only characters have a movement of their own
    if ((TypeBitOfData(Data(ctx, unit)) & kBiped) != 0)
        Call(ctx, base, biped_get_tick_velocities, unit, speed, turning);
    const uint32_t result = Call(ctx, base, unit_leave_seat, unit, isThrownOut, 0u, drawsAtOnce, startedAt);
    if (!keepsMovement)
        return result;
    // Not faster than 3 in any case
    ctx.f1.f64 = Real(kFastest);
    Call(ctx, base, vector3d_clamp_length, speed);
    return Call(ctx, base, object_set_velocities_and_wake, unit, speed, turning);
})

// Lets a unit begin a task in its first motor slot, if it is able to.
//   In:  r3 unit; r4 the task; r5 the action; r6 passed on; r7 the parts of the body that it needs, one bit each; r8 (byte) begin it anyway
//   Out: r3 = the slot, or 0
// (name unconfirmed)
H3_REPLACE_INT(82358270, unit_begin_task, {
    const uint32_t unit = ctx.r3.u32, task = ctx.r4.u32, action = ctx.r5.u32, wanted = ctx.r6.u32, channels = ctx.r7.u32, anyway = ctx.r8.u32;
    GuestFrame frame(ctx, base, 64);
    if (!True(anyway) && !True(Call(ctx, base, motor_action_may_begin, unit, action, channels)))
        return 0;
    // This is asked in any case, also for a task that begins anyway
    if (!True(Call(ctx, base, object_apply_animation_request, unit, wanted, anyway)))
        return 0;
    const uint32_t slot = Call(ctx, base, motor_slot_begin, unit, 0u, 1u, uint32_t(int32_t(int16_t(channels))), task, action);
    if (slot == 0 || task != 0 || !IsMotorSlotUsed(slot))
        return slot;
    const uint32_t description = Call(ctx, base, motor_state_find_task, Load32(kMotorStates + Load32(slot + 8) * 4), Load32(slot));
    if (description != 0 && Load32(description + 20) != 0)
        CallIndirect(ctx, base, Load32(description + 20), unit, slot, 1u);
    return slot;
})

// Does one of the units of a list sit in an object, or in what belongs to it?
//   In:  r3 object, or NONE; r4 only in seats with this name, or 0 or NONE for all; r5 the list, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8235B280, object_is_occupied_by, {
    constexpr uint32_t kMostSeats = 64, kNever = 0x86868686;
    constexpr uint32_t kListSize = 12;  // slots {.., +8 the first member}; {.., +4 object, +8 the next member}
    const uint32_t object = ctx.r3.u32, seatName = ctx.r4.u32, list = ctx.r5.u32;
    if (object == kNone)
        return 0;
    GuestFrame frame(ctx, base, 928);
    const uint32_t countAt = frame.Address(0), search = frame.Address(16), seats = frame.Address(48);  // {vehicle, +4 (2 bytes) seat, +8 definition}
    Store16(countAt, 0);
    // All seats of the object and of what hangs on it
    Call(ctx, base, vehicle_list_seats, object, seats, countAt, kMostSeats, 0u);
    const int32_t count = Short(countAt);
    uint32_t isOccupied = 0;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = seats + uint32_t(i) * 12, vehicle = Load32(entry);
        const int32_t seat = Short(entry + 4);
        // Not one of the wanted seats
        if (seatName != 0 && seatName != kNone && seatName != Load32(Load32(entry + 8) + 4))
            continue;
        // Who sits there? Go through all units
        Store32(search, 0);
        Store32(search + 24, kNever);
        Store32(search + 4, kUnitTypes);
        Store32(search + 8, 0);
        Store32(search + 12, 0);
        Store32(search + 16, 0);
        Store32(search + 20, kNone);
        bool isFound = false;
        while (!isFound && True(Call(ctx, base, object_iterator_next, search)))
        {
            const uint32_t unit = Load32(search);
            isFound = Load32(unit + 16) == vehicle && Short(unit + 582) == seat;
        }
        if (!isFound)
            continue;

        // Is it in the list?
        uint32_t member = kNone;
        uint32_t next = kNone;
        if (list != kNone)
        {
            Store32(countAt, Load32(TlsElement(ctx, tls::kObjectLists, list, kListSize) + 8));
            member = Call(ctx, base, object_list_get_next, list, countAt);
            next = Load32(countAt);
        }
        const uint32_t unit = Load32(search + 20);
        // Go through the list until it ends or the unit was found
        while (member != kNone && member != unit)
        {
            member = kNone;
            if (next == kNone)
                continue;
            const uint32_t members = TlsSlot(ctx, tls::kObjectListEntries), place = Element(members, next, Load32(members + 36));
            next = Load32(place + 8);
            member = Load32(place + 4);
        }
        if (member == unit)
            isOccupied = 1;
    }
    return isOccupied;
})

// Notes how long a weapon can't be picked up or used, by chance between two times, and tells the actor or player whose weapon it was.
//   In:  r3 object; r4 settings: 1 do it; r6 what happened {.., +8 tag, .., +16}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8235DE30, object_begin_waiting_time, {
    const uint32_t object = ctx.r3.u32, event = ctx.r6.u32, data = Data(ctx, object);
    if ((ctx.r4.u32 & 1) == 0)
        return object;
    const uint32_t definition = TagOf(Load32(data));
    GuestFrame frame(ctx, base, 64);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        const double shortest = Real(definition + 496), longest = Real(definition + 500);
        // Only if there is any such time
        if ((shortest > longest ? shortest : longest) > Real(kZero))
        {
            // The game's own random numbers
            const uint32_t seedAt = TlsSlot(ctx, kRandomSeed), seed = Load32(seedAt) * 0x19660Du + 0x3C6EF35Fu;
            Store32(seedAt, seed);
            const double chance = Single(Single(double(seed >> 16)) * Real(kRandomToUnit));
            const double seconds = Single(chance * Single(longest - shortest) + shortest);
            const double ticks = Single(seconds * double(Short(TlsSlot(ctx, kGameTime) + 4)) + Real(kHalf));
            Store16(data + 570, ToWhole(ticks));
        }
    }
    // Whom to tell: 0 a small creature of a swarm, 1 one of a flock; anything else is neither
    const uint32_t kind = Load32(data + 368);
    if (kind > 1)
        return object;
    const uint32_t number = Load16(TagOf(Load32(event + 8)) + 18);
    return Call(ctx, base, kind == 1 ? flock_member_died : swarm_creature_was_attacked, object, Load32(event + 16), number);
})

// Changes the animation of a unit that sits in a vehicle (or stands): it gets another weapon, or leans out, or goes back to what it did
// before. Also starts what is mixed with it: aiming, and the steering wheel.
//   In:  r3 unit; r4 the name of the weapon's animations; r5 the name of what it does; r6 (byte) only change the names, keep nothing
//   Out: r3 = 1, or 0 when there is no such animation
// (name unconfirmed)
H3_REPLACE_INT(82361F60, unit_change_seat_animation, {
    constexpr uint32_t kAny = 226, kUnarmed = 486, kEnter = 38, kUsual = 29;   // names
    // For each of three kinds of animated things {.., +16 function, .., +28 where the mixed ones are}
    constexpr uint32_t kKindSize = 300;
    constexpr uint32_t kChannelSize = 0x8273DDF4 + 4;
    const uint32_t unit = ctx.r3.u32, does = ctx.r5.u32, data = Data(ctx, unit);
    const bool onlyNames = True(ctx.r6.u32);
    if ((Load32(data + 276) & kIsDead) != 0)
        return 1;
    // {tag, .., +10 (2 bytes), +12 (2 bytes) mode, .., +17 (byte) it plays, .., +116 kind, +120 of what, +124, .., +136 and +140 the
    // present names, ..}
    const uint32_t state = data + uint32_t(Short(data + 336)), kept = data + uint32_t(Short(data + 1018));  // {.., +56 and +60 names from before}
    const uint32_t oldWeapon = Load32(state + 136), oldDoes = Load32(state + 140);
    const bool leavesUsual = !onlyNames && does != 1, returnsToUsual = !onlyNames && does == 1;
    GuestFrame frame(ctx, base, 144);

    // In both changes the unit's own animation is one for any deed; what it does is only mixed with it below
    uint32_t weaponName = ctx.r4.u32;
    const uint32_t doesName = leavesUsual || returnsToUsual ? kAny : does;
    if (leavesUsual)
        weaponName = kUnarmed;
    else if (returnsToUsual)
        weaponName = Load32(kept + 56);
    const bool plays = Load8(state + 17) != 0 && Load32(state) != kNone && Load16(state + 10) < 0x8000;
    ctx.r9.u64 = plays ? Load16(state + 12) : kUsual;
    uint32_t result = Call(ctx, base, animation_start_by_name, state, kAny, weaponName, doesName, kAny, kEnter);
    const bool isNewWeapon = oldWeapon != weaponName && weaponName != kAny, isNewDoes = oldDoes != doesName && doesName != kAny;
    if (!True(result) || (!isNewWeapon && !isNewDoes))
        return result;

    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, animation_blend_seconds_get, 1u, 0u, Load32(state + 144), Load32(state + 144));
    const double change = ctx.f1.f64;  // how long the change from one pose to the other takes
    const uint32_t kind = Load32(state + 116), description = kind <= 2 ? kMixingBoards + kind * kKindSize : 0;
    const uint32_t channels = state + Load32(description + 28) + 176, channelSize = Load32(kChannelSize);

    // Starts one of the mixed animations. Without one, what the motor does in that slot has to stop
    const auto Mix = [&](uint32_t channel, uint32_t first, uint32_t second) {
        return Load32(state + 124) != kNone ? Call(ctx, base, animation_play_mixed, state, channels + channel * channelSize, first, second)
            : 0;
    };
    const auto StopSlot = [&](uint32_t at, uint32_t how) {
        const uint32_t slot = Data(ctx, unit) + uint32_t(Short(Data(ctx, unit) + 354)) + at;
        if (slot != 0 && IsMotorSlotUsed(slot))
            Call(ctx, base, motor_slot_interrupt, unit, slot, how);
    };
    if (!True(Mix(0, kAny, kAny)))
        StopSlot(56, 1);
    if (!True(Mix(2, kAny, kAny)))
        StopSlot(28, 1);
    if (change > Real(kZero) && (Load16(state + 128) >> 4 & 1) == 0)
    {
        ctx.f1.f64 = change;
        Call(ctx, base, object_update_node_functions, unit);
    }

    if (leavesUsual)
    {
        Store32(kept + 56, oldWeapon);
        Store32(kept + 60, does);
        Call(ctx, base, animation_state_initialize, channels + channelSize);
        result = Mix(1, kUnarmed, Load32(kept + 60));
        if (!True(result))
            StopSlot(84, 1);
    }
    else if (returnsToUsual)
    {
        Call(ctx, base, animation_state_initialize, channels + channelSize);
        Store32(kept + 60, kNone);
        Store32(kept + 56, kNone);
        StopSlot(84, 0);
    }
    if (const uint32_t now = Load32(state + 116); now <= 2)
        if (const uint32_t function = Load32(kMixingBoards + now * kKindSize + 16); function != 0)
            CallIndirect(ctx, base, function, Load32(state + 120));
    return result;
})

// The action "leap anticipation" (bending the knees before a leap) is over: asks for the leap itself.
//   In:  r3 object {.., +1504 where to, +1516 which way}
//   Out: r3 is a leftover, which nobody uses
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(8237D8B0, action_leap_anticipation_ended, {
    constexpr uint32_t kLeap = 33;  // the action
    const uint32_t object = ctx.r3.u32, entry = ObjectEntry(ctx, object);
    // Only characters
    if ((ShiftBit(Load8(entry + 3)) & kBiped) == 0)
        return object;
    GuestFrame frame(ctx, base, 64);
    const uint32_t request = frame.Address(0);
    BeginRequest(request, kLeap);
    // It was noted before where the leap goes
    Copy(request + 4, Load32(entry + 12) + 1504, 12);
    Copy(request + 16, Load32(entry + 12) + 1516, 12);
    return Call(ctx, base, object_submit_action, object, request);
})

// Makes the sound and dust of landing when a biped was in the air for a while and is fast.
//   In:  r3 the biped
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82384620, biped_check_landing_effect, {
    constexpr uint32_t kLongEnough = 0x82022DBC, kBothFeet = 2, kLanding = 2;
    const uint32_t biped = ctx.r3.u32, data = Data(ctx, biped);
    GuestFrame frame(ctx, base, 48);
    const uint32_t speed = frame.Address(0);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // For how many ticks was it in the air?
        const int32_t count = Byte(data + uint32_t(Short(data + 358)) + 37);
        Store64(speed, uint64_t(int64_t(count)));  // the original converts the number at the same place where the speed goes
        const double ticks = double(count);
        if (!(Single(ticks * Real(TlsSlot(ctx, kGameTime) + 8)) > Real(kLongEnough)))
            return biped;
    }
    const uint32_t result = Call(ctx, base, object_get_velocities, biped, speed, 0u);
    {
        ppc::FlushModeOff flushModeOff(ctx);
        const double x = Real(speed), y = Real(speed + 4), z = Real(speed + 8);
        // Faster than 1? Compared as squares
        ctx.f1.f64 = Real(kOne);
        if (!(Single(z * z + Single(y * y + Single(x * x))) > ctx.f1.f64))
            return result;
    }
    return Call(ctx, base, biped_foot_touches_ground, biped, kLanding, kBothFeet);
})

// Finds out which side of a character is up: this chooses the animation for getting up from the ground.
//   In:  r3 the character
//   Out: r3 = 0 to 5: lying with its back, front, left, right, head or feet up (or so); 6 more when it lies in another way
// (name unconfirmed)
H3_REPLACE_INT(82389930, biped_find_upper_side, {
    constexpr uint32_t kMarker = 177, kSmallest = 0x82022024, kSides = 6;  // the name of the marker for the body's middle
    const uint32_t biped = ctx.r3.u32;
    GuestFrame frame(ctx, base, 240);
    const uint32_t matrix = frame.Address(16), marker = frame.Address(80);
    const bool isOther = True(Call(ctx, base, motor_dead_is_airborne, biped));
    uint32_t axes = marker + 60;  // forward, left, up: three numbers each
    if (int16_t(Call(ctx, base, object_markers_get, biped, kMarker, marker, 1u, 0u)) != 1)
    {
        Call(ctx, base, object_get_world_matrix, biped, matrix);
        axes = matrix + 4;
    }
    ppc::FlushModeOff flushModeOff(ctx);
    const double one = Real(kOne), zero = Real(kZero);
    const auto At = [&](uint32_t index) { return Real(axes + index * 4); };
    // How far each side points up: the axis times (0, 0, 1), written out, for both of its ends
    const double x = Single(At(0) * zero), y = Single(At(1) * zero);
    const double up[kSides] = {
        Single(Single(At(7) + At(6)) * zero - Single(At(8) * one)),
        Single(Single(At(7) + At(6)) * zero + At(8)),
        Single(-Single(At(2) * one - x) + y),
        Single(Single(x + y) + At(2)),
        Single(Single(At(4) + At(3)) * zero - Single(At(5) * one)),
        Single(Single(At(4) + At(3)) * zero + At(5)),
    };
    uint32_t side = Load32(frame.Address(0));  // never used: the first one is always higher than nothing
    double highest = Real(kSmallest);
    for (uint32_t i = 0; i < kSides; ++i)
        if (up[i] > highest)
        {
            highest = up[i];
            side = (isOther ? kSides : 0) + i;
        }
    return side;
})
