// What AI characters know about others, and the cover that they find behind things that can be moved, such as crates.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208D430, crt_sort);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFE20, actor_get_perception_properties);
H3_GAME_FUNCTION(820AFF38, object_aim_state_get);
H3_GAME_FUNCTION(820B1168, view_zone_get);
H3_GAME_FUNCTION(820B19D8, object_get_ai_place);
H3_GAME_FUNCTION(820B2590, actor_update_prop);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B3958, actor_prop_note_position);
H3_GAME_FUNCTION(820B3C10, actor_update_prop_importance);
H3_GAME_FUNCTION(820C1300, reference_frame_point_to_local);
H3_GAME_FUNCTION(820C14A8, scenario_get_bsp_at);
H3_GAME_FUNCTION(820C7FD0, prop_ref_clear);
H3_GAME_FUNCTION(820D1A18, actor_update_knowledge);
H3_GAME_FUNCTION(820D1C58, actor_damage_or_copy);
H3_GAME_FUNCTION(820D55C8, cluster_get_visible_through_doors);
H3_GAME_FUNCTION(820D5B10, bit_vector_4096_or);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82501C08, actor_forget_points);
H3_GAME_FUNCTION(8251B830, ai_surface_reached_get);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(825559A8, clump_nearest_player_distance_update);
H3_GAME_FUNCTION(82556040, actor_clump_list_objects);
H3_GAME_FUNCTION(82556108, clump_rate_target);
H3_GAME_FUNCTION(825568C0, target_initialize);
H3_GAME_FUNCTION(82556D18, actor_clump_new_target);
H3_GAME_FUNCTION(82557088, clump_add_target);
H3_GAME_FUNCTION(82557230, actor_clump_add_prop);
H3_GAME_FUNCTION(82557400, actor_clump_delete_prop);
H3_GAME_FUNCTION(82558C80, actor_get_free_reservation);
H3_GAME_FUNCTION(82559778, moving_cover_new);
H3_GAME_FUNCTION(825598B8, moving_cover_make);
H3_GAME_FUNCTION(82559CC8, moving_cover_add_place);
H3_GAME_FUNCTION(82559E90, table_408_find);
H3_GAME_FUNCTION(82559F28, actor_use_moving_cover);
H3_GAME_FUNCTION(82559FA0, actor_leave_moving_cover);
H3_GAME_FUNCTION(8255A1B8, actor_set_conversation_target);
H3_GAME_FUNCTION(8255A230, actor_is_beside_slow_object);
H3_GAME_FUNCTION(8255A350, object_get_cover_markers);
H3_GAME_FUNCTION(8255A490, moving_cover_place_at_corner);
H3_GAME_FUNCTION(82564B68, actor_prop_raise_awareness);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kMostOf95 = 0x8202215C, kHalfTenth = 0x82022838;               // 0.95, 0.05
    constexpr uint32_t kGroupSize = 264, kTargetSize = 196, kCoverSize = 1412;

    // Every thread can mark objects, so that it doesn't look at one twice: {+0 is in use, +4 number of this round, +8 .. for each object
    // the round in which it was marked}
    uint32_t Marks(const PPCContext& ctx) { return kClusterWalkRuns + TlsSlot(ctx, tls::kThreadIndex) * 16392; }
    void BeginMarks(const PPCContext& ctx)
    {
        const uint32_t marks = Marks(ctx);
        Store8(marks, 1);
        Store32(marks + 4, Load32(marks + 4) + 1);
    }
    uint32_t MarkOf(uint32_t marks, uint32_t object) { return marks + ((object & 0xFFFF) + 2) * 4; }
    void Mark(uint32_t marks, uint32_t object) { Store32(MarkOf(marks, object), Load32(marks + 4)); }

    // Marks all creatures of a swarm
    void MarkSwarm(const PPCContext& ctx, uint32_t marks, uint32_t swarm)
    {
        for (uint32_t creature = Load32(TlsElement(ctx, tls::kSwarms, swarm, 52) + 24); creature != kNone;)
        {
            const uint32_t data = Data(ctx, creature);
            uint32_t next = kNone;
            if (Load32(data + 368) == 0)
                if (const uint32_t part = data + uint32_t(Short(data + 374)); part != 0)
                    next = Load32(part + 12);
            Mark(marks, creature);
            creature = next;
        }
    }

    // The entry of a handle in a table, or 0 if it doesn't exist any more
    uint32_t ValidEntry(uint32_t table, uint32_t handle)
    {
        const uint32_t index = handle & 0xFFFF;
        if (handle == kNone || int32_t(index) >= int32_t(Load32(table + 56)))
            return 0;
        const uint32_t entry = Load32(table + 68) + Load32(table + 36) * index;
        return Short(entry) != 0 && Short(entry) == int32_t(handle) >> 16 ? entry : 0;
    }
    uint32_t Group(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, kActorSquads, handle, kGroupSize); }
    uint32_t Cover(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kDynamicFiringPoints, handle, kCoverSize); }

    // Can this object be used as cover? Its tag has a list of such properties. 0 if not, or the address of the first
    uint32_t CoverProperties(uint32_t objectData)
    {
        constexpr uint32_t kIsMovingCover = 1 << 2;
        const uint32_t tag = TagData(Load32(objectData));
        if (int32_t(Load32(tag + 160)) <= 0)
            return 0;
        const uint32_t properties = Load32(tag + 164);
        return (Load32(properties) & kIsMovingCover) != 0 ? properties : 0;
    }
}

// An actor learns something about an object: it has seen it, heard it, or another one has told it.
//   In:  r3 the actor
//        r4 the object
//        r5 how: 2 it sees it now, 3 it hears of it (2 bytes)
//        r6 sure: how sure it is, or -1
//        r7 about: what this is about
//        r8 knownId: what it knows about the object already, or -1 to look for that
//        r10 toldBy: what another actor knows about it, or -1
//   Out: r3 = 1 if it knows the object now
// (name unconfirmed)
H3_REPLACE_INT(825530F0, actor_learn_about_object, {
    // What an actor knows {+6 how sure, +7 about what, +12 target, +16 object, +20 its tracking, +28 state, +29 best view, +30 view
    // now (high four bits) and heard (low four bits), +52 distance}
    constexpr uint32_t kDistances = 0x8272D348, kPlaceSize = 112, kIsLost = 3;
    constexpr uint32_t kAFewTenths = 0x82022518, kHalfMinute = 0x8202AF7C;  // 0.3, 30
    const uint32_t actor = ctx.r3.u32, object = ctx.r4.u32, how = ctx.r5.u32, sure = ctx.r6.u32, about = ctx.r7.u32, toldBy = ctx.r10.u32;
    uint32_t knownId = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    // It sleeps
    if (Load8(Actor(ctx, actor) + 9) == 0)
        return 0;
    const uint32_t told = toldBy != kNone ? TlsElement(ctx, kProps, toldBy, 60) : 0;
    if (knownId == kNone)
    {
        const uint32_t distance = sure == kNone ? 0 : Load32(kDistances + sure * 4);
        knownId = Call(ctx, base, actor_find_prop_of_object, actor, object, int32_t(distance) > 0 ? 1u : 0u, distance);
        if (knownId == kNone)
            return 0;
    }
    const uint32_t known = TlsElement(ctx, kProps, knownId, 60);
    const auto PlaceKnown = [&] { return Call(ctx, base, prop_reference_position, known); };
    // More about the object, if the actor follows it closely
    const auto Tracking = [&](uint32_t of) {
        const uint32_t handle = Load32(of + 20);
        const uint32_t entry = handle != kNone ? TlsElement(ctx, kTrackings, handle, 256) : 0;
        return entry != 0 ? entry + 116 : 0;
    };
    const auto State = [&] { return int32_t(int8_t(Load8(known + 28))); };
    const auto Update = [&](uint32_t isSeen) { return Call(ctx, base, actor_update_knowledge, actor, knownId, isSeen); };
    uint32_t place = PlaceKnown(), tracking = Tracking(known), knows = 1;
    bool isNew = false;
    if (int32_t(sure) > int32_t(int8_t(Load8(known + 6))))
    {
        Store8(known + 6, sure);
        Store8(known + 7, about);
    }
    const auto Finish = [&] {
        Call(ctx, base, actor_update_prop_importance, actor, knownId);
        return knows;
    };
    // It sees the object itself (or just did), so this is nothing new
    if (State() >= 1 && State() <= 2)
        return Finish();
    if (State() < 1)
    {
        knows = Update(0);
        tracking = Tracking(known);
        place = PlaceKnown();
        isNew = true;
    }
    // It couldn't make anything of it: forget it again
    if (!True(knows))
    {
        if (isNew)
            Call(ctx, base, prop_ref_clear, actor, knownId);
        return Finish();
    }

    const uint32_t from = frame.Address(16), aim = frame.Address(80), more = frame.Address(92);
    const auto Now = [&] { return Load32(TlsSlot(ctx, kGameTime) + 12); };
    // From where would the actor look at that place?
    const auto FindView = [&] {
        Call(ctx, base, object_aim_state_get, Load32(known + 16), aim);
        return True(Call(ctx, base, actor_damage_or_copy, actor, place + 4, from));
    };
    // How well does it see the object there?
    const auto NoteView = [&](uint32_t heard, uint32_t flag) {
        const uint32_t view = Call(ctx, base, view_zone_get, actor, from, aim, more, heard, 0u, flag, 0u);
        Store8(known + 30, (view << 4) | (Load8(known + 30) & 0xF));
        const int32_t now = int32_t(int8_t(Load8(known + 30))) >> 4;
        Store8(known + 29, uint32_t(std::max(int32_t(int8_t(Load8(known + 29))), now)));
        return now >= 1;
    };
    if (State() >= int32_t(kIsLost) && FindView())
    {
        if (toldBy == kNone)
        {
            if (int32_t(Load32(place)) < int32_t(Now()))
                Call(ctx, base, actor_update_prop, actor, knownId, from, aim, 1u);
        }
        else if (const uint32_t other = Call(ctx, base, prop_reference_position, told);
                 place != other && int32_t(Load32(other)) > int32_t(Load32(place)))
        {
            // The other one has seen it later
            Call(ctx, base, memory_copy, place, other, kPlaceSize);
            // Keep it in mind for half a minute
            if (tracking != 0)
                if (const uint32_t otherTracking = Tracking(told); otherTracking != 0)
                    Copy(tracking + 108, otherTracking + 108, 12);
            const double x = Single(Real(place + 4) - Real(from + 12)), z = Single(Real(place + 12) - Real(from + 20));
            const double y = Single(Real(place + 8) - Real(from + 16));
            StoreFloat(known + 52, Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x))))));
        }
        if (!isNew && Load32(place) == Now())
        {
            const uint32_t heard = uint32_t(int32_t(int8_t(Load8(known + 30) << 4)) >> 4);
            if (NoteView(heard, Load8(TlsElement(ctx, kTargets, Load32(known + 12), kTargetSize) + 45)))
                Update(1);
        }
        if (tracking != 0)
        {
            const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
            Store16(tracking + 104, ToWhole(Single(perSecond * Real(kHalfMinute) + Real(kHalf))));
            if (!isNew)
                Call(ctx, base, actor_prop_note_position, actor, knownId);
        }
    }
    if (int16_t(how) == 2)
    {
        if (FindView())
        {
            Store8(known + 30, Load8(known + 30) & 0xF0);
            if (NoteView(0, 0) && (State() < 1 || State() > 2))
                Update(1);
        }
    }
    else if (int16_t(how) == 3 && Load32(Actor(ctx, actor) + 108) != kNone)
    {
        ctx.f1.f64 = Real(kAFewTenths);
        Call(ctx, base, actor_prop_raise_awareness, actor, knownId, 2u, kNone);
    }
    return Finish();
})

// Two groups of actors become one: the first learns about all targets of the second that it doesn't know yet.
//   In:  r3 id: the group that stays
//        r4 otherId: the other one: {.., +28 first target, .., +60 and +64 .., +68 how far it looks, +72, +81 and +84 ..}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82555588, actor_groups_join_targets, {
    constexpr int32_t kMostTargets = 40;
    constexpr uint32_t kCreature = 11;
    const uint32_t id = ctx.r3.u32, otherId = ctx.r4.u32, group = Group(ctx, id), other = Group(ctx, otherId);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    ctx.r3.s64 = 160;  // a leftover of the original
    BeginMarks(ctx);
    const uint32_t marks = Marks(ctx);
    // Mark the objects that it knows
    for (uint32_t target = Load32(group + 28); target != kNone;)
    {
        const uint32_t entry = TlsElement(ctx, kTargets, target, kTargetSize), object = Load32(entry + 8);
        target = Load32(entry + 28);
        const uint32_t valid = ValidEntry(TlsSlot(ctx, tls::kObjects), object);
        if (valid == 0 || ShiftBit(Load8(valid + 3)) == 0)
            continue;
        const uint32_t data = Load32(valid + 12);
        if (data == 0)
            continue;
        uint32_t swarm = kNone;
        if (Load8(data + 154) == kCreature && Load32(data + 368) == 0)
        {
            if (const uint32_t part = data + uint32_t(Short(data + 374)); part != 0)
                swarm = Load32(part + 8);
        }
        // Small creatures of a swarm count together
        if (swarm == kNone)
            Mark(marks, object);
        else
            MarkSwarm(ctx, marks, swarm);
    }

    // Then add the others. The list of targets may change meanwhile
    uint32_t targets[kMostTargets];
    int32_t count = 0;
    for (uint32_t target = Load32(Group(ctx, otherId) + 28); target != kNone;)
    {
        if (count < kMostTargets)
            targets[count++] = target;
        target = Load32(TlsElement(ctx, kTargets, target, kTargetSize) + 28);
    }
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t target = ValidEntry(TlsSlot(ctx, kTargets), targets[i]);
        if (target == 0)
            continue;
        const uint32_t object = Load32(target + 8);
        if (!Call(ctx, base, object_try_and_get_and_verify_type, object, kNone))
            continue;
        const uint32_t mark = MarkOf(Marks(ctx), object), before = Load32(mark);
        Mark(Marks(ctx), object);
        // It was marked already
        if (before == Load32(mark))
            continue;
        ctx.f1.f64 = Real(target + 12);
        if (const uint32_t added = Call(ctx, base, clump_add_target, id, uint32_t(Load16(target + 2)), target, Load32(target + 8), target);
            added != kNone)
            Call(ctx, base, actor_clump_add_prop, id, added);
    }
    Store8(Marks(ctx), 0);

    // The higher numbers of both
    if (Real(other + 68) > Real(group + 68))
        StoreFloat(group + 68, Real(other + 68));
    Store8(group + 81, Load8(other + 81) | Load8(group + 81));
    if (int32_t(Load32(other + 72)) > int32_t(Load32(group + 72)))
        Store32(group + 72, Load32(other + 72));
    if (Short(other + 60) > Short(group + 60))
    {
        Store16(group + 60, Load16(other + 60));
        Store32(group + 64, Load32(other + 64));
        Store16(group + 62, Load16(other + 62) | Load16(group + 62));
    }
    Store32(group + 84, uint32_t(std::max(int32_t(Load32(group + 84)), int32_t(Load32(other + 84)))));
    return ctx.r3.u32;
})

// Chooses which objects a group of actors takes notice of: the 20 best ones that are in parts of the level that it can see.
//   In:  r3 group {+28 first target, +32 first actor, +44 how good a target has to be, +48 the best one, +56 .., +68 how far it looks}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82555AA0, actor_group_choose_targets, {
    constexpr uint32_t kSeenParts = 0x182B;    // types of objects, one bit each
    constexpr uint32_t kFifty = 0x82033B90, kLeastBest = 0x820397E8, kIsBetter = 0x82555960;
    constexpr int32_t kMostTargets = 20;
    const uint32_t id = ctx.r3.u32, group = Group(ctx, id);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2800);
    // The list of objects, 16 bytes each {+0 kind, +4 object, +8 how good, +12 its target or -1}
    const uint32_t countAt = frame.Address(0), search = frame.Address(16), seen = frame.Address(48), fromHere = frame.Address(560);
    const uint32_t list = frame.Address(1072);
    const auto Count = [&] { return Short(countAt); };
    const auto FirstActor = [&] { return Load32(Group(ctx, id) + 32); };
    Store16(countAt, 0);

    // How far does the one look that looks farthest?
    double farthest = Real(kFifty);
    for (uint32_t actor = Load32(group + 32); actor != kNone;)
    {
        const uint32_t next = Load32(Actor(ctx, actor) + 112);
        if (const uint32_t senses = Call(ctx, base, actor_get_perception_properties, actor); senses != 0 && Real(senses + 4) > farthest)
            farthest = Real(senses + 4);
        actor = next;
    }
    StoreFloat(group + 68, farthest);
    Call(ctx, base, clump_nearest_player_distance_update, id);
    if (Load16(group + 56) == 0 && Real(group + 44) > Real(kHalfTenth))
    {
        // It is less strict from time to time
        const double least = Single(Real(group + 44) * Real(kMostOf95));
        StoreFloat(group + 44, least < Real(kHalfTenth) ? Real(kHalfTenth) : least);
    }

    // The parts of the level that one of them can see
    for (uint32_t i = 0; i < 512; i += 4)
        Store32(seen + i, 0);
    for (uint32_t actor = FirstActor(); actor != kNone;)
    {
        const uint32_t entry = Actor(ctx, actor);
        actor = Load32(entry + 112);
        if (Load8(entry + 880) == 0xFF)
        {
            Store32(entry + 880, kNone);
            continue;
        }
        Call(ctx, base, cluster_get_visible_through_doors, uint32_t(Load16(entry + 880)), fromHere);
        Call(ctx, base, bit_vector_4096_or, fromHere, seen, seen);
    }

    // They themselves aren't targets
    BeginMarks(ctx);
    const uint32_t marks = Marks(ctx);
    for (uint32_t actor = FirstActor(); actor != kNone;)
    {
        const uint32_t entry = Actor(ctx, actor);
        actor = Load32(entry + 112);
        if (Load8(entry + 7) == 0)
            Mark(marks, Load32(entry + 20));
        else
            MarkSwarm(ctx, marks, Load32(entry + 24));
    }
    // The targets that it has
    for (uint32_t target = Load32(Group(ctx, id) + 28); target != kNone;)
    {
        const uint32_t entry = TlsElement(ctx, kTargets, target, kTargetSize), next = Load32(entry + 28);
        Call(ctx, base, clump_rate_target, Load32(entry + 8), id, target, list + uint32_t(Count()) * 16, 0u);
        if (ctx.f1.f64 > Real(group + 44))
            Store16(countAt, uint32_t(Count() + 1));
        else
            Call(ctx, base, actor_clump_delete_prop, group, target);
        target = next;
    }
    // And all objects that can be seen
    BeginObjectSearch(search, kSeenParts);
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        const uint32_t object = Load32(search);
        if (Load8(object + 28) == 0xFF)
            continue;
        const uint32_t part = Load16(object + 28), level = uint32_t(int32_t(int8_t(part >> 8)));
        Store16(countAt + 2, part);  // only a leftover on the stack, but the original leaves it there
        if ((Load32(seen + level * 32 + (part >> 5 & 7) * 4) & 1u << (part & 31)) != 0)
            Call(ctx, base, actor_clump_list_objects, Load32(search + 20), id, list, countAt);
    }
    Store8(Marks(ctx), 0);
    Call(ctx, base, crt_sort, list, uint32_t(Count()), 16u, kIsBetter);

    // The best 20 become or stay targets. It begins with the 21st, so that the places of the others are free then
    for (int32_t i = 0; i < Count(); ++i)
    {
        const int32_t which = Count() >= kMostTargets ? int16_t((i + kMostTargets) % Count()) : i;
        const uint32_t one = list + uint32_t(which) * 16, target = Load32(one + 12);
        if (which >= kMostTargets)
        {
            if (ValidEntry(TlsSlot(ctx, kTargets), target) != 0)
                Call(ctx, base, actor_clump_delete_prop, group, target);
        }
        else if (target == kNone)
        {
            const double value = Real(one + 8);
            const uint32_t object = Load32(one + 4), kind = Load16(one);
            ctx.f1.f64 = value;
            const uint32_t added = Call(ctx, base, actor_clump_new_target, Group(ctx, id));
            if (added == kNone)
                continue;
            ctx.f1.f64 = value;
            Call(ctx, base, target_initialize, id, added, kind, ctx.r6.u32, object);
            Call(ctx, base, actor_clump_add_prop, id, added);
        }
        else if (const uint32_t entry = ValidEntry(TlsSlot(ctx, kTargets), target); entry != 0)
        {
            StoreFloat(entry + 12, Real(one + 8));
            Store16(entry + 2, Load16(one));
        }
    }
    double best = Real(kLeastBest);
    for (uint32_t target = Load32(Group(ctx, id) + 28); target != kNone;)
    {
        const uint32_t entry = TlsElement(ctx, kTargets, target, kTargetSize);
        target = Load32(entry + 28);
        if (best < Real(entry + 12))
            best = Real(entry + 12);
    }
    StoreFloat(group + 48, best);
    return ctx.r3.u32;
})

// Makes an object a target of a group of actors, though they haven't chosen it.
//   In:  r3 id: the group
//        r4 the object
//        r5 value: how good the target is, a whole number
//        r6: handed on
//   Out: r3 = the target, or -1
// (name unconfirmed)
H3_REPLACE_INT(82557670, actor_group_force_target, {
    const uint32_t id = ctx.r3.u32, object = ctx.r4.u32, value = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t one = frame.Address(0);  // {+0 kind, +4 object, +8 how good, +12 its target}
    Store16(one, 0);
    Store32(one + 4, kNone);
    StoreFloat(one + 8, Real(kZero));
    Store32(one + 12, kNone);
    BeginMarks(ctx);
    Call(ctx, base, clump_rate_target, object, id, kNone, one, value);
    // How good would the group find it by itself?
    const double found = Real(one + 8);
    Store8(Marks(ctx), 0);
    ctx.f1.f64 = found;
    const uint32_t target = Call(ctx, base, actor_clump_new_target, Group(ctx, id));
    if (target == kNone)
        return target;
    ctx.f1.f64 = found;
    Call(ctx, base, target_initialize, id, target, uint32_t(Load16(one)), ctx.r6.u32, object);
    // But the number that was given counts
    StoreFloat(TlsElement(ctx, kTargets, target, kTargetSize) + 12, ToReal(value));
    Call(ctx, base, actor_clump_add_prop, id, target);
    return target;
})

// Tells all others who take part in something together (such as moving an object or a talk) what to do now.
//   In:  r3 self: the actor who tells it
//        r4 the order, 16 bytes: {.., +2 who gets it, .., +8 what they do together, ..}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82558E88, joint_order_others, {
    constexpr uint32_t kMostActors = 10;
    const uint32_t self = ctx.r3.u32, order = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t joint = TlsElement(ctx, tls::kJointStates, Load32(order + 8), 204);
    uint32_t leftover = self;
    for (uint32_t i = 0; i < kMostActors; ++i)
    {
        const uint32_t member = joint + i * 12, actor = Load32(member + 4);
        leftover = actor;
        // Everybody but the one who tells it
        if (actor == kNone || actor == self)
            continue;
        const uint32_t entry = Actor(ctx, actor);
        leftover = Call(ctx, base, actor_get_free_reservation, actor, uint32_t(Load16(member + 10)));
        if (int16_t(leftover) == -1)
            continue;
        // The order comes into a free place of that actor's list, with its number among those who take part
        const uint32_t to = entry + 648 + uint32_t(int32_t(int16_t(leftover))) * 16;
        Copy(to, order, 16);
        Store16(to + 2, i);
    }
    return leftover;
})

// Begins to note the places behind an object where actors can take cover. The object can move, so they are kept relative to it.
//   In:  r3 the object
//        r4 kind: 1 if the object has marks at its corners
//   Out: r3 = the new entry, or -1: {.., +2 kind, +4 object, +8 how many places, +10 how many use it, +12 where, +28 up and forward, +52
//          sector, +56 .., +60 since when, +64 which corners it knows, one bit each}
// (name unconfirmed)
H3_REPLACE_INT(82559778, moving_cover_new, {
    const uint32_t object = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t sector = frame.Address(0), up = frame.Address(8), forward = frame.Address(24), place = frame.Address(48);
    Store32(sector, kNone);
    Call(ctx, base, object_get_ai_place, object, sector, place);
    // Only an object that stands where actors can go
    if (!True(Call(ctx, base, pathfinding_sector_reference_valid, sector)))
        return kNone;
    const uint32_t id = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kDynamicFiringPoints));
    if (id == kNone)
        return id;
    const uint32_t cover = Cover(ctx, id);
    // No places yet, and nobody uses it
    Store16(cover + 2, kind);
    Store32(cover + 4, object);
    Store16(cover + 8, 0);
    Store16(cover + 10, 0);
    Store32(cover + 64, 0);
    // Where it is now, and how it lies. If that changes, the places have to be made anew
    Call(ctx, base, object_get_orientation, object, forward, up);
    Store32(cover + 52, Load32(sector));
    Copy(cover + 28, up, 12);
    Copy(cover + 40, forward, 12);
    Store8(cover + 56, 1);
    Copy(cover + 12, place, 16);
    Store32(cover + 60, Load32(TlsSlot(ctx, kGameTime) + 12));
    return id;
})

// An actor uses the cover behind an object that can move.
//   In:  r3 handle: the actor: {.., +1452 the cover that it uses}
//        r4 id: the cover: {.., +10 how many use it}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82559F28, actor_use_moving_cover, {
    const uint32_t handle = ctx.r3.u32, id = ctx.r4.u32, actor = Actor(ctx, handle), cover = Cover(ctx, id), old = Load32(actor + 1452);
    GuestFrame frame(ctx, base, 32);
    if (old == id)
        return handle;
    // Only one at a time
    if (old != kNone)
        Call(ctx, base, actor_leave_moving_cover, handle);
    Store32(actor + 1452, id);
    Store16(cover + 10, Load16(cover + 10) + 1);
    return ctx.r3.u32;
})

// An actor doesn't use the cover behind a moving object any more. The last one lets the game forget it.
//   In:  r3 handle: the actor
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82559FA0, actor_leave_moving_cover, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 32);
    const uint32_t id = Load32(actor + 1452);
    Call(ctx, base, actor_forget_points, handle, 1u);
    Store32(actor + 1452, kNone);
    const uint32_t cover = Cover(ctx, id);
    Store16(cover + 10, Load16(cover + 10) - 1);
    // Nobody uses it now
    if (Load16(cover + 10) == 0)
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kDynamicFiringPoints), id);
    return ctx.r3.u32;
})

// Finds the place next to a corner of an object where an actor can take cover.
//   In:  r4: the cover
//        r6 side: on which side of the corner: 1, 2, or 3 for right behind it (2 bytes)
//        r7 the corner: {.., +72 along the wall, +84 away from it, +96 where}
//        r9 to: where to put the place, relative to the object
//        r10 sectorTo: where to put its sector
//   Out: r3 = 1 if an actor can get there
// (name unconfirmed)
H3_REPLACE_INT(8255A490, moving_cover_place_at_corner, {
    constexpr uint32_t kHasCorners = 1, kAside = 0x82033BC0, kAway = 0x8202B10C;  // 0.25, 0.15
    const uint32_t cover = Cover(ctx, ctx.r4.u32), corner = ctx.r7.u32, to = ctx.r9.u32, sectorTo = ctx.r10.u32;
    const int32_t side = int16_t(ctx.r6.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if (Load16(cover + 2) != kHasCorners)
        return 0;
    const uint32_t place = frame.Address(0);
    Copy(place, corner + 72, 8);
    StoreFloat(place + 8, Real(kZero));
    Call(ctx, base, vector3d_normalize, place);
    if (!(ctx.f1.f64 > Real(kZero)) || side < 1 || side > 3)
        return 0;
    // A quarter unit to the side, and a bit away from the wall
    for (uint32_t i = 0; i < 12; i += 4)
    {
        const double along = Real(place + i), at = Real(corner + 96 + i), aside = Real(kAside);
        StoreFloat(place + i, side == 1 ? Single(along * aside + at) : side == 2 ? Single(ppc::Fnmsub(along, aside, at)) : at);
    }
    for (uint32_t i = 0; i < 8; i += 4)
        StoreFloat(place + i, Single(Real(corner + 84 + i) * Real(kAway) + Real(place + i)));
    const uint32_t part = Load16(cover + 24);
    // Relative to the object, because it can move
    if (!True(Call(ctx, base, reference_frame_point_to_local, part, place, to)))
        return 0;
    Store16(to + 12, part);
    Store16(to + 14, Call(ctx, base, scenario_get_bsp_at, place));
    return True(Call(ctx, base, ai_surface_reached_get, cover + 12, Load32(cover + 52), to, sectorTo)) ? 1 : 0;
})

// Looks for an object near an actor behind which it can take cover, and notes the places at its corners that are turned away from
// the enemy.
//   In:  r3 handle: the actor
//        r4 place: the search for a place: {.., +1816 (byte) it knows a place of the enemy, +1824 that, .., +1984 (byte) it has a direction,
//          +1988 that, .., +2272 room for 32 corners, 112 bytes each, .., +5856 their sides}
//        r5 wantsCorners: 1 for objects whose corners are marked
//        r6 wantsOthers: 1 for all others
//   Out: r3 = 1 if it uses an object with corners
// (name unconfirmed)
H3_REPLACE_INT(8255A690, actor_find_moving_cover, {
    constexpr uint32_t kTypes = 0x14CB, kHasCorners = 1 << 5, kMostCorners = 32, kCornerSize = 112;
    constexpr int32_t kMostObjects = 20;
    constexpr uint32_t kFour = 0x8202A1A4, kMinusOne = 0x82032938;
    const uint32_t handle = ctx.r3.u32, place = ctx.r4.u32, wantsCorners = ctx.r5.u32, wantsOthers = ctx.r6.u32;
    const uint32_t corners = place + 2272, sides = place + 5856;
    Store32(ctx.r1.u32 + 28, place);  // as the original does
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t sector = frame.Address(4), at = frame.Address(16), to = frame.Address(32), objects = frame.Address(48);
    const uint32_t unit = Load32(Actor(ctx, handle) + 20);
    bool isFound = false, usesCorners = false;
    // From now on the actor belongs to this cover
    const auto Use = [&](uint32_t object, uint32_t cover) {
        Call(ctx, base, actor_set_conversation_target, handle, object);
        Call(ctx, base, actor_use_moving_cover, handle, cover);
        isFound = true;
    };

    // The nearest object of those that can be used
    const auto FindNearest = [&](bool& hasCorners) {
        uint32_t nearest = kNone;
        if (unit == kNone)
            return nearest;
        const uint32_t own = Data(ctx, unit);
        Store32(sector, Load32(own + 28));
        Call(ctx, base, object_get_origin, unit, at);
        ctx.f1.f64 = Real(kFour);
        const int32_t count = int16_t(Call(ctx, base, objects_find_near, 1u, kTypes, sector, at, ctx.r7.u32, objects, kMostObjects));
        double least = Real(kLargest);
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t object = Load32(objects + uint32_t(i) * 4);
            // Not its own body
            if (object == Load32(Actor(ctx, handle) + 20))
                continue;
            const uint32_t data = Data(ctx, object), properties = CoverProperties(data);
            // It must be made for this, near, and not fast
            if (properties == 0 || object == kNone || !True(Call(ctx, base, actor_is_beside_slow_object, handle, object, 0u)))
                continue;
            const bool isWithCorners = (Load32(properties) & kHasCorners) != 0;
            if (!True(isWithCorners ? wantsCorners : wantsOthers))
                continue;
            const double x = Single(Real(data + 32) - Real(own + 32)), y = Single(Real(data + 36) - Real(own + 36));
            const double z = Single(Real(data + 40) - Real(own + 40));
            if (const double distance = Single(y * y + Single(z * z + Single(x * x))); distance < least)
            {
                least = distance;
                nearest = object;
                hasCorners = isWithCorners;
            }
        }
        return nearest;
    };

    // Is this corner turned away from the enemy, and does the object stand upright there?
    const auto IsSafe = [&](uint32_t corner) {
        double x = 0, y = 0, z = 0;
        if (Load8(place + 1816) != 0)
        {
            x = Single(Real(place + 1824) - Real(corner + 96));
            y = Single(Real(place + 1828) - Real(corner + 100));
            z = Single(Real(place + 1832) - Real(corner + 104));
        }
        else if (Load8(place + 1984) != 0)
        {
            x = Real(place + 1988);
            y = Real(place + 1992);
            z = Real(place + 1996);
        }
        else
        {
            x = Single(Real(corner + 84) * Real(kMinusOne));
            y = Single(Real(corner + 88) * Real(kMinusOne));
            z = Single(Real(corner + 92) * Real(kMinusOne));
        }
        // The wall has to stand upright, also when the object lies on its side
        const double flat = Single(Real(corner + 64) + Real(corner + 60));
        if (!(Single(flat * Real(kZero) + Real(corner + 68)) > Real(kMostOf95)))
            return false;
        const double part = Single(Real(corner + 92) * z + Single(Real(corner + 88) * y));
        return Single(Real(corner + 84) * x + part) < Real(kZero);
    };
    const auto NoteCorners = [&](uint32_t object) {
        const int32_t count = int16_t(Call(ctx, base, object_get_cover_markers, object, corners, sides));
        uint32_t cover = kNone;
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t corner = corners + uint32_t(i) * kCornerSize, side = sides + uint32_t(i) * 2;
            if (!IsSafe(corner))
                continue;
            if (cover == kNone)
            {
                cover = Call(ctx, base, table_408_find, object, 1u);
                if (cover == kNone && CoverProperties(Data(ctx, object)) != 0)
                {
                    cover = Call(ctx, base, moving_cover_new, object, 1u);
                    if (cover != kNone)
                        Store16(Cover(ctx, cover) + 8, kMostCorners);
                }
                if (cover == kNone)
                    return;
                Use(object, cover);
                usesCorners = true;
            }
            if ((Load32(Cover(ctx, cover) + 64 + uint32_t(i >> 5) * 4) & 1u << (i & 31)) != 0)
                continue;  // it knows that one
            Store32(sector, kNone);
            if (True(Call(ctx, base, moving_cover_place_at_corner, handle, cover, uint32_t(i), uint32_t(Load16(side)), corner, 0u, to,
                sector)) && True(Call(ctx, base, pathfinding_sector_reference_valid, sector))) Call(ctx, base, moving_cover_add_place,
                cover, uint32_t(i), uint32_t(Load16(side)), to, Load32(sector), corner + 84);
        }
    };

    bool hasCorners = false;
    if (const uint32_t object = FindNearest(hasCorners); object != kNone)
    {
        // With marks each corner is a place. Without them, the places lie around the object
        if (hasCorners)
            NoteCorners(object);
        else
        {
            uint32_t cover = Call(ctx, base, table_408_find, object, 0u);
            if (cover == kNone)
                cover = Call(ctx, base, moving_cover_make, object);
            if (cover != kNone)
                Use(object, cover);
        }
    }
    if (!isFound)
        Call(ctx, base, actor_set_conversation_target, handle, kNone);
    return usesCorners ? 1 : 0;
})
