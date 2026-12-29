// What a character hits with the weapon in its hand or with its fist, and what a player's buttons do.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A228, weapon_any_trigger_busy);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820ED230, object_is_in_boarding_mode);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820EFCB8, weapon_is_support_or_must_be_readied);
H3_GAME_FUNCTION(820F4290, point_get_ground_material);
H3_GAME_FUNCTION(820F52C8, object_get_timer_block_index);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(821DDDF8, player_take_offered_weapon);
H3_GAME_FUNCTION(821DE068, player_reload_or_swap);
H3_GAME_FUNCTION(821DE180, player_put_weapon_down);
H3_GAME_FUNCTION(821DE270, player_take_over_vehicle_or_object);
H3_GAME_FUNCTION(821DE3A0, player_use_thing_in_reach);
H3_GAME_FUNCTION(8225BE68, line_hits_world);
H3_GAME_FUNCTION(8231C7E0, object_try_and_get_2);
H3_GAME_FUNCTION(82327258, unit_get_fully_noticed_unit);
H3_GAME_FUNCTION(8232B010, unit_get_melee_damage);
H3_GAME_FUNCTION(8232B298, melee_check_clash);
H3_GAME_FUNCTION(8232B440, melee_apply_damage);
H3_GAME_FUNCTION(8232B820, unit_note_hit_time);
H3_GAME_FUNCTION(8232C598, unit_show_melee_result);
H3_GAME_FUNCTION(82348600, biped_get_height_to_attack);
H3_GAME_FUNCTION(8234ACB0, weapon_has_ammo);
H3_GAME_FUNCTION(8234AE28, weapon_has_sword_charge_trigger);
H3_GAME_FUNCTION(823512D0, weapon_battery_is_empty);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82354FD8, object_animation_get_times);
H3_GAME_FUNCTION(8235A5E8, equipment_use);
H3_GAME_FUNCTION(82361B98, biped_flinch_overlay_is_over);
H3_GAME_FUNCTION(823A94C8, object_player_is_here_on_client);
H3_GAME_FUNCTION(823AC530, unit_tell_melee_damage);
H3_GAME_FUNCTION(8240A4D8, simulation_event_send);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace names = h3::native::names;  // the game's own names for parts, animations and values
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

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kUpVector = 0x8203AAE4;  // a direction that points straight up
    constexpr uint32_t kUnknownMaterial = 0x827832DC;  // a material that isn't a real one
    constexpr uint32_t kGlobals = 0x827CF604;  // where the address of the data for the whole game is
    constexpr uint32_t kEventReceivers = 0x82808D10;  // who gets the events of the game over the network
    constexpr uint32_t kLineTestShot = 0x82F03B24;  // what stops a shot

    namespace actions = h3::native::actions;

    // Whether an object is somebody or something with a driver: a biped (0), a vehicle (1) or a giant (12)
    bool IsUnit(const PPCContext& ctx, uint32_t object) { return (ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & 0x1003) != 0; }

    // What was hit, as the damage wants it (60 bytes): {the place, +12 the direction of the surface, +24 a number, +28 the object, +32 (2
    // bytes), +34 (2 bytes), +36 and +40 more about the surface, +44 which part of the object, +48 (2 bytes) the material, +52 how strong,
    // +56 (byte) a kind, +57 (byte) 1 if nobody may die from it}
    constexpr uint32_t kHitSize = 60;

    // The best thing that the lines have found until now
    struct Best
    {
        uint32_t victim = kNone, type = kNone, fromMiddle = 0x7FFFFFFF;  // the object, its type, and how far from the middle the line was
        double way = 0;                                                  // how far along the line, 0 to 1
        bool isAllied = false;
        uint32_t place[3], normal[3], number = kNone, material;  // for what it was hit, see above
        uint32_t part = kNone;                                   // which part of the object
        uint32_t surface = kNone, surface2 = kNone, surface3 = kNone, surface4 = kNone;  // only when the level is hit

        // hit: the result of collision_test_vector
        void Take(uint32_t hit)
        {
            for (uint32_t i = 0; i < 3; i++)
            {
                place[i] = Load32(hit + 8 + i * 4);
                normal[i] = Load32(hit + 36 + i * 4);
            }
            number = Load32(hit + 72);
            material = Load16(hit + 32);
        }
    };

    // A character that hits, and with what
    struct Attack
    {
        uint32_t unit, mode;
        double strength;
        uint32_t damage = kNone, response = kNone, secondDamage = kNone, secondResponse = kNone;
        bool isSecond = false, isShown = true;  // the second kind of damage counts; the character sees and feels the hit
    };
    // What to do with a hit
    enum Mode : uint32_t { kGiveDamage, kTellOthers, kOnlyShow };

    // An object lies on one of the lines: is it a better victim than the one until now?
    //   i, j: which line, -2 to 2 to the side and up; data: the object's; touched: what the line really hit (somebody may carry it)
    void Consider(PPCContext& ctx, uint8_t* base, Best& best, uint32_t object, uint32_t data, uint32_t unitData, uint32_t touched,
        uint32_t hit,
                  int32_t i, int32_t j)
    {
        const int32_t fromMiddle = std::abs(i) + std::abs(j);
        uint32_t areAllied = 0;
        if (IsUnit(ctx, object))
        {
            // Friends of a player are only hit by the line in the middle. (+364 who the player is)
            areAllied = Call(ctx, base, teams_are_allied, Load32(data + 376), Load32(unitData + 376));
            if (True(areAllied) && (Load32(unitData + 364) != kNone || fromMiddle != 0))
                return;
        }
        else if (fromMiddle > 0)
            return;
        // People before vehicles and things, then who is nearer to the middle, and then who is nearer
        const uint32_t type = Load8(data + 154);
        if (best.victim != kNone)
        {
            const bool isPerson = type == 0, wasPerson = Signed16(best.type) == 0;
            const bool isBetter = isPerson != wasPerson                      ? isPerson
                         : uint32_t(fromMiddle) == best.fromMiddle  ? Real(hit + 4) < best.way
                                                                    : fromMiddle < int32_t(best.fromMiddle);
            if (!isBetter)
                return;
        }
        best.victim = object;
        best.type = Signed8(type);
        best.fromMiddle = uint32_t(fromMiddle);
        best.way = Real(hit + 4);
        best.isAllied = True(areAllied);
        best.part = object == touched ? SignedShort(hit + 90) : kNone;
        best.Take(hit);
    }

    // Looks for a victim along one line: first the exact shapes, and then the coarse ones of the physics
    //   from, way: where the line begins, and how far it goes; hit: 104 bytes and bodyHit: 48 bytes, both free
    void TestLine(PPCContext& ctx, uint8_t* base, Best& best, uint32_t unit, uint32_t unitData, uint32_t from, uint32_t way, uint32_t hit,
                  uint32_t bodyHit, int32_t i, int32_t j)
    {
        enum : uint32_t { kLevel = 1, kLevelPiece = 3, kObject = 4, kWeapon = 2, kFilter = 11 };
        if (!True(Call(ctx, base, collision_test_vector, h3::native::Whole{Load64(kLineTestShot)}, 1u, from, way, unit, kNone, kNone, hit)))
            return;
        uint32_t object = kNone, data = 0, touched = kNone;
        if (Load32(hit) == kObject)
        {
            touched = object = Load32(hit + 60);
            data = Data(ctx, object);
            // A weapon in somebody's hands: it is this somebody who counts
            if (Load8(data + 154) == kWeapon && Load32(data + 16) != kNone)
            {
                object = Load32(data + 16);
                data = Data(ctx, object);
            }
        }
        if (object == kNone || !IsUnit(ctx, object))
        {
            // Is there somebody whose body is a little larger than the shape?
            Copy(bodyHit, from, 12);
            Copy(bodyHit + 12, way, 12);
            if (True(Call(ctx, base, line_hits_world, bodyHit, kFilter, Load32(unitData + 160), kNone)))
            {
                const uint32_t body = Load32(bodyHit + 44);
                if (body != kNone && IsUnit(ctx, body))
                {
                    // Write it down as if the first test had found it
                    const double share = Real(bodyHit + 24);
                    const double x = Single(Real(way) * share + Real(from)), y = Single(Real(way + 4) * share + Real(from + 4)),
                        z = Single(Real(way + 8) * share + Real(from + 8));
                    Store32(hit, kObject);
                    Store32(hit + 60, body);
                    StoreFloat(hit + 4, share);
                    StoreFloat(hit + 8, x);
                    StoreFloat(hit + 12, y);
                    StoreFloat(hit + 16, z);
                    Copy(hit + 36, bodyHit + 28, 12);
                    StoreFloat(hit + 48, Single(x * Real(bodyHit + 28) + Single(z * Real(bodyHit + 36) + Single(y * Real(bodyHit + 32)))));
                    return Consider(ctx, base, best, body, Data(ctx, body), unitData, touched, hit, i, j);
                }
            }
        }
        const uint32_t kind = Load32(hit);
        if (kind == kObject)
            return Consider(ctx, base, best, object, data, unitData, touched, hit, i, j);
        // The level only counts straight ahead, and when there is nobody
        if ((kind == kLevel || kind == kLevelPiece) && best.victim == kNone && i == 0 && j == 0)
        {
            best.fromMiddle = 0;
            best.Take(hit);
            if ((Load8(hit + 88) & 8) != 0)
            {
                best.surface = Load8(hit + 92);
                best.surface2 = Load8(hit + 89);
                best.surface3 = Load32(hit + 56);
                best.surface4 = Load32(hit + 80);
            }
        }
    }

    // Looks for a victim in front of a character, with 5 times 5 lines from its eyes. The weapon says how wide, high and deep
    //   sizes: these three numbers; free: 220 bytes on the stack
    void FindVictim(PPCContext& ctx, uint8_t* base, Best& best, uint32_t unit, uint32_t unitData, uint32_t definition, uint32_t sizes,
        uint32_t eye, uint32_t side, uint32_t from, uint32_t way, uint32_t bodyHit, uint32_t hit)
    {
        constexpr uint32_t kBack = 0x8203385C, kAlmostNothing3 = 0x8203AA78, kThickness = 0x8275DD10;  // 0.2, 0.001, 0.0328
        const uint32_t look = unitData + 424;
        Call(ctx, base, unit_get_eye_place, unit, eye);
        Call(ctx, base, vector3d_normalize, Call(ctx, base, vector3d_perpendicular, look, side));
        // The directions to the side and up, as far as one line is from the next
        const double width = Single(Real(sizes) * Real(kHalf)), height = Single(Real(sizes + 4) * Real(kHalf));
        const double lookX = Real(look), lookY = Real(look + 4), lookZ = Real(look + 8), sideX = Real(side), sideY = Real(side + 4),
            sideZ = Real(side + 8);
        const double upX = Single(height * Single(lookY * sideZ - Single(lookZ * sideY)));
        const double upY = Single(height * Single(lookZ * sideX - Single(lookX * sideZ)));
        const double upZ = Single(height * Single(lookX * sideY - Single(lookY * sideX)));
        StoreFloat(side, Single(width * sideX));
        StoreFloat(side + 4, Single(width * sideY));
        StoreFloat(side + 8, Single(width * sideZ));
        for (int32_t i = -2; i <= 2; i++)
        {
            for (int32_t j = -2; j <= 2; j++)
            {
                Copy(from, eye, 12);
                Store16(hit + 32, kNone);
                const double depth = Real(sizes + 8);
                StoreFloat(way, Single(Real(look) * depth + Single(i * Real(side) + Single(j * upX))));
                StoreFloat(way + 4, Single(depth * Real(look + 4) + Single(j * upY + Single(i * Real(side + 4)))));
                StoreFloat(way + 8, Single(depth * Real(look + 8) + Single(j * upZ + Single(i * Real(side + 8)))));
                if (depth > Real(kAlmostNothing3))
                {
                    // Begin a little behind the eyes, but so that the line still goes through the same place
                    const double back = Real(kBack), share = Single(back / depth);
                    for (uint32_t k = 0; k < 12; k += 4)
                        StoreFloat(from + k, Single(share * Real(way + k) + -Single(Real(look + k) * back - Real(from + k))));
                }
                // Somebody who stands on the ground: not lower or higher than its own body
                if (Load32(unitData + 16) == kNone && (ShiftBit(SignedShort(definition)) & 1) != 0)
                {
                    ctx.f1.f64 = Real(kThickness);
                    Call(ctx, base, biped_get_height_to_attack, unit, from);
                }
                TestLine(ctx, base, best, unit, unitData, from, way, hit, bodyHit, i, j);
            }
        }
    }

    // Whether a character's hit counts. Somebody in a vehicle can't hurt friends, except from a seat on which one has jumped
    bool MayHurt(const PPCContext& ctx, uint32_t unitData, bool isAllied)
    {
        constexpr uint32_t kSeats = 676, kSeatSize = 228, kJumpedOn = 1 << 11;
        const uint32_t vehicle = Load32(unitData + 16), seat = SignedShort(unitData + 582);
        if (vehicle == kNone || seat == kNone || !isAllied)
            return true;
        return (Load32(Load32(TagData(Load32(Data(ctx, vehicle))) + kSeats) + seat * kSeatSize) & kJumpedOn) != 0;
    }

    // Does what a hit does to the victim: gives the damage, or tells the other consoles.  Gives back the material that was hit
    //   hit: free for the hit, 60 bytes; owner: 12 bytes; answerAt, isClashAt, isSameAt: free
    uint32_t HitVictim(PPCContext& ctx, uint8_t* base, Attack& attack, const Best& best, uint32_t unitData, uint32_t kind,
        uint32_t material, uint32_t hit, uint32_t owner, uint32_t answerAt, uint32_t isClashAt, uint32_t isSameAt)
    {
        enum : uint32_t { kLedByAnother = 4 };
        const uint32_t unit = attack.unit;
        if (attack.damage == kNone || (best.victim == kNone && best.surface2 == kNone))
        {
            // Nothing was hit
            if (attack.mode == kTellOthers)
                Call(ctx, base, unit_tell_melee_damage, unit, kNone, kNone, 0u);
            return material;
        }
        for (uint32_t i = 0; i < kHitSize; i += 4)
            Store32(hit + i, 0);
        Call(ctx, base, unit_get_damage_owner, unit, owner);
        // A shield that is still up takes the whole hit, and gives its own material
        double strength = attack.strength;
        if (best.victim != kNone)
        {
            const uint32_t victimData = Data(ctx, best.victim);
            const double shield = Real(victimData + 252);
            if ((ShiftBit(Signed8(Load8(victimData + 154))) & 0x1003) != 0 && shield > Real(kZero))
            {
                const uint32_t protection = Call(ctx, base, object_get_damage_info, best.victim);
                if (protection != 0)
                {
                    strength = shield;
                    material = Load16(protection + 220);
                }
                material = Load16(Call(ctx, base, object_get_timer_block_index, answerAt, best.victim, material));
            }
        }
        for (uint32_t i = 0; i < 3; i++)
        {
            Store32(hit + i * 4, best.place[i]);
            Store32(hit + 12 + i * 4, best.normal[i]);
        }
        Store32(hit + 24, best.number);
        Store32(hit + 28, best.victim);
        Store16(hit + 32, best.surface);
        Store16(hit + 34, best.surface2);
        Store32(hit + 36, best.surface3);
        Store32(hit + 40, best.surface4);
        Store32(hit + 44, best.part);
        Store16(hit + 48, material);
        Store8(hit + 56, kind);
        Store8(hit + 57, 0);
        const double least = Real(kZero), most = Real(kOne);
        StoreFloat(hit + 52, strength > least ? (strength < most ? strength : most) : least);

        // Do both hit each other at the same time?
        const bool mayHurt = MayHurt(ctx, unitData, best.isAllied);
        Call(ctx, base, melee_check_clash, unit, attack.damage, attack.secondDamage, 0u, hit, isClashAt, isSameAt);
        attack.isSecond = Load8(isSameAt) != 0;
        if (!mayHurt)
            return material;
        const bool isLedByAnother = Load8(TlsSlot(ctx, tls::kGameGlobals) + 20) == kLedByAnother;
        if (attack.mode == kOnlyShow)
            attack.isShown = isLedByAnother;
        else if (attack.mode == kTellOthers)
            Call(ctx, base, unit_tell_melee_damage, unit, attack.damage, attack.secondDamage, hit);
        // Only the console that leads the game gives the damage. (+214, 2: the character belongs to another one)
        else if (!isLedByAnother && (Load8(Data(ctx, unit) + 214) & 2) == 0)
            Call(ctx, base, melee_apply_damage, unit, attack.damage, attack.secondDamage, owner, hit, Load8(isClashAt), Load8(isSameAt));
        return material;
    }

    // The material of an object as its model says, or the one from before
    uint32_t ModelMaterial(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t vehicle, uint32_t material, uint32_t answerAt)
    {
        const uint32_t model = object != kNone ? Load32(TagData(Load32(Data(ctx, object))) + 64) : kNone;
        if (model == kNone)
            return material;
        const uint32_t definition = TagData(model);
        if (Load32(definition + 136) == 0)
            return material;
        return Load16(Call(ctx, base, object_get_timer_block_index, answerAt, vehicle, Load16(Load32(definition + 140) + 222)));
    }
    // What a player asks for in a tick: {.., +8 wishes (bits), .., +20 and +24 how far the stick is moved to the front and to the side,
    // .., +52 (2 bytes) buttons whose meaning depends on what is near, +54 and +56 (2 bytes each) the weapons for the hands, +60 (2 bytes)
    // how far to zoom in, +64 what is in reach, +72 who is aimed at, .., +80 and +84 (2 bytes) the target for the weapons, .., +108 bits}
    constexpr uint32_t kWishes = 8, kButtons = 52;
    enum Buttons : uint32_t { kTakeRight = 2, kUse = 4, kTakeLeft = 0x20, kUseLeft = 0x40, kReload = 0x800 };
    enum Wishes : uint32_t
    {
        kUseEquipment = 0x10, kMelee = 0x20, kFireInstead = 0x40, kSwitchWeapon = 0x40000, kThrow = 0x10000000, kFireRight = 0x20000000,
        kFireLeft = 0x40000000
    };
    // A player: {.., +4 what was done with the buttons (bits), .., +40 the character, .., +60 (byte) ticks until the sword can lunge
    // again, .., +664 (2 bytes) for how many ticks the player runs, +666 (2 bytes) and since when not any more, .., +672 the target that
    // the weapons keep, +676 (2 bytes) which part of it, +680 for how many ticks}
    constexpr uint32_t kPlayerSize = 880, kLungeWait = 60, kRunning = 664, kResting = 666, kTarget = 672, kTargetPart = 676,
        kTargetAge = 680;
    constexpr uint32_t kSeatsOfVehicle = 676, kSeatSize = 228;

    // Which weapon a character has in a hand: 0 the right one, 1 the left one
    uint32_t WeaponInHand(uint32_t unitData, uint32_t hand)
    {
        const uint32_t place = Signed8(Load8(unitData + 602 + hand));
        return place != kNone ? Load32(unitData + 608 + place * 4) : kNone;
    }
    // The bits of a weapon's kind
    uint32_t WeaponBits(const PPCContext& ctx, uint32_t weapon) { return Load32(TagData(Load32(Data(ctx, weapon))) + 428); }

    // Another console leads the game: this one can only ask
    bool IsLedByAnother(const PPCContext& ctx) { return Load8(TlsSlot(ctx, tls::kGameGlobals) + 20) == simulation::kClient; }

    // The bits of the seat in which a character sits, or 0
    uint32_t SeatBits(const PPCContext& ctx, uint32_t unitData)
    {
        const uint32_t vehicle = Load32(unitData + 16), seat = SignedShort(unitData + 582);
        if (vehicle == kNone || seat == kNone)
            return 0;
        return Load32(Load32(TagData(Load32(Data(ctx, vehicle))) + kSeatsOfVehicle) + seat * kSeatSize);
    }
    bool IsInSeat(uint32_t unitData) { return Load32(unitData + 16) != kNone && SignedShort(unitData + 582) != kNone; }

    // Notes that a button has done something, and takes it out, so that it doesn't do something else as well
    void NoteDone(const PPCContext& ctx, uint32_t player, uint32_t action, uint32_t what, uint32_t buttons)
    {
        const uint32_t its = TlsElement(ctx, kPlayers, player, kPlayerSize);
        Store32(its + 4, Load32(its + 4) | what);
        Store16(action + kButtons, Load16(action + kButtons) & ~buttons);
    }

    // Takes or uses what lies or stands in reach
    void UseWhatIsInReach(PPCContext& ctx, uint8_t* base, uint32_t player, uint32_t action)
    {
        enum : uint32_t { kDone = 16, kDoneLeft = 32, kControlSize = 236 };
        const uint32_t reach = action + 64;
        const auto IsPressed = [&](uint32_t button) { return (Load16(action + kButtons) & button) != 0; };
        if (IsPressed(kUse) && True(Call(ctx, base, player_take_over_vehicle_or_object, player, reach)))
            NoteDone(ctx, player, action, kDone, kUse);
        if (IsPressed(kTakeRight) && True(Call(ctx, base, player_use_thing_in_reach, player, reach)))
            NoteDone(ctx, player, action, kDone, kTakeRight);
        if (IsPressed(kTakeRight) && True(Call(ctx, base, player_take_offered_weapon, player, 1u, reach)))
            NoteDone(ctx, player, action, kDone, kTakeRight);
        if (IsPressed(kTakeLeft) && True(Call(ctx, base, player_take_offered_weapon, player, 0u, reach)))
        {
            // The left trigger throws no grenade then, until it is let go
            const uint32_t user = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((player & 0xFFFF) + 29) * 4);
            NoteDone(ctx, player, action, kDoneLeft, 0);
            if (user != kNone)
            {
                const uint32_t control = TlsSlot(ctx, tls::kPlayerControlGlobals) + user * kControlSize;
                if (Load8(control + 218) != 0)
                    Store8(control + 219, 1);
                Store16(control + 52, kNone);
            }
            Store16(action + kButtons, Load16(action + kButtons) & ~uint32_t(kTakeRight));
        }
    }

    // The button for both hands: puts a heavy weapon down, or reloads the one in the left hand or puts it down. The first that works counts
    void ReloadOrDrop(PPCContext& ctx, uint8_t* base, uint32_t player, uint32_t unit, uint32_t action)
    {
        constexpr uint32_t kDone = 64, kLeft = 1;
        if ((Load16(action + kButtons) & kReload) == 0)
            return;
        const uint32_t unitData = Data(ctx, unit);
        bool canReload[2] = {}, canDrop[2] = {};
        for (uint32_t hand = 0; hand < 2; hand++)
        {
            const uint32_t weapon = WeaponInHand(unitData, hand);
            if (weapon == kNone)
                continue;
            if (True(Call(ctx, base, weapon_is_support_or_must_be_readied, weapon)))
                canDrop[hand] = true;
            else if (hand == kLeft)
                canReload[hand] = canDrop[hand] = true;
        }
        for (uint32_t hand = 0; hand < 2; hand++)
        {
            const uint32_t isRight = hand != kLeft ? 1 : 0;
            if ((canReload[hand] && True(Call(ctx, base, player_reload_or_swap, player, isRight)))
                || (canDrop[hand] && True(Call(ctx, base, player_put_weapon_down, player, isRight))))
                return NoteDone(ctx, player, action, kDone, kReload);
        }
    }

    // The buttons that would use something fire the weapon, if there is one in that hand
    void LeaveGrenadesToHands(const PPCContext& ctx, uint32_t unit, uint32_t action)
    {
        const auto FireInstead = [&](uint32_t button, uint32_t hand, uint32_t wish)
        {
            const uint32_t buttons = Load16(action + kButtons);
            if ((buttons & button) == 0 || WeaponInHand(Data(ctx, unit), hand) == kNone)
                return;
            Store16(action + kButtons, buttons & ~button);
            Store32(action + kWishes, Load32(action + kWishes) | wish);
        };
        FireInstead(kUse, 0, kFireRight);
        FireInstead(kUseLeft, 1, kFireLeft);
    }

    // Asks the console that leads the game to let a character out of a vehicle
    //   objects: two words, more: two words, both free; detaches: 1 to take the weapon of the seat along
    void AskToLeave(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t itsData, uint32_t objects, uint32_t more, uint32_t detaches)
    {
        constexpr uint32_t kLeaveEvent = 12;
        if (!True(Call(ctx, base, object_player_is_here_on_client, unit, 0u)))
            return;
        const uint32_t seat = SignedShort(itsData + 582), vehicle = Load32(itsData + 16), receivers = Load32(kEventReceivers);
        Store32(objects, unit);
        Store8(more + 4, detaches);
        Store32(objects + 4, vehicle);
        Store32(more, seat);
        Call(ctx, base, simulation_event_send, kLeaveEvent, 2u, objects, kNone, 8u, more, receivers);
    }

    // Somebody who has jumped on a vehicle holds on to it, or throws a grenade into it. The others can get out
    void LeaveSeat(PPCContext& ctx, uint8_t* base, uint32_t player, uint32_t unit, uint32_t data, uint32_t action, uint32_t objects,
        uint32_t more)
    {
        constexpr uint32_t kJumpedOnSeat = 1 << 11, kDone = 16;
        if (!IsInSeat(data))
            return;
        if ((SeatBits(ctx, data) & kJumpedOnSeat) != 0 && !True(Call(ctx, base, object_is_in_boarding_mode, unit)))
        {
            const bool boards = !IsLedByAnother(ctx) && True(Call(ctx, base, unit_begin_plain_task, unit, actions::kVehicleBoard));
            if (!boards && (Load32(action + kWishes) & kThrow) != 0)
                Call(ctx, base, unit_begin_plain_task, unit, actions::kGrenade);
        }
        if ((Load16(action + kButtons) & (kUse | kTakeRight)) == 0)
            return;
        // Not while it is still jumping on
        if (True(Call(ctx, base, object_is_in_boarding_mode, unit)))
        {
            Call(ctx, base, object_animation_get_times, unit, 0u);
            if (ctx.f1.f64 < Real(kOne))
                return;
        }
        if (IsLedByAnother(ctx))
            AskToLeave(ctx, base, unit, Data(ctx, unit), objects, more, 0);
        else if (!True(Call(ctx, base, unit_begin_plain_task, unit, actions::kVehicleExit)))
            return;
        NoteDone(ctx, player, action, kDone, kUse | kTakeRight);
    }

    // How a character hits
    struct Lunge
    {
        bool hits = false;       // there is something to do at all
        bool isLunge = false;    // it flies to somebody
        bool isUnaimed = false;  // it flies ahead, without a target
        uint32_t target = kNone;
    };
    // The sword: does its trigger mean a hit, and can it fly to somebody?
    Lunge ChooseLunge(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t weapon, bool hasSecondHit, uint32_t place,
        uint32_t targetPlace)
    {
        constexpr uint32_t kNearSquared = 0x82058C2C, kLungesAhead = 1 << 28;  // 0.81
        Lunge lunge;
        if (True(Call(ctx, base, weapon_has_sword_charge_trigger, weapon)))
            return lunge;
        lunge.hits = true;
        const uint32_t target = Call(ctx, base, unit_get_fully_noticed_unit, unit);
        lunge.isUnaimed = weapon != kNone && (WeaponBits(ctx, weapon) & kLungesAhead) != 0;
        if (target == kNone || True(Call(ctx, base, weapon_battery_is_empty, weapon)))
            return lunge;
        Call(ctx, base, object_get_origin, target, targetPlace);
        Call(ctx, base, object_get_origin, unit, place);
        // Somebody very near is just hit
        if (!hasSecondHit)
        {
            const double x = Single(Real(place) - Real(targetPlace)), y = Single(Real(place + 4) - Real(targetPlace + 4));
            const double z = Single(Real(place + 8) - Real(targetPlace + 8));
            if (!(Single(x * x + Single(z * z + Single(y * y))) > Real(kNearSquared)))
                return lunge;
        }
        lunge.isLunge = true;
        lunge.isUnaimed = false;
        lunge.target = target;
        return lunge;
    }

    // Hits with the weapon in the hand, or with the turret that it takes out of its stand
    //   request: 52 bytes, objects and more: 12 bytes each, all free
    void Hit(PPCContext& ctx, uint8_t* base, uint32_t player, uint32_t unit, uint32_t data, uint32_t playerData, uint32_t action,
        uint32_t request, uint32_t objects, uint32_t more)
    {
        constexpr uint32_t kLungeSeconds = 0x820224F4, kSecondHit = 792, kRequestSize = 52, kCharacters = 0x1003;  // 1.1
        constexpr uint32_t kIsSword = 1 << 24, kDropsWhenHitting = 1 << 13, kDetachesWhenHitting = 1 << 22;
        enum : uint32_t { kPlain = 1, kFliesToTarget = 2, kFliesAhead = 3 };
        const uint32_t wishes = Load32(action + kWishes), weapon = WeaponInHand(Data(ctx, unit), 0);
        const bool isSword = weapon != kNone && (WeaponBits(ctx, weapon) & kIsSword) != 0;
        const bool hasSecondHit = weapon != kNone && Load32(TagData(Load32(Data(ctx, weapon))) + kSecondHit) != kNone;
        // The sword must rest after each time. Without energy, its trigger only hits
        bool mayHit = true;
        if (isSword)
        {
            mayHit = (Load8(Data(ctx, weapon) + 372) & 1) != 0 && Load8(playerData + kLungeWait) == 0;
            if (!True(Call(ctx, base, weapon_has_ammo, weapon)) && (wishes & kFireInstead) != 0)
                Store32(action + kWishes, (wishes & ~uint32_t(kMelee | kFireInstead)) | kMelee);
        }
        // Not while it changes the weapon
        Lunge lunge;
        const uint32_t inHand = Load8(data + 602);
        if (Signed8(inHand) == kNone || Signed8(inHand) == Signed8(Load8(data + 606)))
        {
            const uint32_t wishesNow = Load32(action + kWishes);
            if ((wishesNow & kFireInstead) != 0 && isSword && mayHit)
                lunge = ChooseLunge(ctx, base, unit, weapon, hasSecondHit, objects, more);
            else
                lunge.hits = (wishesNow & kMelee) != 0 && mayHit;
        }
        if (lunge.hits)
        {
            // {which action, +4 (2 bytes) the way, +6 (2 bytes) what to tell the other consoles, .., +12 the target, ..}
            uint32_t target = lunge.target;
            if (!lunge.isLunge)
            {
                const uint32_t aimedAt = Load32(action + 72);
                target = Call(ctx, base, object_try_and_get_2, aimedAt, kCharacters) != 0 ? aimedAt : kNone;
            }
            for (uint32_t i = 0; i < kRequestSize; i += 4)
                Store32(request + i, 0);
            Store32(request, actions::kMeleePlayer);
            Store16(request + 4, lunge.isLunge ? kFliesToTarget : lunge.isUnaimed ? kFliesAhead : kPlain);
            Store32(request + 12, target);
            const bool isOfLeader = True(Call(ctx, base, object_player_is_here_on_client, unit, 0u));
            Store16(request + 6, isOfLeader ? (lunge.isLunge ? 2 : 1) : 0);
            if (True(Call(ctx, base, object_submit_action, unit, request)) && lunge.isLunge)
            {
                const uint32_t perSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
                Store8(playerData + kLungeWait,
                    ToWhole(Single(ToReal(perSecond) * Real(kLungeSeconds) + Real(kHalf))));
            }
        }
        if ((Load32(action + kWishes) & kMelee) == 0)
            return;
        if (weapon != kNone && (WeaponBits(ctx, weapon) & kDropsWhenHitting) != 0)
            Call(ctx, base, player_put_weapon_down, player, 1u);
        // On a turret: tears it off
        if ((Load32(action + kWishes) & kMelee) != 0 && (SeatBits(ctx, data) & kDetachesWhenHitting) != 0)
        {
            if (IsLedByAnother(ctx))
                AskToLeave(ctx, base, unit, Data(ctx, unit), more, objects, 1);
            else
                Call(ctx, base, unit_begin_plain_task, unit, actions::kVehicleExitAndDetach);
        }
    }

    // Throws a grenade, if the weapon in the hand allows it
    void ThrowGrenade(PPCContext& ctx, uint8_t* base, uint32_t player, uint32_t unit, uint32_t data, uint32_t action)
    {
        constexpr uint32_t kNoGrenades = 1 << 12 | 1 << 13, kStaysInHand = 1 << 3;
        const uint32_t weapon = WeaponInHand(Data(ctx, unit), 0);
        if (weapon != kNone && (WeaponBits(ctx, weapon) & kNoGrenades) != 0)
            Store32(action + kWishes, Load32(action + kWishes) & ~uint32_t(kThrow));
        if ((Load32(action + kWishes) & kThrow) != 0)
            Call(ctx, base, unit_begin_plain_task, unit, actions::kGrenade);
        // A thing such as the flag can't be put away: who wants something else drops it
        const uint32_t weaponNow = WeaponInHand(Data(ctx, unit), 0);
        if (weaponNow == kNone || (WeaponBits(ctx, weaponNow) & kStaysInHand) == 0)
            return;
        const uint32_t wishes = Load32(action + kWishes);
        Store16(action + 54, Load16(data + 604));
        Store16(action + 56, Load16(data + 606));
        if ((wishes & (kSwitchWeapon | kThrow)) != 0)
            Call(ctx, base, player_put_weapon_down, player, 1u);
    }

    // Counts for how long a player has run straight ahead. After some time this makes the character faster (in the campaign)
    void CountRunning(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t data, uint32_t playerData, uint32_t action)
    {
        // {.., +32 seconds until it begins, +36 seconds until it is all there, +40 how fast it goes away again, .., +48 how far the stick
        // must be moved at least, +52 how many degrees to the side it may be}
        enum : uint32_t { kPlayerSettings = 264, kMatch = 2, kHardPing = 148 };
        constexpr uint32_t kDegree = 0x82024FD4, kMinusDegree = 0x82058C28;  // pi / 180
        const uint32_t running = playerData + kRunning, resting = playerData + kResting;
        if (Load32(data + 16) != kNone || Load32(TlsSlot(ctx, tls::kGameGlobals) + 16) == kMatch)
        {
            Store16(running, 0);
            Store16(resting, 0);
            return;
        }
        const uint32_t settings = Load32(Load32(kGlobals) + kPlayerSettings);
        const double perSecond = ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4)), fading = Real(settings + 40),
            half = Real(kHalf);
        const auto Rounded = [&](double number) { return ToWhole(Single(number + half)); };
        const uint32_t untilBegin = Rounded(Real(settings + 32) * perSecond), untilAll = Rounded(Real(settings + 36) * perSecond);

        // Is the stick moved to the front?
        ctx.f1.f64 = Real(action + 24);
        ctx.f2.f64 = Real(action + 20);
        Call(ctx, base, game_atan2);
        const double angle = Single(ctx.f1.f64), side = Real(action + 24), ahead = Real(action + 20), widest = Real(settings + 52);
        const bool isRunning = Single(std::sqrt(Single(ahead * ahead + Single(side * side)))) > Real(settings + 48)
            && angle > Single(widest * Real(kMinusDegree)) && angle < Single(widest * Real(kDegree));

        const uint32_t ran = SignedShort(running), rested = SignedShort(resting);
        const double left = Single(ToReal(ran) - Single(ToReal(rested) * fading));
        if (left < Real(kZero))
        {
            Store16(running, 0);
            Store16(resting, 0);
        }
        else if (!(left < ToReal(untilAll + untilBegin)))
        {
            Store16(running, untilAll + untilBegin);
            Store16(resting, 0);
        }

        // Some things bring it back to the beginning of running, others end it
        const uint32_t wishes = Load32(action + kWishes);
        const bool wasHit = True(Call(ctx, base, biped_flinch_overlay_is_over, unit)),
            zooms = Signed8(Load8(data + 656)) != SignedShort(action + 60);
        const uint32_t now = Data(ctx, unit), animation = now + SignedShort(now + 336);
        const bool isFlinching = (Load16(animation + 128) >> 6 & 1) != 0 && Load32(animation + 144) == kHardPing;
        const bool slows = wasHit || zooms || (wishes & (kFireRight | kFireLeft | 1)) != 0;
        const bool stops = isFlinching || (wishes & (kThrow | 0x80000 | kSwitchWeapon | kMelee | kUseEquipment | 1)) != 0;
        if (slows || stops)
        {
            const uint32_t lost = Rounded(ToReal(SignedShort(resting)) * fading);
            const int32_t rest = int32_t(SignedShort(running) - lost);
            Store16(running, rest < 0 ? 0 : uint32_t(rest));
            Store16(resting, 0);
        }
        if (slows && int32_t(SignedShort(running)) > int32_t(untilBegin))
            Store16(running, untilBegin);
        if (stops)
            Store16(running, 0);

        // One more tick. A biped in some states doesn't count
        if (Load8(data + 154) == 0 && True(Call(ctx, base, unit_state_ask_at_28, unit)))
            return;
        const uint32_t counter = isRunning ? running : resting;
        Store16(counter, Load16(counter) + 1);
    }

    // While a weapon is loading up, it keeps its target for a while, even if the player doesn't aim at it any more
    void KeepTarget(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t playerData, uint32_t action)
    {
        constexpr uint32_t kLongest = 0x82024264;  // 5 seconds
        const uint32_t its = Data(ctx, unit), right = WeaponInHand(its, 0), left = WeaponInHand(its, 1);
        const bool isBusy = (right != kNone && True(Call(ctx, base, weapon_any_trigger_busy, right)))
            || (left != kNone && True(Call(ctx, base, weapon_any_trigger_busy, left)));
        if (isBusy)
        {
            const uint32_t target = Load32(action + 80);
            if (target != kNone && (Load32(action + 108) & 2) == 0)
            {
                Store32(playerData + kTarget, target);
                const uint32_t part = Load32(action + 84);
                Store32(playerData + kTargetAge, 0);
                Store16(playerData + kTargetPart, part);
                return;
            }
            if (Load32(playerData + kTarget) == kNone)
                return;
            const uint32_t age = Load32(playerData + kTargetAge) + 1;
            Store32(playerData + kTargetAge, age);
            if (!(Single(Real(TlsSlot(ctx, kGameTime) + 8) * ToReal(age)) > Real(kLongest)))
                return;
        }
        Store16(playerData + kTargetPart, kNone);
        Store32(playerData + kTarget, kNone);
        Store32(playerData + kTargetAge, 0);
    }
}

// Lets a character hit what is in front of it with the weapon in its hand: finds the victim, gives the damage, and shows it. Without a
// weapon it hits the vehicle on which it has jumped, or throws out who sits there.
//   In:  r3 unit: the character
//        r4 animation: the name of the animation
//        r5 mode: (2 bytes) what to do with the hit: 0 give the damage, 1 tell the other consoles, 2 only show it
//        f1 strength: how strong, 0 to 1
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8232B900, unit_melee, {
    const uint32_t unit = ctx.r3.u32, animation = ctx.r4.u32, mode = ctx.r5.u32;
    const double strength = ctx.f1.f64;
    constexpr uint32_t kSeats = 676, kSeatSize = 228, kJumpedOn = 1 << 11, kUsualKind = 3 * 4;
    constexpr uint32_t kSizes = 608, kWeaponKind = 828, kMaterials = 380, kMaterialSize = 368;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 624);
    const uint32_t data = Data(ctx, unit), definition = TagData(Load32(data)), hand = Load8(data + 602);
    const uint32_t weapon = Signed8(hand) != kNone ? Load32(data + 608 + Signed8(hand) * 4) : kNone;
    const uint32_t isSameAt = frame.Address(0), isClashAt = frame.Address(2), answerAt = frame.Address(12), hit = frame.Address(336),
        owner = frame.Address(208);
    // What is known of the hit, and of what was hit
    Attack attack{unit, mode & 0xFFFF, strength};
    // Until something is hit: at the character's own place, and up
    Best best;
    for (uint32_t i = 0; i < 3; i++)
    {
        best.place[i] = Load32(data + 84 + i * 4);
        best.normal[i] = Load32(kUpVector + i * 4);
    }
    best.material = Load16(kUnknownMaterial);
    Store8(isSameAt, 0);
    Store8(isClashAt, 0);
    uint32_t material = best.material;
    if (weapon != kNone)
    {
        const uint32_t tag = TagData(Load32(Data(ctx, weapon)));
        const uint32_t kind = Load8(tag + kWeaponKind) * 4;
        FindVictim(ctx, base, best, unit, data, definition, tag + kSizes, frame.Address(224), frame.Address(48), frame.Address(24),
            frame.Address(128), frame.Address(160), frame.Address(240));
        const uint32_t place = frame.Address(96);
        for (uint32_t i = 0; i < 3; i++)
            Store32(place + i * 4, best.place[i]);
        material = Load16(Call(ctx, base, point_get_ground_material, frame.Address(16), best.material, place));
        // Which damage belongs to the animation?
        const uint32_t damageAt = frame.Address(68), responseAt = frame.Address(84), secondDamageAt = frame.Address(88),
            secondResponseAt = frame.Address(80);
        for (const uint32_t at : {damageAt, responseAt, secondDamageAt, secondResponseAt})
            Store32(at, kNone);
        Call(ctx, base, unit_get_melee_damage, unit, animation, damageAt, responseAt, secondDamageAt, secondResponseAt);
        attack.damage = Load32(damageAt);
        attack.response = Load32(responseAt);
        attack.secondDamage = Load32(secondDamageAt);
        attack.secondResponse = Load32(secondResponseAt);
        material = HitVictim(ctx, base, attack, best, data, kind, material, hit, owner, answerAt, isClashAt, isSameAt);
    }
    else
    {
        // On a vehicle, and on a place where one has jumped?
        const uint32_t vehicle = Load32(data + 16), seatNumber = SignedShort(data + 582);
        const uint32_t seat = vehicle != kNone
            && seatNumber != kNone ? Load32(TagData(Load32(Data(ctx, vehicle))) + kSeats) + seatNumber * kSeatSize : 0;
        if (vehicle != kNone && seatNumber != kNone && (Load32(seat) & kJumpedOn) != 0)
        {
            // Somebody is thrown out of the seat next to it, or the vehicle itself is hit
            if (animation == names::kEjection)
            {
                const uint32_t besides = Load16(seat + 66);
                attack.damage = Load32(definition + 532);
                attack.response = Load32(definition + 548);
                if (besides != 0xFFFF)
                    best.victim = Call(ctx, base, unit_rider_in_seat, vehicle, besides);
            }
            else
            {
                attack.damage = Load32(definition + 500);
                attack.response = Load32(definition + 516);
                best.victim = vehicle;
            }
            material = ModelMaterial(ctx, base, best.victim, vehicle, material, frame.Address(16));
        }
        material = HitVictim(ctx, base, attack, best, data, kUsualKind, material, hit, owner, answerAt, isClashAt, isSameAt);
    }
    // The next hit has to wait for some time after this one
    if (attack.mode != kOnlyShow)
        Call(ctx, base, unit_note_hit_time, unit);
    // Let the player see and feel it, if this material has effects
    const uint32_t globals = Load32(kGlobals);
    if (int16_t(material) < 0 || int16_t(material) >= int32_t(Load32(globals + kMaterials)) || !attack.isShown)
        return ctx.r3.u32;
    if (Load32(globals + kMaterials + 4) + (material & 0xFFFF) * kMaterialSize == 0)
        return ctx.r3.u32;
    for (uint32_t i = 0; i < 3; i++)
    {
        Store32(frame.Address(96) + i * 4, best.place[i]);
        Store32(frame.Address(112) + i * 4, best.normal[i]);
    }
    return Call(ctx, base, unit_show_melee_result, unit, attack.isSecond ? attack.secondDamage : attack.damage,
        attack.isSecond ? attack.secondResponse : attack.response, best.victim, material, frame.Address(96), frame.Address(112));
})

// Does what a player has asked for with the buttons in this tick: takes and drops weapons, gets in and out of vehicles, hits, throws.
// Then counts for how long the player runs, and which target the weapons keep.
//   In:  r3 the player
//        r4 unit: the player's character
//        r5 action: what was asked for; bits are taken out when they were done (see below)
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(821DB0E0, player_do_actions, {
    const uint32_t player = ctx.r3.u32, unit = ctx.r4.u32, action = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    const uint32_t data = Data(ctx, unit), playerData = TlsElement(ctx, kPlayers, player, kPlayerSize);
    // One after the other, because each step can take wishes away from the next ones
    UseWhatIsInReach(ctx, base, player, action);
    ReloadOrDrop(ctx, base, player, unit, action);
    LeaveGrenadesToHands(ctx, unit, action);
    LeaveSeat(ctx, base, player, unit, data, action, frame.Address(24), frame.Address(40));
    // The equipment that the body carries (+640)
    if ((Load32(action + kWishes) & kUseEquipment) != 0)
    {
        const uint32_t its = Load32(TlsElement(ctx, kPlayers, player, kPlayerSize) + 40), equipment = Load32(Data(ctx, its) + 640);
        if (equipment != kNone)
            Call(ctx, base, equipment_use, equipment, its);
    }
    if ((Load32(action + kWishes) & (kMelee | kFireInstead)) != 0)
        Hit(ctx, base, player, unit, data, playerData, action, frame.Address(64), frame.Address(24), frame.Address(40));
    ThrowGrenade(ctx, base, player, unit, data, action);
    CountRunning(ctx, base, unit, data, playerData, action);
    KeepTarget(ctx, base, unit, playerData, action);
    // (with empty hands, the original leaves the number of no weapon)
    const uint32_t its = Data(ctx, unit);
    return WeaponInHand(its, 0) == kNone && WeaponInHand(its, 1) == kNone ? kNone : ctx.r3.u32;
})
