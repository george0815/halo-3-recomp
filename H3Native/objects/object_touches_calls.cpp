// What happens when something touches an object: looks at every touch and works out the damage that the blows do.
//
// It calls other functions of the game and changes its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82099EE0, object_get_lightmap_probe);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820DF668, physics_any_body_is_active);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820F1B10, physics_body_get_mass);
H3_GAME_FUNCTION(820F53B0, object_set_vector_192);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82109290, objects_get_blow);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(8222C3C8, breakable_things_break_near);
H3_GAME_FUNCTION(82260BC8, contact_make_damage);
H3_GAME_FUNCTION(82260E70, object_tree_damage);
H3_GAME_FUNCTION(82260F70, object_hit_by_thing);
H3_GAME_FUNCTION(822618F0, object_tree_collide);
H3_GAME_FUNCTION(82261FA0, biped_is_crouched);
H3_GAME_FUNCTION(82262000, object_get_collision_damage_numbers);  // object_get_lighting_reals

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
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

    using namespace h3::native::cseries::vectors;
}

// Looks at everything that touches an object now and works out what the blows do: damage to it, damage to the others, marks and sounds where they
// meet. Also counts for how long it is crushed, and for how long it lies on the ground.
//   In:  r3 object; r4 number of its body in the physics (s16)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82108628, object_update_touches, {
    constexpr uint32_t kPauseTick = 0x8274B958, kUsualKind = 0x827832DC, kIsReplay = 0x828C425B;
    constexpr uint32_t kMarksSize = 16392, kBodySize = 144, kPartSize = 72, kContactSize = 68;
    constexpr uint32_t kSmall = 0x8203AA78, kTwo = 0x820242D8, kTenth = 0x82022DBC, kMarkSize = 0x8203385C, kPerShield = 0x82022838;
    constexpr uint32_t kCrushedBelow = 0x82033840, kOnGroundBelow = 0x8203384C, kCrushSeconds = 0x82029C6C;
    constexpr uint32_t kMost = 16, kImpactSize = 164, kBlowSize = 44;
    constexpr uint32_t kGiant = 12;                                                                              // a type of object
    constexpr uint32_t kIsNew = 8, kNoBlows = 32, kLies = 0x800000, kNoDamage = 4;                                  // names unconfirmed
    const uint32_t object = ctx.r3.u32, bodyNumber = ctx.r4.u32 & 0xFFFF;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 3824);
    const auto Body = [&](uint32_t handle) { return Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * kBodySize; };
    const auto BodyOf = [&](uint32_t which) { return Body(Load32(Data(ctx, which) + 160)); };
    const uint32_t body = Body(bodyNumber), data = Data(ctx, object);
    if (!True(Call(ctx, base, physics_any_body_is_active, body)))
        return ctx.r3.u32;
    if (const int32_t pause = int32_t(Load32(kPauseTick)); pause != -1)
    {
        if (const int32_t now = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)); pause >= now - 3 && pause <= now)
            return ctx.r3.u32;
    }
    if ((ShiftBit(uint32_t(int32_t(int8_t(Load8(data + 154))))) & 1) != 0 && Call(ctx, base, object_get_lightmap_probe, object) != kNone)
        return ctx.r3.u32;  // a character that moves with others

    // Goes through all that touches it {+0 all of them?, +4 object, +8 part of the body, +10 number}
    const uint32_t cursor = frame.Address(48);
    const auto Next = [&] {
        Call(ctx, base, object_contact_iterator_next, cursor);
        return True(Call(ctx, base, object_contact_iterator_is_valid, cursor));
    };
    const auto Begin = [&](uint32_t which) {
        Store16(cursor + 8, 0);
        Store32(cursor + 4, which);
        Store8(cursor, 0);
        Store16(cursor + 10, 0xFFFF);
        return Next();
    };
    const uint32_t scratch = frame.Address(88);
    const uint32_t gameState = TlsSlot(ctx, kGame);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    const auto Rate = [&] { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); };
    const auto Ticks = [&](uint32_t seconds) { return int32_t(objects::TruncateToInt32(Single(Rate() * Real(seconds) + half))); };
    bool liesOnGround = false;
    if (Begin(object))
    {
        const uint32_t impacts = frame.Address(976), blows = frame.Address(272);
        for (uint32_t i = 0; i < kMost; ++i)
        {
            Store16(impacts + i * kImpactSize + 128, 0xFFFF);
            Store16(blows + i * kBlowSize + 40, 0xFFFF);
        }
        const auto Speed = [&](uint32_t which) {
            const Vector way = ReadVector(Load32(which + 32) + 40);
            return Single(std::sqrt(Single(way.z * way.z + Single(way.x * way.x + Single(way.y * way.y)))));
        };
        const uint32_t definition = TagData(Load32(data)), velocity = Load32(body + 32) + 40;
        const double speed = Speed(body);
        const auto Mass = [&](uint32_t part) {
            Call(ctx, base, physics_body_get_mass, body, part);
            return ctx.f1.f64;
        };
        double mass = zero;
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(body + 36)); ++i)
            mass = Single(Mass(i) + mass);

        // Marks every object that was looked at, so that each one counts only once
        const uint32_t marks = kObjectSearches + (TlsSlot(ctx, tls::kThreadIndex) - 1) * kMarksSize;
        Store32(marks + 4, Load32(marks + 4) + 1);
        Store8(marks, 1);
        const auto Mark = [&](uint32_t which) { return marks + 8 + (which & 0xFFFF) * 4; };
        const uint32_t hitAt = frame.Address(120), hitWay = frame.Address(152), anyAt = frame.Address(104);
        const uint32_t touchAt = frame.Address(136), touchWay = frame.Address(88), touchStrength = frame.Address(84);
        double hardestFixed = zero, hardestFree = zero, hardest = zero;
        uint32_t hitter = kNone, hitKind = Load16(kUsualKind), impactCount = 0, blowCount = 0;
        bool sawWorld = false, isCrushed = false, hasAny = false;
        for (bool goesOn = Begin(Load32(body + 8)); goesOn; goesOn = Next())
        {
            // The place where they touch {.., +14 kind, +16 the other body, +20 the other object, .., +48 how deep, .., +64 bits, +65 and +66 parts}
            const uint32_t contact = Load32(Load32(BodyOf(Load32(cursor + 4)) + 32) + uint32_t(Short(cursor + 8)) * kPartSize) +
                                     uint32_t(Short(cursor + 10)) * kContactSize;
            const uint32_t other = Load32(contact + 20);
            const bool wasSeen = other == kNone ? sawWorld : Load32(Mark(other)) == Load32(marks + 4);
            if (wasSeen && (Load8(contact + 64) & kIsNew) == 0)
                continue;
            if (other != kNone && True(Call(ctx, base, biped_is_crouched, other)))
                continue;
            const uint32_t otherBody = Load32(contact + 16) != kNone ? Body(Load32(contact + 16)) : 0;
            const bool isGiant = other != kNone && (ShiftBit(Load8(ObjectEntry(ctx, other) + 3)) & (1u << kGiant)) != 0;
            if (other == kNone)
                sawWorld = true;
            else
                Store32(Mark(other), Load32(marks + 4));

            // How hard they meet; a light part of a heavy object counts less
            const auto Part = [&](uint32_t at) { return uint32_t(int32_t(int8_t(Load8(contact + at)))); };
            Call(ctx, base, objects_get_blow, body, Part(65), Load32(contact + 20), Part(66), touchStrength, touchAt, touchWay);
            const double strength = Single(Single(Mass(Part(65)) / mass) * Real(touchStrength));

            // Is it something that doesn't give way?
            enum : uint32_t { kMovedByGame = 6, kFixed = 7 };  // how a body moves
            const auto Motion = [&] { return Load8(Load32(Load32(otherBody + 32) + Part(66) * kPartSize + 64) + 168); };
            const bool isFixed = otherBody == 0 || Motion() == kFixed || (!isGiant && Motion() == kMovedByGame);
            if (otherBody == 0)
                liesOnGround = liesOnGround || Real(contact + 48) < Real(kOnGroundBelow);
            else if (Motion() == kMovedByGame)
                isCrushed = isCrushed || Real(contact + 48) < Real(kCrushedBelow);
            if (isFixed && !(hardestFixed > strength))
                hardestFixed = strength;
            const bool canHurt = other == kNone || (Load16(TagData(Load32(Data(ctx, other))) + 2) & kNoBlows) == 0;
            if (!isFixed && canHurt && strength > hardestFree)
            {
                hardestFree = strength;
                hitKind = Load16(contact + 14);
                hitter = other;
                Copy(hitAt, touchAt, 12);
                Copy(hitWay, touchWay, 12);
            }
            if (canHurt && strength > hardest)
            {
                hardest = strength;
                Copy(anyAt, touchAt, 12);
                hasAny = true;
            }

            // Remembers what is to be done when all have been looked at
            if ((Load8(contact + 64) & kIsNew) != 0 && impactCount < kMost)
            {
                if (True(Call(ctx, base, contact_make_damage, Load32(body + 8), Load32(cursor + 8), impacts + impactCount * kImpactSize)))
                    ++impactCount;
            }
            if (!isFixed || (Load16(definition + 2) & kNoBlows) != 0 || other == kNone || strength < Real(kSmall) || blowCount >= kMost)
                continue;
            const uint32_t blow = blows + blowCount++ * kBlowSize;
            Copy(blow, touchAt, 12);
            Store32(blow + 12, other);
            StoreFloat(blow + 16, zero);
            Copy(blow + 20, kZeroVector, 12);
            Store32(blow + 32, object);
            StoreFloat(blow + 36, strength);
            Store16(blow + 40, Load16(contact + 12));
        }
        Store8(marks, 0);

        // For how long it has been crushed
        bool isHurt = false, isGone = false;
        if (isCrushed)
        {
            const int32_t more = int32_t(Load8(data + 159)) + 1, ticks = more < 254 ? more : 254;
            Store8(data + 159, uint32_t(ticks));
            isHurt = ticks == Ticks(kCrushSeconds);
            isGone = ticks == Ticks(kHalf);
        }
        else
            Store8(data + 159, 0);

        // Who hit it is to blame for what it does from now on, if they were faster
        if (hitter != kNone && Load32(Data(ctx, hitter) + 160) != kNone)
        {
            if (const uint32_t otherBody = BodyOf(hitter); Speed(otherBody) > speed)
            {
                Call(ctx, base, unit_get_damage_owner, Load32(otherBody + 8), scratch);
                Call(ctx, base, object_set_vector_192, object, scratch, 0u);
            }
        }

        // The damage of the hardest blow
        const auto Damage = [&](uint32_t of, uint32_t to) { return True(Call(ctx, base, object_get_collision_damage_numbers, of, to)); };
        const uint32_t kindOnStack = frame.Address(6), own = frame.Address(224), others = frame.Address(176);
        const auto CanBeHurt = [&] {
            const uint32_t model = Load32(definition + 64);
            return model != kNone && int32_t(Load32(TagData(model) + 136)) > 0;
        };
        if ((!(hardestFixed < Real(kSmall)) || !(hardestFree < zero)) && (Load32(data + 276) & kNoDamage) == 0 && CanBeHurt())
        {
            const uint32_t self = Load32(body + 8);
            if (hitter == kNone)
            {
                if (hasAny && Damage(self, own))
                {
                    ctx.f1.f64 = speed;
                    ctx.f2.f64 = hardest;
                    ctx.f3.f64 = hardestFree;
                    Call(ctx, base, object_tree_collide, own, anyAt, self, 0u, hitKind, 0u, 0u, kNone);
                }
            }
            else if (Damage(self, own) && Damage(hitter, others))
            {
                Store8(frame.Address(23), hasAny ? 1 : 0);  // the last two values go on the stack
                Store16(kindOnStack, hitKind);
                ctx.f1.f64 = speed;
                ctx.f2.f64 = hardestFree;
                ctx.f3.f64 = hardest;
                Call(ctx, base, object_tree_damage, own, others, hitAt, self, 0u, hitWay, velocity, hitter);
            }
        }

        // Marks and sounds, but not in this state of the game
        constexpr uint32_t kGameStateWithout = 4;
        if (Load8(gameState + 20) != kGameStateWithout)
        {
            for (uint32_t i = 0; i < impactCount; ++i)
            {
                const uint32_t impact = impacts + i * kImpactSize + 32;
                ctx.f1.f64 = Real(kMarkSize);
                Call(ctx, base, breakable_things_break_near, impact, impact + 16);
            }
        }

        // What it does to those that it ran into
        for (uint32_t i = 0; i < blowCount; ++i)
        {
            const uint32_t blow = blows + i * kBlowSize, victim = Load32(blow + 12), from = Load32(blow + 32);
            if (!Damage(victim, others) || !Damage(from, own))
                continue;
            Store16(kindOnStack, Load16(blow + 40));
            ctx.f1.f64 = Real(blow + 16);
            ctx.f2.f64 = Real(blow + 36);
            Call(ctx, base, object_hit_by_thing, others, own, blow, victim, 0u, 0u, blow + 20, from);
        }

        // Crushed for too long: first it is hurt, then it goes away. A new object is safe for a while
        const auto IsSafe = [&] {
            const uint32_t safe = Load8(data + 183);
            return safe != 0 && !(Single(double(safe) * Real(kPerShield)) < one);
        };
        if (isHurt && !IsSafe())
        {
            Call(ctx, base, object_get_center_of_mass, object, anyAt);
            Call(ctx, base, object_get_collision_damage_numbers, object, others);
            const double much = Single(Real(others + 12) * Real(kTwo));
            ctx.f1.f64 = much;
            ctx.f2.f64 = much;
            ctx.f3.f64 = zero;
            Call(ctx, base, object_tree_collide, others, anyAt, object, 0u, uint32_t(Load16(kUsualMaterial)), 0u, 0u, kNone);
        }
        if (isGone && Load8(gameState + 20) != kGameStateWithout && !IsSafe())
            Call(ctx, base, object_delete, object);
    }

    // For how long it has been on the ground, or has not been there: the physics treats it differently then
    if (Load8(kIsReplay) != 0)
        return ctx.r3.u32;
    if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & 1) != 0)
        return object;
    const int32_t before = Short(data + 184);
    if (liesOnGround)
        Store16(data + 184, uint32_t(std::clamp(before + 1, 0, 32766)));
    else
        Store16(data + 184, uint32_t(std::max(before - 1, -32767)));
    const int32_t count = Short(data + 184);
    const uint32_t bits = Load32(data + 172);
    if ((bits & kLies) == 0)
    {
        if (count < Ticks(kTenth))
            return object;
        Store32(data + 172, bits | kLies);
    }
    else
    {
        if (-count < Ticks(kTwo))
            return object;
        Store32(data + 172, bits & ~kLies);
    }
    return Call(ctx, base, object_restart_body, object, 0u);
})
