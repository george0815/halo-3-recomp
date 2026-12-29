// What the display on a player's screen (ammunition, shield, motion sensor, points ..) has to know: all of it is collected here once for each tick.
// The pieces of the display then only compare their conditions with it.
//
// It calls other functions of the game or changes its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(82098870, players_count_active);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(82118B80, player_get_voice_state);
H3_GAME_FUNCTION(8212BB80, weapon_get_next_zoom_level);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(8212F388, output_user_get_state_class);
H3_GAME_FUNCTION(8212F438, object_get_weapon_slot_flags);
H3_GAME_FUNCTION(8212F520, chud_part_is_shown);
H3_GAME_FUNCTION(8212F628, player_has_shields);
H3_GAME_FUNCTION(8212F6A8, player_aim_target_describe);
H3_GAME_FUNCTION(8212F920, chud_note_weapon);
H3_GAME_FUNCTION(82130438, unit_get_weapon_to_switch_to);
H3_GAME_FUNCTION(82130610, campaign_scoring_get_display);
H3_GAME_FUNCTION(82130BF0, film_get_timeline);
H3_GAME_FUNCTION(82130E28, record_rate_from_ticks);
H3_GAME_FUNCTION(82130F10, chud_get_aspect_layout);
H3_GAME_FUNCTION(821C2E10, game_rules_are_symmetric);
H3_GAME_FUNCTION(821D74D8, player_traits_get_shield_multiplier);
H3_GAME_FUNCTION(8220B4B8, scoreboard_make_for_user);
H3_GAME_FUNCTION(82266908, motion_sensor_get_range);
H3_GAME_FUNCTION(82278110, team_get_role);
H3_GAME_FUNCTION(823B5468, network_quality_summary);
H3_GAME_FUNCTION(823C02F0, voice_player_speaks);
H3_GAME_FUNCTION(82472B88, player_has_motion_sensor);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::vars::kDisplaySettings, h3::native::vars::kGameEngines, h3::native::vars::kVoiceNotes, h3::native::vars::kVoices;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // What is known about a player, 1,772 bytes
    namespace known
    {
        enum : uint32_t
        {
            kUser = 0, kPlayer = 4, kUnit = 8,
            kIsNewBody = 16,           // (byte) they have another body than before
            kParts = 20,               // twelve things that have a part of the display, see "Part"
            kConditions = 1028,        // the words that the pieces of the display ask for, see below
            kHasBody = 1060,           // (byte)
            kAimsHowSurely = 1064, kAimsHowSurely2 = 1068,
            kHealth = 1072, kShield = 1076,          // fractions; a shield can be more than 1
            kChosenGrenade = 1080, kGrenades = 1084,  // which kind (0 to 3), and how many of each of the four
            kHasOneWeapon = 1100, kHasTwoWeapons = 1101, kSeatForbidsWeapons = 1108,  // (bytes)
            kZoom = 1104,              // which step, or -1. Only while the picture is what the character sees
            kFirstGrenades = 1112, kSecondGrenades = 1116,
            kWhenHit = 1120,
            kHasBinoculars = 1124,     // (byte) they look through something although their weapon can't enlarge
            kHasMotionSensor = 1125, kHasShields = 1132,  // (bytes)
            kPlayerBit14 = 1140, kPlayerBit15 = 1141,     // (bytes)
            kEquipment = 1144,         // what they can use with the X button, or -1
            kTarget = 1148,            // what they aim at, or -1
            kMatch = 1156,             // filled in by scoreboard_make_for_user
            kCampaign = 1596,          // filled in by campaign_scoring_get_display
            kFilm = 1688, kFilmBytes = 68,  // filled in by film_get_timeline
            kNetwork = 1756,           // filled in by network_quality_summary
        };
    }

    // Things that have a part of the display: {a weapon or -1, +4 the tag with the pieces ("chud definition"), ..}, 84 bytes each
    constexpr uint32_t kPartBytes = 84, kPartCount = 12;
    enum Part : uint32_t
    {
        kRightHand, kLeftHand, kBackpack,
        kHeavyWeapon,    // one that was torn off its stand, and that needs both hands
        kGunOfSeat,      // the gun that belongs to the seat
        kBody, kSeat, kEquipmentInUse,
        kPoints,         // of the match or of the mission
        kPartOfLook9, kPartOfLook10,  // parts that are always there
        kRules,          // of this kind of match
    };

    // The words of conditions, in the order of the display's tag (its fields "game state", "skin state", ..), with the names of the bits
    // that the tag uses
    enum Word : uint32_t
    {
        kGameState = known::kConditions, kSkin = 1030, kTeamAndVoice = 1032, kWindow = 1034, kMatchState = 1036, kMisc = 1038, kForge = 1040,
        kSensorAndCampaign = 1042, kZoomed = 1046, kArmed = 1048, kUnitMisc = 1050,
        kFlashing = 1052,  // (4 bytes)
        kHidden = 1056,
    };
    enum GameState : uint32_t
    {
        kCampaignAlone = 1, kCampaignTogether = 2, kEveryoneForHimself = 4, kTeams = 8, kCaptureTheFlag = 0x10, kSlayer = 0x20, kOddball = 0x40,
        kKing = 0x80, kJuggernaut = 0x100, kTerritories = 0x200, kAssault = 0x400, kVip = 0x800, kInfection = 0x1000, kSandbox = 0x4000,
        kIsFilm = 0x8000,
    };
    enum TeamAndVoice : uint32_t
    {
        kOffense = 1, kDefense = 2, kDoesNotApply = 4, kIsSpecial = 8, kIsSpecialAndDefends = 0x10, kVoiceNone = 0x20, kVoiceBanned = 0x40,
        kVoiceRadio = 0x80, kVoiceRadioSends = 0x100, kVoiceOpen = 0x200, kVoiceOpenSends = 0x400,
    };
    enum MatchState : uint32_t
    {
        kOwnPoints = 1, kOtherPoints = 2, kHasName = 4, kSomebodySpeaks = 8, kArming = 0x10, kTimeLeft = 0x20, kOwnPossession = 0x40,
        kOtherPossession = 0x80, kCustomA = 0x100, kCustomB = 0x200, kCustomC = 0x400, kRoundBegins = 0x800, kNetworkTest = 0x1000,
    };
    enum Misc : uint32_t { kTextureCamera = 1, kAimsThroughScope = 2, kTraining = 0x10, kObjective = 0x20 };
    enum SensorAndCampaign : uint32_t
    {
        kRange10 = 1, kRange25 = 2, kRange75 = 4, kRange150 = 8,  // how far the motion sensor reaches, in meters
        kPlayer1Speaks = 0x20,                                    // then for players 2 to 4: they are there, they speak
        kNewPoints = 0x1000, kSeveralKills = 0x2000, kPointsLost = 0x4000,
    };
    enum Zoomed : uint32_t { kNotZoomed = 1, kZoom1 = 2, kZoom2 = 4 };
    enum Armed : uint32_t { kUnarmed = 1, kOneWeapon = 2, kTwoWeapons = 4, kHasHeavyWeapon = 8 };
    enum UnitMisc : uint32_t
    {
        kSensorIsOn = 1, kSensorIsOff = 2, kFirstGrenade = 4, kBinoculars = 0x40, kNoBinoculars = 0x80, kFirstPerson = 0x100, kThirdPerson = 0x200,
        kSpeaks = 0x400, kSendsVoice = 0x800, kOvershield2 = 0x1000, kOvershield3 = 0x2000, kOvershield4 = 0x4000, kCanHaveShield = 0x8000,
    };
    enum Flashing : uint32_t { kShieldLow = 1, kShieldEmpty = 2, kFirstGrenadeEmpty = 4 };
    enum Hidden : uint32_t { kWhileZoomed = 1, kWithoutGrenades = 2, kWithoutBackpack = 4 };

    constexpr uint32_t kPlayerBytes = 880, kUnitOfPlayer = 40;   // in a player: their body
    constexpr uint32_t kCampaignMode = 1, kMultiplayerMode = 2;  // at [kGameGlobals] + 16
    constexpr uint32_t kDisplayBytes = 10368, kLookBytes = 520;
    // (bytes) not 0 while the quality of the network is shown for a test. With the first one the game doesn't work it out here
    constexpr uint32_t kNetworkTestOther = 0x827F1956, kNetworkTest1 = 0x827F1957;

    uint32_t Mode(const PPCContext& ctx) { return Load32(TlsSlot(ctx, kGame) + 16); }

    void AddTo(uint32_t word, uint32_t bits) { Store16(word, Load16(word) | bits); }
    // Switches a bit on or off
    void Mark(uint32_t word, uint32_t bit, bool isOn)
    {
        const uint32_t old = Load16(word);
        Store16(word, isOn ? old | bit : old & ~bit);
    }

    // The first of a tag's displays: the list has 16 bytes for each, {.., +12 the tag}
    uint32_t FirstDisplay(uint32_t list)
    {
        const int32_t last = int32_t(Load32(list) - 1);
        const int32_t which = int16_t(last < 0 ? last : 0);
        return which < 0 ? kNone : Load32(Load32(list + 4) + uint32_t(which) * 16 + 12);
    }

    // The weapon that a unit has in one of its hands: +602 and +603 say which of the four from +608 on that is
    enum Hand : uint32_t { kRight = 602, kLeft = 603 };
    uint32_t WeaponInHand(uint32_t unit, Hand hand)
    {
        const int32_t which = Byte(unit + hand);
        return which == -1 ? kNone : Load32(unit + 608 + uint32_t(which) * 4);
    }

    uint32_t PartAt(uint32_t state, Part part) { return state + known::kParts + part * kPartBytes; }
    void SetPart(uint32_t state, Part part, uint32_t display)
    {
        Store32(PartAt(state, part), kNone);
        Store32(PartAt(state, part) + 4, display);
    }

    // ---- The steps ----

    // The numbers of the character itself
    void NoteBody(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t player, uint32_t user, uint32_t hands)
    {
        const uint32_t unit = Load32(player + kUnitOfPlayer), body = Data(ctx, unit), aim = body + 532;
        const auto Now = [&] { return Data(ctx, Load32(player + kUnitOfPlayer)); };
        Store32(state + known::kUnit, unit);
        Call(ctx, base, object_get_weapon_slot_flags, unit, hands);
        Store8(state + known::kHasBody, 1);
        StoreFloat(state + known::kAimsHowSurely, Real(aim + 12));
        StoreFloat(state + known::kAimsHowSurely2, Real(aim + 16));
        StoreFloat(state + known::kHealth, Real(body + 248));
        StoreFloat(state + known::kShield, Real(body + 252));
        Store32(state + known::kChosenGrenade, uint32_t(Byte(Now() + 650)));
        for (uint32_t i = 0; i < 4; ++i)
            Store32(state + known::kGrenades + i * 4, uint32_t(Byte(Now() + 652 + i)));
        Store8(state + known::kHasOneWeapon, Load8(hands + 8));
        Store8(state + known::kHasTwoWeapons, Load8(hands + 9));
        const bool isOwnView = Load32(TlsSlot(ctx, tls::kDirectors) + user * 12 + 1412) == 0;
        const uint32_t zoom = isOwnView ? uint32_t(Byte(Now() + 656)) : kNone;
        Store32(state + known::kZoom, zoom);
        Store8(state + known::kSeatForbidsWeapons, Load8(hands + 10));
        Store32(state + known::kFirstGrenades, uint32_t(Byte(Now() + 652)));
        Store32(state + known::kSecondGrenades, uint32_t(Byte(Now() + 653)));
        Store8(state + known::kHasBinoculars, 0);
        Store32(state + known::kWhenHit, Load32(body + 276));

        // If the weapon in their hand has no first step of enlarging, it must be something else that they look through
        if (zoom != kNone && WeaponInHand(Now(), kRight) != kNone)
        {
            const uint32_t next = Call(ctx, base, weapon_get_next_zoom_level, WeaponInHand(Now(), kRight), kNone);
            if (int16_t(next) == -1)
                Store8(state + known::kHasBinoculars, 1);
        }
        Store8(state + known::kHasMotionSensor, Call(ctx, base, player_has_motion_sensor, user));
        Store8(state + known::kHasShields, Call(ctx, base, player_has_shields, Load32(state + known::kPlayer)));
        Store8(state + known::kPlayerBit14, Load32(player + 4) >> 14 & 1);
        Store8(state + known::kPlayerBit15, Load32(player + 4) >> 15 & 1);

        // Their equipment, unless it can't be used any more: how often that is possible is in its tag (-1 for always)
        const uint32_t equipment = Load32(Data(ctx, Load32(state + known::kUnit)) + 640);
        Store32(state + known::kEquipment, equipment);
        if (equipment != kNone)
        {
            const uint32_t object = Data(ctx, equipment);
            const int32_t uses = Short(TagData(Load32(object)) + 436);
            if (uses != -1 && uses == int32_t(Load8(object + 380)))
                Store32(state + known::kEquipment, kNone);
        }
    }

    // The counters of the third and fourth kind of grenades aren't shown at first. They appear as soon as the player has some
    // ("shown": what the scripts' commands "chud_show" and so on switch: all, +1 the weapon's numbers, crosshair, shield, grenades, messages,
    // +6 the motion sensor, +7 spike grenades, +8 fire grenades)
    enum Shown : uint32_t { kSpikeGrenades = 7, kFireGrenades = 8 };
    void ShowGrenades(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t user, uint32_t global, Shown which, uint32_t grenades)
    {
        const uint32_t shown = global + 324;
        if ((Call(ctx, base, chud_part_is_shown, shown, which) & 0xFF) == 0 && int32_t(Load32(state + grenades)) > 0)
            Store8(shown + which, 1);
    }

    // The gun of a seat: that of the vehicle, or of something that is fixed to it
    uint32_t FindGunOfSeat(const PPCContext& ctx, uint32_t body, uint32_t vehicle)
    {
        const uint32_t own = WeaponInHand(Data(ctx, Load32(body + 16)), kRight);
        if (own != kNone)
            return own;
        for (uint32_t child = Load32(vehicle + 12); child != kNone;)
        {
            constexpr uint32_t kUnitKinds = 0x1003;  // characters, vehicles, small creatures
            const uint32_t object = Data(ctx, child);
            if ((Load32(object + 4) >> 26 & 1) != 0 && (ShiftBit(uint32_t(Byte(object + 154))) & kUnitKinds) != 0 &&
                (Load32(TagData(Load32(object)) + 248) >> 26 & 1) != 0)
            {
                const uint32_t weapon = WeaponInHand(object, kRight);
                if (weapon != kNone)
                    return weapon;
            }
            child = Load32(object + 8);
        }
        return kNone;
    }

    // The things in their hands, on their back and under them. Each brings its own part of the display
    void NoteThings(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t player, uint32_t body, uint32_t aim)
    {
        if (const uint32_t equipment = Load32(state + known::kEquipment); equipment != kNone)
            SetPart(state, kEquipmentInUse, Load32(TagData(Load32(Data(ctx, equipment))) + 572));

        // In a seat they can't use their weapons, except where the seat allows it
        bool isSeatOnly = false;
        const uint32_t vehicle = Load32(body + 16);
        const int32_t seat = Short(body + 582);
        if (vehicle != kNone && seat != -1)
        {
            constexpr uint32_t kSeatBytes = 228;
            const uint32_t object = Data(ctx, vehicle), definition = Load32(TagData(Load32(object)) + 676) + uint32_t(seat) * kSeatBytes;
            Store32(PartAt(state, kSeat) + 4, FirstDisplay(definition + 164));
            Store32(PartAt(state, kSeat), kNone);
            const uint32_t bits = Load32(definition);
            const bool allowsWeapons = (bits >> 5 & 1) != 0, isGunner = (bits >> 3 & 1) != 0;
            isSeatOnly = !allowsWeapons;
            if (isGunner)
            {
                if (const uint32_t gun = FindGunOfSeat(ctx, body, object); gun != kNone)
                {
                    Call(ctx, base, chud_note_weapon, state, gun, kGunOfSeat, aim);
                    Store32(PartAt(state, kSeat), Load32(PartAt(state, kGunOfSeat)));
                }
            }
        }

        const auto Now = [&] { return Data(ctx, Load32(player + kUnitOfPlayer)); };
        if (!isSeatOnly)
        {
            if (const uint32_t weapon = WeaponInHand(Now(), kRight); weapon != kNone)
            {
                const bool isHeavy = (Load32(TagData(Load32(Data(ctx, weapon))) + 428) >> 13 & 1) != 0;
                Call(ctx, base, chud_note_weapon, state, weapon, isHeavy ? kHeavyWeapon : kRightHand, aim);
            }
            if (const uint32_t weapon = WeaponInHand(Now(), kLeft); weapon != kNone)
                Call(ctx, base, chud_note_weapon, state, weapon, kLeftHand, aim);
        }
        const uint32_t other = Call(ctx, base, unit_get_weapon_to_switch_to, Load32(player + kUnitOfPlayer));
        if (!isSeatOnly && other != kNone)
            Call(ctx, base, chud_note_weapon, state, other, kBackpack, aim);
    }

    // The points and what else belongs to the whole match or mission
    void NoteGame(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t user, uint32_t look)
    {
        if (Mode(ctx) == kMultiplayerMode)
        {
            Call(ctx, base, scoreboard_make_for_user, user, state + known::kMatch);
            const uint32_t display = Load32(look + 296);
            const bool isOther = Load8(kNetworkTestOther) != 0;
            SetPart(state, kPoints, display);
            if (!isOther)
            {
                SetToZero(state + known::kNetwork, 16);
                Call(ctx, base, network_quality_summary, state + known::kNetwork);
            }
        }
        else if (Mode(ctx) == kCampaignMode)
        {
            if (True(Call(ctx, base, campaign_scoring_get_display, user, state + known::kCampaign)))
                SetPart(state, kPoints, Load32(look + 312));
        }
        SetPart(state, kPartOfLook9, Load32(look + 344));
        Call(ctx, base, memory_fill, state + known::kFilm, 0u, known::kFilmBytes);
        Call(ctx, base, film_get_timeline, state + known::kFilm);
        Call(ctx, base, record_rate_from_ticks, state + known::kFilm);
        SetPart(state, kPartOfLook10, Load32(look + 328));
        if (Mode(ctx) == kMultiplayerMode)
        {
            const uint32_t engine = EngineOfMatch(ctx);
            const uint32_t display = engine != 0 ? CallMethod(ctx, base, engine, 304) : kNone;
            Store32(PartAt(state, kRules) + 4, display);
            Store32(PartAt(state, kRules), kNone);
        }
    }

    // Which kind of game is it, and which task does the player have?
    void MarkGame(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t player)
    {
        if (Mode(ctx) != kMultiplayerMode)
        {
            const bool isTogether = Mode(ctx) == kCampaignMode && int32_t(Call(ctx, base, players_count_active)) > 1;
            AddTo(state + kGameState, isTogether ? kCampaignTogether : kCampaignAlone);
            return;
        }
        const bool isWithTeams = EngineOfMatch(ctx) != 0 && (Load32(TlsSlot(ctx, tls::kGameEngineGlobals)) & 8) != 0;
        AddTo(state + kGameState, isWithTeams ? kTeams : kEveryoneForHimself);
        constexpr uint32_t kKinds[] = {kCaptureTheFlag, kSlayer, kOddball, kKing, kSandbox, kVip, kJuggernaut, kTerritories, kAssault, kInfection};
        if (const uint32_t kind = Load32(state + known::kMatch); kind >= 1 && kind <= 10)
            AddTo(state + kGameState, kKinds[kind - 1]);

        // Does their team attack or defend?
        const uint32_t engine = EngineOfMatch(ctx);
        const uint32_t role = engine != 0 ? CallMethod(ctx, base, engine, 176, Load32(state + known::kPlayer))
                                          : Call(ctx, base, team_get_role, Load32(player + 312));
        const uint32_t options = TlsSlot(ctx, kGame) + 16, rules = Load32(options) == kMultiplayerMode ? options + 552 : 0;
        const bool isSameForAll = rules != 0 && True(Call(ctx, base, game_rules_are_symmetric, rules));

        // In three kinds of matches one player can be special: the VIP, the juggernaut, a zombie
        enum { kVipRules = 6, kJuggernautRules = 7, kInfectionRules = 10 };
        const uint32_t kind = Load32(rules), word = state + kTeamAndVoice;
        const bool canBeSpecial = kind == kVipRules || kind == kJuggernautRules || kind == kInfectionRules;
        if (canBeSpecial && (Load32(state + known::kMatch + 420) & 1) != 0)
        {
            AddTo(word, kIsSpecial);
            if (kind == kVipRules && !isSameForAll)
                AddTo(word, kIsSpecialAndDefends);
        }
        else if (isSameForAll)
        {
            AddTo(word, kDoesNotApply);
        }
        else
        {
            Mark(word, kOffense, role != 0);
            Mark(word, kDefense, role == 0);
        }
    }

    // The voice chat: what to show for them, as player_get_voice_state tells it
    void MarkVoice(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t show, uint32_t second)
    {
        Call(ctx, base, player_get_voice_state, Load32(state + known::kPlayer) & 0xFFFF, show, second);
        const uint32_t what = Load32(show), how = Load32(second), word = state + kTeamAndVoice;
        Mark(word, kVoiceNone, what == 0);
        Mark(word, kVoiceBanned, what == 1 || what == 2);
        Mark(word, kVoiceRadio, what == 3 && how == 0);
        Mark(word, kVoiceRadioSends, what == 3 && how == 1);
        Mark(word, kVoiceOpen, what == 4 && how == 0);
        Mark(word, kVoiceOpenSends, what == 4 && how == 2);
    }

    // What there is to show about the match
    void MarkMatch(uint32_t state)
    {
        const uint32_t word = state + kMatchState, match = state + known::kMatch;
        const auto IsOn = [&](uint32_t offset) { return Load8(match + offset) != 0; };
        Mark(word, kSomebodySpeaks, IsOn(148));
        Mark(word, kArming, IsOn(214));
        Mark(word, kTimeLeft, IsOn(69) || IsOn(68));
        Mark(word, kOwnPossession, IsOn(112));
        Mark(word, kOtherPossession, IsOn(125));
        const bool isBeginning = IsOn(110);
        if (!isBeginning)
        {
            const uint32_t bits = Load32(match + 420);
            Mark(word, kCustomA, (bits & 1) != 0);
            Mark(word, kCustomB, (bits & 2) != 0);
            Mark(word, kCustomC, (bits & 4) != 0);
        }
        Mark(word, kRoundBegins, isBeginning);
        Mark(word, kNetworkTest, Load8(kNetworkTest1) != 0 || Load8(kNetworkTestOther) != 0);
    }

    // How far their motion sensor reaches. In a match the rules decide
    void MarkSensor(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t player)
    {
        constexpr uint32_t k10 = 0x82022850, k25 = 0x82024448, k75 = 0x82000A5C, k150 = 0x82000A58, kAlmostNoDifference = 0x8202490C;
        double range = Real(k25);
        if (Mode(ctx) == kMultiplayerMode)
        {
            Call(ctx, base, motion_sensor_get_range, player + 744);
            range = ctx.f1.f64;
        }
        const auto Is = [&](uint32_t meters) { return std::fabs(Single(range - Real(meters))) < Real(kAlmostNoDifference); };
        const uint32_t word = state + kSensorAndCampaign;
        StoreFloat(state + 1128, range);
        Mark(word, kRange10, Is(k10));
        Mark(word, kRange25, Is(k25));
        Mark(word, kRange75, Is(k75));
        Mark(word, kRange150, Is(k150));
    }

    // The points of the mission: who is there, who speaks, and what has just happened
    void MarkCampaign(uint32_t state)
    {
        const uint32_t word = state + kSensorAndCampaign, points = state + known::kCampaign;
        const int32_t players = int32_t(Load32(points));
        for (uint32_t i = 0; i < 4; ++i)
        {
            const uint32_t speaks = kPlayer1Speaks << (i * 2);
            if (i != 0)
                Mark(word, speaks >> 1, players > int32_t(i));
            Mark(word, speaks, Load8(points + 20 + i) != 0);
        }
        Mark(word, kNewPoints, Load32(points + 76) != 0);
        Mark(word, kSeveralKills, Load8(points + 80) != 0);
        Mark(word, kPointsLost, Load8(points + 88) != 0);
    }

    // Can voices be sent now?
    bool HasVoices()
    {
        const int32_t rules = int32_t(Load32(kVoices + 16));
        return Load8(kVoices + 953) != 0 && rules > 0 && rules <= 2;
    }

    // Their weapons, grenades and shield
    void MarkBody(PPCContext& ctx, uint8_t* base, uint32_t state, uint32_t player, uint32_t user, uint32_t zoom)
    {
        constexpr uint32_t kZero2 = 0x8202251C, k3 = 0x820242D4, k2 = 0x820242D8, k1 = 0x820221FC, kLowShield = 0x82033BC0;
        Call(ctx, base, player_traits_get_shield_multiplier, player + 720);
        const bool canHaveShield = ctx.f1.f64 > Real(kZero2);
        if (zoom == kNone || zoom <= 1)
            AddTo(state + kZoomed, zoom == kNone ? kNotZoomed : zoom == 0 ? kZoom1 : kZoom2);
        const auto Has = [&](Part part) { return Load32(PartAt(state, part)) != kNone; };
        AddTo(state + kArmed, Has(kHeavyWeapon) ? kHasHeavyWeapon : Has(kLeftHand) ? kTwoWeapons : Has(kRightHand) ? kOneWeapon : kUnarmed);

        const uint32_t word = state + kUnitMisc;
        AddTo(word, Load8(state + known::kHasMotionSensor) != 0 ? kSensorIsOn : kSensorIsOff);
        const uint32_t grenade = Load32(state + known::kChosenGrenade);
        if (grenade < 4 && int32_t(Load32(state + known::kGrenades + grenade * 4)) > 0)
            AddTo(word, kFirstGrenade << grenade);
        AddTo(word, Load8(state + known::kHasBinoculars) != 0 ? kBinoculars : kNoBinoculars);
        const uint32_t view = Load32(TlsSlot(ctx, tls::kDirectors) + user * 12 + 1412);
        AddTo(word, view == 1 ? kThirdPerson : kFirstPerson);

        // Do they speak, and does anybody get it?
        if (const uint32_t who = Load32(state + known::kPlayer); who != kNone && HasVoices())
        {
            if (True(Call(ctx, base, voice_player_speaks, who & 0xFFFF)))
                AddTo(word, kSpeaks);
        }
        if (const uint32_t who = Load32(state + known::kPlayer); who != kNone && HasVoices())
        {
            if (Load8(kVoiceNotes) != 0 && Load32(kVoiceNotes + 68 + (who & 0xFFFF) * 4) != 0)
                AddTo(word, kSendsVoice);
        }

        // An extra shield counts as 2, 3 or 4 times the usual one
        const double shield = Real(state + known::kShield);
        if (shield > Real(k3))
            AddTo(word, kOvershield4);
        if (shield > Real(k2))
            AddTo(word, kOvershield3);
        if (shield > Real(k1))
            AddTo(word, kOvershield2);
        Mark(word, kCanHaveShield, canHaveShield);

        // What has to flash because it is empty or almost
        const uint32_t flashing = state + kFlashing;
        if (canHaveShield)
        {
            if (shield == Real(kZero2))
                Store32(flashing, Load32(flashing) | kShieldEmpty);
            else if (!(shield > Real(kLowShield)))
                Store32(flashing, Load32(flashing) | kShieldLow);
        }
        for (uint32_t i = 0; i < 4; ++i)
        {
            const uint32_t bit = kFirstGrenadeEmpty << i, old = Load32(flashing);
            Store32(flashing, Load32(state + known::kGrenades + i * 4) == 0 ? old | bit : old & ~bit);
        }
    }
}

// Collects all that the display of a player's screen has to know in this tick: the player's body, weapons, shield, points, the voice chat, and
// so on.
//   In:  r3 state: gets it all, 1,772 bytes (see "known" above)
//        r4 user: which player at this console
//        r5 oldBody: the body that they had in the last tick, or -1
//        r6 isNew: (byte) not 0 to act as if they had a new one
//   Out: r3 = state
// (name unconfirmed)
H3_REPLACE_INT(8212DB38, chud_state_collect, {
    const uint32_t state = ctx.r3.u32, user = ctx.r4.u32, oldBody = ctx.r5.u32, isNew = ctx.r6.u32 & 0xFF;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240 - 80);

    // Nothing is known yet
    Call(ctx, base, memory_fill, state, 0u, 1772u);
    Store32(state + known::kUser, user);
    Store32(state + known::kPlayer, kNone);
    Store32(state + known::kUnit, kNone);
    for (uint32_t i = 0; i < kPartCount; ++i)
        SetPart(state, Part(i), kNone);

    // Who plays at this part of the screen?
    const uint32_t entry = Call(ctx, base, output_user_find_state_entry, user), look = Load32(Load32(kDisplaySettings) + 4) + entry * kLookBytes;
    const uint32_t handle = user == kNone ? kNone : Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4);
    Store32(state + known::kPlayer, handle);
    if (handle == kNone)
        return state;
    const uint32_t player = TlsElement(ctx, kPlayers, handle, kPlayerBytes);
    if (isNew != 0 || Load32(player + kUnitOfPlayer) != oldBody)
        Store8(state + known::kIsNewBody, 1);

    // ---- The player's body, and what they have ----
    if (const uint32_t unit = Load32(player + kUnitOfPlayer); unit != kNone)
    {
        const uint32_t body = Data(ctx, unit), aim = body + 532;
        NoteBody(ctx, base, state, player, user, frame.Address(8));
        SetPart(state, kBody, FirstDisplay(TagData(Load32(body)) + 616));
        const uint32_t global = TlsSlot(ctx, tls::kChudGlobalData);
        ShowGrenades(ctx, base, state, user, global, kSpikeGrenades, known::kGrenades + 8);
        ShowGrenades(ctx, base, state, user, global, kFireGrenades, known::kGrenades + 12);
        Call(ctx, base, player_aim_target_describe, state, Load32(player + kUnitOfPlayer));
        NoteThings(ctx, base, state, player, body, aim);
    }
    NoteGame(ctx, base, state, user, look);

    // ---- Now the conditions ----
    MarkGame(ctx, base, state, player);
    MarkVoice(ctx, base, state, frame.Address(0), frame.Address(4));
    if (const uint32_t skin = Call(ctx, base, output_user_get_state_class, user); skin < 3)
        AddTo(state + kSkin, 1 << skin);
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isFilm = game != 0 && (Load8(game) != 0 || Load8(game + 1) != 0) && Load16(game + 320) != 0;
    Mark(state + kGameState, kIsFilm, isFilm);
    AddTo(state + kWindow, ShiftBit(Call(ctx, base, chud_get_aspect_layout, user)));

    // In Forge the monitor has crosshairs of its own
    constexpr uint32_t kBudget = 0x10;
    if (Load32(player + kUnitOfPlayer) != kNone && True(Call(ctx, base, player_is_forge_monitor, Load32(state + known::kPlayer), 0u, 0u)))
        AddTo(state + kForge, ShiftBit(Load32(state + known::kMatch + 424)) | kBudget);

    const uint32_t match = state + known::kMatch;
    Mark(state + kMatchState, kOwnPoints, Load8(match + 111) != 0);
    Mark(state + kMatchState, kOtherPoints, Load8(match + 124) != 0);
    Mark(state + kMatchState, kHasName, Call(ctx, base, ustrlen, match + 4) != 0);
    MarkMatch(state);

    // The picture of the second camera isn't shown while Cortana's picture covers the screen
    const uint32_t displays = TlsSlot(ctx, tls::kChudUserData);
    const bool hasCortana = Load32(TlsSlot(ctx, tls::kCortanaEffect)) != kNone;
    Mark(state + kMisc, kTextureCamera, !hasCortana && Load8(displays + user * kDisplayBytes + 108) != 0);
    const uint32_t zoom = Load32(state + known::kZoom);
    if (zoom != kNone && Load32(state + known::kTarget) != kNone)
        AddTo(state + kMisc, kAimsThroughScope);
    const uint32_t own = displays + Load32(state + known::kUser) * kDisplayBytes;
    Mark(state + kMisc, kTraining, Load8(own + 3848) != 0);
    Mark(state + kMisc, kObjective, int32_t(Load32(own + 4364)) > 0);

    MarkSensor(ctx, base, state, player);
    if (Mode(ctx) == kCampaignMode && int32_t(Load32(state + known::kCampaign)) > 0)
        MarkCampaign(state);
    if (Load32(state + known::kUnit) != kNone)
    {
        MarkBody(ctx, base, state, player, user, zoom);
    }
    else
    {
        AddTo(state + kZoomed, kNotZoomed);
        AddTo(state + kUnitMisc, kThirdPerson);
    }

    // What must not be shown now
    const auto Has = [&](Part part, uint32_t offset) { return Load32(PartAt(state, part) + offset) != kNone; };
    Mark(state + kHidden, kWhileZoomed, Load32(state + known::kUnit) != kNone && Load32(state + known::kZoom) != kNone);
    Mark(state + kHidden, kWithoutGrenades, Has(kHeavyWeapon, 0) || Has(kGunOfSeat, 0) || Has(kSeat, 4));
    if (!Has(kBackpack, 0))
        AddTo(state + kHidden, kWithoutBackpack);
    return state;
})
