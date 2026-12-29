// AI characters: how a new one starts, how it keeps track of its body, its vehicle and who may ride along, and how a script of the level
// finds the characters that fit its roles.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/character_names.h"
#include "types/string_names.h"
#include "types/variables_levels.h"

#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace characters = h3::native::characters;  // the kinds of characters

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081428, math_cosine);  // cosine
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A2C8, object_find_seat_value);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C990, teams_are_friendly);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(820A1AD0, object_is_upended);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820A95B0, object_is_forgotten);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820ADD38, object_look_state_get);
H3_GAME_FUNCTION(820ADF48, object_get_aim_target_position);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE198, actor_unit_can_turn);
H3_GAME_FUNCTION(820AE250, object_get_scariness);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820B5580, actor_can_board_vehicle);
H3_GAME_FUNCTION(820B5870, actor_object_reachable);
H3_GAME_FUNCTION(820B5978, actor_can_use_seat);
H3_GAME_FUNCTION(820B7348, actor_behavior_begin);
H3_GAME_FUNCTION(820BF010, character_get_grenade_properties);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(820C3F98, game_skull_is_on);
H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(8234B318, weapon_set_rounds);
H3_GAME_FUNCTION(8234B4C8, weapon_set_ammo_fraction);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(824FAD58, user_record_find);
H3_GAME_FUNCTION(824FBB30, actor_begin_command_script);
H3_GAME_FUNCTION(824FBDF0, hs_thread_wait_clear);
H3_GAME_FUNCTION(824FBFF8, actor_command_scripts_allow);
H3_GAME_FUNCTION(824FC080, actor_take_for_scene);
H3_GAME_FUNCTION(824FC188, scene_role_rate_actor);
H3_GAME_FUNCTION(824FC588, scene_find_casts);
H3_GAME_FUNCTION(82501138, actor_delete);
H3_GAME_FUNCTION(82505078, actor_choice_update);
H3_GAME_FUNCTION(8250B5C8, character_get_morph_form);
H3_GAME_FUNCTION(82519920, actor_take_seat);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);
H3_GAME_FUNCTION(8251A2D0, actor_vehicle_part_choose);
H3_GAME_FUNCTION(8251A388, vehicle_all_take_seats);
H3_GAME_FUNCTION(8251B4B8, object_count_variables);
H3_GAME_FUNCTION(8251B568, vehicle_get_size_class);
H3_GAME_FUNCTION(82522430, unit_get_importance);
H3_GAME_FUNCTION(82526B80, flock_update_middle);
H3_GAME_FUNCTION(8254F8B0, actor_tell_unit_alertness);
H3_GAME_FUNCTION(8254FE00, actor_teleport_back);
H3_GAME_FUNCTION(825502D8, body_stand_up_again);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(825622D8, actor_recent_values_reset);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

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

    constexpr uint32_t kScriptSize = 392, kThreadSize = 1316, kSquadSize = 176, kCastSize = 144;
    constexpr uint32_t kForwardVector = 0x8203AACC;                         // (1, 0, 0)
    constexpr uint32_t kFourth = 0x8202A1A4, kFive = 0x82024264, kFifteen = 0x82022BBC, kTen = 0x82022850;  // 4, 5, 15, 10
    constexpr uint32_t kFifth = 0x8203385C, kTenth = 0x82022DBC;            // 0.2, 0.1

    // How many ticks a time in seconds is, rounded
    int32_t Ticks(const PPCContext& ctx, uint32_t secondsAt)
    {
        const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return int32_t(ppc::Fctiwz(Single(perSecond * Real(secondsAt) + Real(kHalf))));
    }

    uint32_t Script(const PPCContext& ctx, uint32_t script) { return TlsElement(ctx, tls::kCommandScripts, script, kScriptSize); }

    // What the unit does now: the first word of the part of it that says so
    uint32_t UnitState(uint32_t data) { return Load32(data + Short(data + 358)); }

    // One of the two weapons that a unit has in its hands
    uint32_t HeldWeapon(uint32_t data, uint32_t hand)
    {
        const int32_t place = Byte(data + 602 + hand);
        return place == -1 ? kNone : Load32(data + (place + 152) * 4);
    }

    // Looks for a list in what a character's tag says. A character takes over from the one that it was made from what it doesn't say.
    // Gives the first word of the list, or 0
    uint32_t ListOfCharacter(uint32_t character, uint32_t place)
    {
        while (character != kNone)
        {
            const uint32_t tag = TagData(character);
            if (int32_t(Load32(tag + place)) > 0)
                return Load32(tag + place + 4);
            character = Load32(tag + 16);
        }
        return 0;
    }

    // Lets a thread that waits for something go on
    void EndWaiting(const PPCContext& ctx, uint32_t threadId)
    {
        const uint32_t thread = TlsElement(ctx, tls::kScriptThreads, threadId, kThreadSize);
        if (const uint32_t flags = Load8(thread + 29); (flags & 0x80) == 0)
            Store8(thread + 29, 0xC0 | (flags & 0x3F));
        Store32(thread + 8, 0);
    }

    // How much of one vector goes along another
    double Along(uint32_t vector, uint32_t direction)
    {
        const double y = Single(Real(vector + 4) * Real(direction + 4));
        const double z = Single(Real(vector + 8) * Real(direction + 8) + y);
        return Single(Real(vector) * Real(direction) + z);
    }

    // The difference of two points, or of two speeds
    void Subtract(uint32_t to, uint32_t from, uint32_t what)
    {
        const double x = Single(Real(from) - Real(what)), y = Single(Real(from + 4) - Real(what + 4));
        const double z = Single(Real(from + 8) - Real(what + 8));
        StoreFloat(to, x);
        StoreFloat(to + 4, y);
        StoreFloat(to + 8, z);
    }
}

// Keeps the few objects that wait for an AI character in order: up to eight, such as a body that shall become a character later. When its
// time has come and nobody looks, it becomes one or is forgotten. Runs once per tick.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed: what these eight are for is a guess)
H3_REPLACE_INT(824F7CB0, waiting_bodies_update, {
    constexpr uint32_t kPlaces = 8, kPlaceSize = 16;
    // An entry {+1020 object, +1024 character, +1028 bits, +1030 ticks left, +1032 how far players have to be}
    constexpr uint32_t kObject = 1020, kCharacter = 1024, kBits = 1028, kTicksLeft = 1030, kDistance = 1032;
    constexpr uint32_t kWantsActor = 1, kWaits = 2;
    constexpr uint32_t kEighthOfTurn = 0x82029244;  // 0.7853982: 45 degrees
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 384);
    const uint32_t way = frame.Address(0), search = frame.Address(16), marker = frame.Address(32), head = frame.Address(144);
    const auto Globals = [&] { return TlsSlot(ctx, tls::kAiGlobals); };
    if (const int32_t pause = Short(Globals() + 34); pause > 0)
        Store16(Globals() + 34, uint32_t(pause - 1));

    for (uint32_t i = 0; i < kPlaces; ++i)
    {
        const auto Entry = [&] { return Globals() + i * kPlaceSize; };
        const auto ClearBit = [&](uint32_t bit) { Store16(Entry() + kBits, Load16(Entry() + kBits) & ~bit); };
        const uint32_t object = Load32(Entry() + kObject);
        if (object == kNone)
            continue;
        ctx.r3.u64 = Load32(Entry() + kCharacter);  // the original has it there already
        const uint32_t data = Data(ctx, object);
        const auto Actor_ = [&] { return Load32(data + 364); };

        // Is the part of the level where it lies asleep, and its actor too (+76 since when, -1 = awake)? Then it doesn't matter who looks
        bool atOnce = false;
        uint32_t root = object;
        for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
            root = next;
        if ((Load8(ObjectEntry(ctx, root) + 2) & 1) == 0 && (Actor_() == kNone || Load32(Actor(ctx, Actor_()) + 76) != kNone))
        {
            atOnce = true;
            Store16(Entry() + kBits, Load16(Entry() + kBits) | kWantsActor | kWaits);
            Store16(Entry() + kTicksLeft, 0xFFFF);
            StoreFloat(Entry() + kDistance, Real(kZero));
        }

        if ((Load32(data + 276) >> 2 & 1) == 0)
            ClearBit(kWantsActor);
        else
        {
            // It lies on the ground. May it get up again? Either this was asked for, or its kind does so by itself
            const uint32_t entry = Entry(), vitality = Call(ctx, base, character_get_vitality_properties, Load32(entry + kCharacter));
            bool getsUp = (Load16(entry + kBits) & kWantsActor) != 0;
            if (!getsUp && vitality != 0 && (Load32(vitality) & 1) != 0)
                getsUp = True(Call(ctx, base, object_is_forgotten, object));
            if (getsUp)
            {
                // Does it lie on its back (1) or on its front (2)?
                uint32_t side = 2;
                const uint32_t found = Call(ctx, base, object_markers_get, object, names::kBody, marker, 1u, 0u);
                if (int16_t(found) > 0)
                {
                    const double sum = Single(Real(marker + 64) + Real(marker + 60));
                    if (Single(sum * Real(kZero) + Real(marker + 68)) > Real(kZero))
                        side = 1;
                }
                const uint32_t team = uint32_t(int32_t(int16_t(Load32(data + 376))));
                if (Call(ctx, base, body_stand_up_again, object, team, side, uint32_t(Load16(data + 1712))) != kNone)
                    ClearBit(kWantsActor);
            }
        }

        if ((Load16(Entry() + kBits) & kWaits) == 0 || Actor_() == kNone)
            continue;
        // Is a player near, or does one look at it?
        bool isAlone = true;
        const auto StopWaiting = [&] {
            ClearBit(kWaits);
            Store16(Entry() + kTicksLeft, 0);
        };
        if (!atOnce)
        {
            const double distance = Real(Entry() + kDistance);
            Store32(search + 12, kNone);
            Store32(search + 8, kNone);
            Store32(search + 4, TlsSlot(ctx, kPlayers));
            const auto NextPlayer = [&] {
                const uint32_t player = Call(ctx, base, data_iterator_next, search + 4);
                Store32(search, player);
                return player;
            };
            while (const uint32_t player = NextPlayer())
            {
                const uint32_t unit = Load32(player + 40);
                if (unit == kNone)
                    continue;
                const uint32_t unitData = Data(ctx, unit);
                Call(ctx, base, object_markers_get, unit, names::kHead, head, 1u, 0u);
                Subtract(way, data + 32, head + 96);
                Call(ctx, base, vector3d_normalize, way);
                const double length = ctx.f1.f64;
                if (length < distance)
                {
                    StopWaiting();
                    isAlone = false;
                    break;
                }
                // The angle in which it would be seen: half of its size at that distance, and 45 degrees for half of the picture
                const double looks = Along(way, unitData + 412);
                ctx.f1.f64 = Real(data + 44);
                ctx.f2.f64 = length;
                Call(ctx, base, game_atan2);
                ctx.f1.f64 = Single(Single(ctx.f1.f64) + Real(kEighthOfTurn));
                Call(ctx, base, math_cosine);
                if (looks > Single(ctx.f1.f64))
                {
                    isAlone = false;
                    break;
                }
            }
        }
        // Nobody: the character ends now
        if (isAlone && True(Call(ctx, base, actor_teleport_back, Actor_())))
            StopWaiting();
        if (const int32_t left = Short(Entry() + kTicksLeft); left > 0)
        {
            Store16(Entry() + kTicksLeft, uint32_t(left - 1));
            if (left == 1)
                ClearBit(kWaits);
        }
    }
    return ctx.r3.u32;
})

// Lets a driver wait for a player who wants to get in: one who comes near, looks at the vehicle or runs towards it. The actor remembers for
// whom it waits, for how long the player has been there, and for how long they haven't cared.
//   In:  r3 actor {+1360 vehicle, +1420 for whom it waits: 0 to 3 or -1, +1422 ticks near, +1424 ticks without interest}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824FAE50, driver_wait_for_player, {
    constexpr uint32_t kLocalPlayerSize = 44, kWhom = 1420, kNear = 1422, kBored = 1424;
    constexpr uint32_t kTypesWithSeats = 0b1'0000'1011;  // of a vehicle's physics
    constexpr uint32_t kTwo = 0x820242D8, kCosine30 = 0x82022160, kFastRise = 0x8205897C;  // 2, 0.866, 7.46: makes 0.866..1 to 0..1
    constexpr uint32_t kOneAndMore = 0x82022C0C, kThreeAndMore = 0x82022BC4;               // 2.5, 3.5
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    const uint32_t speed = frame.Address(24), way = frame.Address(40), closing = frame.Address(56), origin = frame.Address(72);
    const uint32_t ownSpeed = frame.Address(88), looks = frame.Address(104), search = frame.Address(128);
    const auto Forget = [&] {
        Store16(actor + kWhom, 0xFFFF);
        Store16(actor + kNear, 0);
        Store16(actor + kBored, 0);
    };
    const auto Vehicle = [&] { return Load32(actor + 1360); };
    const auto MayWait = [&] {
        if (Load32(actor + 20) == kNone || Vehicle() == kNone)
            return false;
        // In the campaign only friends of the players wait
        const uint32_t team = uint32_t(Short(actor + 32));
        if (Load32(TlsSlot(ctx, kGame) + 16) == 1 && team != 1 && True(Call(ctx, base, teams_are_enemies, team, 1u)))
            return false;
        return (ShiftBit(Call(ctx, base, vehicle_get_physics_type, Vehicle())) & kTypesWithSeats) != 0;
    };
    if (!MayWait())
    {
        Forget();
        return ctx.r3.u32;
    }

    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    Store32(search + 4, TlsSlot(ctx, kPlayers));
    const auto NextPlayer = [&] {
        const uint32_t player = Call(ctx, base, data_iterator_next, search + 4);
        Store32(search, player);
        return player;
    };
    while (const uint32_t player = NextPlayer())
    {
        // In the game, and not about to leave
        if ((Load32(player + 4) & 1) == 0 || (Load32(player + 4) & 2) != 0)
            continue;
        // Which of the four at this console is it?
        const uint32_t playerId = Load32(search + 8), isLocal = Call(ctx, base, user_record_find, playerId);
        int32_t place = -1;
        for (int32_t i = 0; i < 4 && place == -1; ++i)
            if (Load32(TlsSlot(ctx, tls::kAiPlayerStates) + uint32_t(i) * kLocalPlayerSize) == playerId)
                place = i;
        const int32_t longEnough = int16_t(Ticks(ctx, kTwo));
        const auto WaitsForHim = [&] { return Short(actor + kWhom) == place; };

        // Says whether it goes on waiting for this player
        const auto Update = [&] {
            if (isLocal == 0 || True(Call(ctx, base, teams_are_enemies, uint32_t(Short(actor + 32)), Load32(player + 312))))
                return false;
            if (Load32(player + 40) == kNone || (Short(actor + kWhom) != -1 && !WaitsForHim()))
                return false;
            // They must not sit anywhere yet
            if (Load16(Data(ctx, Load32(player + 40)) + 582) != 0xFFFF)
                return false;
            Call(ctx, base, object_get_orientation, Load32(player + 40), looks, 0u);
            const uint32_t unit = Load32(player + 40);
            Call(ctx, base, object_get_origin, unit, origin);
            Subtract(way, actor + 856, origin);
            Call(ctx, base, vector3d_normalize, way);
            const double distance = ctx.f1.f64;
            const bool wasNearLong = WaitsForHim() && Short(actor + kNear) > longEnough;
            if (!(distance > Real(kZero)))
                return true;

            // How fast they come, by themselves and as seen from the vehicle
            const uint32_t known = Call(ctx, base, actor_find_prop_of_object, handle, unit, 0u, 0u);
            Call(ctx, base, object_get_velocities, Load32(player + 40), speed, 0u);
            Call(ctx, base, object_get_velocities, Vehicle(), ownSpeed, 0u);
            Subtract(closing, speed, ownSpeed);
            double comes = Real(kZero), directly = Real(kZero), interest = Real(kZero);
            Call(ctx, base, vector3d_normalize, speed);
            if (ctx.f1.f64 > Real(kZero))
                comes = Along(speed, way);
            Call(ctx, base, vector3d_normalize, closing);
            if (ctx.f1.f64 > Real(kZero))
                if (const double relative = Along(closing, way); relative > comes)
                    comes = relative;
            // The upper half of this byte says how much it knows of them. Somebody whom it has never noticed counts too
            const bool counts = known == kNone || Byte(TlsElement(ctx, kProps, known, 60) + 30) >= 16;

            bool wantsIn = false;
            if (distance < Real(kFifteen))
            {
                if (counts)
                {
                    directly = Along(looks, way);
                    if (directly > Real(kCosine30))
                        interest = Single(Single(directly - Real(kCosine30)) * Real(kFastRise));
                    else if (distance < Real(kOne))
                        interest = Real(kOne);
                    if (!wasNearLong && distance > Real(kThreeAndMore) && comes < Real(kHalf))
                        interest = Real(kZero);
                }
                if (wasNearLong)
                {
                    if (distance < Real(kOneAndMore))
                        interest = Single(interest + Real(kOne));
                    else if (!(distance > Real(kThreeAndMore)))
                    {
                        double beyond = Single(distance - Real(kOneAndMore));
                        if (!(beyond > Real(kZero)))
                            beyond = Real(kZero);
                        interest = Single(Single(Real(kOne) - beyond) + interest);
                    }
                    if (comes > Real(kHalf))
                        interest = Single(interest + Real(kOne));
                }
                wantsIn = interest > Real(kZero);
            }
            bool goesOn = true;
            if (wantsIn)
            {
                if (Short(actor + kWhom) == -1)
                {
                    // The first moment
                    Store16(actor + kNear, 0);
                    Store16(actor + kBored, 0);
                    Store16(actor + kWhom, uint32_t(place));
                }
                else if (WaitsForHim())
                {
                    if (const int32_t bored = Short(actor + kBored); bored > 0)
                        Store16(actor + kBored, uint32_t(bored - 2));
                    Store16(actor + kWhom, uint32_t(place));
                }
            }
            else if (WaitsForHim())
            {
                // Counts twice when they go away
                Store16(actor + kBored, Load16(actor + kBored) + (comes < Real(kZero) ? 2u : 1u));
                const int32_t bored = Short(actor + kBored), near = Short(actor + kNear);
                if (bored > Ticks(ctx, kFourth) || (bored > near && near < longEnough))
                    goesOn = false;
            }
            if (WaitsForHim())
            {
                const bool isClear = directly > Real(kCosine30) && distance < Real(kOneAndMore);
                Store16(actor + kNear, Load16(actor + kNear) + (isClear ? 2u : 1u));
            }
            return goesOn;
        };
        if (!Update() && WaitsForHim())
            Forget();
    }
    return ctx.r3.u32;
})

// Ends a command script of an actor, and lets the script of the level that waits for it go on.
//   In:  r3 actor; r4 command script {+12 thread, +16 the actor's next script, +22 ends its thread too, +278 and +279 what it had started}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824FBE40, actor_end_command_script, {
    // What the unit does because of the script
    constexpr uint32_t kIsMovedFromOutside = 9, kPlaysAnimation = 11, kOwnThread = 4;
    const uint32_t handle = ctx.r3.u32, scriptId = ctx.r4.u32;
    const uint32_t actor = Actor(ctx, handle), script = Script(ctx, scriptId);
    GuestFrame frame(ctx, base, 64);
    if (Load32(script + 12) != kNone)
    {
        const uint32_t thread = TlsElement(ctx, tls::kScriptThreads, Load32(script + 12), kThreadSize);
        if (Call(ctx, base, ai_handle_get_actor, Load32(thread + 32)) == handle)
            Store32(thread + 32, 0);
        if (Load8(thread + 28) == kOwnThread || Load8(script + 22) != 0)
            Call(ctx, base, hs_thread_wait_clear, Load32(script + 12));
    }
    // Stop the animation that it had asked for
    const auto UnitDoes = [&](uint32_t what) {
        const uint32_t unit = Load32(actor + 20);
        return unit != kNone && UnitState(Data(ctx, unit)) == what;
    };
    if (Load8(script + 278) != 0 && UnitDoes(kIsMovedFromOutside))
        Call(ctx, base, actor_tell_unit_alertness, handle);
    else if (Load8(script + 279) != 0 && UnitDoes(kPlaysAnimation))
        Call(ctx, base, unit_begin_plain_task, Load32(actor + 20), 2u);
    // Take it out of the actor's chain
    for (uint32_t link = actor + 2688; Load32(link) != kNone; link = Script(ctx, Load32(link)) + 16)
        if (Load32(link) == scriptId)
        {
            Store32(link, Load32(script + 16));
            break;
        }
    if (Load32(actor + 2692) == scriptId)
        Store32(actor + 2692, kNone);
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kCommandScripts), scriptId);
})

// Takes an actor for a scene that a script of the level plays, unless it does something at least as important.
//   In:  r3 handle: the actor
//        r4 thread: the script's thread
//        r5 waits: 1 if that waits for the actor
//        r6 priority: how important the scene is (2 bytes)
//   Out: r3 = the new command script, or NONE
// (name unconfirmed)
H3_REPLACE_INT(824FC080, actor_take_for_scene, {
    const uint32_t handle = ctx.r3.u32, thread = ctx.r4.u32, waits = ctx.r5.u32, priority = ctx.r6.u32;
    bool isFree = true;
    // Look at all command scripts that the actor has now
    for (uint32_t id = Load32(Actor(ctx, handle) + 2688); id != kNone && isFree; id = Load32(Script(ctx, id) + 16))
        isFree = Load32(Script(ctx, id) + 12) != thread && Short(Script(ctx, id) + 32) < int16_t(priority);
    GuestFrame frame(ctx, base, 48);
    uint32_t taken = kNone;
    if (isFree)
        taken = Call(ctx, base, actor_begin_command_script, handle, kNone, thread);
    if (taken == kNone)
    {
        // Nobody to wait for: let the thread go on
        if (True(waits))
            Call(ctx, base, hs_thread_wait_clear, thread);
    }
    else
    {
        const uint32_t script = Script(ctx, taken);
        Store8(script + 22, waits);
        Store8(script + 20, 1);
        Store16(script + 32, priority);
    }
    return taken;
})

// Says how well an actor fits a role in a scene. It has to be free, and to be able to speak with the voice that the role wants.
//   In:  r3 handle: the actor
//        r4 thread: the script's thread
//        r5 priority: how important the scene is
//        r6 role: {.., +4 how many voices fit, +8 which}, or 0
//        r7 cast: who has a role already: {10 actors, 10 marks, 10 voices, ..}
//        r8 count: how many of these (2 bytes)
//        r9 voiceAt: where to put the voice, or 0
//        r10 numberAt: where to put the number of the voice in the list of its character, or 0
//        on the stack isFreeAt: where to put 1 if it is free, or 0
//   Out: f1 = how well, 0: not at all
// (name unconfirmed)
H3_REPLACE_FLOAT(824FC188, scene_role_rate_actor, {
    const uint32_t handle = ctx.r3.u32, role = ctx.r6.u32, cast = ctx.r7.u32, voiceAt = ctx.r9.u32, numberAt = ctx.r10.u32;
    const uint32_t thread = ctx.r4.u32, priority = ctx.r5.u32, isFreeAt = Load32(ctx.r1.u32 + 84);
    const int32_t count = int16_t(ctx.r8.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t isBusy = frame.Address(0);
    Store8(isBusy, 0);
    if (voiceAt != 0)
        Store32(voiceAt, 0);
    if (numberAt != 0)
        Store16(numberAt, 0xFFFF);
    if (isFreeAt != 0)
        Store8(isFreeAt, 0);
    const double none = Real(kZero);
    // Nobody plays two roles
    for (int32_t i = 0; i < count; ++i)
    {
        if (Load32(cast + uint32_t(i) * 4) == handle)
            return none;
    }
    // Does it do something that is more important?
    if (!True(Call(ctx, base, actor_command_scripts_allow, handle, thread, priority, isBusy)))
        return none;
    const uint32_t actor = Actor(ctx, handle);
    if (isFreeAt != 0)
        Store8(isFreeAt, 1);
    // It needs a body
    if (Load32(actor + 20) == kNone)
        return none;

    // Which voice? Best is the one that it has. Otherwise one that its kind of character could have
    bool fits = false, isOwn = false;
    if (role == 0 || int32_t(Load32(role + 4)) <= 0)
        fits = isOwn = true;
    else
    {
        const auto Wanted = [&](int32_t i) { return Load32(Load32(role + 8) + uint32_t(i) * 24); };
        const auto WantedCount = [&] { return int32_t(Load32(role + 4)); };
        const auto IsTaken = [&](uint32_t voice) {
            for (int32_t i = 0; i < count; ++i)
                if (Load32(cast + uint32_t(i + 20) * 4) == voice)
                    return true;
            return false;
        };
        const uint32_t data = Data(ctx, Load32(actor + 20)), dialogue = data + uint32_t(Short(data + 1022));
        if (Load32(dialogue) != kNone)
        {
            const uint32_t own = Load32(dialogue + 4);
            if (!IsTaken(own))
            {
                for (int32_t i = 0; i < WantedCount() && !fits; ++i)
                {
                    if (Wanted(i) == own)
                    {
                        fits = isOwn = true;
                        Store32(voiceAt, own);
                    }
                }
            }
            const uint32_t voices = fits ? 0 : ListOfCharacter(Load32(actor + 92), 96);
            // Not its own voice: is there one in the list of its character that fits?
            if (voices != 0 && int32_t(Load32(voices)) > 0)
            {
                for (int32_t i = 0; i < WantedCount() && !fits; ++i)
                {
                    if (IsTaken(Wanted(i)))
                        continue;
                    const uint32_t wanted = Wanted(i);
                    for (int32_t number = 0; number < int32_t(Load32(voices)) && !fits; ++number)
                    {
                        if (const uint32_t voice = Load32(voices + 4) + uint32_t(number) * 24; Load32(voice + 16) == wanted)
                        {
                            fits = true;
                            Store32(voiceAt, Load32(voice + 16));
                            Store16(numberAt, uint32_t(number));
                        }
                    }
                }
            }
        }
    }

    double rating = none;
    if (fits)
    {
        // Important ones first, and those that have something to say
        Call(ctx, base, unit_get_importance, Load32(actor + 20));
        rating = Single(ctx.f1.f64 + Real(kTenth));
        const uint32_t speech = ListOfCharacter(Load32(Actor(ctx, handle) + 92), 108);
        if (speech != 0 && Short(speech + 6) > 0 && isOwn)
            rating = Single(rating + Real(kFifth));
    }
    // Rather not one that has to stop another scene for this
    if (Load8(isBusy) != 0)
        rating = Single(rating * Real(kHalf));
    if (isOwn)
        return Single(rating + Real(kOne));
    return rating;
})

// Finds all the ways to give the roles of a scene to a group of actors, up to a limit: tries each actor in one role, and calls itself for
// the next role.
//   In:  r3 thread: the script's thread
//        r4 someAreEnough: 1 if it is enough to fill only some roles
//        r5 priority: how important the scene is
//        r6 roles: list of the roles
//        r7 count: how many (2 bytes)
//        r8 index: which role (2 bytes)
//        r9 casts: list of the ways, 144 bytes each: {10 actors, 10 marks, 10 voices, +120 numbers of voices, +140 how many}
//        r10 foundAt: how many ways there are
//        on the stack limit: how many ways fit; group: the group; playable: bits of the roles that somebody could play; freeAt: where to
//          put how many are free, or 0
//   Out: r3 = 1 if somebody could play this role
// (name unconfirmed)
H3_REPLACE_INT(824FC588, scene_find_casts, {
    const uint32_t thread = ctx.r3.u32, someAreEnough = ctx.r4.u32, priority = ctx.r5.u32, roles = ctx.r6.u32, count = ctx.r7.u32;
    const uint32_t index = ctx.r8.u32, casts = ctx.r9.u32, foundAt = ctx.r10.u32;
    const uint32_t limit = Load16(ctx.r1.u32 + 86), group = Load32(ctx.r1.u32 + 92), playable = Load32(ctx.r1.u32 + 100);
    const uint32_t freeAt = Load32(ctx.r1.u32 + 108);
    const uint32_t role = uint32_t(int32_t(int16_t(index)));
    const bool isLast = int32_t(role) + 1 >= int16_t(count);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t isFree = frame.Address(32), number = frame.Address(36), voice = frame.Address(40), search = frame.Address(48);
    const uint32_t lastArgument = frame.Address(4);  // on the stack, for the next function
    const auto Cast = [&] { return casts + uint32_t(Short(foundAt)) * kCastSize; };
    const auto FirstActor = [&] {
        Call(ctx, base, ai_reference_search_begin, group, search);
        return Call(ctx, base, squad_actors_iterator_next, search);
    };
    const auto NextActor = [&] { return Call(ctx, base, squad_actors_iterator_next, search); };
    uint32_t cast = Cast(), free = 0;
    bool isPlayable = false;

    // How many could play at all?
    if (freeAt != 0 && group != kNone)
    {
        for (uint32_t found = FirstActor(); found != 0; found = NextActor())
        {
            Store8(isFree, 0);
            Store32(lastArgument, isFree);
            Call(ctx, base, scene_role_rate_actor, Load32(search), thread, priority, 0u, 0u, kNone, 0u, 0u);
            if (Load8(isFree) != 0)
                ++free;
        }
    }
    if (group != kNone)
    {
        for (uint32_t found = FirstActor(); found != 0; found = NextActor())
        {
            if (Short(foundAt) >= int16_t(limit))
                break;
            Store32(lastArgument, 0);
            Call(ctx, base, scene_role_rate_actor, Load32(search), thread, priority, Load32(roles + role * 4), cast, index, voice, number);
            const double mark = ctx.f1.f64;
            // This one can't play the role
            if (!(mark > Real(kZero)))
                continue;
            const uint32_t bits = playable + uint32_t(int32_t(role) >> 5) * 4;
            // Note who it would be, and how well they fit
            Store32(bits, Load32(bits) | 1u << (role & 31));
            StoreFloat(cast + (role + 10) * 4, mark);
            Store32(cast + role * 4, Load32(search));
            Store32(cast + (role + 20) * 4, Load32(voice));
            Store16(cast + (role + 60) * 2, Load16(number));
            isPlayable = true;

            // The other roles. If they can be filled, the ways are in the list already
            bool isWay = isLast;
            if (!isLast)
            {
                Store32(frame.Address(20), playable);
                Store32(frame.Address(12), group);
                Store16(frame.Address(6), limit);
                Store32(frame.Address(28), 0);
                const uint32_t next = uint32_t(int32_t(int16_t(role + 1)));
                if (True(Call(ctx, base, scene_find_casts, thread, someAreEnough, priority, roles, count, next, casts, foundAt)))
                    cast = Cast();
                else
                    isWay = True(someAreEnough);
            }
            // Nobody for the rest of the roles: try the next actor in this one
            if (!isWay)
                continue;
            Store16(cast + 140, role + 1);
            Store16(foundAt, Load16(foundAt) + 1);
            if (Short(foundAt) >= int16_t(limit))
                break;
            // The next way begins like this one
            cast = Cast();
            Call(ctx, base, memory_copy, cast, cast - kCastSize, kCastSize);
        }
    }
    if (freeAt != 0)
        Store16(freeAt, free);
    return isPlayable ? 1 : 0;
})

// Chooses who of a group plays the roles of a scene, and takes them for it. This is what the script function "vs_cast" does.
//   In:  r3 thread: the script's thread
//        r4 group: the group of actors
//        r5 waits: 1 if the thread waits for them
//        r6 priority: how important the scene is
//        r7 names: names of the roles
//        r8 count: how many (2 bytes)
//   Out: r3 = 1 if all are there
// (name unconfirmed)
H3_REPLACE_INT(824FC878, scene_cast_roles, {
    constexpr uint32_t kMostWays = 50;
    const uint32_t thread = ctx.r3.u32, group = ctx.r4.u32, waits = ctx.r5.u32, priority = ctx.r6.u32, names = ctx.r7.u32;
    const uint32_t count = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 7440);
    const uint32_t foundAt = frame.Address(32), freeAt = frame.Address(34), playable = frame.Address(36), search = frame.Address(48);
    const uint32_t roles = frame.Address(64), casts = frame.Address(112);
    // The scripts that this thread has started before don't count any more
    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    Store32(search + 4, TlsSlot(ctx, tls::kCommandScripts));
    const auto NextScript = [&] {
        const uint32_t script = Call(ctx, base, data_iterator_next, search + 4);
        Store32(search, script);
        return script;
    };
    while (const uint32_t script = NextScript())
        if (Load32(script + 12) == thread)
            Store16(script + 30, 0xFFFF);

    // The level names a tag that says for each role which voices fit
    const auto FindRoles = [&] {
        const uint32_t level = Load32(kScenario);
        if (int32_t(Load32(level + 1636)) <= 0 || Load32(Load32(level + 1640) + 12) == kNone)
            return false;
        const uint32_t list = TagData(Load32(Load32(level + 1640) + 12));
        for (int32_t i = 0; i < int16_t(count); ++i)
        {
            const uint32_t name = Load32(names + uint32_t(i) * 4);
            uint32_t role = 0;
            for (int32_t k = 0; name != 0 && role == 0 && k < int32_t(Load32(list)); ++k)
                if (Load32(Load32(list + 4) + uint32_t(k) * 20) == name)
                    role = Load32(list + 4) + uint32_t(k) * 20;
            if (name != 0 && role == 0)
                return false;
            Store32(roles + uint32_t(i) * 4, role);
        }
        return true;
    };
    const auto PlayersIn = [](uint32_t cast) { return Short(cast + 140); };
    const auto ChooseCast = [&]() -> uint32_t {
        Store16(foundAt, 0);
        Store16(freeAt, 0);
        Store32(playable, 0);
        for (uint32_t i = 0; i < kMostWays; ++i)
            Store16(casts + i * kCastSize + 140, 0);
        const auto Find = [&](uint32_t someAreEnough, uint32_t putFreeAt) {
            Store32(frame.Address(12), group);
            Store32(frame.Address(20), playable);
            Store32(frame.Address(28), putFreeAt);
            Store16(frame.Address(6), kMostWays);
            Call(ctx, base, scene_find_casts, thread, someAreEnough, priority, roles, count, 0u, casts, foundAt);
        };
        // First all roles. If nobody waits, it is enough to have some of them
        Find(0, freeAt);
        if (Load16(foundAt) == 0 && !True(waits))
            Find(1, 0);
        // The way with the highest sum of marks
        uint32_t best = 0;
        double bestSum = Real(kZero);
        for (int32_t i = 0; i < Short(foundAt); ++i)
        {
            const uint32_t cast = casts + uint32_t(i) * kCastSize;
            double sum = Real(kZero);
            for (int32_t k = 0; k < PlayersIn(cast); ++k)
                sum = Single(Real(cast + uint32_t(k + 10) * 4) + sum);
            if (sum > bestSum)
            {
                bestSum = sum;
                best = cast;
            }
        }
        return best;
    };

    bool isDone = false;
    if (const uint32_t cast = FindRoles() ? ChooseCast() : 0; cast != 0)
    {
        // Those who play a role with another voice than their own get that voice
        for (int32_t i = 0; i < PlayersIn(cast); ++i)
        {
            const uint32_t actor = Actor(ctx, Load32(cast + uint32_t(i) * 4)), voice = Load32(cast + uint32_t(i + 20) * 4);
            const int32_t number = Short(cast + uint32_t(i + 60) * 2);
            const uint32_t data = Data(ctx, Load32(actor + 20)), dialogue = data + uint32_t(Short(data + 1022));
            // It is their own voice, or the role wants none
            if (Load32(dialogue + 4) == voice || voice == 0 || number == -1)
                continue;
            const uint32_t voices = ListOfCharacter(Load32(actor + 92), 96);
            if (number < 0 || number >= int32_t(Load32(voices)))
                continue;
            Store32(dialogue, Load32(Load32(voices + 4) + uint32_t(number) * 24 + 12));
            Store32(dialogue + 4, voice);
        }
        isDone = true;
        for (int32_t i = 0; i < PlayersIn(cast) && isDone; ++i)
        {
            // Each of them gets a script, which knows its role by its number, from 1 on
            const uint32_t script = Call(ctx, base, actor_take_for_scene, Load32(cast + uint32_t(i) * 4), thread, waits, priority);
            // One of them can't come any more, so there is no scene
            if (script == kNone)
                isDone = false;
            else
                Store16(Script(ctx, script) + 30, uint32_t(i + 1));
        }
    }
    // Not everybody can come: then the thread doesn't have to wait for them either
    if (!isDone && True(waits))
        EndWaiting(ctx, thread);
    return isDone ? 1 : 0;
})

// Makes a new AI character: takes a free place in the table of actors and gives each of its values a start.
//   In:  r3 character (tag)
//   Out: r3 = the new actor, or NONE if there is no free place
// (name unconfirmed)
H3_REPLACE_INT(824FD748, actor_new, {
    constexpr uint32_t kStartNumber = 0x8272D274;
    constexpr uint32_t kFloodForms = 1 << 20 | 1 << 21 | 1 << 22;  // kinds of actors that can change their form
    const uint32_t character = ctx.r3.u32;
    if (character == kNone)
        return kNone;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t handle = Call(ctx, base, datum_new, TlsSlot(ctx, kActors));
    if (handle == kNone)
        return kNone;
    const uint32_t actor = Actor(ctx, handle);
    const uint32_t general = Call(ctx, base, character_get_general_properties, character);
    // Ways to say what many values start with. "Nothing" is -1: no object, no place, no number
    using Places = std::initializer_list<uint32_t>;
    const auto Bytes = [&](uint32_t value, Places places) { for (const uint32_t at : places) Store8(actor + at, value); };
    const auto Shorts = [&](uint32_t value, Places places) { for (const uint32_t at : places) Store16(actor + at, value); };
    const auto Words = [&](uint32_t value, Places places) { for (const uint32_t at : places) Store32(actor + at, value); };
    const auto Floats = [&](uint32_t valueAt, Places places) { for (const uint32_t at : places) StoreFloat(actor + at, Real(valueAt)); };
    const auto Vectors = [&](uint32_t valueAt, Places places) { for (const uint32_t at : places) Copy(actor + at, valueAt, 12); };

    // Who it is, to which unit, squad and group it belongs (none yet), and since when it is there
    Store32(actor + 92, character);
    Store8(actor + 7, Load32(general) & 1);  // is it a flock of small creatures?
    Store16(actor + 4, Load16(general + 4));
    Store32(actor + 68, Load32(TlsSlot(ctx, kGameTime) + 12));
    Store8(actor + 8, 1);
    Bytes(0, { 9, 10, 12, 34 });
    Shorts(0, { 42, 44, 46, 62, 64, 88, 90 });
    Shorts(kNone, { 40, 58 });
    Words(kNone, { 20, 24, 36, 48, 72, 76, 80, 84, 96, 100, 108 });
    Floats(kZero, { 16, 104 });
    // What it has to do
    Store32(actor + 1488, Load32(kStartNumber));
    Bytes(0, { 1445, 1446, 1508 });
    Shorts(0, { 1448 });
    Shorts(kNone, { 1460 });
    Words(kNone, { 1180, 1452, 1456 });
    Call(ctx, base, actor_recent_values_reset, handle);

    // How alert it is: asleep until it has heard of somebody
    Store16(actor + 768, 3);
    Store16(actor + 770, 1);
    Store32(actor + 772, 0);
    Bytes(0, { 820, 821, 822, 823, 824, 826, 829, 830, 831, 832, 833, 834, 835 });
    Store8(actor + 825, Load32(general) >> 1 & 1);  // can it fly?
    Store8(actor + 838, 0xFF);
    Shorts(kNone, { 840, 842 });
    // Its behaviors: none runs
    Call(ctx, base, memory_fill, actor + 116, 0u, 512u);
    const uint32_t behavior = actor + uint32_t(Short(actor + 628));
    Store16(behavior + 116, 0xFFFF);
    Store32(behavior + 124, kNone);
    Store16(behavior + 120, 0);
    Shorts(kNone, { 628, 630, 632, 634, 636, 638, 640, 642, 644 });
    // The first of them: 142 is what flocks do
    Call(ctx, base, actor_behavior_begin, handle, 0u, Load8(actor + 7) != 0 ? 142u : 1u, 0u);
    for (uint32_t i = 0; i < 14; ++i)
        Store32(actor + 712 + i * 4, kNone);
    Words(kNone, { 776, 784, 792, 800, 808 });
    Store32(actor + 816, 0);
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t entry = actor + 648 + i * 16;
        Store16(entry, 0xFFFF);
        Store32(entry + 12, 0);
        Store32(entry + 8, kNone);
        Store16(entry + 2, 0xFFFF);
        Store32(entry + 4, 0);
    }

    // Scripts, vehicle, and where it sits
    Bytes(0, { 899, 900, 901, 916, 1020 });
    Shorts(0, { 908 });
    Shorts(kNone, { 936, 938, 1352, 1354, 1356 });
    Words(kNone, { 904, 912, 1344, 1348, 1440, 2688, 2692 });
    Words(0, { 1428, 1432, 1436 });
    // Where it wants to go and where it stands
    Words(0, { 1672, 1680 });
    Bytes(0, { 1676, 1677 });
    Shorts(0, { 1678 });
    Vectors(kZeroVector, { 1684 });
    Shorts(kNone, { 1696, 1698, 1716, 1718 });
    Words(kNone, { 1700, 1892 });
    Vectors(kForwardVector, { 1704 });
    Bytes(0, { 1836 });
    Shorts(0, { 1828, 1896, 2012, 2014 });
    Call(ctx, base, destination_initialize, actor + 1724);
    // How it moves and to where it looks
    Store32(actor + 1720, 0x08008800);
    Floats(kZero, { 2332, 2472 });
    Floats(kOne, { 2328 });
    Store16(actor + 2314, 1);
    Shorts(0, { 2052, 2054, 2102, 2132, 2194, 2308, 2312, 2316, 2318, 2320, 2322, 2340, 2366, 2496 });
    Words(0, { 2360 });
    Words(kNone, { 2124, 2128, 2136, 2196, 2216, 2220, 2224, 2228, 2248, 2268, 2336, 2344, 2368, 2500, 2520, 2560 });
    Vectors(kForwardVector, { 2200, 2232, 2252, 2272, 2284, 2296 });
    Shorts(kNone, { 2212, 2214, 2244, 2246, 2264, 2266 });
    Call(ctx, base, memory_fill, actor + 2140, 0u, 52u);
    Shorts(kNone, { 2164 });
    Vectors(kZeroVector, { 2040, 2584 });
    Bytes(0, { 2580 });
    // Whom it fights, and what it knows about that one
    Shorts(0, { 1064, 1144, 1150, 1188 });
    Shorts(kNone, { 1072, 1120, 1122, 1136, 1138, 1142, 1190, 1216 });
    Words(0, { 1200 });
    Words(kNone, { 1060, 1068, 1108, 1152, 1192, 1196, 1204, 1208, 1212 });
    Bytes(0, { 1146, 1147, 1148, 1218 });
    Floats(kZero, { 1112 });
    Vectors(kZeroVector, { 1124 });
    for (uint32_t i = 0; i < 4; ++i)
        Words(kNone, { 1076 + i * 8, 1080 + i * 8 });
    for (uint32_t i = 0; i < 3; ++i)
    {
        Store32(actor + 1028 + i * 8, kNone);
        Store32(actor + 1032 + i * 8, 0);
    }
    Store32(actor + 1052, 0xFFFF);
    Store32(actor + 1056, 0);
    // What it can turn into
    Shorts(kNone, { 1168, 1170 });
    Bytes(0, { 1165, 1166 });
    Shorts(0, { 1156, 1158, 1160, 1172 });
    uint32_t form = kNone;
    if ((ShiftBit(uint32_t(Short(actor + 4))) & kFloodForms) != 0)
        form = Call(ctx, base, character_get_morph_form, Load32(actor + 92));
    Store16(actor + 1162, form);
    Store8(actor + 1164, 1);
    // Which vehicle it wants. It looks for one for the first time after ten seconds
    Words(kNone, { 1360, 1364, 1388 });
    Shorts(kNone, { 1374, 1378, 1392, 1394, 1396, 1414, 1420 });
    Shorts(0, { 1372, 1376, 1380, 1382, 1406, 1408, 1412, 1422, 1424 });
    Store16(actor + 1398, uint32_t(Short(TlsSlot(ctx, kGameTime) + 4)) * 10);
    Words(0, { 1400 });
    Bytes(0, { 1404, 1405, 1410, 1411 });
    Floats(kZero, { 1416 });
    return handle;
})

// Prepares what a dying character leaves behind: whether its weapon goes on shooting for a moment, how many shots are left in its weapons,
// and whether its grenades are lost. All by chance, as its tag says.
//   In:  r3 actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82502798, actor_prepare_death, {
    constexpr uint32_t kFights = 4, kOnlyWeapon = 0x840000;
    constexpr uint32_t kHalfAsMuch = 5;  // the skull with which the enemies leave less
    constexpr uint32_t kMostChance = 0x82022514, kThree = 0x820242D4;                                // 0.6, 3
    constexpr uint32_t kShortest = 0x82022510, kLongest = 0x8273D02C, kLongerBy = 0x82058B60;       // seconds: 0.8, .., 0.5
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t rounds = frame.Address(0);
    const uint32_t weapon = Call(ctx, base, actor_get_current_weapon_properties, handle);  // how it uses its weapon
    const auto Unit = [&] { return Load32(actor + 20); };
    const auto Chance = [&] { return NextRandomUnit(TlsSlot(ctx, kRandomSeed)); };

    // Those who are in a fight and hold the trigger go on
    const auto KeepsShooting = [&] {
        if (Load16(actor + 768) != kFights || Short(actor + 770) < 3 || Unit() == kNone)
            return false;
        const uint32_t data = Data(ctx, Unit());
        if ((Load32(data + 372) & 1) == 0 || Byte(data + 576) <= 0)
            return false;
        if (HeldWeapon(data, 0) == kNone && HeldWeapon(data, 1) == kNone)
            return false;
        // How likely: 0.1 to 0.6, and four times as likely if it was already about to
        double likely = Real(kTenth);
        if (weapon != 0 && Real(weapon + 96) > Real(kTenth))
            likely = Real(weapon + 96) < Real(kMostChance) ? Real(weapon + 96) : Real(kMostChance);
        if (Load8(actor + 834) != 0 || (Short(actor + 2342) > 0 && Real(actor + 2404) < Real(kThree)))
        {
            double more = Single(likely * Real(kFourth));
            if (more > Real(kMostChance))
                more = Real(kMostChance);
            if (!(likely > more))
                likely = more;
        }
        return Chance() < likely;
    };
    if (KeepsShooting())
    {
        // For how long: as its tag says, or 0.8 to 1.3 seconds
        double seconds;
        if (weapon != 0 && Real(weapon + 100) != Real(kZero))
        {
            const double wanted = Real(weapon + 100);
            if (wanted > Real(kShortest))
                seconds = wanted < Real(kLongest) ? wanted : Real(kLongest);
            else
                seconds = Real(kShortest);
        }
        else
            seconds = Single(Chance() * Real(kLongerBy) + Real(kShortest));
        const uint32_t data = Data(ctx, Unit());
        Store32(data + 572, kOnlyWeapon);
        const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        const int32_t ticks = int16_t(ppc::Fctiwz(Single(perSecond * seconds + Real(kHalf))));
        Store32(data + 568, uint32_t(ticks));
        Store8(data + 576, uint32_t(ticks));
    }

    if (Unit() != kNone)
    {
        const uint32_t data = Data(ctx, Unit());
        const uint32_t grenades = Call(ctx, base, character_get_grenade_properties, Load32(actor + 92), uint32_t(Byte(data + 650)));
        const uint32_t held[2] = { HeldWeapon(data, 0), HeldWeapon(data, 1) };
        // Its grenades: a rule of the game can leave them, and otherwise chance decides
        const uint32_t game = TlsSlot(ctx, kGame);
        const uint32_t rules = Load32(game + 16) == 1 ? Load32(game + 340) : 0;
        if ((rules >> 3 & 1) == 0)
        {
            if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 960) == 0 || (grenades != 0 && Chance() < Real(grenades + 56)))
                Store32(data + 652, 0);
        }
        // Its weapons: those with a battery {+148 least, +152 most}, those with shots {+156 fewest, +158 most}
        for (const uint32_t one : held)
        {
            if (weapon == 0 || one == kNone)
                continue;
            if (Real(weapon + 148) > Real(kZero) || Real(weapon + 152) > Real(kZero))
            {
                const double least = Real(weapon + 148), range = Single(Real(weapon + 152) - least);
                double part = Single(Chance() * range + least);
                if (True(Call(ctx, base, game_skull_is_on, kHalfAsMuch)))
                    part = Single(part * Real(kHalf));
                ctx.f1.f64 = part;
                Call(ctx, base, weapon_set_ammo_fraction, one);
            }
            if (Short(weapon + 156) <= 0 && Short(weapon + 158) <= 0)
                continue;
            const int32_t fewest = Short(weapon + 156), choices = int16_t(Short(weapon + 158) + 1) - fewest;
            const int32_t left = int16_t(NextRandomBelow(TlsSlot(ctx, kRandomSeed), choices) + uint32_t(fewest));
            Store32(rounds, 0);
            Store16(rounds, uint32_t(left));
            if (True(Call(ctx, base, game_skull_is_on, kHalfAsMuch)))
                Store16(rounds, ToWhole(Single(Single(double(left)) * Real(kHalf))));
            Call(ctx, base, weapon_set_rounds, one, rounds);
        }
        if ((ShiftBit(uint32_t(Byte(data + 154))) & 1) != 0)
            Store16(data + 1712, Load32(actor + 48));  // its body still knows its squad
    }
    // One more of its group has died
    if (const uint32_t group = Load32(actor + 108); group != kNone)
    {
        const uint32_t clump = TlsElement(ctx, kActorSquads, group, 264);
        Store16(clump + 82, Load16(clump + 82) + 1);
    }
    return Call(ctx, base, actor_delete, handle, 1u);
})

// Brings an actor to the vehicle that it wants to use: chooses a seat, goes there, and gives up when it takes too long.
//   In:  r3 actor {+1360 vehicle, +1364 whose seat, +1374 which seat, +1376 how far it is: 1 chooses, 2 has chosen, 3 goes, 4 can't get
//        there, +1378 ticks until it chooses, +1380 ticks on the way, +1382 ticks without a reason, +1384 ticks of having chosen}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82503D08, actor_update_boarding, {
    constexpr uint32_t kVehicle = 1360, kBits = 1372, kSeat = 1374, kStep = 1376, kChooseIn = 1378, kOnTheWay = 1380, kNoReason = 1382;
    constexpr uint32_t kChosenFor = 1384, kChooses = 1, kHasChosen = 2, kGoes = 3, kIsBlocked = 4;
    constexpr uint32_t kIsTold = 1 << 1, kBitOfChoice = 1 << 2, kFarAway = 0x82024448;  // 25: five meters or so, squared
    constexpr uint32_t kGoesToVehicle = 102;                                            // a behavior
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    if (Load16(actor + 4) == characters::kMountedWeapon)
        return handle;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t place = frame.Address(0);  // a point, or the search for passengers
    const auto Vehicle = [&] { return Load32(actor + kVehicle); };
    const auto GiveUp = [&] { return Call(ctx, base, actor_set_vehicle_to_enter, handle, kNone, 0u); };
    const auto ClearBit = [&](uint32_t bit) { Store16(actor + kBits, Load16(actor + kBits) & ~bit); };
    const auto ChooseAgain = [&] {
        Store16(actor + kStep, kHasChosen);
        Store16(actor + kChosenFor, 0);
        ClearBit(kBitOfChoice);
    };

    // The vehicle that it has left: it doesn't go back at once
    if (Load32(actor + 1388) != kNone)
    {
        const int32_t left = int16_t(Short(actor + 1394) - 1);
        Store16(actor + 1394, uint32_t(left));
        if (left <= 0)
        {
            Store32(actor + 1388, kNone);
            Store16(actor + 1392, 0xFFFF);
            Store16(actor + 1394, 0xFFFF);
        }
    }
    for (const uint32_t timer : { 1396u, 1398u })
        if (const int32_t left = Short(actor + timer); left > 0)
            Store16(actor + timer, uint32_t(left - 1));

    // Its squad wants it to use a vehicle, but it has nothing to do there: this ends after five seconds
    if (const uint32_t squad = Load32(actor + 48); squad != kNone)
    {
        const bool isWanted = (Vehicle() == kNone && (Load16(TlsElement(ctx, tls::kSquads, squad, kSquadSize) + 2) & 0x800) != 0) ||
                              (Load16(actor + kBits) & kIsTold) != 0;
        const int32_t waited = Short(actor + kNoReason);
        if (isWanted && waited > Ticks(ctx, kFive))
            GiveUp();
        else if (isWanted && Load32(actor + 904) == kNone && Load16(actor + 1420) == 0xFFFF && Short(actor + 770) <= 4)
            Store16(actor + kNoReason, uint32_t(waited + 1));
        else
            Store16(actor + kNoReason, 0);
    }
    if (Vehicle() == kNone)
        return ctx.r3.u32;

    // Is there still a seat for it, and a way to it?
    const bool canBoard = True(Call(ctx, base, actor_can_board_vehicle, handle, Vehicle(), 0u, 1u));
    if (!canBoard)
    {
        if (Short(actor + kStep) > int32_t(kHasChosen))
            ChooseAgain();
        else if (Short(actor + kStep) < int32_t(kHasChosen))
            GiveUp();
    }
    else
    {
        ctx.f1.f64 = Real(kZero);
        const bool isReachable = True(Call(ctx, base, actor_object_reachable, handle, Vehicle(), ctx.r5.u32, 0u));
        if (isReachable && Load16(actor + kStep) == kIsBlocked)
        {
            Store16(actor + kStep, kGoes);
            Store16(actor + kOnTheWay, 0);
            ClearBit(kIsTold);
        }
        else if (!isReachable && Load16(actor + kStep) == kGoes)
            Store16(actor + kStep, kIsBlocked);
    }

    const uint32_t step = Load16(actor + kStep);
    if (step == kGoes)
    {
        const uint32_t team = uint32_t(Short(actor + 32));
        if (!True(Call(ctx, base, actor_can_use_seat, handle, Load32(actor + 1364), uint32_t(Load16(actor + kSeat)), team)))
            ChooseAgain();
        if (Load32(actor + 904) != kNone)
            return ctx.r3.u32;  // it is in already
        // The time counts when the vehicle is far away, or when it does something else
        Call(ctx, base, object_get_origin, Vehicle(), place);
        const double x = Single(Real(place) - Real(actor + 856)), y = Single(Real(place + 4) - Real(actor + 860));
        const double z = Single(Real(place + 8) - Real(actor + 864));
        const double squared = Single(y * y + Single(z * z + Single(x * x)));
        if (squared > Real(kFarAway) || int16_t(Call(ctx, base, actor_find_behavior_depth, handle, kGoesToVehicle)) == -1)
            Store16(actor + kOnTheWay, Load16(actor + kOnTheWay) + 1);
        if (Short(actor + kOnTheWay) >= Ticks(ctx, kTen))
            GiveUp();
    }
    else if (step == kHasChosen)
    {
        const int32_t waited = int16_t(Short(actor + kChosenFor) + 1);
        Store16(actor + kChosenFor, uint32_t(waited));
        if (waited >= Ticks(ctx, kFifteen))
            return GiveUp();
        if (!canBoard)
            return ctx.r3.u32;
        const bool hasSeat = True(Call(ctx, base, actor_vehicle_part_choose, handle));
        // Normally it lets others go first. But if a player sits in there, it hurries
        int32_t wait = int16_t(Ticks(ctx, kFive));
        Call(ctx, base, vehicle_passenger_iterator_new, place, Vehicle());
        while (True(Call(ctx, base, object_passenger_iterator_next, place)))
            if (Load32(Data(ctx, Load32(place + 16)) + 380) != kNone)
            {
                wait = int16_t(Ticks(ctx, kFifth));
                break;
            }
        if (hasSeat && Short(actor + kChosenFor) >= wait)
        {
            Call(ctx, base, actor_take_seat, handle, Load32(actor + 1364), uint32_t(Load16(actor + kSeat)));
            Store16(actor + kStep, kGoes);
            Store16(actor + kOnTheWay, 0);
        }
    }
    else if (step == kChooses)
    {
        Call(ctx, base, actor_vehicle_part_choose, handle);
        if (const int32_t left = Short(actor + kChooseIn); left > 0)
            Store16(actor + kChooseIn, uint32_t(left - 1));
        if (Short(actor + kChooseIn) > 0 || Load16(actor + kSeat) == 0xFFFF)
            return ctx.r3.u32;
        // One that lies on its roof needs enough hands to turn it
        const uint32_t vehicle = Vehicle(), team = uint32_t(Short(actor + 32));
        bool canGo = true;
        if (True(Call(ctx, base, object_is_upended, vehicle)))
        {
            const int32_t helpers = int16_t(Call(ctx, base, object_count_variables, vehicle, team));
            canGo = helpers >= int16_t(Call(ctx, base, vehicle_get_size_class, vehicle));
        }
        if (canGo)
            return Call(ctx, base, vehicle_all_take_seats, Vehicle(), uint32_t(Short(actor + 32)));
        // Look again in half a second
        Store16(actor + kBits, Load16(actor + kBits) | kIsTold);
        Store16(actor + kChooseIn, uint32_t(Ticks(ctx, kHalf)));
    }
    return ctx.r3.u32;
})

// Lets an actor notice what its body does: where it is and to where it looks, whether it flies, which vehicle and which weapon it uses, how
// much life it has, and how scary it is.
//   In:  r3 actor {+20 unit, +840 to +1020 what is noticed}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825044D8, actor_notice_own_body, {
    constexpr uint32_t kIsFlock = 7, kCanFly = 825, kHadControl = 896, kClimbs = 898, kDrives = 899, kIsCarried = 900, kHasTurret = 901;
    constexpr uint32_t kSeatShoots = 902, kFriendNear = 903, kVehicle = 904, kKind = 908, kTurret = 912;
    constexpr uint32_t kOnWall = 7, kLeaps = 8;  // what a body does
    constexpr uint32_t kUnitTypes = 0x1003, kIsVehicle = 1, kGuardian = 5;
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t holder = frame.Address(0), point = frame.Address(16), search = frame.Address(20), area = frame.Address(32);
    const auto Unit = [&] { return Load32(actor + 20); };
    const auto NoticeScariness = [&] {
        const uint32_t scariness = Call(ctx, base, object_get_scariness, Unit());
        StoreFloat(actor + 1000, ctx.f1.f64);
        Store8(actor + 1020, 0);
        return scariness;
    };
    if (Load8(actor + kIsFlock) != 0)
    {
        // A flock of small creatures has no body of its own
        Call(ctx, base, flock_update_middle, Load32(actor + 24));
        return NoticeScariness();
    }
    const uint32_t general = Call(ctx, base, character_get_general_properties, Load32(actor + 92));
    const uint32_t data = Data(ctx, Unit()), carrier = Load32(data + 16);
    const uint32_t carrierData = carrier == kNone ? 0 : Data(ctx, carrier);
    const auto Type = [&] { return Load8(data + 154); };
    const bool isBiped = Type() == 0;

    // Where it is, and whether that is under water
    Call(ctx, base, object_look_state_get, handle, Unit(), actor + 844);
    Call(ctx, base, object_get_aim_target_position, Unit(), point);
    Store16(frame.Address(92), 0xFFFF);
    ctx.f1.f64 = Real(kZero);
    Store8(actor + 897, Call(ctx, base, water_find_at, 1u, point, ctx.r5.u32, area));
    Store8(actor + kCanFly, (Load32(general) & 2) != 0 || (isBiped && Load8(Data(ctx, Unit()) + 1218) == 2) ? 1 : 0);
    Store8(actor + kClimbs, carrier == kNone && UnitState(Data(ctx, Unit())) == kOnWall ? 1 : 0);

    // Its vehicle: the one that carries it, or itself
    const uint32_t vehicleBefore = Load32(actor + kVehicle);
    for (const uint32_t place : { kDrives, kIsCarried, kHasTurret, kSeatShoots, kFriendNear })
        Store8(actor + place, 0);
    Store32(actor + kVehicle, kNone);
    Store16(actor + kKind, 0);
    Store32(actor + kTurret, kNone);
    uint32_t vehicle = kNone;
    if (carrierData != 0 && Load8(carrierData + 154) == kIsVehicle)
        vehicle = carrier;
    else if (Type() == kIsVehicle)
        vehicle = Unit();
    if (vehicle != kNone)
    {
        const uint32_t root = Call(ctx, base, object_or_carrying_vehicle, vehicle), rootData = Data(ctx, root);
        const uint32_t physics = Call(ctx, base, vehicle_get_physics_type, root);
        Store32(actor + kVehicle, root);
        if ((Load32(rootData + 664) == Unit() || Load32(rootData + 364) == handle) && physics != kGuardian)
        {
            // It drives. The vehicle's tag says how it moves: 2 to 5, or 1 for the usual
            Store8(actor + kDrives, 1);
            const uint32_t bits = Load32(TagData(Load32(rootData)) + 780);
            uint32_t kind = 1;
            if ((bits >> 5 & 1) != 0)
            {
                const bool flies = (bits >> 6 & 1) != 0;
                kind = (flies ? 4 : 5) - (bits >> 7 & 1) * 2;
                if (flies)
                    Store8(actor + kCanFly, 1);
            }
            Store16(actor + kKind, kind);
        }
        // Does a player who is its friend sit in there too?
        Store32(search + 8, kNone);
        Store32(search + 4, kNone);
        Store32(search, TlsSlot(ctx, kPlayers));
        const auto NextPlayer = [&] {
            const uint32_t player = Call(ctx, base, data_iterator_next, search);
            Store32(point, player);
            return player;
        };
        while (const uint32_t player = NextPlayer())
        {
            if (Load32(player + 40) == kNone)
                continue;
            if (!True(Call(ctx, base, teams_are_friendly, uint32_t(Short(actor + 32)), Load32(player + 312))))
                continue;
            uint32_t outer = Load32(Data(ctx, Load32(player + 40)) + 16);
            if (outer == kNone)
                continue;
            while (outer != kNone && (Load32(Data(ctx, outer) + 4) >> 26 & 1) != 0)
                outer = Load32(Data(ctx, outer) + 16);
            if (outer == root)
            {
                Store8(actor + kFriendNear, 1);
                break;
            }
        }
    }
    if (vehicleBefore != Load32(actor + kVehicle))
        Call(ctx, base, actor_choice_update, handle);

    // Does it use a weapon that belongs to the vehicle?
    if (const uint32_t seatOf = Load32(data + 16); seatOf != kNone && (ShiftBit(Load8(ObjectEntry(ctx, seatOf) + 3)) & kUnitTypes) != 0)
    {
        const uint32_t seatData = Data(ctx, seatOf);
        if (Load32(seatData + 668) == Unit())
        {
            Store32(holder, kNone);
            const uint32_t weapon = Call(ctx, base, object_find_seat_value, seatOf, holder);
            if (weapon != kNone && Call(ctx, base, character_get_weapon_properties, Load32(actor + 92), Load32(Data(ctx, weapon))) != 0)
            {
                Store8(actor + kHasTurret, 1);
                Store32(actor + kTurret, Load32(holder));
            }
        }
        if (Load8(actor + kHasTurret) == 0 && Load8(actor + kDrives) == 0 && Short(data + 582) != -1)
        {
            const uint32_t seat = Load32(TagData(Load32(seatData)) + 676) + uint32_t(Short(data + 582)) * 228;
            Store8(actor + kSeatShoots, Load32(seat) >> 11 & 1);
        }
    }
    if (Load32(data + 16) != kNone)
        Store8(actor + kIsCarried, Load8(actor + kDrives) == 0 ? 1 : 0);
    // Can it walk at all?
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
    Store8(actor + 916, Load8(actor + kIsCarried));
    if (movement != 0 && (Load32(movement) & 0x800) != 0)
        Store8(actor + 916, 1);
    if (True(Call(ctx, base, actor_unit_can_turn, handle)))
    {
        Store16(actor + 936, 0xFFFF);
        Store16(actor + 938, 0xFFFF);
        Store8(actor + 917, 0);
    }

    // When it gets the control over its body back, that moves at once at full strength
    const bool noControl = Type() == 0 && Load32(actor + kVehicle) == kNone && True(Call(ctx, base, unit_state_ask_at_28, Unit()));
    if (Load8(actor + kHadControl) != 0 && !noControl)
        StoreFloat(Data(ctx, Unit()) + 1704, Real(kOne));
    Store8(actor + kHadControl, noControl ? 1 : 0);

    // To where its body points. Who can't fly stands upright, except on walls
    const uint32_t body = actor + 940, aims = actor + 952, looks = actor + 964, side = actor + 976, up = actor + 988;
    Call(ctx, base, object_get_orientation, Load8(actor + kDrives) != 0 ? Load32(actor + kVehicle) : Unit(), body, 0u);
    if (Load8(actor + kCanFly) == 0)
        if (const uint32_t state = UnitState(Data(ctx, Unit())); state != kOnWall && state != kLeaps)
        {
            Call(ctx, base, vector2d_normalize, body);
            if (ctx.f1.f64 > Real(kZero))
                StoreFloat(body + 8, Real(kZero));
            else
                Copy(body, kForwardVector, 12);
        }
    // To where its weapon points
    const uint32_t turret = Load32(actor + kTurret);
    if (Load8(actor + kHasTurret) == 0)
        Copy(aims, data + 424, 12);
    else if (Load8(ObjectEntry(ctx, turret) + 3) == kIsVehicle && (Load32(TagData(Load32(Data(ctx, turret))) + 780) >> 3 & 1) != 0)
        Call(ctx, base, object_get_orientation, turret, aims, 0u);
    else
        Copy(aims, Data(ctx, turret) + 424, 12);
    // To where it looks, and what is left and up from there
    Copy(looks, data + 460, 12);
    const double zero = Real(kZero), x = Real(looks), y = Real(looks + 4), z = Real(looks + 8);
    const double zNone = Single(z * zero), xNone = Single(x * zero);
    StoreFloat(side + 4, Single(x - zNone));
    StoreFloat(side, Single(zNone - y));
    StoreFloat(side + 8, Single(y * zero - xNone));
    Call(ctx, base, vector3d_normalize, side);
    const double xSide = Real(side), ySide = Real(side + 4), zSide = Real(side + 8);
    StoreFloat(up + 8, Single(x * ySide - Single(xSide * y)));
    StoreFloat(up, Single(zSide * y - Single(z * ySide)));
    StoreFloat(up + 4, Single(z * xSide - Single(zSide * x)));

    // Its shield and its life
    if (Load8(actor + 1148) != 0 && !(Real(data + 252) > zero))
        Store8(actor + 1148, 0);
    StoreFloat(actor + 1004, Real(data + 248));
    StoreFloat(actor + 1008, Real(data + 252));
    StoreFloat(actor + 1012, Real(data + 268));
    StoreFloat(actor + 1016, Real(data + 264));
    return NoticeScariness();
})
