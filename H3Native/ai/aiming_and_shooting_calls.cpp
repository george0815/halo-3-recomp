// How AI characters aim and shoot.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/speech_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B01F0, line_of_sight_get);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820BEFB0, actor_get_current_grenade_properties);
H3_GAME_FUNCTION(820BF098, actor_get_engage_properties);
H3_GAME_FUNCTION(820BF180, actor_should_lower_weapon);
H3_GAME_FUNCTION(820BF208, actor_set_weapon_lowered);
H3_GAME_FUNCTION(820BF268, actor_get_shot_start);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(820C04A8, unit_get_muzzle);
H3_GAME_FUNCTION(820C05E8, actor_aim_weapon);
H3_GAME_FUNCTION(820C0C60, unit_weapon_is_up);
H3_GAME_FUNCTION(820C0DD8, actor_get_target_aim_place);
H3_GAME_FUNCTION(820C1510, cluster_is_visible);
H3_GAME_FUNCTION(820C1570, actor_unit_is_busy);
H3_GAME_FUNCTION(820C1688, actor_attends_target);
H3_GAME_FUNCTION(820C1B00, actor_get_firing_pattern);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C88E0, weapon_barrel_get_projectile_travel_time);
H3_GAME_FUNCTION(820C8960, actor_path_is_clear);
H3_GAME_FUNCTION(820CA4E0, team_difficulty_value_get);
H3_GAME_FUNCTION(820CD828, ai_point_distance_squared);
H3_GAME_FUNCTION(8211BB78, actor_target_memory_get);
H3_GAME_FUNCTION(8221A048, game_difficulty_get_real_value);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(8235FB98, giant_is_buckling);
H3_GAME_FUNCTION(824F8A38, actor_line_is_free);
H3_GAME_FUNCTION(8251C120, actor_passes_combat_test);
H3_GAME_FUNCTION(8251C230, actor_may_leave_for_thing);
H3_GAME_FUNCTION(8251C5C8, actor_get_velocity);
H3_GAME_FUNCTION(8251C8A0, actor_plan_burst);
H3_GAME_FUNCTION(8251CF68, actor_pick_reaction_delay);
H3_GAME_FUNCTION(8251D068, actor_pick_search_delay);
H3_GAME_FUNCTION(8251DA98, place_is_free_of_friends);
H3_GAME_FUNCTION(8254F958, actor_is_evading);
H3_GAME_FUNCTION(82564E60, actor_say);
H3_GAME_FUNCTION(825701B8, actor_try_grenade_while_moving);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace speech = h3::native::speech;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    // what each character knows about somebody, 60 bytes each: +12 whom, +16 their body, +28 how it knows of them, +30 how well it sees
    // them, +52 how far away they are
    // everybody that a character can know, 196 bytes each: +8 their object, +43 (byte) they are an enemy, +45 (byte) they are a player

    // Places in the game's memory
    constexpr uint32_t kAlmostNothing = 0x8202490C;  // 0.0001
    constexpr uint32_t kOneAndHalf = 0x82026484;  // 1.5
    constexpr uint32_t kQuarter = 0x82033BC0;  // 0.25: the square of how far a place must have moved to count as another one
    constexpr uint32_t kThird = 0x820340AC;  // 0.33

    // What is kept of an AI character. Those with an s are numbers of 2 bytes, those with a b are bytes
    enum : uint32_t
    {
        kBody = 20, kTeamS = 32, kKind = 92, kClump = 108, kIsWaitingB = 832, kEyes = 844, kRoomB = 880, kVehicle = 904,
        kUsesGunB = 901,         // it shoots with the gun of a vehicle
        kOrderB = 1636,          // its behavior wants it to shoot, at:
        kOrderKind = 1640,       // 0 its target, 1 somebody else, 2 a place
        kOrderTarget = 1644,     // whom, or where
        kAtOnceB = 1639,         // .. without waiting until it is ready
        kBits = 1720,
        kGunIsHotS = 2312,
        kStateS = 2314,          // see below
        kTicksLeftS = 2316,      // .. in this state
        kMayNotYetS = 2318,      // for so many ticks it mustn't shoot
        kNextShotS = 2320,       // ticks until it may pull the trigger again
        kInTheWayS = 2322,       // for how many ticks somebody has been in the way
        kSpecialWaitS = 2324,    // ticks until it thinks about a special shot again
        kSpecialKindS = 2326,
        kAccuracy = 2328,        // it gets better the longer it shoots at the same target
        kBurstTime = 2336,       // when the burst began, or -1
        kBurstsHereS = 2340,     // how many bursts since it has moved
        kTargetKindS = 2342,     // what it aims at: 0 nothing, 1 somebody (known 2344), 2 a place (2344)
        kTarget = 2344,
        kTargetTicks = 2360,     // for how long
        kHiddenS = 2364,         // how much is in the way: 0 nothing, 1 a part, 4 all
        kPlayerTicksS = 2366,    // for how many ticks a player of its own side has been in the way, and when that was
        kPlayerTime = 2368,
        kAim = 2372,             // where it aims {place, +12 on what}
        kDistance = 2388,
        kAimDirection = 2392,
        kShotDistance = 2404,
        kBurstAim = 2408,        // the same when the burst began
        kBurstMiddle = 2424,     // where that is now
        kBurstBeside = 2436,     // how far beside it shoots now, and how that changes in a tick
        kBurstMove = 2448,
        kShotTarget = 2460,      // the sum of both
        kShotSpeed = 2472,
        kShotDirection = 2476,
        kGrenadeTicksS = 2496,   // for so many ticks it tries to throw a grenade
        kGrenadeTime = 2500,
        kControls = 2616,        // what the body shall do: buttons, and how far both triggers are pulled
        kFirstTrigger = 2632,
        kSecondTrigger = 2636
    };
    // The states of shooting
    enum : uint32_t { kQuiet = 0, kGetsReady = 1, kShoots = 2, kPauses = 3, kShootsWildly = 4 };
    enum : uint32_t { kNothing = 0, kSomebody = 1, kPlace = 2 };
    enum : uint32_t
    {
        kGoes = 1 << 0, kHolds = 1 << 2, kGunIsLowered = 1 << 8, kGunIsPointed = 1 << 11,
        kCharges = 1 << 12,          // it holds the trigger until the shot is charged
        kUsesSecond = 1 << 13,       // the second barrel of the weapon
        kWantsSecond = 1 << 14,
        kHasGone = 1 << 15,
        kSeesTarget = 1 << 16, kTargetIsCovered = 1 << 17, kInHighArc = 1 << 18, kBombards = 1 << 19, kTargetIsFarOff = 1 << 20,
        kMayShoot = 1 << 23, kKnowsSpeed = 1 << 24
    };
    // How a kind of character uses a kind of weapon. "Pattern" is how it shoots now: {how many shots in a second, +4 how well it follows
    // the target, +8 how well it aims ahead of it, .. see actor_plan_burst}
    enum : uint32_t
    {
        kUseBits = 0, kFarthest = 20, kNearest = 24, kBombardRange = 36, kSpecialS = 128, kSpecialWhenS = 130, kSpecialChance = 132,
            kSpecialDelay = 136,
        kAccuracyBounds = 160        // {worst, best, seconds from one to the other}, and the same for heroic and legendary
    };
    // Kinds of objects
    enum : uint32_t { kGiant = 12, kIsVehicle = 1 << 1, kIsUnit = 1 << 0 | 1 << 1 | 1 << 12 };

    // One tick of an AI character's shooting
    struct Shooter
    {
        PPCContext& ctx;
        uint8_t* const base;
        const uint32_t handle, actor;
        // Places on the stack for the answers of other functions. isAwayAt: (byte) the weapon doesn't point to the target yet; numberAt,
        // vectorAt: for anything; aimAt: where it aims; startAt: from where the shot comes; seatsAt: 64 seats; arguments: what doesn't fit
        // into registers
        const uint32_t isAwayAt, numberAt, aimAt, vectorAt, startAt, patternAt, seatsAt, arguments;

        uint32_t weapon = kNone, secondWeapon = kNone;
        uint32_t weaponKind = 0;     // the data of its kind
        uint32_t use = 0;            // how this character uses it, or 0
        uint32_t body = 0;           // the data of its body, or 0
        uint32_t grenade = 0, engage = 0;
        bool hasGun = false;         // the weapon shoots, so that distances matter
        bool isNewTarget = false, hasAim = false;
        double blast = 0;            // how far away the shot still hurts
        bool pullsFirst = false, pullsSecond = false;

        int32_t Number(uint32_t field) const { return Short(actor + field); }
        void SetNumber(uint32_t field, uint32_t number) const { Store16(actor + field, number); }
        bool Has(uint32_t bits) const { return (Load32(actor + kBits) & bits) != 0; }
        void Set(uint32_t bits, bool isOn) const { Store32(actor + kBits,
            isOn ? Load32(actor + kBits) | bits : Load32(actor + kBits) & ~bits); }
        uint32_t BarrelCount() const { return Load32(weaponKind + 1116); }
        uint32_t WholeTicks(double seconds) const
        {
            return ToWhole(Single(Single(double(Short(TlsSlot(ctx, kGameTime) + 4))) * seconds + Real(kHalf)));
        }
        uint32_t Difficulty() const
        {
            const uint32_t game = TlsSlot(ctx, tls::kGameGlobals);
            return Load32(game + 16) == 1 ? SignedShort(game + 332) : 1;
        }
        bool IsFriend(uint32_t team) const
        {
            const uint32_t own = SignedShort(actor + kTeamS);
            return own == team || True(Call(ctx, base, teams_are_allied, own, team));
        }

        // Which weapons it has, and how it uses them
        void Begin()
        {
            weapon = Call(ctx, base, actor_get_current_weapon, handle);
            const uint32_t unit = Load32(actor + kBody);
            if (unit != kNone)
            {
                const uint32_t data = Data(ctx, unit), second = Signed8(Load8(data + 603));
                if (second != kNone)
                    secondWeapon = Load32(data + (second + 152) * 4);
            }
            Store8(isAwayAt, 0);
            grenade = Call(ctx, base, actor_get_current_grenade_properties, handle);
            engage = Call(ctx, base, actor_get_engage_properties, handle);
            if (unit != kNone)
                body = Data(ctx, unit);
            SetNumber(kGunIsHotS, 0);
            if (Has(kGoes))
            {
                SetNumber(kBurstsHereS, 0);
                Set(kHasGone, true);
            }
            if (weapon == kNone)
                return;
            const uint32_t data = Data(ctx, weapon), now = Call(ctx, base, actor_get_current_weapon, handle);
            weaponKind = now == kNone ? 0 : TagData(Load32(Data(ctx, now)));
            use = Call(ctx, base, character_get_weapon_properties, Load32(actor + kKind), Load32(data));
            if ((Load16(data + 372) & 2) != 0)
                SetNumber(kGunIsHotS, 1);
        }

        void CountTicks() const
        {
            const auto OneLess = [&](uint32_t field) {
                if (Number(field) > 0)
                    SetNumber(field, uint32_t(Number(field) - 1));
            };
            for (uint32_t field : {kTicksLeftS, kMayNotYetS, kNextShotS, kSpecialWaitS})
                OneLess(field);
            if (Number(kTargetKindS) > 0)
                Store32(actor + kTargetTicks, Load32(actor + kTargetTicks) + 1);
            OneLess(2104);
        }

        // Some seats of vehicles don't let anybody shoot, others only while the vehicle isn't speeding up as fast as it can
        bool IsStoppedBySeat() const
        {
            constexpr uint32_t kNever = 1 << 27, kNotAtFullSpeed = 1 << 12, kSayTooFast = 30;
            if (body == 0 || Load32(body + 16) == kNone || SignedShort(body + 582) == kNone)
                return false;
            const uint32_t vehicle = Load32(body + 16),
                seat = Load32(TagData(Load32(Data(ctx, vehicle))) + 676) + SignedShort(body + 582) * 228;
            const bool never = (Load32(seat) & kNever) != 0;
            if (never)
                SetNumber(kTargetKindS, kNothing);
            if ((Load32(seat) & kNotAtFullSpeed) == 0 || (Load8(Data(ctx, Load32(actor + kBody)) + 372) & 1) == 0)
                return never;
            SetNumber(kTargetKindS, kNothing);
            Call(ctx, base, actor_say, handle, kSayTooFast, kNone);
            return true;
        }

        // Takes over from its behavior what it shall shoot at
        void ChooseTarget()
        {
            const uint32_t kind = Load32(actor + kOrderKind), target = Load32(actor + (kind == 1 ? kOrderTarget : 1196));
            uint32_t wanted = kNothing;
            if (Load8(actor + kOrderB) != 0)
                wanted = kind == 2 ? kPlace : target != kNone ? kSomebody : kNothing;
            if (int32_t(wanted) != Number(kTargetKindS))
                isNewTarget = true;
            else if (wanted == kSomebody)
                isNewTarget = target != Load32(actor + kTarget);
            else if (wanted == kPlace)
            {
                Call(ctx, base, ai_point_distance_squared, actor + kTarget, actor + kOrderTarget);
                isNewTarget = ctx.f1.f64 > Real(kQuarter);
            }
            if (isNewTarget)
                Store32(actor + kTargetTicks, 0);
            SetNumber(kTargetKindS, wanted);
            if (wanted == kSomebody)
                Store32(actor + kTarget, target);
            else if (wanted == kPlace)
                Copy(actor + kTarget, actor + kOrderTarget, 16);
        }

        // It tries to throw a grenade until the time for that is over
        void ThrowGrenade() const
        {
            bool isThrown = false;
            if (True(Call(ctx, base, actor_try_grenade_while_moving, handle)))
            {
                // It gets one if it has none of this kind
                if (grenade != 0)
                {
                    const uint32_t kind = SignedShort(grenade + 4), unit = Load32(actor + kBody);
                    if (kind == kNone || Load8(Data(ctx, unit) + 652 + kind) == 0)
                    {
                        const uint32_t count = Data(ctx, unit) + 652 + kind;
                        Store8(count, Load8(count) + 1);
                        Store8(Data(ctx, unit) + 651, kind);
                        Store8(Data(ctx, unit) + 650, kind);
                    }
                }
                if (True(Call(ctx, base, unit_begin_plain_task, Load32(actor + kBody), h3::native::actions::kGrenade)))
                {
                    Call(ctx, base, actor_say, handle, speech::kThrowsGrenade, kNone);
                    isThrown = true;
                    SetNumber(kGrenadeTicksS, 0);
                    Store32(actor + kGrenadeTime, Load32(TlsSlot(ctx, kGameTime) + 12));
                }
            }
            if (!isThrown)
                SetNumber(kGrenadeTicksS, uint32_t(Number(kGrenadeTicksS) - 1));
        }

        // Could its body shoot now?
        bool IsReady() const
        {
            constexpr uint32_t kNotWhileHolding = 1 << 4;
            if (Number(2104) > 0 || !True(Call(ctx, base, actor_has_weapon_that_shoots, handle)) || Has(kGunIsLowered))
                return false;
            const uint32_t unit = Load32(actor + kBody);
            if (!True(Call(ctx, base, unit_weapon_is_up, unit)))
                return false;
            if (Has(kHolds) && ((engage != 0 && (Load32(engage) & kNotWhileHolding) != 0) || Load32(actor + kVehicle) != kNone))
                return false;
            if (body == 0 || Load8(body + 154) != 0)
                return true;
            // Somebody who walks (0) can't for a few ticks when they begin to move. (The data of an object can have moved meanwhile)
            const uint32_t data = Data(ctx, unit);
            return Load8(data + 154) != 0 || Load8(data + 1170) == 0;
        }

        // Can it do anything with its weapon as it is?
        bool CanUseWeapon() const
        {
            constexpr uint32_t kMustCrouch = 1 << 1, kCrouched = 880;
            if (Load8(actor + kIsWaitingB) != 0)
            {
                const uint32_t clump = Load32(actor + kClump);
                if (clump == kNone || Load16(TlsElement(ctx, tls::kClumps, clump, 264) + 60) != 1)
                    return false;
            }
            if (use == 0)
                return false;
            if (body == 0)
                return true;
            if (Load8(actor + 900) == 0 && (Load32(use) & kMustCrouch) != 0 && Real(body + kCrouched) < Real(kOne))
                return false;
            // A Scarab whose knees give way doesn't shoot
            const uint32_t unit = Load32(actor + kBody);
            return Load8(ObjectEntry(ctx, unit) + 3) != kGiant || !True(Call(ctx, base, giant_is_buckling, unit));
        }

        // Shall the next burst be a special one: with a charged shot, or with the weapon's second barrel?
        void ChooseSpecialShot() const
        {
            enum : uint32_t { kCharged = 1, kSecondBarrel = 2, kOnlyOnce = 3 };
            constexpr uint32_t kOftenCharged = 17, kOftenSecond = 18;  // numbers that depend on how hard the game is
            if (Load8(actor + 1661) != 0 && int32_t(BarrelCount()) > 1)
            {
                Set(kWantsSecond, true);
                return;
            }
            if (Short(use + kSpecialS) <= 0 || Number(kStateS) == int32_t(kShoots) || Number(kSpecialWaitS) > 0
                || Number(kSpecialKindS) > 0)
                return;
            double chance = Real(use + kSpecialChance);
            const uint32_t special = Load16(use + kSpecialS), when = Load16(use + kSpecialWhenS);
            Call(ctx, base, team_difficulty_value_get, kOftenSecond, SignedShort(actor + kTeamS));
            if (special == kCharged)
            {
                Call(ctx, base, team_difficulty_value_get, kOftenCharged, SignedShort(actor + kTeamS));
                chance = Single(ctx.f1.f64 * chance);
            }
            if ((special == kCharged && int32_t(BarrelCount()) <= 0) || (special == kSecondBarrel && int32_t(BarrelCount()) <= 1))
                return;
            if (!True(Call(ctx, base, actor_passes_combat_test, handle, when)))
                return;
            // It thinks about that only now and then
            const uint32_t seed = TlsSlot(ctx, kRandomSeed);
            SetNumber(kSpecialWaitS, WholeTicks(Single(NextRandomUnit(seed) * Real(kOneAndHalf) + Real(use + kSpecialDelay))));
            if (!(NextRandomUnit(seed) < chance) || !True(Call(ctx, base, actor_may_leave_for_thing, handle, when)))
                return;
            if (when == kOnlyOnce)
                SetNumber(kSpecialKindS, when);
            if (special == kCharged)
                Set(kCharges, true);
            else if (special == kSecondBarrel)
                Set(kWantsSecond, true);
        }

        void AimAtSomebody() const
        {
            const uint32_t target = Load32(actor + kTarget), known = TlsElement(ctx, tls::kPropReferences, target, 60),
                where = Call(ctx, base, prop_reference_position, known);
            StoreFloat(actor + kDistance, Real(known + 52));
            Call(ctx, base, actor_get_target_aim_place, handle, target, aimAt, actor + kAim);
            // How well it sees them: 1 a part of them, 2 and 3 all
            const uint32_t sight = uint32_t(Byte(known + 30) >> 4);
            const bool isHidden = (Load8(known + 31) & 4) != 0 || sight < 1 || sight > 3;
            SetNumber(kHiddenS, isHidden ? 4 : sight == 1 ? 1 : 0);
            Set(kTargetIsCovered, Load8(where + 109) != 0);
            Set(kTargetIsFarOff, !True(Call(ctx, base, cluster_is_visible, where + 52)));
        }

        void AimAtPlace() const
        {
            constexpr uint32_t kIsInside = 1 << 26;
            const uint32_t target = actor + kTarget, eyes = actor + kEyes, ticks = WholeTicks(Real(kThird));
            Copy(actor + kAim, target, 16);
            Call(ctx, base, ai_point_distance_squared_to_position, target, eyes);
            StoreFloat(actor + kDistance, Single(std::sqrt(ctx.f1.f64)));
            Set(kTargetIsCovered | kTargetIsFarOff, false);
            Call(ctx, base, ai_point_get_world_position, actor + kAim, aimAt);
            // Three times in a second: is something in the way?
            if (Remainder(Load32(actor + kTargetTicks), ticks) != 0)
                return;
            // Its own body doesn't count, or the vehicle that hides it
            uint32_t own = Load32(actor + kBody);
            while (own != kNone && (Load32(Data(ctx, own) + 4) & kIsInside) != 0)
                own = Load32(Data(ctx, own) + 16);
            Store32(arguments, Load32(actor + kVehicle) != kNone ? 1 : 0);
            Store32(arguments + 8, 1);
            Store32(arguments + 16, 0);
            Store32(arguments + 24, 0);
            const uint32_t room = Load8(actor + kRoomB) == 255 ? kNone : uint32_t(Load16(actor + kRoomB));
            SetNumber(kHiddenS, Call(ctx, base, line_of_sight_get, eyes, room, aimAt, kNone, 0u, 1u, kNone, own));
        }

        // Finds out where it has to aim
        void Aim()
        {
            if (Number(kTargetKindS) <= 0)
                return;
            hasAim = true;
            if (Number(kTargetKindS) == int32_t(kSomebody))
                AimAtSomebody();
            else
                AimAtPlace();
            Set(kInHighArc, false);
            Set(kBombards, Load8(actor + 1637) != 0 && Real(use + kBombardRange) > Real(kZero));
            Store32(arguments, actor + kShotDistance);
            Store32(arguments + 8, 0);
            Store32(arguments + 16, 0);
            if (!True(Call(ctx, base, actor_aim_weapon, handle, weapon, 0u, startAt, aimAt, Has(kInHighArc) ? 1u : 0u,
                actor + kAimDirection))) SetNumber(kTargetKindS, kNothing);
        }

        // Does it look to where it shoots, if it aims at its target?
        bool LooksAtTarget() const
        {
            if (!True(Call(ctx, base, actor_attends_target, handle)))
                return false;
            // Its head may have something else to look at (see actor_update_looking)
            const uint32_t interest = SignedShort(actor + 1536), kind = Load32(actor + 1540);
            if (interest == 0)
                return Number(770) >= 3 && True(Call(ctx, base, actor_attends_target, handle));
            return interest == 2 && (kind == 2 || (kind == 1 && Load32(actor + 1544) == Load32(actor + 1196)));
        }

        bool MayShootAtTarget() const
        {
            constexpr uint32_t kAtAnyAngle = 1 << 3;                                       // of the way it uses the weapon
            constexpr uint32_t kPerDistance = 0x82001010, kWide = 0x8202974C, kNarrow = 0x82000938;  // 0.175, 0.707 (45 degrees), 0.97
            if (Number(kTargetKindS) == int32_t(kNothing) || Has(kTargetIsFarOff))
                return false;
            const bool atOnce = Load8(actor + kAtOnceB) != 0;
            if (!atOnce && Number(kMayNotYetS) > 0)
                return false;
            if (True(Call(ctx, base, actor_unit_is_busy, handle)) && !True(Call(ctx, base, actor_is_evading, handle)))
                return false;
            if (!atOnce && Load8(actor + 896) != 0 && Load8(actor + 825) == 0)
                return false;
            if (Has(kTargetIsCovered) || Load8(actor + 897) != 0 || !Has(kGunIsPointed))
                return false;
            if (Load32(actor + kOrderKind) == 0 && !LooksAtTarget())
                return false;
            if (Number(kStateS) == int32_t(kShoots))
                return true;

            // Some things only matter at the begin of a burst. Does it see the target?
            const uint32_t hidden = Load16(actor + kHiddenS);
            Set(kSeesTarget, hidden == 0 || hidden == 1);
            if (Load8(actor + 1660) == 0 && !Has(kSeesTarget) && !Has(kBombards))
                return false;
            const double distance = Real(actor + kDistance);
            if (!atOnce && hasGun && (!(distance < Real(use + kFarthest)) || !(distance > Real(use + kNearest))))
                return false;
            Set(kMayShoot, true);
            if ((Load32(use) & kAtAnyAngle) != 0)
                return true;
            // And does its weapon point there already? If not, it waits
            const double least = distance < Real(kOneAndHalf) ? Single(distance * Real(kPerDistance) + Real(kWide)) : Real(kNarrow);
            Call(ctx, base, actor_get_velocity, handle, vectorAt);
            const uint32_t aim = actor + kAimDirection;
            const double z = Single(Real(aim + 8) * Real(vectorAt + 8)), yz = Single(Real(aim + 4) * Real(vectorAt + 4) + z);
            if (Single(Real(aim) * Real(vectorAt) + yz) < least)
                Store8(isAwayAt, 1);
            return true;
        }

        bool WantsToShoot()
        {
            if (Number(kGrenadeTicksS) > 0)
            {
                ThrowGrenade();
                return false;
            }
            if (!IsReady())
                return false;
            if (Number(kStateS) == int32_t(kShootsWildly))
                return true;
            if (!CanUseWeapon())
                return false;
            ChooseSpecialShot();
            Aim();
            return MayShootAtTarget();
        }

        // The outermost thing to which an object belongs: the vehicle in which it sits, and so on
        uint32_t Outermost(uint32_t object) const
        {
            uint32_t outermost = kNone;
            for (; object != kNone; object = Load32(Data(ctx, object) + 16))
                outermost = object;
            return outermost;
        }

        // Is somebody of its own side on the target's vehicle to take it over, or is the target itself about to do that with a friend's
        // vehicle?
        bool WouldHitFriend() const
        {
            constexpr uint32_t kIsBoardingSeat = 11, kSquadOfVehicle = 1280, kMostSeats = 64;
            const uint32_t known = TlsElement(ctx, tls::kPropReferences, Load32(actor + kTarget), 60),
                person = TlsElement(ctx, tls::kProps, Load32(known + 12), 196);
            const uint32_t object = Load32(person + 8), entry = ObjectEntry(ctx, object);
            if ((ShiftBit(Load8(entry + 3)) & kIsUnit) == 0)
                return false;
            const uint32_t vehicle = Load32(Load32(entry + 12) + 16), seat = Load16(Load32(entry + 12) + 582);
            if (vehicle == kNone || seat == 0xFFFF || (ShiftBit(Load8(ObjectEntry(ctx, vehicle) + 3)) & kIsVehicle) == 0)
                return false;
            const uint32_t whole = Outermost(object);
            if (whole != Outermost(Load32(actor + kBody)) && True(Call(ctx, base, unit_seat_test_flag, vehicle, seat, kIsBoardingSeat)))
            {
                const uint32_t squad = Load32(Data(ctx, vehicle) + kSquadOfVehicle);
                return squad != kNone && IsFriend(Signed8(Load8(TlsElement(ctx, tls::kSquads, squad, 176) + 122)));
            }
            // {the vehicle or a part of it, +4 which of its seats, +8 the seat's settings}
            Store16(vectorAt, 0);
            Call(ctx, base, vehicle_list_seats, whole, seatsAt, vectorAt, kMostSeats, 0u);
            const int32_t count = Short(vectorAt);
            for (int32_t i = 0; i < count; i++)
            {
                const uint32_t one = seatsAt + uint32_t(i) * 12;
                if ((Load32(Load32(one + 8)) >> kIsBoardingSeat & 1) == 0)
                    continue;
                const uint32_t rider = Call(ctx, base, unit_rider_in_seat, Load32(one), uint32_t(Load16(one + 4)));
                if (rider != kNone && IsFriend(Load32(Data(ctx, rider) + 376)))
                    return true;
            }
            return false;
        }

        // How far away from where it hits does a shot still hurt?
        void FindBlast()
        {
            if (weaponKind != 0 && int32_t(BarrelCount()) > 0)
                if (const uint32_t shot = Load32(Load32(weaponKind + 1120) + 164); shot != kNone)
                    blast = Real(TagData(shot) + 264);
        }

        // Is anybody of its own side so close to the target that an explosion there would hurt them?
        bool WouldHurtFriend() const
        {
            if (!hasAim || Number(kTargetKindS) <= 0 || !(blast > Real(kZero)))
                return false;
            ctx.f1.f64 = Real(kZero);
            ctx.f2.f64 = Single(blast + Real(kOne));
            return !True(Call(ctx, base, place_is_free_of_friends, handle, 0u, 0u, aimAt, 0u, 0u));
        }

        // The longer it shoots at a target, the better it hits
        void UpdateAccuracy(uint32_t state) const
        {
            constexpr uint32_t kHeroic = 2, kLegendary = 3, kBoundsSize = 12;
            const uint32_t difficulty = Difficulty();
            const uint32_t bounds = use + kAccuracyBounds + (difficulty == kHeroic ? 1 : difficulty == kLegendary ? 2 : 0) * kBoundsSize;
            double accuracy = Real(bounds);
            if (!isNewTarget && (state == kShoots || state == kPauses || state > kShootsWildly))
            {
                const double ticks = Single(Single(double(Short(TlsSlot(ctx, kGameTime) + 4))) * Real(bounds + 8));
                accuracy = Single(Single(Single(Real(bounds + 4) - accuracy) / ticks) + Real(actor + kAccuracy));
            }
            const double notLess = accuracy > Real(kZero) ? accuracy : Real(kZero), most = Real(bounds + 4);
            StoreFloat(actor + kAccuracy, notLess < most ? notLess : most);
        }

        // Goes from one state to the next: it gets ready, shoots a burst, pauses, shoots the next one ..
        void ChangeState(bool mayShoot) const
        {
            if (!mayShoot)
                SetNumber(kStateS, kQuiet);
            const uint32_t state = SignedShort(actor + kStateS);
            const bool isOver = Load16(actor + kTicksLeftS) == 0;
            uint32_t next = kNone;
            if (state == kQuiet && mayShoot)
                next = kGetsReady;
            else if ((state == kGetsReady || state == kPauses) && Load8(isAwayAt) == 0 && isOver)
                next = kShoots;
            else if (state == kShoots && isOver)
                next = kPauses;
            else if (state == kShootsWildly && isOver)
                next = kQuiet;

            if (use != 0)
            {
                UpdateAccuracy(state);
                ctx.f1.f64 = Real(actor + kAccuracy);
                // Without a pattern it can't shoot
                if (!True(Call(ctx, base, actor_get_firing_pattern, handle, 0u, patternAt)))
                    next = state == kQuiet ? kNone : uint32_t(kQuiet);
            }
            if (next == kNone)
                return;
            // Some don't have to get ready
            if (next == kGetsReady && !True(Call(ctx, base, actor_pick_search_delay, handle, use)) && Load8(isAwayAt) == 0)
                next = kShoots;
            if (next == kShoots)
                Call(ctx, base, actor_plan_burst, handle, weapon, use, patternAt);
            else if (next == kPauses)
                Call(ctx, base, actor_pick_reaction_delay, handle, use, patternAt);
            SetNumber(kStateS, next);
        }

        // Moves the aim of the burst along with the target, as well as this character can do that. Gives what the target sits in, or -1
        uint32_t FollowTarget() const
        {
            constexpr uint32_t kFollowsBetter = 15;  // a number that depends on how hard the game is
            const uint32_t target = Load32(actor + kTarget), known = TlsElement(ctx, tls::kPropReferences, target, 60), object = Load32(known + 16);
            const uint32_t data = Data(ctx, object), where = Call(ctx, base, prop_reference_position, known), middle = actor + kBurstMiddle,
                vehicle = Load32(data + 16);
            const bool isInside = vehicle != kNone && (ShiftBit(Load8(ObjectEntry(ctx, vehicle) + 3)) & kIsUnit) != 0;
            Call(ctx, base, game_difficulty_get_real_value, kFollowsBetter, Difficulty());
            const double follows = Real(patternAt + 4), ahead = Real(patternAt + 8);
            if (Single(ctx.f1.f64 + follows) > Real(kZero) && !Has(kBombards))
            {
                // From where the target was when the burst began to where it is now
                Call(ctx, base, ai_point_get_world_position, actor + kBurstAim, aimAt);
                Call(ctx, base, actor_get_target_aim_place, handle, target, vectorAt, 0u);
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(middle + i, Single(follows * Single(Real(vectorAt + i) - Real(aimAt + i)) + Real(middle + i)));
            }
            if (ahead > Real(kZero))
            {
                // And to where it will be when the shot gets there
                ctx.f1.f64 = Real(actor + kShotDistance);
                Call(ctx, base, weapon_barrel_get_projectile_travel_time, weapon, Has(kUsesSecond) ? 1u : 0u);
                const double seconds = ctx.f1.f64;
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(middle + i, Single(ahead * Single(Real(where + 28 + i) * seconds) + Real(middle + i)));
            }
            return isInside ? vehicle : kNone;
        }

        // What is too close is hard to hit: then it aims at a place behind it
        void KeepAimAway() const
        {
            const uint32_t target = actor + kShotTarget;
            const double x = Single(Real(target) - Real(startAt)), y = Single(Real(target + 4) - Real(startAt + 4)),
                z = Single(Real(target + 8) - Real(startAt + 8));
            const double nearest = Real(use + kNearest), square = Single(x * x + Single(z * z + Single(y * y)));
            if (!(square < Single(nearest * nearest)))
                return;
            StoreFloat(aimAt, x);
            StoreFloat(aimAt + 4, y);
            StoreFloat(aimAt + 8, z);
            Call(ctx, base, vector3d_normalize, aimAt);
            if (!(ctx.f1.f64 > Real(kZero)))
                return;
            const double more = Single(nearest - Single(std::sqrt(square)));
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(target + i, Single(more * Real(aimAt + i) + Real(target + i)));
        }

        // Somebody is in the way. If that is a player of its own side, it complains after a second
        void WaitForFreeWay() const
        {
            constexpr uint32_t kLongest = 60, kKnowsHimWell = 7;
            const uint32_t time = TlsSlot(ctx, kGameTime), who = Load32(numberAt);
            if (Number(kInTheWayS) < Short(time + 4) * int32_t(kLongest))
                SetNumber(kInTheWayS, uint32_t(Number(kInTheWayS) + 1));
            // The burst takes longer
            SetNumber(kTicksLeftS, uint32_t(Number(kTicksLeftS) + 1));
            const bool isOnPath = Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1;
            if (who == kNone || isOnPath || Load32(actor + kVehicle) != kNone)
                return;
            if (int32_t(Signed16(Call(ctx, base, actor_target_memory_get, actor))) < int32_t(kKnowsHimWell))
                return;
            const uint32_t known = TlsElement(ctx, tls::kPropReferences, who, 60), person = TlsElement(ctx, tls::kProps, Load32(known + 12), 196);
            const bool isPlayer = Load8(person + 45) != 0, isEnemy = Load8(person + 43) != 0;
            if (!isPlayer || isEnemy)
                return;
            if (Load32(actor + kPlayerTime) != Load32(time + 12) - 1)
                SetNumber(kPlayerTicksS, 0);
            if (Number(kPlayerTicksS) < 32767)
                SetNumber(kPlayerTicksS, uint32_t(Number(kPlayerTicksS) + 1));
            if (Number(kPlayerTicksS) == int32_t(WholeTicks(Real(kOne))))
                Call(ctx, base, actor_say, handle, speech::kPlayerIsInTheWay, Load32(known + 16));
            Store32(actor + kPlayerTime, Load32(TlsSlot(ctx, kGameTime) + 12));
        }

        // One tick of a burst: where does the shot go, and is the way free?
        void ShootBurst()
        {
            if (Has(kUsesSecond) && weaponKind != 0)
                Set(kUsesSecond, int32_t(BarrelCount()) > 1);
            Call(ctx, base, ai_point_get_world_position, actor + kBurstAim, actor + kBurstMiddle);
            const uint32_t vehicle = Load16(actor + kTargetKindS) == kSomebody ? FollowTarget() : kNone;

            // The shots move across the target, as planned
            const uint32_t target = actor + kShotTarget, beside = actor + kBurstBeside;
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(beside + i, Single(Real(beside + i) + Real(actor + kBurstMove + i)));
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(target + i, Single(Real(actor + kBurstMiddle + i) + Real(beside + i)));
            if (Has(kUsesSecond))
                Call(ctx, base, actor_get_shot_start, handle, 0u, startAt);
            KeepAimAway();

            Store32(numberAt, weapon);  // (if there is no answer, the original takes what it finds there: the weapon's handle)
            Store32(arguments, 0);
            Store32(arguments + 8, numberAt);
            Store32(arguments + 16, isAwayAt);
            Call(ctx, base, actor_aim_weapon, handle, weapon, Has(kUsesSecond) ? 1u : 0u, startAt, target, Has(kInHighArc) ? 1u : 0u,
                actor + kShotDirection);
            // A shot that flies in an arc needs a certain speed (here the function says whether it flies straight on)
            Set(kKnowsSpeed, Load8(isAwayAt) == 0);
            if (Has(kKnowsSpeed))
                StoreFloat(actor + kShotSpeed, Real(numberAt));

            if (True(Call(ctx, base, unit_get_muzzle, Load32(actor + kBody), 1u, aimAt)))
                Copy(startAt, aimAt, 12);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(aimAt + i, Single(Real(target + i) - Real(startAt + i)));
            Store32(numberAt, kNone);
            const bool isFree = True(Call(ctx, base, actor_path_is_clear, handle, vehicle, startAt, aimAt, numberAt))
                && (!(blast > Real(kZero)) || True(Call(ctx, base, actor_line_is_free, handle, vehicle, startAt, target)));
            if (!isFree)
            {
                WaitForFreeWay();
                return;
            }
            SetNumber(kInTheWayS, 0);
            (Has(kUsesSecond) ? pullsSecond : pullsFirst) = true;
        }

        // Pulls the triggers of the weapon, or lets them go
        void PullTriggers() const
        {
            enum : uint32_t { kFirst = 1 << 18, kSecond = 1 << 19, kFirstLeft = 1 << 23, kSecondLeft = 1 << 24, kSecondOfGun = 1u << 31 };
            const auto Press = [&](uint32_t button, bool isDown) {
                Store32(actor + kControls, isDown ? Load32(actor + kControls) | button : Load32(actor + kControls) & ~button);
            };
            bool first = false, second = false;
            if (pullsFirst || pullsSecond)
            {
                const double shotsPerSecond = Real(patternAt);
                if (Has(kCharges))
                    Set(kCharges, false);  // the shot is charged: it goes off when the trigger is let go
                else if (!pullsFirst)
                    second = true;
                else if (shotsPerSecond < Real(kAlmostNothing))
                    first = true;          // it just holds the trigger
                else if (Load16(actor + kNextShotS) == 0)
                {
                    first = true;
                    const double ticks = Single(Single(double(Short(TlsSlot(ctx, kGameTime) + 4))) / shotsPerSecond);
                    const int32_t whole = int16_t(ppc::Fctiwz(Single(ticks + Real(kHalf))));
                    SetNumber(kNextShotS, uint32_t(whole < 2 ? 2 : whole));
                }
            }
            else if (Has(kCharges))
                first = true;

            const double pull = first ? Real(kOne) : Real(kZero);
            Press(kFirst, first);
            StoreFloat(actor + kFirstTrigger, pull);
            Press(kSecond, second);
            if (Load8(actor + kUsesGunB) != 0)
                Press(kSecondOfGun, second);
            if (secondWeapon == kNone)
                return;
            // The weapon in the other hand does the same
            Press(kFirstLeft, first);
            StoreFloat(actor + kSecondTrigger, pull);
            Press(kSecondLeft, second);
        }
    };
}

// Lets an AI character shoot, one tick: takes the target that its behavior has chosen, finds out where it has to aim, decides if it may
// shoot now (is it ready, does it see the target, is no friend in the way?), and pulls the triggers. It shoots in bursts with pauses
// between them.
//   In:  r3 handle: the character
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820BD378, actor_update_shooting, {
    const uint32_t handle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1120);
    Shooter shooter{ctx, base, handle, TlsElement(ctx, kActors, handle, 2700), frame.Address(32), frame.Address(36), frame.Address(40),
        frame.Address(56), frame.Address(72), frame.Address(96), frame.Address(160), frame.Address(4)};
    shooter.Begin();
    // The weapon is lowered while there is nothing to shoot at
    Call(ctx, base, actor_set_weapon_lowered, handle, Call(ctx, base, actor_should_lower_weapon, handle));
    shooter.hasGun = True(Call(ctx, base, actor_has_weapon_that_shoots, handle));
    shooter.CountTicks();
    if (!shooter.IsStoppedBySeat() && Load16(shooter.actor + kStateS) != kShoots)
        shooter.ChooseTarget();
    shooter.Set(kMayShoot, false);
    Call(ctx, base, actor_get_shot_start, handle, 1u, shooter.startAt);

    // All that can speak against a shot, one after the other
    bool shoots = shooter.WantsToShoot();
    if (shoots && Load16(shooter.actor + kTargetKindS) == kSomebody && shooter.WouldHitFriend())
        shoots = false;
    shooter.FindBlast();
    if (shoots && shooter.WouldHurtFriend())
        shoots = false;
    shooter.ChangeState(shoots);
    if (shooter.use == 0)
        return ctx.r3.u32;
    // Now the shots: without end if it shoots wildly, else in bursts with pauses
    shooter.Set(kKnowsSpeed, false);
    if (Load16(shooter.actor + kStateS) == kShootsWildly)
    {
        Store32(shooter.actor + kBurstTime, kNone);
        shooter.pullsFirst = true;
    }
    else if (Load16(shooter.actor + kStateS) == kShoots)
        shooter.ShootBurst();
    shooter.PullTriggers();
    return ctx.r3.u32;
})
