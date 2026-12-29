// One barrel of a weapon fires, or tries to.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/weapon_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(8209B150, transition_function_evaluate);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(821302F0, weapon_owner_play_animation);
H3_GAME_FUNCTION(8220C4A0, rules_player_set_state);
H3_GAME_FUNCTION(82215568, player_turn_view);
H3_GAME_FUNCTION(82216E40, player_control_apply);
H3_GAME_FUNCTION(82233F30, effect_start_on_object_until_it_goes);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(8232CFE0, object_feel_damage_effect);
H3_GAME_FUNCTION(8232DBB8, unit_fade_reduce);
H3_GAME_FUNCTION(8234AC10, weapon_wait_for_host_numbers);
H3_GAME_FUNCTION(8234B940, weapon_add_age);
H3_GAME_FUNCTION(8234BA40, object_get_model_source);
H3_GAME_FUNCTION(8234BB00, unit_get_controlling_unit);
H3_GAME_FUNCTION(8234E188, weapon_play_effect_or_sound);
H3_GAME_FUNCTION(8234E9D8, weapon_blow_up);
H3_GAME_FUNCTION(82350348, weapon_barrel_open_slide);
H3_GAME_FUNCTION(823503E8, weapon_set_state);
H3_GAME_FUNCTION(82350678, weapon_set_magazine_state);
H3_GAME_FUNCTION(82351268, weapon_get_age);
H3_GAME_FUNCTION(823512D0, weapon_battery_is_empty);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(823AA930, unit_mark_parent_weapon_slot);
H3_GAME_FUNCTION(823AC000, weapon_tell_empty_click);
H3_GAME_FUNCTION(82491C10, message_choose);
H3_GAME_FUNCTION(824FA238, object_tell_of_damage);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace weapon_kinds = h3::native::weapon_kinds;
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
    using h3::native::Four;

    namespace actions = h3::native::actions;

    constexpr uint32_t kUnits = 4099;  // types of objects: those that can hold weapons

    uint32_t GameMode(PPCContext& ctx) { return Load32(TlsSlot(ctx, kGame) + 16); }  // 1 the campaign, 2 multiplayer
    bool IsOfTypes(PPCContext& ctx, uint32_t object, uint32_t types) { return (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & types) != 0; }

    struct FiringBarrel
    {
        // The state of a barrel: {(byte) for how many ticks it has not fired, .., +4 bits, +6 shots of this burst, +8 which of its effects had
        // their turn, +10 the effect that has it now, +12 for how many shots still, .., +16 how fast it fires, .., +24 how much it kicks, .., +32 how
        // far it has turned, +36 shots that it owes, .., +44 extra shots, +46 (byte) counts the shots, +48 the effect that runs}
        enum { kIsBroken = 4, kIsHeld = 64, kHasEffect = 128, kHasFired = 2 };  // its bits
        // The bits of its definition
        enum : uint32_t
        {
            kEffectsByChance = 1 << 1, kFiresWithTooFew = 1 << 2, kEffectForEachShot = 1 << 12, kNeedsNoBattery = 1 << 14, kOnceForBurst = 1 << 15,
        };
        enum : uint32_t { kHasBattery = 1 << 11, kNotWhileBoosting = 1 << 19, kKeepsBattery = 1 << 26 };  // bits of the weapon's definition (+428)
        static constexpr uint32_t kRoundsCount = 2;  // a bit of the weapon: its rounds aren't endless

        // Which of the effects comes, and its strengths
        enum { kShot = 0, kMisfire = 1, kNothingLeft = 2, kLaterShot = 3 };
        struct Effects
        {
            uint32_t effect = kNone, holderFeels = kNone, ridersFeel = kNone;  // the last two are damage
            double strength = 0, heat = 0;
        };

        PPCContext& ctx;
        uint8_t* base;
        uint32_t weapon, barrel, isForced, room;  // room: 24 bytes
        uint32_t index, data, definition, state, kind, holder;  // kind: the barrel's definition
        bool isFirstShot;
        uint32_t needed;  // rounds
        uint32_t extraShots = 0;
        bool isMisfire = false;

        FiringBarrel(PPCContext& ctx, uint8_t* base, uint32_t weapon, uint32_t barrel, uint32_t isForced, uint32_t room)
            : ctx(ctx), base(base), weapon(weapon), barrel(barrel), isForced(isForced), room(room), index(Signed16(barrel)), data(Data(ctx, weapon)),
              definition(TagData(Load32(data))), state(data + 436 + index * 52), kind(Load32(definition + 1120) + index * 308),
              holder(Load8(data + 353) != 0 ? Load32(data + 364) : kNone), isFirstShot(Load16(state + 6) == 0),
              needed(SignedShort(kind + 42))
        {
        }

        uint32_t Seed() const { return TlsSlot(ctx, kRandomSeed); }
        bool IsKind(uint32_t bit) const { return (Load32(kind) & bit) != 0; }

        // ---- before it ----

        // Its battery would be needed, but it is used up
        bool LacksBattery()
        {
            return (Load32(definition + 428) & kHasBattery) != 0 && !IsKind(kNeedsNoBattery)
                && True(Call(ctx, base, weapon_battery_is_empty, weapon));
        }

        // May it fire? Then the rounds are taken out of the magazine
        bool TakeRounds()
        {
            // If it fires more often than there are ticks, it owes some shots
            if (!(Real(state + 36) < Real(kOne)))
            {
                ctx.f1.f64 = Real(state + 36);
                Call(ctx, base, game_floor);
                extraShots = uint32_t(ppc::Fctiwz(Single(ctx.f1.f64)));
                needed *= extraShots + 1;
            }
            const uint32_t magazine = Load16(kind + 40);
            if (magazine == 0xFFFF)
                return !LacksBattery() || isForced;

            // A magazine: {.., +10 rounds in it, .., +22 when it fills itself again}
            const uint32_t rounds = data + 564 + Signed16(magazine) * 24 + 10;
            const int32_t present = Short(rounds);
            if (present < int32_t(needed))
            {
                // Not enough for the extra shots
                const uint32_t forOne = SignedShort(kind + 42);
                if (present >= int32_t(forOne) && !isForced)
                {
                    extraShots = 0;
                    needed = forOne;
                }
                if (present < int32_t(needed) && !IsKind(kFiresWithTooFew) && !isForced)
                    return false;
            }
            if (LacksBattery() && !isForced)
                return false;
            if (present < int32_t(SignedShort(kind + 44)) && !isForced)
                return false;
            // Some vehicles can't fire while they are at their fastest
            if ((Load32(definition + 428) & kNotWhileBoosting) != 0 && holder != kNone && IsOfTypes(ctx, holder, 2))
            {
                Call(ctx, base, unit_get_boost, holder);
                if (ctx.f1.f64 > Real(kZero))
                    return false;
            }
            if ((Load16(state + 4) & kIsBroken) != 0)
                return false;

            if (int32_t(needed) > 0 && (Load8(data + 352) & kRoundsCount) != 0)
            {
                Store16(rounds, uint32_t(present) - needed);
                Call(ctx, base, weapon_wait_for_host_numbers, weapon);
            }
            constexpr uint32_t kIsChambered = 2, kChambering = 5;
            if (Short(rounds) <= 0)
                Store16(rounds, 0);
            else if ((Load32(Load32(definition + 1096) + Signed16(magazine) * 128) & kIsChambered) != 0)
                Call(ctx, base, weapon_set_magazine_state, weapon, uint32_t(Load16(kind + 40)), kChambering);
            // A shotgun is loaded one shot after the other: a pause of one second
            if (Load16(definition + 1030) == weapon_kinds::kShotgun)
            {
                const double ticks = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
                Store16(rounds + 12, uint32_t(ppc::Fctiwz(Single(ticks + Real(kHalf)))));
            }
            return true;
        }

        // ---- which effect it has ----

        // A barrel can have several, for some shots each. The next one that had no turn yet comes, by turns or by chance
        void ChooseNextEffects()
        {
            const uint32_t before = Load16(state + 10);
            uint32_t next = SignedShort(state + 10);
            if (IsKind(kEffectsByChance))
            {
                const int32_t random = int32_t(NextRandom(Seed()) >> 16);
                next = Signed16(uint32_t(random % int32_t(Load32(kind + 296))));
            }
            do
            {
                // Everyone had a turn
                if (Load16(state + 8) == ShiftBit(Load32(kind + 296)) - 1)
                    Store16(state + 8, 0);
                const uint32_t hadTurn = Load16(state + 8);
                do
                {
                    next = Signed16(next + 1);
                    if (int32_t(next) >= int32_t(Load32(kind + 296)))
                        next = 0;
                } while ((ShiftBit(next) & hadTurn) != 0);
                Store16(state + 10, next);
                Store16(state + 8, ShiftBit(next) | hadTurn);
                // {For so many shots at least, +2 at most, ..}
                const uint32_t effects = Load32(kind + 300) + next * 196, fewest = Load16(effects), most = Load16(effects + 2);
                uint32_t shots = fewest;
                if (Signed16(fewest) != Signed16(most))
                    shots += NextRandomBelow(Seed(), Short(effects + 2) - Short(effects));
                Store16(state + 12, shots);
            } while (Short(state + 12) <= 0 && next != Signed16(before));
        }

        // The more the battery is used up, the more often a shot fails
        bool Fails()
        {
            const double failsFrom = Real(definition + 952);
            if (!(failsFrom > Real(kZero) && failsFrom < Real(kOne)))
                return false;
            Call(ctx, base, weapon_get_age, weapon);
            const double age = ctx.f1.f64;
            if (!(age > failsFrom) || IsKind(kNeedsNoBattery))
                return false;
            const double chance = Single(Single(Single(age - failsFrom) * Real(definition + 956)) / Single(Real(kOne) - failsFrom));
            return NextRandomUnit(Seed()) < chance;
        }

        Effects ChooseEffects(bool isFiring)
        {
            Effects chosen;
            if (int32_t(Load32(kind + 296)) <= 0)
                return chosen;
            if (Short(state + 12) <= 0)
                ChooseNextEffects();
            Store16(state + 12, Load16(state + 12) - 1);
            const uint32_t effects = Load32(kind + 300) + SignedShort(state + 10) * 196;
            isMisfire = Fails();

            uint32_t which = kShot;
            if (!isFiring)
            {
                which = kNothingLeft;
                Store16(state + 4, Load16(state + 4) | kIsHeld);
                chosen.strength = Real(kOne);
                if (Load16(kind + 52) != 1)
                    Call(ctx, base, weapon_tell_empty_click, weapon);
            }
            else
            {
                chosen.strength = Real(state + 16);
                if (isMisfire)
                    which = kMisfire;
                else
                {
                    const double hottest = Real(definition + 488);
                    if (hottest != Real(kZero))
                        chosen.heat = Single(Real(data + 396) / hottest);
                    if (!isFirstShot && Load32(effects + 16 + kLaterShot * 16) != kNone)
                        which = kLaterShot;
                }
            }
            // Four of each
            chosen.effect = Load32(effects + 16 + which * 16);
            chosen.holderFeels = Load32(effects + 80 + which * 16);
            chosen.ridersFeel = Load32(effects + 144 + which * 16);
            return chosen;
        }

        // ---- the shot ----

        // The players' states change when they shoot
        void TellRules()
        {
            const uint32_t unit = Call(ctx, base, unit_get_controlling_unit, weapon);
            if (unit == kNone)
                return;
            const uint32_t unitData = Data(ctx, unit);
            if (Load32(unitData + 380) == kNone)
                return;
            enum { kCampaign = 1, kMultiplayer = 2 };
            if (GameMode(ctx) == kMultiplayer)
            {
                Call(ctx, base, rules_player_set_state, Load32(unitData + 380), 1u);
                return;
            }
            if (!True(Call(ctx, base, game_has_several_coop_players)))
                return;
            const uint32_t player = Load32(unitData + 380);
            if (GameMode(ctx) != kCampaign || !True(Call(ctx, base, game_has_several_coop_players)))
                return;
            // {the player's record, +4 all of them, +8 which player, +12 where it is}
            const uint32_t cursor = room;
            Store32(cursor + 12, kNone);
            Store32(cursor + 8, kNone);
            Store32(cursor + 4, TlsSlot(ctx, kPlayers));
            uint32_t message = 336;
            for (uint32_t isThere = Call(ctx, base, players_iterator_next_active, cursor); True(isThere); isThere = Call(ctx, base,
                players_iterator_next_active, cursor))
            {
                if (Load32(cursor + 8) == player)
                    Call(ctx, base, message_choose, TlsSlot(ctx, tls::kChudGlobalData) + message, 1u);
                message += 24;
            }
        }

        void AddHeat()
        {
            const double heat = Single(Real(kind + 228) + Real(data + 396));
            StoreFloat(data + 396, heat);
            if ((Load8(data + 352) & kRoundsCount) == 0 && heat > Real(definition + 488))
                StoreFloat(data + 396, Real(definition + 488));
            else if (heat > Real(kOne))
                StoreFloat(data + 396, Real(kOne));
        }

        void UseBattery()
        {
            if ((Load32(definition + 428) & kKeepsBattery) != 0)
                return;
            // Multiplayer may have a number of its own
            double part = Real(kind + 236);
            if (GameMode(ctx) == 2 || part == Real(kZero))
                part = Real(kind + 232);
            if (!(part > Real(kZero)))
                return;
            if (IsKind(kOnceForBurst))
                part = isFirstShot ? Single(Single(double(Short(kind + 28))) * part) : Real(kZero);
            ctx.f1.f64 = part;
            Call(ctx, base, weapon_add_age, weapon);
        }

        void MakeNoise()
        {
            Store16(state + 4, Load16(state + 4) | kHasFired);
            Store16(data + 372, Load16(data + 372) | 1);
            const uint32_t noise = SignedShort(kind + 54);
            if (holder != kNone && IsOfTypes(ctx, holder, kUnits))
                Call(ctx, base, object_tell_of_damage, holder, 1u, noise);
            // When was the last loud one?
            if (noise == 2)
                Store32(TlsSlot(ctx, tls::kObjectGlobals) + 20, Load32(TlsSlot(ctx, kGameTime) + 12));
        }

        void Feel(uint32_t object, uint32_t damage)
        {
            ctx.f1.f64 = Real(kOne);
            Call(ctx, base, object_feel_damage_effect, object, damage);
        }
        // The holder feels the shot. If it is a vehicle's weapon, the players who ride along do so, too
        void LetFeel(const Effects& effects)
        {
            uint32_t shooter = holder;
            for (uint32_t next = Load32(Data(ctx, shooter) + 668); next != kNone; next = Load32(Data(ctx, shooter) + 668))
                shooter = next;
            Feel(shooter, effects.holderFeels);
            if (effects.ridersFeel == kNone || shooter == kNone)
                return;
            uint32_t vehicle = shooter;
            for (uint32_t next = Load32(Data(ctx, vehicle) + 16); next != kNone; next = Load32(Data(ctx, vehicle) + 16))
                vehicle = next;
            constexpr uint32_t kVehicle = 1;
            if (Load8(ObjectEntry(ctx, vehicle) + 3) != kVehicle)
                return;
            const uint32_t cursor = room;  // {.., +16 who}
            Call(ctx, base, vehicle_passenger_iterator_new, cursor, vehicle);
            while (True(Call(ctx, base, object_passenger_iterator_next, cursor)))
            {
                const uint32_t rider = Load32(cursor + 16);
                if (rider != shooter && Load32(Data(ctx, rider) + 380) != kNone)
                    Feel(rider, effects.ridersFeel);
            }
        }

        // The view of each player who controls the holder goes up
        void KickView()
        {
            const uint32_t player = Load32(Data(ctx, holder) + 380);
            uint32_t user = kNone;
            while (player != kNone)
            {
                user = Call(ctx, base, player_next_user_get, player, user);
                if (user == kNone)
                    break;
                const double least = Real(kind + 244);
                ctx.f1.f64 = Real(state + 32);
                Call(ctx, base, transition_function_evaluate, uint32_t(Load16(kind + 260)));
                ctx.f2.f64 = Single(std::fma(ctx.f1.f64, Single(Real(kind + 248) - least), least));
                ctx.f1.f64 = ctx.f3.f64 = ctx.f4.f64 = Real(kZero);
                Call(ctx, base, player_turn_view, user);
                Call(ctx, base, player_control_apply, user);
            }
        }

        // What the holder did with the weapon until now ends
        void EndReloading()
        {
            for (uint32_t action = actions::kPrimaryWeaponPrimaryReload; action <= actions::kSecondaryWeaponSecondaryReload; action++)
                if (const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, holder, action); slot != 0)
                    Call(ctx, base, motor_slot_interrupt, holder, slot, 1u);
        }

        void Fire(const Effects& effects)
        {
            if (extraShots != 0)
                StoreFloat(state + 36, Single(Real(state + 36) - Single(double(int32_t(extraShots)))));
            Store16(state + 44, extraShots);
            Store8(state + 46, Load8(state + 46) + 1);
            Store16(state + 6, Load16(state + 6) + extraShots + 1);
            Store32(data + 616, Load32(TlsSlot(ctx, kGameTime) + 12));  // when it fired
            if (Load16(definition + 1030) == weapon_kinds::kShotgun && holder != kNone)
                EndReloading();

            const uint32_t isSecond = index != 0 ? 1u : 0u;
            Call(ctx, base, weapon_owner_play_animation, weapon, isSecond + (isMisfire ? 3 : 1));
            Call(ctx, base, weapon_barrel_open_slide, weapon, barrel, 0u);
            if (Real(kind + 224) > Real(kZero))
                StoreFloat(state + 24, Real(kOne));
            TellRules();
            // Who is invisible shows a little
            if (holder != kNone && Load32(Data(ctx, holder) + 380) != kNone)
            {
                ctx.f1.f64 = Real(definition + 1008);
                ctx.f2.f64 = Real(definition + 1012);
                Call(ctx, base, unit_fade_reduce, holder);
            }
            AddHeat();
            UseBattery();
            Call(ctx, base, weapon_set_state, weapon, isSecond + 1, 0u);
            if (!isMisfire)
                MakeNoise();
            if (holder != kNone && effects.holderFeels != kNone)
                LetFeel(effects);
            const uint32_t kindOfWeapon = SignedShort(definition + 1030);
            if ((kindOfWeapon == weapon_kinds::kPlasmaPistol || kindOfWeapon == weapon_kinds::kSpartanLaser) && index == 1)
                Store16(data + 372, Load16(data + 372) | 8);
            if (holder != kNone)
            {
                KickView();
                Call(ctx, base, unit_stop_zoom, holder, 1u);
            }
        }

        // Starts the effect, or lets the one that runs go on
        void Show(const Effects& effects)
        {
            if (IsKind(kOnceForBurst) && (Load16(state + 4) & kHasEffect) != 0)
                return;
            if (IsKind(kEffectForEachShot))
            {
                const uint32_t shot = Load8(state + 46);
                const uint32_t object = Call(ctx, base, object_get_model_source, weapon);
                Store32(ctx.r1.u32 + 84, shot);  // an argument on the stack
                ctx.f1.f64 = effects.strength;
                ctx.f2.f64 = effects.heat;
                Call(ctx, base, effect_start_on_object_until_it_goes, effects.effect, 0u, object);
                return;
            }
            ctx.f1.f64 = effects.strength;
            ctx.f2.f64 = effects.heat;
            Store32(state + 48, Call(ctx, base, weapon_play_effect_or_sound, weapon, Load32(state + 48), effects.effect));
        }
    };
}

// One barrel of a weapon fires: takes the rounds, makes the shots, and does all that belongs to it: the effect, the kick, the heat, the
// used battery, the noise and what the holder feels. If it can't fire, there is only the effect for that.
//   In:  r3 weapon: the weapon {.., +352 (byte) bits, +353 (byte) somebody holds it, +364 who, +372 bits, +396 how hot it is, from +436
//          52 bytes for each barrel, from +564 24 bytes for each magazine}
//        r4 barrel: which barrel
//        r5 isForced: (byte) 1: it fires in any case, even without rounds
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8234D410, weapon_barrel_discharge, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336 - 80);
    const uint32_t weapon = ctx.r3.u32, barrel = ctx.r4.u32, isForced = ctx.r5.u8;
    FiringBarrel firing(ctx, base, weapon, barrel, isForced, frame.Address(32));
    Call(ctx, base, object_wake, weapon);

    const bool isFiring = firing.TakeRounds();
    if (isFiring)
        Call(ctx, base, unit_mark_parent_weapon_slot, weapon);
    // Which effect belongs to it depends on whether there were rounds
    const FiringBarrel::Effects effects = firing.ChooseEffects(isFiring);
    if (isFiring)
        firing.Fire(effects);

    // What is too hot can blow up
    if (Real(firing.data + 396) > Real(firing.definition + 492)
        && NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < Real(firing.definition + 496))
        Call(ctx, base, weapon_blow_up, weapon);
    Store8(firing.state, 0);
    firing.Show(effects);
    Store16(firing.state + 4, Load16(firing.state + 4) | FiringBarrel::kHasEffect);
    return ctx.r3.u32;
})
