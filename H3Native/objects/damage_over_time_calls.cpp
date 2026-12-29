// What damage does to an object as time goes on: delayed answers of its parts, dying, and how shield and body heal again.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(820A7940, game_is_not_kind_four);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820CA4E0, team_difficulty_value_get);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);
H3_GAME_FUNCTION(820F5AF0, object_damage_aftermath);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(821D74D8, player_traits_get_shield_multiplier);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(82265E08, player_traits_get_shield_regeneration);
H3_GAME_FUNCTION(8231C2A0, object_choose_versions_again);
H3_GAME_FUNCTION(82336398, object_destroy_or_kill);
H3_GAME_FUNCTION(82336950, object_break_completely);
H3_GAME_FUNCTION(82338E98, decay_counters_step);
H3_GAME_FUNCTION(8233A760, variant_allows_object);
H3_GAME_FUNCTION(8233A980, damage_part_answer);
H3_GAME_FUNCTION(8233CE18, object_break_off_parts);
H3_GAME_FUNCTION(8233D180, object_destroy_at_once);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
}

// Brings everything about an object's health up to date, once in each tick: parts whose answer to damage was delayed (a fuse that burns), objects
// that are marked to die, the shield and the body that heal after a while without new damage, and how strong the glow of the last damage still is.
//   In:  r3 the object. In its data: +4 bits, +16 what it hangs on, +154 kind, +240 and +244 how much body and shield it has at most, +248 and +252
//        how full both are (1 = full), +272 and +274 (shorts) ticks until each begins to heal, +276 bits, +326 and +328 (shorts) size and place of
//        its parts, 8 bytes each: {(short) answers that have been given, one bit each, +2 damage, +3, +4 (short) ticks until the next answer; the
//        highest 4 bits say which, +6 (short) ticks until it heals}
//   Out: r3 = 1 if anything goes on, so that the object must not be put to rest
// (name unconfirmed)
H3_REPLACE_INT(820DD9E0, object_update_damage, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kCampaign = 1, kMultiplayer = 2 };
    enum : uint32_t  // bits of the object
    {
        kKeepsHealing = 0x2,
        kIsDead = 0x4,
        kShieldIsBroken = 0x8,
        kNeverHeals = 0x10,
        kOvercharges = 0x20,  // the shield fills up above its usual limit
        kMustDie1 = 0x40,
        kMustDie2 = 0x80,
        kBodyHeals = 0x200,
        kShieldHeals = 0x400,
        kIsShown = 0x800,
        kMustDie3 = 0x1000,
        kGlowIsFixed = 0x2000,
        kMustBeDestroyed = 0x8000
    };
    constexpr uint32_t kUnitKinds = 0x1003, kActorSize = 2700, kPlayerSize = 880, kTraits = 720, kUp = 0x8203AAE4;
    constexpr uint32_t kPartSize = 8, kPartKindSize = 68, kResultSize = 60, kShieldChanged = 128, kBodyChanged = 64;
    constexpr uint32_t kNinety = 0x82029FC8, kLargestByte = 0x82000A2C, kTwo = 0x820242D8;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 432);
    // from its model's tag: {bits, +56 .., +196 how many parts, +200 those, ..}
    const uint32_t info = Call(ctx, base, object_get_damage_info, object);
    const auto IsUnit = [&] { return (objects::ShiftBit(uint32_t(Byte(data + 154))) & kUnitKinds) != 0; };
    const auto Mode = [&] { return Load32(TlsSlot(ctx, kGame) + 16); };
    // In a match over the network, does another console decide what happens? Then this one doesn't count the time itself
    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == h3::native::simulation::kClient; };
    const auto Bits = [&] { return Load32(data + 276); };
    const auto Has = [&](uint32_t bit) { return (Bits() & bit) != 0; };
    const auto SetBits = [&](uint32_t bits) { Store32(data + 276, bits); };
    const auto Changed = [&](uint32_t what) { Call(ctx, base, object_changed, object, what); };
    const double zero = Real(kZero), one = Real(kOne), two = Real(kTwo);

    // With one of the campaign's skulls the shields of players don't heal: the waiting never ends
    if (IsUnit() && Mode() == kCampaign && (Load32(TlsSlot(ctx, kGame) + 340) >> 1 & 1) != 0 && Load32(data + 380) != kNone && Short(data + 272) > 1)
        Store16(data + 272, 10);
    if (info == 0)
        return 0;
    uint32_t isBusy = 0;

    // Parts that answer to their damage after some time, for example with an explosion
    const int32_t partCount = Short(data + 326) >> 3;
    if (int32_t(Load32(info + 196)) > 0 && !IsClient())
    {
        const uint32_t parts = data + uint32_t(Short(data + 328)), result = frame.Address(176);
        for (uint32_t i = 0; int32_t(i) < partCount; ++i)
        {
            constexpr uint32_t kTicks = 0xFFF;
            const uint32_t part = parts + i * kPartSize, waits = Load16(part + 4);
            if ((waits & kTicks) == 0)
                continue;
            isBusy = 1;
            Store16(part + 4, waits - 1);
            if (((waits - 1) & kTicks) != 0)
                continue;

            // The time is over. Who has done it? A part of another object (a door of a car) asks that one if it doesn't know
            const uint32_t doer = frame.Address(32);
            const uint32_t itsData = Data(ctx, object);
            Copy(doer, itsData + 192, 12);
            if (Load32(itsData + 196) == kNone && (Load32(data + 4) >> 26 & 1) != 0 && Load32(data + 16) != kNone)
                Copy(doer, Data(ctx, Load32(data + 16)) + 192, 12);
            const uint32_t answer = Load16(part + 4) >> 12;
            if (!True(Call(ctx, base, variant_allows_object, info, object, 0u, i, answer)))
                continue;
            const uint32_t kind = Load8(part + 3);
            for (uint32_t at = 0; at < kResultSize; at += 4)
                Store32(result + at, 0);
            Store16(part, 1u << answer | Load16(part));
            Call(ctx, base, damage_part_answer, info, object, doer, kind, i, answer, result);

            // What is left to do for the caller: parts that come off, telling others, and the end of the whole object
            enum : uint32_t { kIsTold = 0x1, kEnds = 0x4 };
            const uint32_t goneParts = Load16(result + 44), brokenParts = Load16(result + 46);
            if (goneParts != 0 || brokenParts != 0)
                Call(ctx, base, object_break_off_parts, object, goneParts, brokenParts);
            const uint32_t settings = Load32(result + 48);
            if (True(Call(ctx, base, game_is_not_kind_four)) && (settings & kIsTold) != 0 && IsUnit())
            {
                // {kind, +4 bits, +8 tag, +12 player, +16 unit, +20 team, +24 direction, .., +56 .., +64 how much, ..}
                const uint32_t news = frame.Address(48);
                constexpr uint32_t kNewsSize = 84;
                for (uint32_t at = 0; at < kNewsSize; at += 4)
                    Store32(news + at, 0);
                Store32(news + 4, (settings & kEnds) != 0 ? 0x201 : 0x1);
                StoreFloat(news + 64, one);
                Store32(news + 56, kNone);
                Store8(news, kind);
                Store32(news + 8, Load32(Load32(Load32(kGameGlobalsTag) + 372) + 20));
                Copy(news + 12, doer, 12);
                Copy(news + 24, kUp, 12);
                Call(ctx, base, object_damage_aftermath, object, news);
            }
            if ((Load32(result + 48) & kEnds) != 0)
                Call(ctx, base, object_break_completely, object, Load32(doer), Load32(doer + 4), kind, 0u);
        }
    }

    // AI characters have their own numbers for healing
    uint32_t vitality = 0;
    if (IsUnit() && Load32(data + 364) != kNone)
        vitality = Call(ctx, base, character_get_vitality_properties,
            Load32(TlsElement(ctx, kActors, Load32(data + 364), kActorSize) + 92));

    // Objects that were marked to be destroyed
    if (Has(kMustBeDestroyed))
    {
        const uint32_t doer = frame.Address(136), result = frame.Address(176);
        Call(ctx, base, unit_get_damage_owner, object, doer);
        for (uint32_t at = 0; at < kResultSize; at += 4)
            Store32(result + at, 0);
        Call(ctx, base, object_destroy_or_kill, object, 0u, doer, result, 1u, 0u);
        SetBits(Bits() & ~kMustBeDestroyed);
    }
    if (Has(kMustDie1 | kMustDie2 | kMustDie3))
    {
        if (!IsClient())
        {
            const uint32_t bits = Bits(), doer = frame.Address(16);
            Copy(doer, Data(ctx, object) + 192, 12);
            if (Mode() == kCampaign && Load32(doer) == kNone && IsUnit())
            {
                // Nobody is known: takes the player among the last four that hurt it who did so last, in the last 1024 ticks
                constexpr uint32_t kLastHits = 924, kLastHitSize = 16;  // {tick, .., +12 player}
                uint32_t player = kNone, newest = 1024;
                for (uint32_t i = 0; i < 4; ++i)
                {
                    const uint32_t hit = data + kLastHits + i * kLastHitSize;
                    if (Load32(hit + 12) == kNone)
                        continue;
                    const uint32_t age = Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(hit);
                    if (age < newest)
                    {
                        player = Load32(hit + 12);
                        newest = age;
                    }
                }
                Store32(doer, player);
            }
            Call(ctx, base, object_destroy_at_once, object, (bits & kMustDie2) != 0 ? 1u : 0u, (bits & kMustDie3) != 0 ? 1u : 0u, 0u, doer,
                0u);
        }
        SetBits(Bits() & ~(kMustDie1 | kMustDie2 | kMustDie3));
    }

    // In multiplayer the traits of a player say how large its shield is and how fast it heals
    const uint32_t mode = Mode();
    const bool hasTraits = mode == kMultiplayer && IsUnit() && Load32(data + 380) != kNone;
    const auto Traits = [&] { return TlsElement(ctx, kPlayers, Load32(data + 380), kPlayerSize) + kTraits; };
    double fullShield = one, twoShields = two, shieldSpeed = one;
    if (hasTraits)
    {
        Call(ctx, base, player_traits_get_shield_multiplier, Traits());
        fullShield = ctx.f1.f64;
        twoShields = Single(fullShield * two);
        Call(ctx, base, player_traits_get_shield_regeneration, Traits());
        shieldSpeed = ctx.f1.f64;
    }
    // Enemies have their own speed for each difficulty
    const auto ForDifficulty = [&](double amount) {
        if (!IsUnit())
            return amount;
        constexpr uint32_t kHealing = 3;
        Call(ctx, base, team_difficulty_value_get, kHealing, Load32(data + 376));
        return Single(ctx.f1.f64 * amount);
    };
    const auto TickLength = [&] { return Real(TlsSlot(ctx, kGameTime) + 8); };
    const auto TicksPerSecond = [&] { return double(float(Short(TlsSlot(ctx, kGameTime) + 4))); };
    const uint32_t shieldAt = data + 252, bodyAt = data + 248;

    const auto UpdateShield = [&] {
        const uint32_t bits = Bits();
        if ((bits & (kIsDead | kNeverHeals)) != 0 || !(Real(data + 244) > zero))
            return;
        bool drains = false;  // some traits let the shield go down by itself
        if (hasTraits)
        {
            Call(ctx, base, player_traits_get_shield_regeneration, Traits());
            drains = ctx.f1.f64 < zero;
        }
        if ((bits & kOvercharges) != 0)
        {
            // Fills up to more than full in about two seconds
            const double limit = Single(twoShields + one);
            const double shield = Single(Single(twoShields / Single(TicksPerSecond() * two)) + Real(shieldAt));
            StoreFloat(shieldAt, shield);
            if (shield < limit)
            {
                isBusy = 1;
                SetBits(Bits() | kShieldHeals);
                return;
            }
            StoreFloat(shieldAt, limit);
            SetBits(Bits() & ~(kOvercharges | kShieldHeals));
            return;
        }
        const double shield = Real(shieldAt);
        if (shield > fullShield && mode == kMultiplayer)
        {
            // What is above full goes away again, slowly
            const double above = Single(shield - one);
            SetBits(Bits() & ~kShieldHeals);
            const double step = Single(twoShields / Single(TicksPerSecond() * Real(kNinety)));
            StoreFloat(shieldAt, step > above ? fullShield : Single(shield - step));
            Changed(kShieldChanged);
            isBusy = 1;
            return;
        }
        if ((bits & kShieldHeals) == 0 && !(shield < fullShield) && !drains)
        {
            SetBits(Bits() & ~kShieldHeals);
            return;
        }

        // It waits some ticks after each hit
        if (const int32_t wait = Short(data + 272); wait != 0)
        {
            constexpr int32_t kForever = 32767;
            if (!IsClient() && wait != kForever)
            {
                isBusy = 1;
                Store16(data + 272, uint32_t(wait - 1));
            }
            SetBits(Bits() & ~kShieldHeals);
            Changed(kShieldChanged);
            return;
        }
        const double speed = Real(vitality != 0 ? vitality + 108 : info + 224);
        const double amount = ForDifficulty(Single(Single(speed * shieldSpeed) * TickLength()));
        if (amount > zero)
        {
            // It begins to heal: the shield can be seen again, and an effect (with its sound) starts
            const uint32_t itsBits = Data(ctx, object) + 276;
            if ((Load32(itsBits) & kShieldIsBroken) != 0)
            {
                Store32(itsBits, Load32(itsBits) & ~kShieldIsBroken);
                Call(ctx, base, object_choose_versions_again, object, kNone, 2u, 0u, 1u);
            }
            constexpr uint32_t kOnlyFromZero = 0x2000;
            if (!Has(kShieldHeals) && (Real(shieldAt) == zero || (Load32(info) & kOnlyFromZero) == 0))
            {
                const uint32_t color = frame.Address(152);
                Call(ctx, base, unit_get_damage_owner, object, color);
                Store32(frame.Address(4), 1);
                ctx.f1.f64 = zero;
                ctx.f2.f64 = zero;
                Call(ctx, base, effect_start_at_object, Load32(info + 192), color, 0u, object);
            }
        }
        const double healed = Single(Real(shieldAt) + amount);
        StoreFloat(shieldAt, healed);
        bool heals = false, goesOn = false;
        if (!(healed < fullShield))
        {
            if (IsClient())
            {
                isBusy = 1;
                heals = Has(kIsShown);
            }
            StoreFloat(shieldAt, fullShield);
        }
        else if (amount > zero)
            isBusy = heals = goesOn = true;
        else if (healed < zero)
            StoreFloat(shieldAt, zero);
        else
            isBusy = 1;
        // While it still fills up, the bit that says so stays as it is
        SetBits((heals ? Bits() | kShieldHeals : Bits() & ~kShieldHeals) & (goesOn ? ~0u : ~kKeepsHealing));
        Changed(kShieldChanged);
    };
    UpdateShield();

    const auto UpdateBody = [&] {
        constexpr uint32_t kHealsWhenDead = 0x1000;
        if (!(Real(data + 240) > zero) || (Has(kIsDead) && (Load32(info) & kHealsWhenDead) == 0))
            return;
        const double speed = Real(vitality != 0 ? vitality + 104 : info + 228), limit = Real(vitality != 0 ? vitality + 20 : info + 56);
        if (!(Real(bodyAt) < limit) || !(speed > zero))
            return;
        if (const int32_t wait = Short(data + 274); wait != 0)
        {
            if (!IsClient())
            {
                Store16(data + 274, uint32_t(wait - 1));
                isBusy = 1;
            }
        }
        else
        {
            const double amount = ForDifficulty(Single(TickLength() * speed));
            const double healed = Single(Real(bodyAt) + amount);
            const bool isHealed = healed > limit;
            StoreFloat(bodyAt, isHealed ? limit : healed);
            SetBits(isHealed ? Bits() & ~kBodyHeals : Bits() | kBodyHeals);
            if (!isHealed)
                isBusy = 1;
        }
        Changed(kBodyChanged);
    };
    UpdateBody();

    // Single parts heal, too, if their definition says so
    if (Real(data + 240) > zero && !Has(kIsDead))
    {
        const int32_t count = Short(data + 326) >> 3;
        const uint32_t parts = data + uint32_t(Short(data + 328));
        for (uint32_t i = 0; int32_t(i) < count; ++i)
        {
            const uint32_t part = parts + i * kPartSize;
            const int32_t damage = Load8(part + 2);
            if (damage == 0)
                continue;
            if (Short(part + 6) != 0 || int32_t(Load32(info + 196)) <= int32_t(i))
            {
                Store16(part + 6, Load16(part + 6) - 1);
                isBusy = 1;
                continue;
            }
            const double speed = Real(Load32(info + 200) + i * kPartKindSize + 56);
            if (!(speed > zero))
                continue;
            const int32_t healed = objects::TruncateToInt32(Single(Single(TickLength() * speed) * Real(kLargestByte) + Real(kHalf)));
            if (damage > healed)
                isBusy = 1;
            Store8(part + 2, damage > healed ? uint32_t(damage - healed) : 0);
        }
    }

    // The glow of the last damage, for body and shield. It becomes weaker, unless it has been fixed for some ticks
    const auto UpdateGlow = [&](bool isOver, uint32_t level, uint32_t change, uint32_t ticks) {
        return Call(ctx, base, decay_counters_step, vitality, isOver ? 1u : 0u, data + level, data + change, data + ticks) & 0xFF;
    };
    isBusy |= UpdateGlow(Has(kIsDead), 260, 268, 281);
    if (Has(kGlowIsFixed))
    {
        if (const int32_t ticks = int8_t(Load8(data + 280)); ticks > 0)
        {
            StoreFloat(data + 256, Single(Real(data + 264) + Real(data + 256)));
            Store8(data + 280, uint32_t(ticks - 1));
        }
        return 1;
    }
    return isBusy | UpdateGlow(Has(kShieldIsBroken), 256, 264, 280);
})
