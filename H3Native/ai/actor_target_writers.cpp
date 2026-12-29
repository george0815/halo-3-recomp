// What an actor makes of its target: does it see it, search for it, or has it lost it? And whose turn it is for work that
// is too much for all actors in each tick.
//
// What an actor knows about somebody is a prop reference (60 bytes). What its whole group knows is a prop (196 bytes). If
// it follows somebody closely there is a larger record, too (256 bytes).
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_questions.h"
#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"

#include <cstdint>

H3_GAME_FUNCTION(820AE198, actor_unit_can_turn);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFAF0, prop_reference_get_visibility_record);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
    using cseries::vectors::ReadVector;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::GuestFrame;

    constexpr uint32_t kPostures = 0x820239E0, kPostureBytes = 20;  // {.., +15 (byte) 1 for those in which somebody can't fight, ..}
    constexpr uint32_t kNear = 0x820242D8, kFar = 0x8202B100;  // 2 and 12

    // The entry of a prop: what the whole group knows about somebody {.., +36 its actor, or NONE, ..}
    uint32_t Prop(const PPCContext& ctx, uint32_t prop)
    {
        return TlsElement(ctx, tls::kProps, prop, 196);
    }

    // Whether the somebody that an actor knows of is an actor that fights with somebody else
    bool IsBusyWithAnother(const PPCContext& ctx, uint32_t actor, uint32_t known)
    {
        const uint32_t enemy = Load32(Prop(ctx, Load32(known + 12)) + 36);
        if (enemy == kNone)
            return false;
        // Whom does that one have as its target?
        const uint32_t itsTarget = Load32(Actor(ctx, enemy) + 1196);
        if (itsTarget == kNone)
            return true;
        const uint32_t prop = Load32(TlsElement(ctx, tls::kPropReferences, itsTarget, 60) + 12);
        return Load32(Prop(ctx, prop) + 36) != actor;
    }
}

// Decides in what state an actor's relation to somebody whom it knows of is, 0 to 13.
//   In:  r3 actor; r4 its posture; r5 what it knows of them {+2 how they stand to each other, +6 a kind, +12 the prop, +20 the record when it
//          follows them closely, or NONE, +28 how it knows of them, +52 how far away they are}
//   Out: r3 = 0 nothing, 1 they are dead, 2 they fight with somebody else, 3 to 6 it searches for them, 7 and 8 it sees them (far and not so
//          far), 9 to 11 the same, and it follows them closely, 12 they are very near, 13 a kind of its own (3 at +6). The same is put into the
//          record {+2}
// (name unconfirmed)
H3_REPLACE_INT(82563C90, prop_reference_state_update, {
    const uint32_t actor = ctx.r3.u32, posture = ctx.r4.u32, known = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t follows = Load32(known + 20), record = follows != kNone ? TlsElement(ctx, tls::kTrackings, follows, 256) + 116 : 0;
    const auto Decide = [&]() -> uint32_t {
        // 0 it knows nothing, 1 and 2 it sees them, more: it only remembers them. Only enemies count (1 and 6)
        const uint32_t how = Signed8(Load8(known + 28)), relation = Load8(known + 2);
        if (how == 0 || (relation != 1 && relation != 6))
            return 0;
        if (Load8(Call(ctx, base, prop_reference_position, known) + 100) != 0)
            return 1;
        if (Load8(known + 6) == 3)
            return 13;

        if (ai::questions::IsSeen(known))
        {
            const bool isHarmless = int32_t(posture) > 0 && Load8(kPostures + posture * kPostureBytes + 15) != 0;
            if (isHarmless && IsBusyWithAnother(ctx, actor, known))
                return 2;
            const double distance = Real(known + 52);
            if (distance < Real(kNear))
                return 12;
            // When it doesn't follow them closely, or hasn't seen them well yet {+52}, only the distance counts
            const uint32_t byDistance = distance < Real(kFar) ? 8 : 7;
            if (record == 0 || int32_t(Signed8(Load8(record + 52))) > 2)
                return byDistance;
            if (Load8(Call(ctx, base, prop_reference_position, known) + 104) == 0)
                return 9;
            return int32_t(Signed8(Load8(record + 52))) > 1 ? 10 : 11;
        }

        // It doesn't see them. Has the search begun (flag 16), or has it been given up (flag 64)?
        if (int32_t(how) < 3)
            return 0;
        if (record == 0 || (Load16(record) & 0x10) != 0)
            return 3;
        if ((Load16(record) & 0x40) != 0)
            return 4;
        // In the first second after it has lost them it still counts as almost seen
        const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals);
        const int32_t ticks = int32_t(Load32(time + 12) - Load32(record + 16));
        // The original leaves the number of ticks on the stack; so do we
        Store64(frame.Address(0), uint64_t(int64_t(ticks)));
        const double seconds = Single(Single(double(ticks)) * Real(time + 8));
        return seconds < Real(kOne) && int16_t(Load16(record + 2)) >= 6 ? 6 : 5;
    };
    const uint32_t state = Decide();
    if (record != 0)
        Store16(record + 2, state);
    return state;
})

// Gives by how much an actor aims beside its target on purpose, for example at the ground in front of it.
//   In:  r3 actor {+1196 its target, +2342 for how many ticks still, +2392 the vector}; r4 where to put the vector
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(8211BA70, actor_target_offset_get, {
    const uint32_t actor = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Actor(ctx, actor), target = Load32(data + 1196);
    // It has to see its target (a state of more than 7, see prop_reference_state_update)
    const uint32_t record = target != kNone ? Call(ctx, base, prop_reference_get_visibility_record, target) : 0;
    if (record == 0 || int16_t(Load16(record + 2)) <= 7)
        return 0u;
    // And it has to be fighting at a distance
    if (Signed16(Call(ctx, base, actor_find_behavior_depth, actor, behaviors::kEngage)) == kNone)
        return 0u;
    if (int16_t(Load16(data + 2342)) <= 0)
        return 0u;
    Copy(out, data + 2392, 12);
    // Is it more than 0 long? By Pythagoras, but without the root
    const auto offset = ReadVector(out);
    return Single(offset.z * offset.z + Single(offset.x * offset.x + Single(offset.y * offset.y))) > Real(kZero) ? 1u : 0u;
})

namespace
{
    // Whether it is an actor's turn. In each tick it is only the turn of one: the one that has waited longest, if that is more than
    // half a second.
    //   waited: where the actor keeps how many ticks it has waited; turn: {+0 how long the longest had waited in the tick before,
    //   +2 the longest in this tick, +4 (byte) somebody had their turn in this tick already}
    bool IsItsTurn(const PPCContext& ctx, uint32_t leftover, uint32_t waited, uint32_t turn)
    {
        const int32_t ticks = int16_t(Load16(waited));
        if (Load8(turn + 4) == 0 && ticks > int16_t(Load16(turn)))
        {
            // The original leaves the number of ticks on the stack; so do we
            Store64(leftover, uint64_t(int64_t(ticks)));
            if (Single(Real(TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * Single(double(ticks))) > Real(kHalf))
            {
                Store16(waited, 0);
                Store8(turn + 4, 1);
                return true;
            }
        }
        // Not yet: note the longest time for the next tick
        if (ticks > int16_t(Load16(turn + 2)))
            Store16(turn + 2, uint32_t(ticks));
        return false;
    }
}

// Decides which actor may do certain costly work in this tick. There are two kinds of such work, and for each only one actor may in a
// tick, and no one more often than every half second.
//   In:  r3 actor {+60 and +61 where to put whether it is its turn, for both kinds, +62 and +64 how many ticks it has waited}
//   Out: r3 = 1 when it can turn at all, else 0. Then it doesn't get the first kind
// (name unconfirmed)
H3_REPLACE_INT(82504330, actor_activity_counters_update, {
    const uint32_t actor = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = Actor(ctx, actor), globals = TlsSlot(ctx, tls::kAiGlobals);
    // One tick more for both kinds. Whoever can't turn now doesn't take part in the first
    Store16(data + 64, Load16(data + 64) + 1);
    Store16(data + 62, Load16(data + 62) + 1);
    const uint32_t canTurn = Call(ctx, base, actor_unit_can_turn, actor);
    Store8(data + 60, True(canTurn) && IsItsTurn(ctx, frame.Address(0), data + 62, globals + 6));
    Store8(data + 61, IsItsTurn(ctx, frame.Address(0), data + 64, globals + 12));
    return canTurn;
})
