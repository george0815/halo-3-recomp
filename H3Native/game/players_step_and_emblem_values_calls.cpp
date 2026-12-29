// The players' part of a step of the game, the colors of a player's emblem, and which stage a mission's task takes.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"

#include <cstdint>

H3_GAME_FUNCTION(820807A0, game_is_playback);  // game_globals_option_304_active
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A1970, player_action_clear);
H3_GAME_FUNCTION(820A33D8, player_action_is_valid);  // sound_source_valid
H3_GAME_FUNCTION(820A7860, game_is_network_client);  // game_globals_type_is_4
H3_GAME_FUNCTION(820A7888, players_flag_12_clear);
H3_GAME_FUNCTION(820A7940, game_is_not_kind_four);
H3_GAME_FUNCTION(820A79F8, player_spawn);
H3_GAME_FUNCTION(820A8508, player_control_record_push);
H3_GAME_FUNCTION(820A8730, unit_control_begin);
H3_GAME_FUNCTION(820A8828, unit_control_apply);
H3_GAME_FUNCTION(821B8CF8, game_can_lose_co_op_player);
H3_GAME_FUNCTION(821D7868, players_bring_together_at_switch);
H3_GAME_FUNCTION(821D9478, player_come_back);
H3_GAME_FUNCTION(821D9960, players_update_activity);
H3_GAME_FUNCTION(821DAE10, player_input_note_changes);
H3_GAME_FUNCTION(821DB0E0, player_do_actions);
H3_GAME_FUNCTION(821DC288, player_control_unit);
H3_GAME_FUNCTION(821E0650, player_set_pending_input);
H3_GAME_FUNCTION(82215458, player_input_keep);
H3_GAME_FUNCTION(822197A0, argument_list_initialize);
H3_GAME_FUNCTION(82240050, cinematic_scene_stops_players);
H3_GAME_FUNCTION(82266F10, player_work_out_traits);
H3_GAME_FUNCTION(8227B5A8, player_wait_for_life);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kPlayerSize = 880, kGameKind = 16;  // (offset in the game's data)
    enum : uint32_t
    {
        kCampaign = 1,
        kMultiplayer = 2
    };

    // The bit that stands for one player, 0 for numbers that have none (the console's shifts look at 6 bits)
    uint32_t OneBit(uint32_t which) { return (which & 63) > 31 ? 0 : 1u << (which & 63); }
}

// The players' part of each step of the game, before anything moves: lets the dead come back, and hands on what each player pressed to the body.
//   In:  r3 what the players do {.., +8 one bit for each player who does something, +12 the picture's number, +16 for each player 116 bytes {how the
//        body is chosen, +4 (byte) which body, +12 where the player looks, .., +52 (short) buttons, ..}}
//   Out: r3 = 0
// (ElDorito: players_update_before_game)
H3_REPLACE_INT(820A70C0, players_update_before_game, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kActionSize = 116;
    constexpr uint32_t kSkipFilm = 0x1000, kCinematicsText = 0x8203CC94, kSkippedText = 0x8203CCA0;
    enum : uint32_t  // a player's bits
    {
        kInGame = 0x1,
        kLeft = 0x2,
        kIsNew = 0x8,  // has had no body yet
        kMustWait = 0x2000
    };
    const uint32_t step = ctx.r3.u32;
    GuestFrame frame(ctx, base, 512);
    const uint32_t search = frame.Address(52), handleAt = frame.Address(56), list = frame.Address(80), action = frame.Address(80);
    const auto Ticks = [&] { return double(float(Short(TlsSlot(ctx, kGameTime) + 4))); };  // in a second
    // Goes on to the next player; gives the data, or 0 at the end
    const auto Next = [&] {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(48), player);
        return player;
    };
    const auto First = [&] {
        Store32(frame.Address(60), kNone);
        Store32(handleAt, kNone);
        Store32(search, TlsSlot(ctx, kPlayers));
        return Next();
    };

    if (Load8(TlsSlot(ctx, tls::kPlayersGlobals) + 124) != 0)
        Call(ctx, base, players_bring_together_at_switch);
    Call(ctx, base, players_update_activity);
    Store32(TlsSlot(ctx, tls::kPlayerControlDeterministic), Load32(step + 12));

    // In a film the players at this console do what was recorded
    if (True(Call(ctx, base, game_is_playback)))
        for (uint32_t user = 0; user < 4; ++user)
        {
            const uint32_t player = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + user * 4);
            if (player == kNone)
                continue;
            const int32_t which = int16_t(player);
            if ((Load32(step + 8) & OneBit(uint32_t(which))) != 0)
                Call(ctx, base, player_input_keep, user, step + 16 + uint32_t(which) * kActionSize);
        }

    // Who is in the game but has no body? In multiplayer they are put on a list
    int32_t waiting = 0;
    for (uint32_t player = First(); player != 0; player = Next())
    {
        const uint32_t bits = Load32(player + 4);
        if ((bits & kLeft) != 0 || (bits & kInGame) == 0 || Load32(player + 40) != kNone)
            continue;
        const uint32_t kind = Load32(TlsSlot(ctx, kGame) + kGameKind);
        if (kind == kMultiplayer)
        {
            if (!True(Call(ctx, base, game_is_not_kind_four)))
                continue;
            const uint32_t handle = Load32(handleAt);
            if (True(Call(ctx, base, player_wait_for_life, handle)))
                Store32(list + uint32_t(waiting++) * 4, handle);
            continue;
        }
        if (kind != kCampaign || True(Call(ctx, base, game_is_network_client)) || (bits & kMustWait) != 0)
            continue;
        if ((bits & kIsNew) != 0)
        {
            // The first body comes at once
            Call(ctx, base, player_spawn, Load32(handleAt), 0u);
            continue;
        }
        if (!True(Call(ctx, base, game_has_several_coop_players)) || !True(Call(ctx, base, game_can_lose_co_op_player)))
            continue;
        // Playing together: the player comes back in three seconds
        const uint32_t data = TlsElement(ctx, kPlayers, Load32(handleAt), kPlayerSize);
        if (Load8(data + 628) != 0)
            continue;
        constexpr uint32_t kSeconds = 0x820242D4;  // 3
        Store8(data + 628, 1);
        Store8(data + 629, 0);
        Store32(data + 624, uint32_t(objects::TruncateToInt32(Single(Ticks() * Real(kSeconds) + Real(kHalf)))));
    }

    // They come back in random order, so that nobody always gets the best place
    while (waiting > 0)
    {
        int32_t which = 0;
        if (waiting > 1)
            which = int32_t(NextRandom(TlsSlot(ctx, kRandomSeed)) >> 16) % waiting;
        const uint32_t handle = Load32(list + uint32_t(which) * 4);
        const auto TellEngine = [&](uint32_t function) {
            if (Call(ctx, base, multiplayer_engine_get) == 0)
                return;
            const uint32_t engine = Call(ctx, base, multiplayer_engine_get);
            CallMethod(ctx, base, engine, function, handle);
        };
        if (True(Call(ctx, base, player_wait_for_life, handle)))
        {
            constexpr uint32_t kBeforeSpawn = 64, kAfterSpawn = 68;
            TellEngine(kBeforeSpawn);
            Call(ctx, base, player_work_out_traits, handle);
            if (True(Call(ctx, base, player_spawn, handle, 0u)))
                TellEngine(kAfterSpawn);
        }
        else if (const uint32_t data = TlsElement(ctx, kPlayers, handle, kPlayerSize); (Load32(data + 4) & kIsNew) != 0)
        {
            // There is no place for a new one now: the player waits as many seconds as the rules say
            const uint32_t game = TlsSlot(ctx, kGame) + kGameKind, rules = Load32(game) == kMultiplayer ? game + 552 : 0;
            const double seconds = double(float(Load8(rules + 267)));
            Store32(data + 632, uint32_t(objects::TruncateToInt32(Single(Ticks() * seconds + Real(kHalf)))));
        }
        --waiting;
        if (which != waiting)
            Store32(list + uint32_t(which) * 4, Load32(list + uint32_t(waiting) * 4));
    }
    Call(ctx, base, players_flag_12_clear);
    Store16(TlsSlot(ctx, tls::kPlayersGlobals) + 122, 0);
    for (uint32_t player = First(); player != 0; player = Next())
        Call(ctx, base, player_come_back, Load32(handleAt));

    // Note in which part of the level each player is: that of the body, or of what it sits in
    for (uint32_t player = First(); player != 0; player = Next())
    {
        uint32_t object = Load32(player + 40);
        if (object == kNone)
            object = Load32(player + 44);  // the last body
        if (object == kNone)
            continue;
        for (uint32_t parent = object; parent != kNone; parent = Load32(Data(ctx, parent) + 16))
            object = parent;
        const uint32_t data = Data(ctx, object);
        if (Load8(data + 28) == 255)
            continue;
        Store8(player + 36, Load8(data + 28));
        Store8(player + 37, Load8(data + 29));
    }

    // At last hand on what each player does
    for (uint32_t player = First(); player != 0; player = Next())
    {
        const uint32_t handle = Load32(handleAt), which = handle & 0xFFFF, wanted = step + 16 + which * kActionSize;
        if ((Load32(step + 8) & OneBit(which)) == 0 || !True(Call(ctx, base, player_action_is_valid, wanted)) || wanted == 0)
            continue;
        const uint32_t body = Load32(player + 40);
        if (body == kNone)
            continue;
        const uint32_t bodyData = Data(ctx, body);
        if ((Load32(bodyData + 372) & 1) == 0)
            continue;
        if ((Load16(wanted + 52) & kSkipFilm) != 0 && (True(Call(ctx, base, cinematic_scene_stops_players)) || Load8(kMovieRuns + 6) != 0))
        {
            // A film within the campaign is skipped, a few ticks from now
            const uint32_t switches = TlsSlot(ctx, tls::kCinematics);
            if (Load8(switches + 48) == 0)
            {
                Store8(switches + 48, 1);
                Store32(switches + 52, Load32(TlsSlot(ctx, kGameTime) + 12));
                Store32(switches + 56, Load32(TlsSlot(ctx, kGameTime) + 12) + 10);
            }
            Call(ctx, base, argument_list_initialize, frame.Address(336), 0u, kSkippedText, 1u, kCinematicsText);
        }
        const uint32_t input = TlsSlot(ctx, tls::kPlayersGlobals);
        if (Load8(input + 4) == 0)
        {
            Call(ctx, base, memory_copy, action, wanted, kActionSize);
            Call(ctx, base, player_set_pending_input, handle, action);
            if (Load8(input + 5) != 0)
            {
                // The player may only look around: keep that and forget the rest
                const uint32_t how = Load32(action), chosen = Load8(action + 4);
                const uint64_t look = Load64(action + 12);
                Call(ctx, base, player_action_clear, action);
                Store32(action, how);
                Store8(action + 4, chosen);
                Store64(action + 12, look);
            }
            Call(ctx, base, player_input_note_changes, handle, action);
            Call(ctx, base, player_control_record_push, handle, action);
            if (!True(Call(ctx, base, player_is_forge_monitor, handle, 0u, 0u)))
                Call(ctx, base, player_do_actions, handle, Load32(player + 40), action);
            if (Load32(action) == 1 && Load8(action + 4) == Load8(bodyData + 520))
                Call(ctx, base, player_control_unit, handle, Load32(player + 40), action);
            continue;
        }
        if (Load32(bodyData + 364) != kNone)
            continue;
        // The players can't do anything now: the body stands still and goes on looking where it looked
        const uint32_t control = frame.Address(208), unit = Load32(player + 40), unitData = Data(ctx, unit);
        Call(ctx, base, unit_control_begin, control);
        Copy(control + 40, unitData + 400, 12);
        Copy(control + 52, unitData + 412, 12);
        Copy(control + 64, unitData + 448, 12);
        Call(ctx, base, unit_control_apply, unit, control);
    }
    return 0;
})

// Gives a value of a player's emblem, the picture on the armor, for the models and pictures that show it.
//   In:  r3 player, or -1; r4 (number of) the value's name; r5 where to put the value; r6 where to put whether there is one (byte)
//   Out: r3 (bool) there is one
// (name unconfirmed)
H3_REPLACE_INT(820A82B8, player_get_emblem_value, {
    // The names' numbers follow each other: emblem_active, emblem_foreground_index, emblem_background_index, emblem_alternate_foreground_enabled,
    // emblem_flip_foreground_image, emblem_flip_background_image, emblem_primary_color_index, emblem_secondary_color_index and
    // emblem_background_color_index
    constexpr uint32_t kFirstName = 628, kNames = 9;
    const uint32_t player = ctx.r3.u32, name = ctx.r4.u32 - kFirstName, valueAt = ctx.r5.u32, existsAt = ctx.r6.u32;
    if (player == kNone || name >= kNames)
    {
        Store32(valueAt, Load32(kZero));
        Store8(existsAt, 0);
        return 0;
    }
    const uint32_t data = TlsElement(ctx, kPlayers, player, kPlayerSize), bits = Load8(data + 120);
    const auto Value = [&]() -> int32_t {
        switch (name)
        {
        case 0:
            return Load32(TlsSlot(ctx, kGame) + kGameKind) == kMultiplayer ? 1 : 0;
        case 1:
            return Load8(data + 118);
        case 2:
            return Load8(data + 119);
        case 3:
            return (bits & 1) == 0 ? 1 : 0;
        case 4:
            return (bits & 2) != 0 ? 1 : 0;
        case 5:
            return (bits & 4) != 0 ? 1 : 0;
        case 6:
            return int8_t(Load8(data + 121));
        case 7:
            return int8_t(Load8(data + 122));
        default:
            return int8_t(Load8(data + 123));
        }
    };
    StoreFloat(valueAt, double(float(Value())));
    Store8(existsAt, 1);
    return 1;
})

// Chooses the stage of a mission's task for a creature or the whole group: the furthest one after the present that may begin; if there is none, the
// present stage says itself how it goes on.
//   In:  r3 {(short) the present stage, 0 to 3, ..}; r4 and r5 are handed on to the stages' functions
//   Out: r3 the new stage, or -1: it stays (or what the present stage's function gave)
// (name unconfirmed)
H3_REPLACE_INT(820AA420, task_choose_stage, {
    constexpr uint32_t kStages = 0x8272D288, kStageSize = 12;  // {number, +4 may it begin?, +8 how does it go on?}, functions or 0
    constexpr int32_t kLastStage = 3;
    const uint32_t state = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    for (int32_t stage = kLastStage; stage > Short(state); --stage)
    {
        const uint32_t mayBegin = Load32(kStages + uint32_t(stage) * kStageSize + 4);
        if (mayBegin != 0 && True(CallIndirect(ctx, base, mayBegin, first, second)))
            return uint32_t(stage);
    }
    const uint32_t goesOn = Load32(kStages + uint32_t(int32_t(Short(state))) * kStageSize + 8);
    // No later stage may begin: stay
    if (goesOn == 0)
        return kNone;
    CallIndirect(ctx, base, goesOn, state, first, second);
    return ctx.r3.u32;
})
