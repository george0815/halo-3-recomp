// A new character of the AI is made: its body, what it holds and carries, and the actor that thinks for it.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/string_names.h"
#include "types/motor_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(8210DF38, object_group_index_get);
H3_GAME_FUNCTION(8219D2E8, angles_to_forward_and_up);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(8231FDA0, placed_object_make);
H3_GAME_FUNCTION(82320050, object_find_by_placement);
H3_GAME_FUNCTION(8232F3C0, object_is_early_mover);
H3_GAME_FUNCTION(8236D508, unit_state_change);
H3_GAME_FUNCTION(823AA4F0, unit_register_in_network);
H3_GAME_FUNCTION(824FDF70, actor_create_for_unit);
H3_GAME_FUNCTION(824FE198, actor_create_for_object);
H3_GAME_FUNCTION(824FE5D8, actor_give_equipment);
H3_GAME_FUNCTION(824FE958, character_choose_variant);
H3_GAME_FUNCTION(824FEBD0, unit_choose_voice);
H3_GAME_FUNCTION(824FF158, ai_unit_slot_add);
H3_GAME_FUNCTION(82517238, actor_can_play_mode);
H3_GAME_FUNCTION(82518B90, group_key_find);
H3_GAME_FUNCTION(82518CA8, actor_set_emotion);
H3_GAME_FUNCTION(82524680, swarm_new);
H3_GAME_FUNCTION(82524E58, swarm_delete);
H3_GAME_FUNCTION(8254CF10, character_get_upgrade_chance);
H3_GAME_FUNCTION(8254D328, squad_chance_roll);
H3_GAME_FUNCTION(825501D8, body_find_infection_place);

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
    using h3::native::With;

    using namespace h3::native::vars;
    namespace actions = h3::native::actions;
    namespace motor_states = h3::native::motor_states;
    namespace names = h3::native::names;

    constexpr uint32_t kUp = 0x8203AAE4, kForward = 0x8203AACC;  // the directions (0, 0, 1) and (1, 0, 0)
    constexpr uint32_t kUnits = 4099;                            // types of objects: bipeds, vehicles and Scarabs

    struct NewActor
    {
        // How a character moves: the bits of that part of its tag
        enum : uint32_t { kFlies = 0x40, kClimbs = 0x80, kPerches = 0x200 };
        // How it begins (place +74)
        enum { kBeginsClimbing = 1, kBeginsFlying = 2 };

        PPCContext& ctx;
        uint8_t* base;
        uint32_t character, squad, cellNumber, place, bits;
        uint32_t room;  // memory for descriptions, places and orders
        uint32_t cell = 0, general = 0;
        uint32_t unit = kNone, actor = kNone;
        uint32_t beginsAwake = 0, howItBegins = 0;
        bool perches = false;
        uint32_t equipmentNumber = kNone;  // which in the character's list

        uint32_t SquadNumber() const { return Signed16(squad); }
        static uint32_t Scenario() { return Load32(kScenario); }
        uint32_t FindGeneral() { return Call(ctx, base, character_get_general_properties, character); }
        uint32_t FindMovement(uint32_t of) { return Call(ctx, base, character_get_movement_properties, of); }

        // ---- which character ----

        // A character can have a stronger one that comes sometimes in its place, and that one again
        void ChooseStronger(uint32_t tag)
        {
            const uint32_t isSure = room, mayCome = room + 2, chance = room + 4;
            while (Load32(tag + 80) != kNone)
            {
                StoreFloat(chance, Real(kZero));
                Store8(mayCome, 0);
                Store8(isSure, 0);
                Call(ctx, base, character_get_upgrade_chance, character, uint32_t(Load16(cell + 6)), isSure, mayCome, chance);
                uint32_t comes = Load8(isSure);
                if (Load8(mayCome) != 0)
                {
                    ctx.f1.f64 = Real(chance);
                    comes = Call(ctx, base, squad_chance_roll, squad);
                }
                if (!True(comes))
                    return;
                character = Load32(tag + 80);
                tag = TagData(character);
                general = FindGeneral();
            }
        }

        // ---- the body ----

        // Each of these gives whether there is a body
        bool TakeScarab(uint32_t number)
        {
            const uint32_t placed = Load32(Scenario() + 420) + number * 132;
            unit = Call(ctx, base, object_find_by_placement, placed + 56);
            if (unit != kNone)
                return Load32(Data(ctx, unit) + 364) == kNone;  // nobody has it yet
            constexpr uint32_t kScarab = 12;
            unit = Call(ctx, base, placed_object_make, kScarab, number, placed, Scenario() + 428, kNone, 1u, 0u, 0u);
            return unit != kNone;
        }

        // A body that lies there. The Flood lets it stand up
        bool TakeBody(uint32_t number)
        {
            constexpr uint32_t kIsDead = 1 << 2;
            unit = Call(ctx, base, object_find_by_placement, Load32(Scenario() + 216) + number * 116 + 56);
            if (unit == kNone)
                return false;
            if ((Load32(Data(ctx, unit) + 276) & kIsDead) == 0)
                return true;
            const uint32_t order = room + 128, isInFront = room;  // {the action, .., +4 (2 bytes) how many ticks, +6 (2 bytes) which way}
            Clear(order);
            Store8(isInFront, 0);
            Call(ctx, base, body_find_infection_place, unit, 0u, isInFront);
            Store32(order, actions::kResurrect);
            Store16(order + 6, Load8(isInFront) == 0 ? 4 : 3);
            Store16(order + 4, Load16(TlsSlot(ctx, kGameTime) + 4));
            return True(Call(ctx, base, object_submit_action, unit, order));
        }
        static void Clear(uint32_t order)
        {
            for (uint32_t i = 0; i < 52; i += 4)
                Store32(order + i, 0);
        }

        bool MakeBody()
        {
            if (Load32(TagData(character) + 32) == kNone)
                return false;
            const uint32_t movement = FindMovement(character);
            // (See object_new)
            const uint32_t object = room + 192, forward = object + 40, up = object + 52;
            Store16(object + 340, 0);
            Store8(object + 347, 0);
            Call(ctx, base, object_description_begin, object, Load32(TagData(character) + 32), kNone, 0u);
            const uint32_t position = room + 16, upFound = room + 32, forwardFound = room + 48;
            Call(ctx, base, ai_point_get_world_position, place + 8, position);
            Call(ctx, base, angles_to_forward_and_up, forwardFound, upFound, place + 24);
            Copy(object + 28, position, 12);
            Copy(forward, forwardFound, 12);
            Copy(up, upFound, 12);
            const uint32_t form = Load32(place + 56);
            Store32(object + 12, form != 0 ? form : Call(ctx, base, character_choose_variant, character));
            Store8(object + 320, bits >> 1 & 1);

            // Only those that fly or climb can begin on a wall or on the ceiling. The others stand upright
            constexpr uint32_t kSteep = 0x8202974C;  // 0.707: 45 degrees
            const bool isOnWall = Real(up + 8) < Real(kSteep) && movement != 0 && (Load32(movement) & (kFlies | kClimbs | kPerches)) != 0;
            if (!isOnWall)
            {
                StoreFloat(forward + 8, Real(kZero));
                Copy(up, kUp, 12);
                Call(ctx, base, vector3d_normalize, forward);
                if (ctx.f1.f64 == Real(kZero))
                    Copy(forward, kForward, 12);
            }
            unit = Call(ctx, base, object_new, object);
            if (unit == kNone)
                return false;
            StandOnMover();
            if (isOnWall)
            {
                if ((Load32(movement) & kFlies) != 0)
                {
                    howItBegins = kBeginsFlying;
                    perches = true;
                }
                else if ((Load32(movement) & kClimbs) != 0)
                    howItBegins = kBeginsClimbing;
            }
            return true;
        }

        // It may stand on something that moves, such as a lift
        void StandOnMover()
        {
            const uint32_t name = SignedShort(place + 20);
            if (int32_t(name) < 0 || int32_t(name) >= int32_t(Load32(Scenario() + 1808)))
                return;
            const uint32_t mover = Load32(TlsSlot(ctx, tls::kReferenceFrames) + name * 8);
            if (mover == kNone || Load16(Load32(Scenario() + 1812) + name * 16 + 8) == 0xFFFF)
                return;
            if (!True(Call(ctx, base, object_is_early_mover, mover, 1u)))
                return;
            const uint32_t data = Data(ctx, unit);
            if (Call(ctx, base, object_group_index_get, mover) == kNone)
                return;
            Store32(data + 164, mover);
            Store32(data + 172, Load32(data + 172) | 14);
        }

        bool FindBody()
        {
            if (const uint32_t number = SignedShort(place + 70); number != kNone)
                return TakeScarab(number);
            if (const uint32_t number = SignedShort(place + 72); number != kNone)
                return TakeBody(number);
            return MakeBody();
        }

        // ---- what it carries ----

        // The place may say something, and otherwise that part of the squad
        uint32_t PlaceOrCell(uint32_t inPlace, uint32_t inCell) const
        {
            const uint32_t number = SignedShort(place + inPlace);
            return number == kNone && cell != 0 ? SignedShort(cell + inCell) : number;
        }
        // Gives a tag of one of the level's lists {how many, +4 the list, 48 bytes each {a tag, ..}}. The number must be in it
        static uint32_t ListedTag(uint32_t list, uint32_t number) { return Load32(Load32(list + 4) + number * 48 + 12); }
        static bool IsListed(uint32_t list, uint32_t number) { return int32_t(number) >= 0 && int32_t(number) < int32_t(Load32(list)); }

        // The equipment that a kind of character can have {how many, +4 the list, 36 bytes each {a tag, .., +20 how often, +24 how many uses, +28
        // those, 12 bytes each}}: its own list, or that of the character it comes from. 0 if there is none
        uint32_t FindEquipmentList() const
        {
            for (uint32_t kind = character; kind != kNone; kind = Load32(TagData(kind) + 16))
                if (int32_t(Load32(TagData(kind) + 432)) > 0)
                    return TagData(kind) + 432;
            return 0;
        }
        static uint32_t ListedEquipment(uint32_t list, uint32_t number) { return Load32(list + 4) + number * 36; }

        // Chooses the equipment by chance
        uint32_t DrawEquipment(uint32_t list)
        {
            if (list == 0)
                return kNone;
            double all = Real(kZero);
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list)); i = Signed16(i + 1))
                all = Single(Real(ListedEquipment(list, i) + 20) + all);
            if (!(all > Real(kZero)))
                return kNone;
            double left = Single(NextRandomUnit(TlsSlot(ctx, kRandomSeed)) * all);
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list)); i = Signed16(i + 1))
            {
                const uint32_t entry = ListedEquipment(list, i);
                left = Single(left - Real(entry + 20));
                if (!(left > Real(kZero)))
                {
                    equipmentNumber = i;
                    return Load32(entry + 12);
                }
            }
            return kNone;
        }

        uint32_t ChooseEquipment(uint32_t list)
        {
            const uint32_t all = Scenario() + 272, wanted = PlaceOrCell(110, 16);
            uint32_t equipment = kNone;
            if (IsListed(all, wanted))
            {
                equipment = ListedTag(all, wanted);
                for (uint32_t i = 0; list != 0 && int32_t(i) < int32_t(Load32(list)); i = Signed16(i + 1))
                    if (Load32(ListedEquipment(list, i) + 12) == equipment)
                    {
                        equipmentNumber = i;
                        break;
                    }
            }
            else
                equipment = DrawEquipment(list);
            if (equipment == kNone)
                equipmentNumber = kNone;
            return equipment;
        }

        uint32_t ChooseWeapon(uint32_t inPlace, uint32_t inCell) const
        {
            const uint32_t list = Scenario() + 296, number = PlaceOrCell(inPlace, inCell);
            return IsListed(list, number) ? ListedTag(list, number) : kNone;
        }

        // These numbers are one higher than the kind. 0 means that nothing is said about it
        uint32_t ChooseGrenades() const
        {
            uint32_t kind = SignedShort(place + 52) - 1;
            if (kind == kNone && cell != 0)
                kind = SignedShort(cell + 14) - 1;
            if (kind == kNone && int32_t(SignedShort(general + 24)) > 0)
                kind = SignedShort(general + 24) - 1;
            return kind;
        }

        // ---- the actor ----

        uint32_t MakeForUnit(uint32_t of, uint32_t kind) { return Call(ctx, base, actor_create_for_unit, of, kind, SquadNumber(),
            beginsAwake); }

        // What hangs on the body can have characters of its own, such as the turrets of a vehicle
        void MakeForParts()
        {
            for (uint32_t part = Load32(Data(ctx, unit) + 12); part != kNone;)
            {
                const uint32_t data = Data(ctx, part);
                if ((ShiftBit(Signed8(Load8(data + 154))) & kUnits) != 0)
                    if (const uint32_t kind = Load32(TagData(Load32(data)) + 428); kind != kNone)
                        MakeForUnit(part, kind);
                part = Load32(data + 8);
            }
        }

        // It may be told not to go too far in the direction where it looks
        void SetLimit(uint32_t data)
        {
            if (!(Real(place + 64) > Real(kZero)))
                return;
            const uint32_t position = room + 48, direction = room + 32, limit = data + 2080;  // {a plane, +16 how far, +20 (2 bytes)}
            Call(ctx, base, ai_point_get_world_position, place + 8, position);
            Call(ctx, base, vector3d_from_angles, direction, place + 24);
            Copy(limit, direction, 12);
            const double z = Single(Real(limit + 8) * Real(position + 8));
            const double yz = Single(std::fma(Real(limit + 4), Real(position + 4), z));
            StoreFloat(limit + 12, Single(std::fma(Real(position), Real(limit), yz)));
            StoreFloat(limit + 16, Real(place + 64));
            Store16(limit + 20, 0xFFFF);
            constexpr uint32_t kHasLimit = 0x20, kLimitIsOver = 8;
            Store32(data + 1720, (Load32(data + 1720) & ~(kHasLimit | kLimitIsOver)) | kHasLimit);
        }

        void SetState(uint32_t state)
        {
            const uint32_t data = Data(ctx, unit), at = data + SignedShort(data + 358);
            if (Load32(at) != state)
                Call(ctx, base, unit_state_change, at, unit, state);
        }

        // It begins in the air, or on a wall
        void BeginOffGround(uint32_t data)
        {
            const uint32_t body = Load32(data + 20);
            if (body == kNone)
                return;
            if (Signed16(howItBegins) == kBeginsFlying)
            {
                const uint32_t movement = FindMovement(Load32(data + 92));
                if (movement == 0 || (Load32(movement) & kPerches) == 0)
                    return;
                SetState(motor_states::kFlying);
                if (!perches)
                    return;
                const uint32_t order = room + 64;  // {the action, .., +8 where, +20 which way is up}
                Clear(order);
                Store32(order, actions::kPerch);
                Call(ctx, base, object_get_origin, Load32(data + 20), order + 8);
                Call(ctx, base, object_get_orientation, Load32(data + 20), 0u, order + 20);
                Call(ctx, base, object_submit_action, unit, order);
            }
            else if (Signed16(howItBegins) == kBeginsClimbing)
            {
                SetState(motor_states::kClimb);
                constexpr uint32_t kBiped = 0;
                if (Load8(ObjectEntry(ctx, unit) + 3) != kBiped)
                    return;
                const uint32_t position = room + 48, up = room + 32, forward = room + 16, unitData = Data(ctx, unit), climber = Load32(data + 20);
                Call(ctx, base, object_get_origin, climber, position);
                Call(ctx, base, object_get_orientation, climber, forward, up);
                Copy(unitData + 1324, forward, 12);
                Call(ctx, base, object_move_and_tell, unit, position, forward, up, 0u, 0u);
            }
        }

        // Does the weapon in its hands need special care?
        void LookAtWeapon(uint32_t data)
        {
            const uint32_t body = Load32(data + 20);
            if (body == kNone)
                return;
            const uint32_t unitData = Data(ctx, body), inHand = Signed8(Load8(unitData + 602));
            if (inHand == kNone)
                return;
            const uint32_t weapon = Load32(unitData + 608 + inHand * 4);
            if (weapon != kNone && Load32(TagData(Load32(Data(ctx, weapon))) + 1164) != kNone)
                Store8(data + 826, 1);
        }

        // What it does in the beginning, for example sleep
        void SetBehavior(uint32_t data)
        {
            if (Load32(data + 20) == kNone)
                return;
            uint32_t behavior = Load32(place + 112);
            if (behavior == 0 && cell != 0)
                behavior = Load32(cell + 60);
            if (behavior == 0)
                return;
            uint32_t until = kNone, isFromPlace = 0;
            if (Load16(place + 120) != 0xFFFF)
            {
                until = Load16(place + 120);
                isFromPlace = 1;
            }
            else if (cell != 0 && Load16(cell + 66) != 0xFFFF)
                until = Load16(cell + 66);
            const uint32_t number = room, group = room + 2;
            Store16(group, 0xFFFF);
            Store16(number, 0xFFFF);
            if (True(Call(ctx, base, group_key_find, behavior, group, number)))
                Call(ctx, base, actor_set_emotion, actor, uint32_t(Load16(group)), uint32_t(Load16(number)), until, isFromPlace);
        }

        // Chance decides for each use of its equipment whether it knows it. With a higher difficulty more of them do
        void ForgetUses(uint32_t data)
        {
            Store32(data + 96, equipmentNumber);
            if (equipmentNumber == kNone)
                return;
            constexpr uint32_t kCampaign = 1, kNormal = 1, kHeroic = 2;
            const uint32_t equipment = ListedEquipment(FindEquipmentList(), equipmentNumber);
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(equipment + 24)); i = Signed16(i + 1))
            {
                // {(2 bytes) which use, .., +4 how often it is known, +8 the same for the highest difficulty}
                const uint32_t use = Load32(equipment + 28) + i * 12, game = TlsSlot(ctx, kGame);
                const uint32_t difficulty = Load32(game + 16) == kCampaign ? SignedShort(game + 332) : kNormal;
                double chance = Real(difficulty < kHeroic ? use + 4 : use + 8);
                if (difficulty == kHeroic)
                    chance = Single(Single(chance + Real(use + 4)) * Real(kHalf));
                chance = ClampToUnit(chance);
                if (NextRandomUnit(TlsSlot(ctx, kRandomSeed)) > chance)
                    Store16(data + 46, Load16(data + 46) | ShiftBit(SignedShort(use)));
            }
        }

        // Both give false if there is no actor
        bool MakeSwarm()
        {
            const uint32_t swarm = Call(ctx, base, swarm_new, character, place, bits);
            if (swarm == kNone)
                return false;
            actor = Call(ctx, base, actor_create_for_object, kNone, swarm, character, SquadNumber(), beginsAwake);
            if (actor == kNone)
                Call(ctx, base, swarm_delete, swarm);
            return actor != kNone;
        }
        bool MakeOne()
        {
            if (!FindBody())
                return false;
            const uint32_t list = FindEquipmentList();
            Call(ctx, base, unit_choose_voice, character, unit);
            const uint32_t equipment = ChooseEquipment(list), weapon = ChooseWeapon(42, 10), secondWeapon = ChooseWeapon(44, 12);
            Call(ctx, base, actor_give_equipment, character, unit, weapon, secondWeapon, ChooseGrenades(), equipment);
            actor = MakeForUnit(unit, character);
            // Without an actor the body goes again
            if (actor == kNone)
                Call(ctx, base, object_delete, unit);
            return actor != kNone;
        }

        void SetUp()
        {
            if (unit != kNone)
                MakeForParts();
            const uint32_t data = Actor(ctx, actor);
            SetLimit(data);
            BeginOffGround(data);
            LookAtWeapon(data);
            SetBehavior(data);
            ForgetUses(data);
            constexpr uint32_t kIsHidden = 8, kIsForScripts = 0x80;
            if (Load32(data + 20) != kNone && (Load32(place + 36) & kIsHidden) != 0)
                Call(ctx, base, object_set_hidden, Load32(data + 20), 1u);
            if (Load32(data + 20) != kNone && (Load32(general) & kIsForScripts) != 0)
                Call(ctx, base, ai_unit_slot_add, actor, character);
            if (Load32(data + 20) != kNone && Real(data + 1008) > Real(kZero)
                && True(Call(ctx, base, actor_can_play_mode, actor, names::kArmored))) Store8(data + 1148, 1);
            if (unit != kNone)
                Call(ctx, base, unit_register_in_network, unit);
        }
    };
}

// Makes a new character of the AI at a place: a body of its own, one that already lies there, a Scarab, or a whole swarm. It gets
// weapons, grenades and equipment, and an actor that thinks for it.
//   In:  r3 character: the tag of the character
//        r4 squad: (2 bytes) the squad, or -1
//        r5 cell: (2 bytes) which part of the squad, or -1
//        r6 the place, with what is special about it {.., +8 where, +20 (2 bytes) the named object on which it stands, or -1, +24
//          its angles, .., +36 bits, .., +42 and +44 (2 bytes) its weapons, +52 (2 bytes) its grenades, +56 its form, .., +64 how far
//          away it may go, +70 (2 bytes) the Scarab for it, or -1, +72 (2 bytes) the body, or -1, +74 (2 bytes) how it begins, .., +110
//          (2 bytes) its equipment, +112 what it does, .., +120 (2 bytes)}
//        r7 bits: (2 bytes) 1: a stronger kind may come in its place, 2: a bit for the new object
//   Out: r3 = the actor, or kNone
H3_REPLACE_INT(824FF238, actor_create, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 832 - 80);
    NewActor made{ctx, base, ctx.r3.u32, ctx.r4.u32, Signed16(ctx.r5.u32), ctx.r6.u32, ctx.r7.u32, frame.Address(0)};
    const uint32_t tag = TagData(made.character);  // {.., +80 the stronger character}
    made.general = made.FindGeneral();
    // The squad says more about it {.., +32 bits, .., +52 its parts, 96 bytes each}
    const uint32_t squad = made.SquadNumber() != kNone ? Load32(NewActor::Scenario() + 912) + (made.squad & 0xFFFF) * 64 : 0;
    if (squad != 0 && made.cellNumber != kNone)
        made.cell = Load32(squad + 52) + made.cellNumber * 96;
    if ((made.bits & 1) != 0 && squad != 0 && made.cell != 0)
        made.ChooseStronger(tag);
    if (made.general == 0)
        return kNone;

    const uint32_t place = made.place;
    made.howItBegins = Load16(place + 74);
    made.beginsAwake = squad != 0 ? Load32(squad + 32) >> 3 & 1 : 0;
    const bool isSwarm = (Load32(made.general) & 1) != 0;
    if (!(isSwarm ? made.MakeSwarm() : made.MakeOne()))
        return kNone;
    made.SetUp();
    return made.actor;
})
