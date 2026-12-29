// What a group of players is told (somebody left, the search failed), and measuring how good the connection to the network is.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"

#include <algorithm>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(82093F18, life_cycle_sessions_are_ready);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(822197A0, argument_list_initialize);
H3_GAME_FUNCTION(8239EAC0, list16_initialize);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A72D0, network_get_nat_type);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823D3088, connections_measure_end);
H3_GAME_FUNCTION(823D30F0, connections_measure_is_done);
H3_GAME_FUNCTION(823D3258, connections_measure_get_result);
H3_GAME_FUNCTION(823DCBA8, network_speed_add_measurement);
H3_GAME_FUNCTION(823ECC50, broadcast_reply_pack);
H3_GAME_FUNCTION(823F8AC0, session_parameters_ready);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82609AA0, XNetQosListen);
H3_GAME_FUNCTION(82609B28, XNetQosServiceLookup);
H3_GAME_FUNCTION(82609B40, XNetQosRelease);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::TlsSlot;

    // The time in milliseconds. While the network code works it stands still
    uint32_t NetworkTime(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    }

    constexpr uint32_t kSessionState = 0x679F8;
}

// Shows the players of a group what the leader's console tells them: the search for a match failed, somebody left the campaign, and so on. Each is
// shown once.
//   In:  r3 {which state, .., +80 the group's session, .., +88 the other session, .., +39160 (bool) it is known who plays here, +39161 who, 8 bytes,
//        .., +39172 the number of the last thing that was told, or -1}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82093780, life_cycle_show_group_news, {
    constexpr uint32_t kEverybody = 255, kMenuMap = 3;
    constexpr uint32_t kSettings = 0x4F08, kNews = 0x628C0, kWhoLeft = 0x62938, kIsKnown = 40, kValues = 44;  // parts of a session
    constexpr uint32_t kMembers = 32, kMemberSize = 312, kLongest = 0x100000;
    enum : uint32_t { kLeaderIsIdle = 0, kSearchFailed = 1, kSearchAgain = 2, kRematchFailed = 3, kPlayerLeft = 4 };
    enum : uint32_t { kNobody = 0, kQuit = 1, kLostConnection = 3 };
    // Numbers of the names of the messages: party_leader_idle_controller and so on
    const uint32_t cycle = ctx.r3.u32, session = Load32(cycle + 80), settings = session + kSettings;
    GuestFrame frame(ctx, base, 80);
    const auto Show = [&](uint32_t message, bool mustPress) {
        Call(ctx, base, player_message_show, kPlayerMessages, message, 0u, 0u, kEverybody, 0u, mustPress ? 1u : 0u);
    };
    const auto ShowNews = [&](uint32_t news) {
        switch (Load32(news))
        {
        case kLeaderIsIdle:
            return Show(alerts::kPartyLeaderIdleController, true);
        case kSearchFailed:
            return Show(alerts::kMatchmakingSearchTimedOut, true);
        case kSearchAgain:
            return Show(alerts::kToastRestartingSearch, false);
        case kRematchFailed:
            return Show(alerts::kRematchErrorEncountered, false);
        case kPlayerLeft:
        {
            // Who, and how?
            const uint32_t left = settings + kWhoLeft;
            if ((Load32(left + kIsKnown) & 1) == 0)
                return;
            const uint32_t how = Load32(left + kValues);
            if (how == kQuit && Load32(left + kValues + 4) != Load32(session + 19092))  // not this console itself
                Show(alerts::kPlayerQuitFromCampaignError, true);
            else if (how == kLostConnection)
                Show(alerts::kPlayerDroppedFromCampaignError, true);
            return;
        }
        default:
            return;
        }
    };

    const uint32_t state = Load32(session + kSessionState);
    if (state >= 4 && state < 10 && True(Call(ctx, base, game_in_progress)) && Load32(TlsSlot(ctx, kGame) + 16) == kMenuMap)
    {
        const uint32_t player = frame.Address(0), isKnown = cycle + 39160, lastNews = cycle + 39172;
        if (True(Call(ctx, base, system_session_get_id, Load32(session + 0x682F0), player)))
        {
            Store64(isKnown + 1, Load64(player));
            Store8(isKnown, 1);
        }
        const uint32_t part = settings + kNews;
        if (Load8(isKnown) != 0 && (Load32(part + kIsKnown) & 1) == 0)
            Store32(lastNews, kNone);
        else if (Load8(isKnown) != 0)
        {
            // Since when is somebody of this console in the group? News from before that aren't shown
            const uint32_t news = part + kValues, members = session + kMembers, own = Load32(members + 19060);
            int32_t since = kLongest;
            uint32_t i = Call(ctx, base, bit_vector16_first_set_4524, members);
            while (i != kNone)
            {
                const uint32_t member = members + i * kMemberSize;
                if (Load32(member + 4540) == own)
                    since = std::min(since, int32_t(Load32(member + 4548)));
                i = Call(ctx, base, bit_vector16_next_set_4524, members, i);
            }
            if (Load32(news + 4) != Load32(lastNews) && since < int32_t(Load32(news + 8)))
                ShowNews(news);
            Store32(lastNews, Load32(news + 4));
        }
    }

    // While a match is prepared or played, another console may have to take over
    const int32_t step = int32_t(Load32(cycle));
    const bool isMatch = (step >= 11 && step <= 14) || step == 17;
    if (isMatch && Load32(Load32(cycle + 88) + kSessionState) == 10)
        Show(alerts::kToastMatchmakingProblemMigration, false);
    return ctx.r3.u32;
})

// Do both sessions have the settings that the present state needs? If they don't, asks for them.
//   In:  r3 {which state, +4 the states {functions, .., +16 bits: 1 needs the group's session, 2 needs the other one, .., +24 and +32 which settings,
//        one bit each}, .., +80 the group's session, .., +88 the other session}
//   Out: r3 (bool) they have
// (name unconfirmed)
H3_REPLACE_INT(82094020, life_cycle_settings_are_ready, {
    constexpr uint32_t kSettings = 0x4F08, kAskFor = 20;  // a function of the state
    const uint32_t cycle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t isReady = Call(ctx, base, life_cycle_sessions_are_ready, cycle);
    // Without the sessions themselves there is nothing to ask
    if (!True(isReady))
        return isReady;
    const uint32_t state = Load32(cycle + 4 + Load32(cycle) * 4);
    const auto IsMissing = [&](uint32_t which, uint32_t session, uint32_t needed) {
        if ((Load8(state + 16) & which) == 0)
            return false;
        const uint32_t address = Load32(cycle + session);
        if (True(Call(ctx, base, session_parameters_ready, address + kSettings, Whole{Load64(state + needed)})))
            return false;
        if (True(Call(ctx, base, session_is_host, address)))
            CallMethod(ctx, base, state, kAskFor, which);
        return true;
    };
    // First the group's session, then the other one
    if (IsMissing(1, 80, 24))
        isReady = 0;
    if (IsMissing(2, 88, 32))
        isReady = 0;
    return isReady;
})

// Measures how fast this console's connection to the network is, and keeps the result for others to ask.
//   In:  r3 {the result, 32 bytes {.., +16 and +20 two speeds, ..}, +32 bits: 1 it runs, 2 there is a result, 4 it failed, +36 the request or -1, +40
//        when it was started, or 0}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820941F0, network_speed_measure, {
    enum : uint32_t { kIsRunning = 1, kHasResult = 2, kHasFailed = 4 };
    constexpr uint32_t kRequestSize = 12, kInUse = 1;
    constexpr int32_t kTimeBetween = 2000;                                         // milliseconds
    constexpr uint32_t kLastResult = 0x82F2842C, kHasLast = 0x82F2842A, kLastCounts = 0x82F2844C;
    constexpr uint32_t kNetworking = 0x8204E004, kQuality = 0x8204E010;           // "networking", "qos"
    const uint32_t measure = ctx.r3.u32, bits = measure + 32, request = measure + 36, startTime = measure + 40;
    GuestFrame frame(ctx, base, 128);
    const auto MayStart = [&] {
        if ((Load8(bits) & (kHasResult | kIsRunning)) != 0 || !True(Call(ctx, base, console_is_online)))
            return false;
        const uint32_t before = Load32(startTime);
        return before == 0 || int32_t(NetworkTime(ctx, base) - before) >= kTimeBetween;
    };
    if (MayStart())
    {
        const uint32_t made = frame.Address(48);
        uint32_t handle = kNone;
        if (Load8(kMeasuringIsReady) != 0 && Call(ctx, base, XNetQosServiceLookup, 0u, 0u, made) == 0)
        {
            handle = Call(ctx, base, datum_new, Load32(kMeasurements));
            if (handle != kNone)
            {
                const uint32_t entry = Element(Load32(kMeasurements), handle, kRequestSize);
                Store32(entry + 4, kInUse);
                Store32(entry + 8, Load32(made));
            }
            else
                Call(ctx, base, XNetQosRelease, Load32(made));  // no place to note it: give it back
        }
        Store32(request, handle);
        Store32(startTime, NetworkTime(ctx, base));
        Store8(bits, Load8(bits) | (Load32(request) == kNone ? kHasFailed : kIsRunning));
    }

    if ((Load8(bits) & kIsRunning) == 0)
        return ctx.r3.u32;
    const uint32_t handle = Load32(request);
    if (!True(Call(ctx, base, connections_measure_is_done, handle)))
        return ctx.r3.u32;  // not finished yet
    if (True(Call(ctx, base, connections_measure_get_result, handle, 0u, measure)))
    {
        // One of the speeds is often measured much too high; then it is estimated from the other one
        if (Load8(kSpeedIsLimited) != 0)
        {
            const int32_t least = int32_t(Load32(measure + 16) * Load32(kSpeedLeastPercent)) / 100, other = int32_t(Load32(measure + 20));
            const int32_t divisor = int32_t(Load32(kSpeedDivisor));
            if (least > other)
                Store32(measure + 16, divisor != 0 ? uint32_t(other / divisor) : 0);
        }
        Call(ctx, base, network_get_nat_type);
        Call(ctx, base, argument_list_initialize, frame.Address(64), 0u, kQuality, 1u, kNetworking);
        Call(ctx, base, network_speed_add_measurement, measure);
        Store8(kHasLast, 1);
        for (uint32_t i = 0; i < 32; i += 4)
            Store32(kLastResult + i, Load32(measure + i));
        Store32(kLastCounts, Load32(kNetworkSpeedCounts));
        Store32(kLastCounts + 4, Load32(kNetworkSpeedCounts + 4));
        Store8(bits, (Load8(bits) | kHasResult) & ~kHasFailed);
    }
    else
        Store8(bits, Load8(bits) | kHasFailed);
    Call(ctx, base, connections_measure_end, Load32(request));
    Store32(request, kNone);
    Store8(bits, Load8(bits) & ~kIsRunning);
    return ctx.r3.u32;
})

// Keeps ready what other consoles get when they ask about this one's session (which game, how many players), so that they can answer without the
// game.
//   In:  r3 {functions {the session's name, whether it may be found, what is told, how many bits each second it may use, it was given}, .., +12 when
//        it was given last, +16 what was given last, 5064 bytes}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82094470, session_answer_update, {
    enum : uint32_t { kGetName = 0, kMayBeFound = 4, kDescribe = 8, kGetSpeed = 12, kWasGiven = 16 };
    enum : uint32_t { kStart = 1, kStop = 2, kSetAnswer = 4, kSetSpeed = 8 };  // what the system is told
    constexpr uint32_t kSpeedWhenOff = 0x82808B4C, kSize = 5064, kMostPacked = 1020;
    const uint32_t answer = ctx.r3.u32, timeBefore = answer + 12, given = answer + 16;
    GuestFrame frame(ctx, base, 6160);
    const uint32_t name = frame.Address(0), packed = frame.Address(16), now = frame.Address(1040);
    const auto CallOwn = [&](uint32_t function, auto... arguments) {
        return CallMethod(ctx, base, answer, function, arguments...);
    };
    const auto Tell = [&](uint32_t text, uint32_t size, uint32_t speed, uint32_t what) {
        if (Load8(kMeasuringIsReady) != 0)
            Call(ctx, base, XNetQosListen, name, text, size, speed, what);
    };
    // Without a name nobody can find it
    if (!True(CallOwn(kGetName, name)))
        return ctx.r3.u32;
    // Not all the time
    if (const uint32_t before = Load32(timeBefore); before != 0)
        if (int32_t(NetworkTime(ctx, base) - before) < int32_t(Load32(kAnswerPause)))
            return ctx.r3.u32;

    const auto Give = [&] {
        // What would be told now?
        if (!True(CallOwn(kMayBeFound)))
            return false;
        Call(ctx, base, list16_initialize, now);
        Call(ctx, base, memory_fill, now, 0u, kSize);
        if (!True(CallOwn(kDescribe, now)))
            return false;
        bool isSame = true;
        for (uint32_t i = 0; i < kSize && isSame; ++i)
            isSame = Load8(now + i) == Load8(given + i);
        // The system tells the same as before, so it needs nothing
        if (isSame)
            return true;
        // It must fit into one packet
        const uint32_t size = Call(ctx, base, broadcast_reply_pack, now, kMostPacked, packed);
        if (int32_t(size) <= 0)
            return false;
        Tell(packed, size, 0, kStart | kSetAnswer);
        Tell(0, 0, CallOwn(kGetSpeed), kStart | kSetSpeed);
        CallOwn(kWasGiven);
        Call(ctx, base, memory_copy, given, now, kSize);
        return true;
    };
    // Nothing may be told: the system stops answering
    if (!Give())
    {
        Tell(0, 0, 0, kStop | kSetAnswer);
        Tell(0, 0, Load32(kSpeedWhenOff), kStop | kSetSpeed);
        Call(ctx, base, memory_fill, given, 0u, kSize);
    }
    const uint32_t time = NetworkTime(ctx, base);
    Store32(timeBefore, time);
    ctx.r3.u64 = time;
    return time;
})
