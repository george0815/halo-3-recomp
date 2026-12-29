// Changes one of the 600 settings of the rules for a multiplayer game, as chosen in the menu.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82264C58, map_variant_set_weapon_set);
H3_GAME_FUNCTION(82264CD0, map_variant_set_vehicle_set);
H3_GAME_FUNCTION(822663C8, weapon_traits_set_first_weapon_by_name);
H3_GAME_FUNCTION(82266490, weapon_traits_set_second_weapon_by_name);
H3_GAME_FUNCTION(822E0BF0, multiplayer_weapon_set_find);
H3_GAME_FUNCTION(822E0D18, multiplayer_vehicle_set_find);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load8;

    // The rules: {.., +4 a part with functions of its own, .., +260 general, +264 coming back, +300 the players among each other, +304 the map,
    // +428 (2 bytes) bit 0: they are the game's own rules, unchanged, from +430 on what only this kind of game has, ..}.
    // So settings of several kinds of games share a place
    struct RuleSettings
    {
        // How the new value is looked at before it is compared with the limits. The original does it differently from one setting to the next
        enum View : uint8_t { kWhole, kLowByte, kSignedByte, kLowShort, kSignedShort };
        enum Size : uint8_t { kByte = 1, kShort = 2 };
        struct Setting
        {
            uint16_t number;
            View view;
            Size size;
            uint16_t place;              // where it is in the rules, or in the abilities
            int16_t least, most, usual;  // what is allowed, and what it becomes otherwise
        };
        static constexpr Setting kSettings[] = {
            // What every kind of game has
            {2, kLowByte, kByte, 261, 0, 60, 8},                // minutes for a round
            {3, kLowByte, kByte, 262, 0, 10, 1},                // how many rounds
            {4, kLowByte, kByte, 263, 0, 5, 2},                 // rounds that a team must win to win the game early
            {9, kLowByte, kByte, 265, 0, 50, 0},                // lives in a round
            {10, kLowByte, kByte, 266, 0, 100, 0},              // lives of the whole team in a round
            {11, kLowByte, kByte, 267, 0, 240, 5},              // seconds until a player comes back
            {12, kLowByte, kByte, 268, 0, 240, 5},              // ..: more after killing themself
            {13, kLowByte, kByte, 269, 0, 240, 5},              // ..: more after killing one of their own team
            {14, kLowByte, kByte, 270, 0, 15, 0},               // ..: more after each death
            {15, kLowByte, kByte, 271, 0, 60, 5},               // seconds that the abilities after coming back last
            {132, kLowByte, kByte, 424, 0, 120, 5},             // seconds that the red power-up lasts
            {133, kLowByte, kByte, 425, 0, 120, 30},            // ..: the blue one
            {134, kLowByte, kByte, 426, 0, 120, 30},            // ..: the yellow one
            // Slayer
            {135, kWhole, kShort, 430, 0, 3, 0},                // how the points of a team are counted
            {136, kSignedShort, kShort, 436, -1, 250, 25},      // points to win
            {137, kSignedByte, kShort, 438, -10, 10, 1},        // points for: killing somebody
            {138, kSignedByte, kByte, 440, -10, 10, 0},         // ..: helping
            {139, kSignedByte, kByte, 441, -10, 10, 0},         // ..: dying
            {140, kSignedByte, kByte, 442, -10, 10, -1},        // ..: killing themself
            {141, kSignedByte, kByte, 443, -10, 10, -1},        // ..: killing one of their own team
            {142, kSignedByte, kByte, 444, -10, 10, 0},         // ..: killing the leader
            {143, kSignedByte, kByte, 445, -10, 10, 0},         // ..: throwing somebody out of the game
            {144, kSignedByte, kByte, 446, -10, 10, 0},         // ..: killing from behind
            {145, kSignedByte, kByte, 447, -10, 10, 0},         // ..: a shot in the head
            {146, kSignedByte, kByte, 448, -10, 10, 0},         // ..: a blow
            {147, kSignedByte, kByte, 449, -10, 10, 0},         // ..: a grenade that sticks
            {148, kSignedByte, kByte, 450, -10, 10, 0},         // ..: running somebody over
            {149, kSignedByte, kByte, 451, -10, 10, 0},         // ..: killing several without dying
            // Oddball
            {173, kWhole, kShort, 430, 0, 3, 0},                // how the points of a team are counted
            {175, kSignedShort, kShort, 440, -1, 1000, 200},    // points to win
            {176, kSignedByte, kShort, 442, -10, 10, 1},        // points for: each second with the ball
            {177, kSignedByte, kByte, 444, -10, 10, 0},         // ..: killing somebody
            {178, kSignedByte, kByte, 445, -10, 10, 0},         // ..: killing somebody with the ball
            {179, kSignedByte, kByte, 446, -10, 10, 0},         // ..: killing the one with the ball
            {180, kLowByte, kByte, 447, 1, 3, 1},               // how many balls
            {181, kLowShort, kShort, 448, 0, 120, 5},           // seconds until a ball comes
            {182, kLowShort, kShort, 450, 0, 120, 30},          // seconds until a ball that lies around comes back
            // Capture the flag
            {207, kWhole, kByte, 437, 0, 3, 1},                 // when the place of the own flag is shown
            {209, kWhole, kByte, 438, 0, 2, 0},                 // with one, two or a neutral flag
            {210, kWhole, kByte, 439, 0, 3, 0},                 // when players come back after a point
            {211, kLowShort, kShort, 444, 0, 50, 5},            // points to win
            {212, kSignedShort, kShort, 442, -1, 300, 0},       // seconds that the last attack may still take
            {213, kLowShort, kShort, 446, 0, 300, 30},          // seconds until a flag that lies around goes back
            // Infection
            {238, kWhole, kByte, 437, 0, 2, 0},                 // are there havens, and how do they move
            {239, kWhole, kByte, 438, 0, 3, 0},                 // who begins as a zombie in the next round
            {240, kWhole, kByte, 439, 0, 16, 2},                // how many zombies at the beginning
            {241, kLowShort, kShort, 440, 0, 120, 30},          // seconds until the haven moves
            {242, kSignedByte, kByte, 442, -10, 10, 1},         // points for: a zombie that kills somebody
            {243, kSignedByte, kByte, 443, -10, 10, 0},         // ..: making somebody a zombie
            {244, kSignedByte, kByte, 444, -10, 10, 0},         // ..: reaching the haven
            {245, kSignedByte, kByte, 445, -10, 10, -1},        // ..: killing themself
            {246, kSignedByte, kByte, 446, -10, 10, -1},        // ..: killing one of their own team
            {247, kSignedByte, kByte, 447, -10, 10, 0},         // ..: being the last man
            // King of the hill
            {333, kLowShort, kShort, 440, 0, 1000, 100},        // points to win
            {334, kWhole, kShort, 430, 0, 3, 0},                // how the points of a team are counted
            {335, kWhole, kByte, 442, 0, 8, 3},                 // when the hill moves
            {336, kWhole, kByte, 443, 0, 1, 1},                 // in which order
            {337, kSignedByte, kByte, 444, -10, 10, 1},         // points for: each second in the hill
            {338, kSignedByte, kByte, 445, -10, 10, 0},         // ..: each second outside
            {339, kSignedByte, kByte, 446, -10, 10, 0},         // ..: being alone in the hill
            {340, kSignedByte, kByte, 447, -10, 10, 0},         // ..: killing somebody
            // Territories
            {362, kLowShort, kShort, 440, 0, 120, 30},          // seconds to take a territory
            {365, kLowShort, kShort, 442, 0, 300, -1},          // seconds that the last attack may still take
            {366, kWhole, kShort, 438, 0, 3, 0},                // when players come back after one was taken
            // VIP
            {409, kLowShort, kShort, 436, 0, 500, 15},          // points to win
            {413, kSignedByte, kByte, 440, -10, 10, 0},         // points for: killing somebody
            {414, kSignedByte, kByte, 441, -10, 10, 0},         // ..: killing the VIP
            {415, kSignedByte, kByte, 442, -10, 10, 0},         // ..: killing somebody as the VIP
            {416, kSignedByte, kByte, 443, -10, 10, 0},         // ..: dying as the VIP
            {417, kSignedByte, kByte, 444, -10, 10, 0},         // ..: reaching the place
            {418, kSignedByte, kByte, 445, -10, 10, 0},         // ..: killing themself
            {419, kSignedByte, kByte, 447, -10, 10, 0},         // ..: killing their own VIP
            {420, kSignedByte, kByte, 446, -10, 10, 0},         // ..: killing one of their own team
            {421, kWhole, kByte, 448, 0, 3, 0},                 // who is the next VIP
            {422, kWhole, kByte, 449, 0, 10, 0},                // when the place moves
            {423, kWhole, kByte, 450, 0, 1, 1},                 // in which order
            {424, kLowShort, kShort, 452, 0, 50, 0},            // how far the VIP's help reaches
            // Juggernaut
            {488, kLowShort, kShort, 436, 0, 500, 15},          // points to win
            {489, kSignedByte, kByte, 445, -10, 10, 0},         // points for: killing somebody
            {490, kSignedByte, kByte, 446, -10, 10, 1},         // ..: killing the juggernaut
            {491, kSignedByte, kByte, 447, -10, 10, 1},         // ..: killing somebody as the juggernaut
            {492, kSignedByte, kByte, 448, -10, 10, 1},         // ..: reaching the place
            {493, kSignedByte, kByte, 449, -10, 10, 1},         // ..: killing themself
            {494, kSignedByte, kByte, 450, -10, 10, 1},         // ..: killing one of their own side
            {495, kWhole, kByte, 440, 0, 2, 0},                 // who is the first juggernaut
            {496, kWhole, kByte, 441, 0, 3, 0},                 // who is the next one
            {498, kLowByte, kByte, 451, 0, 10, 0},              // seconds until there is a new one
            {500, kWhole, kByte, 443, 0, 10, 0},                // when the place moves
            {501, kWhole, kByte, 444, 0, 1, 1},                 // in which order
            // Assault
            {545, kLowShort, kShort, 450, 0, 30, 5},            // seconds to arm the bomb
            {546, kLowShort, kShort, 452, 0, 30, 5},            // seconds to disarm it
            {547, kLowShort, kShort, 454, 0, 30, 5},            // seconds until it explodes
            {548, kLowShort, kShort, 448, 0, 60, 30},           // seconds until a bomb that lies around goes back
            {570, kWhole, kShort, 442, 0, 3, 1},                // when the place of the enemy's bomb is shown
            {571, kWhole, kShort, 440, 0, 2, 0},                // with one, two or a neutral bomb
            {573, kWhole, kShort, 438, 0, 3, 0},                // when players come back after a point
            {574, kLowShort, kShort, 444, 0, 50, 3},            // points to win
            {575, kSignedShort, kShort, 446, -1, 300, 0},       // seconds that the last attack may still take
            // Forge
            {577, kWhole, kByte, 437, 0, 1, 0},                 // who may change the map
            {578, kLowShort, kShort, 438, 0, 60, 5},            // seconds until a player comes back
        };

        // Settings that are only yes or no
        struct YesOrNo
        {
            uint16_t number, place;  // the place of the byte
            uint8_t mask;
        };
        static constexpr YesOrNo kYesOrNo[] = {
            {0, 260, 0x1},          // teams play against each other
            {5, 264, 0x1},          // coming back: the time goes on from the last life
            {6, 264, 0x2},          // ..: with someone of the same team
            {7, 264, 0x4},          // ..: at the place of death
            {8, 264, 0x8},          // ..: at once when somebody is killed
            {39, 301, 0x1},         // blows and shots hurt players of the same team
            {40, 301, 0x2},         // traitors can be sent away
            {41, 301, 0x4},         // all can hear each other when they are near
            {42, 301, 0x8},         // all can always hear each other
            {43, 301, 0x10},        // the dead can be heard
            {44, 307, 0x1},         // the map has grenades
            {45, 307, 0x2},         // vehicles can't be destroyed
            {171, 439, 0x1},        // the ball is picked up without a button
            {172, 439, 0x2},        // the ball glows
            {205, 436, 0x1},        // the own flag must be at home for a point
            {237, 436, 0x1},        // players come back when the haven moves
            {332, 439, 0x1},        // nobody can look into the hill
            {363, 437, 0x1},        // only one side attacks
            {364, 437, 0x2},        // a territory that was taken stays taken
            {410, 439, 0x1},        // only one team has a VIP
            {411, 439, 0x2},        // there are places that they must reach
            {412, 439, 0x4},        // the round ends when they die
            {497, 442, 0x1},        // all others are one team
            {499, 442, 0x4},        // there are places that they must reach
            {502, 442, 0x2},        // the players come back when there is only a juggernaut
            {572, 437, 0x1},        // the bomb goes back when it was disarmed
            {576, 436, 0x1},        // all can always hear each other
        };

        // The abilities of players: 21 settings, one after the other. The rules have several sets of them
        static constexpr Setting kAbilities[] = {
            {0, kWhole, kByte, 0, 0, 12, 0},                    // how much damage they take
            {1, kWhole, kByte, 4, 0, 5, 0},                     // how strong the shield is
            {2, kWhole, kByte, 1, 0, 9, 0},                     // how fast the shield comes back
            {3, kWhole, kByte, 3, 0, 2, 0},                     // shots in the head do no more than others
            {4, kWhole, kByte, 2, 0, 5, 0},                     // damage that they do heals them
            {5, kWhole, kByte, 12, 0, 12, 0},                   // how much damage they do
            {8, kWhole, kShort, 8, 0, 2, 0},                    // how many grenades they begin with
            {9, kWhole, kByte, 13, 0, 2, 0},                    // used grenades come back
            {10, kWhole, kByte, 14, 0, 2, 0},                   // they never run out of ammunition
            {11, kWhole, kByte, 15, 0, 2, 0},                   // they may pick up weapons
            {12, kWhole, kByte, 16, 0, 10, 0},                  // how fast they are
            {13, kWhole, kByte, 17, 0, 5, 0},                   // how heavy they are
            {14, kWhole, kByte, 18, 0, 3, 0},                   // which seats of vehicles they may take
            {15, kWhole, kShort, 24, 0, 4, 0},                  // what the motion sensor shows
            {16, kWhole, kShort, 26, 0, 7, 0},                  // how far it reaches
            {17, kWhole, kByte, 21, 0, 3, 0},                   // who sees the mark over their head
            {18, kWhole, kByte, 20, 0, 4, 0},                   // how invisible they are
            {19, kWhole, kByte, 22, 0, 4, 0},                   // which glow they have
            {20, kWhole, kByte, 23, 0, 13, 0},                  // which color they get
        };
        enum { kFirstWeapon = 6, kSecondWeapon = 7, kAbilityCount = 21 };
        static constexpr uint32_t kWeapons = 8;  // where the functions for the weapons look, in the abilities
        struct Abilities
        {
            uint16_t firstNumber, place;
        };
        static constexpr Abilities kWhoseAbilities[] = {
            {16, 272},     // after coming back
            {46, 308},     // all players
            {69, 340},     // with the red power-up
            {90, 368},     // with the blue one
            {111, 396},    // with the yellow one
            {150, 452},    // Slayer: the leader
            {183, 452},    // Oddball: with the ball
            {216, 448},    // Capture the flag: with a flag
            {248, 448},    // Infection: zombies
            {269, 476},    // .., the first zombies
            {290, 504},    // .., in the haven
            {311, 532},    // .., the last man
            {341, 448},    // King of the hill: in the hill
            {367, 444},    // Territories: those who defend
            {388, 472},    // .., those who attack
            {425, 454},    // VIP: their team
            {446, 482},    // .., those near them
            {467, 510},    // .., the VIP
            {503, 452},    // Juggernaut: the juggernaut
            {524, 484},    // Assault: with an armed bomb
            {549, 456},    // .., with the bomb
            {579, 440},    // Forge: all players
        };

        // The few that are something else than a value in the rules
        enum Other
        {
            kReset = 1,         // what begins anew after a round: 0 nothing, 1 the players, 2 everything
            kWatchers = 37,     // may others watch? Always no
            kTeamChange = 38,   // may players change the team: 0 no, 1 yes, 2 only when it makes the teams more even
            kWeaponSet = 67,    // which weapons the map has
            kVehicleSet = 68,   // which vehicles it has
            kFlagTouched = 204, // seconds until a flag goes back that somebody of its team touches: any number is allowed
            kFirstVip = 409, kLastVip = 487, kFirstForge = 576,
        };
        enum { kNumber = 0, kName = 1 };  // what kind of value it is
        static constexpr uint32_t kMap = 304, kState = 428, kIsUnchanged = 1;

        PPCContext& ctx;
        uint8_t* base;
        uint32_t rules, number, value;

        // From now on they are not the game's own rules any more. The original doesn't note that for the settings of VIP and Forge; it isn't
        // known if that is a bug
        void NoteChange()
        {
            if ((number < kFirstVip || number > kLastVip) && number < kFirstForge)
                Store16(rules + kState, Load16(rules + kState) & ~kIsUnchanged);
        }
        uint32_t Set(const Setting& setting, uint32_t whose)
        {
            NoteChange();
            int64_t given = value;
            switch (setting.view)
            {
            case kWhole: break;
            case kLowByte: given = value & 0xFF; break;
            case kSignedByte: given = int8_t(value); break;
            case kLowShort: given = value & 0xFFFF; break;
            case kSignedShort: given = int16_t(value); break;
            }
            const uint32_t stored = uint32_t(given < setting.least || given > setting.most ? setting.usual : int32_t(given));
            if (setting.size == kByte)
                Store8(whose + setting.place, stored);
            else
                Store16(whose + setting.place, stored);
            return 1;
        }
        void SetBits(uint32_t address, uint32_t mask, uint32_t bits) { Store8(address, (Load8(address) & ~mask) | bits); }

        // One of the abilities of these players
        uint32_t SetAbility(uint32_t which, uint32_t whose, uint32_t kind)
        {
            // Weapons only have a name, and all others only a number
            const bool isWeapon = which == kFirstWeapon || which == kSecondWeapon;
            if (kind != (isWeapon ? kName : kNumber))
                return 0;
            if (isWeapon)
            {
                NoteChange();
                if (which == kFirstWeapon)
                    Call(ctx, base, weapon_traits_set_first_weapon_by_name, whose + kWeapons, value);
                else
                    Call(ctx, base, weapon_traits_set_second_weapon_by_name, whose + kWeapons, value);
                return 1;
            }
            for (const Setting& setting : kAbilities)
                if (setting.number == which)
                    return Set(setting, whose);
            return 0;
        }

        // The things that a map has: a set of weapons and a set of vehicles, chosen by name
        uint32_t SetMapThings()
        {
            if (number != kWeaponSet && number != kVehicleSet)
                return 0;
            NoteChange();
            if (number == kWeaponSet)
                Call(ctx, base, map_variant_set_weapon_set, rules + kMap, Call(ctx, base, multiplayer_weapon_set_find, value));
            else
                Call(ctx, base, map_variant_set_vehicle_set, rules + kMap, Call(ctx, base, multiplayer_vehicle_set_find, value));
            return 1;
        }

        uint32_t SetNumber()
        {
            for (const Setting& setting : kSettings)
                if (setting.number == number)
                    return Set(setting, rules);
            for (const YesOrNo& setting : kYesOrNo)
                if (setting.number == number)
                {
                    NoteChange();
                    SetBits(rules + setting.place, setting.mask, value != 0 ? setting.mask : 0);
                    return 1;
                }
            switch (number)
            {
            case kReset:
            {
                constexpr uint32_t kPlayers = 2, kEverything = 4;
                NoteChange();
                SetBits(rules + 260, kPlayers | kEverything, value == 1 ? kPlayers : value == 2 ? kPlayers | kEverything : 0);
                return 1;
            }
            case kWatchers:
                NoteChange();
                return 1;
            case kTeamChange:
                // Here a value that isn't allowed changes nothing
                NoteChange();
                if (value <= 2)
                    Store16(rules + 302, value);
                return 1;
            case kFlagTouched:
                NoteChange();
                Store16(rules + 440, value);
                return 1;
            }
            return 0;
        }

        uint32_t Change(uint32_t kind)
        {
            for (const Abilities& abilities : kWhoseAbilities)
                if (number >= abilities.firstNumber && number - abilities.firstNumber < kAbilityCount)
                    return SetAbility(number - abilities.firstNumber, rules + abilities.place, kind);
            return kind == kNumber ? SetNumber() : kind == kName ? SetMapThings() : 0;
        }
    };
}

// Changes one setting of the rules for a multiplayer game. The menus know the settings only by their numbers, 0 to 599; the counterpart
// is rules_get_setting_value. A value that isn't allowed becomes the usual one.
//   In:  r3 the rules
//        r4 number: the number of the setting
//        r5 kind: 0 the value is a number, 1 it is a name (a string id)
//        r6 value: the new value
//   Out: r3 = 1 if there is a setting with this number and this kind of value, otherwise 0
H3_REPLACE_INT(821C6298, rules_set_setting_value, {
    const uint32_t rules = ctx.r3.u32, number = ctx.r4.u32, kind = ctx.r5.u32, value = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96 - 80);
    return RuleSettings{ctx, base, rules, number, value}.Change(kind);
})
