// How consoles find and join each other's sessions, and what the lobby does until the next match begins.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"

#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(821E5A18, map_get_file_name);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823B1E60, network_session_get_start_mode);
H3_GAME_FUNCTION(823B5898, map_choice_set_or_ask);
H3_GAME_FUNCTION(823C9F90, bit_vector16_first_set);
H3_GAME_FUNCTION(823C9FE0, bit_vector16_next_set);
H3_GAME_FUNCTION(823CC5E0, session_row_admit_first);
H3_GAME_FUNCTION(823CC6C0, session_row_find);
H3_GAME_FUNCTION(823CE2B0, session_add_console_players);
H3_GAME_FUNCTION(823CE468, session_answer_player_request);
H3_GAME_FUNCTION(823CE568, session_remove_machine);
H3_GAME_FUNCTION(823CE618, session_leave);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823D03A8, session_drop_console);
H3_GAME_FUNCTION(823D1748, session_test_player_request);
H3_GAME_FUNCTION(823D8CA0, setting_may_be_asked_for);
H3_GAME_FUNCTION(823DE560, lobby_choose_playlist);
H3_GAME_FUNCTION(823DF5B8, menu_countdown_update);
H3_GAME_FUNCTION(823DF6B0, session_advance_start);
H3_GAME_FUNCTION(823DFA48, lobby_share_match_lists);
H3_GAME_FUNCTION(823E0068, lobby_update_status);
H3_GAME_FUNCTION(823E0B70, lobby_choose_default_map);
H3_GAME_FUNCTION(823FD908, system_session_make_anew);
H3_GAME_FUNCTION(823FDAD0, system_session_add_players);
H3_GAME_FUNCTION(823FDB60, system_session_remove_players);
H3_GAME_FUNCTION(823FE040, system_session_get_flags);
H3_GAME_FUNCTION(82450AC8, loading_picture_may_end);
H3_GAME_FUNCTION(8257B530, skill_values_update);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kConsoleSize = 280, kPlayerSize = 312;  // in a session's list of members
    constexpr uint32_t kProfileSize = 1592;

    bool Bit(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }

    // What all consoles in a session share: {.., +40 bits: 1 it is known, +44 the value}. Gives the value's address, or 0
    uint32_t Shared(uint32_t setting) { return Bit(Load32(setting + 40), 0) ? setting + 44 : 0; }

    // Milliseconds, or the time that was set for all
    uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        if (Load8(kClockIsHeld) == 0)
            return Call(ctx, base, system_milliseconds);
        ctx.r3.u64 = Load32(kClockIsHeld + 4);
        return ctx.r3.u32;
    }

    // Says how a task of the lobby ended: {.., +96 it did, +100 how, +104 how many bytes, +108 them}
    void SetAnswer(PPCContext& ctx, uint8_t* base, uint32_t task, uint32_t how, uint32_t from, uint32_t bytes)
    {
        Store32(task + 104, bytes);
        Store32(task + 100, how);
        Store8(task + 96, 1);
        for (uint32_t i = 0; i < 16; i += 4)
            Store32(task + 108 + i, 0);
        if (int32_t(bytes) > 0)
            Call(ctx, base, memory_copy, task + 108, from, bytes);
    }

    // Is this console the one that leads the session?
    bool Leads(uint32_t session) { return Load32(session + 40) != kNone && Load32(session + 19092) == Load32(session + 44); }
}

// Works out again a player's experience and skill in a session. If they are different now, all consoles are to be told.
//   In:  r3 members: the session's list of members
//        r4: which player
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823CBFD8, session_update_skill, {
    const uint32_t members = ctx.r3.u32, player = members + ctx.r4.u32 * kPlayerSize + 4528, skill = player + 272;
    GuestFrame frame(ctx, base, 64);
    const uint32_t now = frame.Address(0);
    for (uint32_t i = 0; i < 32; i += 4)
        Store32(now + i, 0);
    const uint32_t result = Call(ctx, base, skill_values_update, player + 144, player + 204, now);
    bool same = true;
    for (uint32_t i = 0; i < 32; i += 4)
        same = same && Load32(now + i) == Load32(skill + i);
    // Nothing new: nobody has to know
    if (same)
        return result;
    Copy(skill, now, 32);
    // Two counters that say: something about the members has changed
    Store32(members + 8, Load32(members + 8) + 1);
    Store32(members + 19064, Load32(members + 19064) + 1);
    return result;
})

// Looks after the consoles that want to come into a session, or that this console wants to follow into another one: takes them when their
// profile was accepted, refuses them if not, and forgets those that wait for too long.
//   In:  r3 session: its last part, from +426736 on: {which profile is asked, .., +8 this console's own id (8 bytes), .., +24 when somebody
//          was last taken, .., +40 who is asked about (8 bytes), +48, +52, +56 (8 bytes), +64, +65 and +66 what is known about it}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823CDB80, session_update_joining, {
    // What a console in the list does (+76)
    enum : uint32_t { kLost = 3, kAsks = 4, kWaitsForAnswer = 5, kRefused = 6, kAccepted = 7, kJoined = 8 };
    constexpr uint32_t kNoAnswer = 22;
    const uint32_t session = ctx.r3.u32, members = session + 32, asked = session + 426736, stateAt = session + 424440;
    const uint32_t who = asked + 40;
    GuestFrame frame(ctx, base, 192);
    const uint32_t flagsAt = frame.Address(16);

    const auto First = [&] { return Call(ctx, base, bit_vector16_first_set, members); };
    const auto Next = [&](uint32_t console) { return Call(ctx, base, bit_vector16_next_set, members, console); };
    const auto Entry = [&](uint32_t console) { return members + console * kConsoleSize; };
    const auto TellAll = [&] {
        Store32(members + 8, Load32(members + 8) + 1);
        Store32(members + 19064, Load32(members + 19064) + 1);
    };
    const auto Check = [&] {
        Store8(frame.Address(7), 1);
        return Call(ctx, base, session_test_player_request, session, who, Load32(asked + 48), Load32(asked + 52),
            Whole{ Load64(asked + 56) }, uint32_t(Load8(asked + 64)), uint32_t(Load8(asked + 65)));
    };
    const auto Answer = [&](uint32_t what) { Call(ctx, base, session_answer_player_request, session, what); };
    const auto Forget = [&](uint64_t id) { Call(ctx, base, session_remove_machine, session, Whole{ id }); };

    // Bits: 5 waits, 6 the profile was accepted, 7 it was refused
    const uint32_t profile = Load32(asked);
    Call(ctx, base, system_session_get_flags, flagsAt, profile);
    uint32_t flags = Load16(flagsAt);
    const bool accepted = Bit(flags, 6);
    if (accepted || Bit(flags, 7))
    {
        const uint32_t profileBits = kSystemSessions + profile * kProfileSize + 8;
        Store32(profileBits, Load32(profileBits) & ~0x1800u);
        if (Load64(who) == 0)
        {
            // This console, or one of those that go with it
            uint32_t console = First();
            while (console != kNone && Load32(Entry(console) + 76) != kWaitsForAnswer)
                console = Next(console);
            // Everybody who came with that console gets the same answer
            if (console != kNone)
            {
                const uint64_t id = Load64(Entry(console) + 288);
                if (accepted)
                {
                    for (; console != kNone; console = Next(console))
                    {
                        const uint32_t entry = Entry(console);
                        if (Load32(entry + 76) != kWaitsForAnswer || Load64(entry + 288) != id)
                            continue;
                        Store32(entry + 76, console == Load32(members + 16) ? kAccepted : kRefused);
                        TellAll();
                    }
                }
                else if (id == Load64(asked + 8))
                {
                    if (const uint32_t mine = Load32(asked);
                             mine == kNone || !Bit(Load32(kSystemSessions + mine * kProfileSize + 8), 1))
                    {
                        Call(ctx, base, session_close, session);
                        flags = 0;
                    }
                    else
                    {
                        // Ask again for this console, and let the others go
                        for (console = First(); console != kNone; console = Next(console))
                        {
                            if (console == Load32(members + 16))
                            {
                                Store32(Entry(console) + 76, kAsks);
                                TellAll();
                            }
                            else
                                Call(ctx, base, session_drop_console, session, console, uint32_t(kRefused));
                        }
                        Call(ctx, base, system_session_make_anew, Load32(asked), 1u);
                    }
                }
                else
                    Forget(id);
            }
        }
        else
        {
            // Another console asked this one
            uint32_t answer = kNoAnswer;
            bool isTaken = false;
            if (accepted)
            {
                answer = Check();
                if (answer == 0)
                {
                    isTaken = Call(ctx, base, session_row_find, members, who) != kNone;
                    if (isTaken)
                        Call(ctx, base, session_row_admit_first, members);
                    else
                        answer = kNoAnswer;
                }
                if (!isTaken)
                    Call(ctx, base, system_session_remove_players, Load32(asked), who, 1u);
            }
            Answer(answer);
        }
    }

    if (Load32(stateAt) != 0)
    {
        // Consoles that belong together (they have the same id) go on together: only when all of them are as far
        uint32_t ready = 0;
        for (uint32_t console = First(); console != kNone; console = Next(console))
        {
            const uint32_t state = Load32(Entry(console) + 76);
            if (state == kAccepted || (state == kAsks && !Bit(flags, 5)))
                ready |= ShiftBit(console);
        }
        for (uint32_t i = 0; ready != 0; ++i)
        {
            if ((ready & ShiftBit(i)) == 0)
                continue;
            ready &= ~ShiftBit(i);
            const uint32_t state = Load32(Entry(i) + 76);
            const uint64_t id = Load64(Entry(i) + 288);
            bool all = true;
            for (uint32_t console = First(); console != kNone; console = Next(console))
            {
                if (Load64(Entry(console) + 288) == id)
                {
                    ready &= ~ShiftBit(console);
                    all = all && Load32(Entry(console) + 76) == state;
                }
            }
            // Another console of this group isn't as far
            if (!all)
                continue;
            if (state == kAsks)
            {
                Call(ctx, base, session_add_console_players, session, Whole{ id });
                flags |= 32;
            }
            else
            {
                for (uint32_t console = i; console != kNone; console = Next(console))
                {
                    if (Load64(Entry(console) + 288) != id)
                        continue;
                    Store32(Entry(console) + 76, kJoined);
                    Store64(Entry(console) + 288, 0);
                    TellAll();
                }
                Store32(asked + 24, Now(ctx, base));
            }
            break;
        }
    }

    // The next one who asked, out of a list in which the newest is written behind the last
    if (Load32(stateAt) != 0 && !Bit(flags, 5))
    {
        const uint32_t oldest = Load32(members + 20192), newest = Load32(members + 20196);
        const uint32_t request = oldest == newest ? 0 : members + oldest * 232 + 19264, askedAt = frame.Address(16);
        Store8(askedAt, 1);
        if (request != 0)
        {
            Copy(who, request, 8);
            Copy(asked + 48, request + 8, 8);
            Copy(asked + 56, request + 88, 8);
            Store8(asked + 64, Load8(request + 97));
            Store8(asked + 65, Load8(request + 104));
            Store8(asked + 66, Load8(request + 105));
            // Refuse them, or ask the online service about them
            if (const uint32_t answer = Check(); answer != 0)
                Answer(answer);
            else
                Call(ctx, base, system_session_add_players, Load32(asked), request + 88, asked + 64, askedAt, 1u);
        }
    }

    // Forget those that don't get any further
    const uint32_t state = Load32(stateAt);
    if (state != 0 && state != 7 && state != 8 && state != 9)
    {
        const uint32_t limit = Load32(Load32(session + 20) == 1 ? kJoiningLimit : kJoiningLimitOther);
        for (uint32_t console = First(); console != kNone; console = Next(console))
        {
            const uint32_t entry = Entry(console), since = Load32(entry + 84);
            const uint64_t id = Load64(entry + 288);
            bool isTooLate = false;
            if (id != Load64(asked + 8) && int32_t(Load32(entry + 76)) < int32_t(kJoined) && limit != kNone)
                isTooLate = Now(ctx, base) - since >= limit;
            if (isTooLate || (id != Load64(asked + 8) && Load32(entry + 76) == kLost))
                Forget(id);
        }
    }
    return ctx.r3.u32;  // whatever the last function left
})

// One tick of the lobby before a match: gets the map, chooses what is played, tells the others how it stands, and counts down.
//   In:  r3 lobby: {.., +12 its task {.., +80 the session}}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823DF030, lobby_update, {
    constexpr uint32_t kMatchmaking = 2, kStarts = 1;
    const uint32_t lobby = ctx.r3.u32, session = Load32(Load32(lobby + 12) + 80);
    GuestFrame frame(ctx, base, 32);
    const auto Runs = [&] { return True(Call(ctx, base, session_is_host, session)); };
    // In matchmaking the kinds of games (the playlists) have to be there first
    if (Call(ctx, base, network_session_get_start_mode) == kMatchmaking)
    {
        if (Runs())
            Call(ctx, base, lobby_share_match_lists, lobby);
        Call(ctx, base, lobby_choose_playlist, lobby);
    }
    if (Leads(session))
        Call(ctx, base, lobby_choose_default_map, lobby);
    if (Runs())
        Call(ctx, base, lobby_update_status, lobby);
    if (Bit(Load32(session + 20272), 0) && Load32(session + 20280) == kStarts)
    {
        if (Leads(session))
            Call(ctx, base, menu_countdown_update, lobby);
        if (Runs())
            Call(ctx, base, session_advance_start, lobby);
    }
    return ctx.r3.u32;  // whatever the last function left
})

// One tick of loading a map together: is every console ready, or is there a reason to stop?
//   In:  r3: {.., +12 the task {.., +80 the session, .., +96 how it ended}}
//   Out: r3 = 0 it ended without an answer, 1 it goes on, 2 there is an answer
// (name unconfirmed)
H3_REPLACE_INT(823DF160, lobby_update_loading, {
    enum : uint32_t { kNothing = 0, kGoesOn = 1, kAnswered = 2 };
    constexpr uint32_t kText = 0x820266C0;  // 12 bytes
    const uint32_t task = Load32(ctx.r3.u32 + 12), session = Load32(task + 80), shared = session + 20232;
    const uint32_t step = Shared(shared) != 0 ? Load32(shared + 48) : 0;
    GuestFrame frame(ctx, base, 48);
    // What does the session do? 2 and 3 are loading, 4 the end, and with 6, 7 and 9 it goes on in matchmaking
    switch (step)
    {
    case 1: return kGoesOn;
    case 2: case 3: break;
    case 4: SetAnswer(ctx, base, task, 4, 0, 0); return kAnswered;
    case 6: case 7: case 9: SetAnswer(ctx, base, task, 7, kText, 12); return kAnswered;
    default: return kNothing;
    }
    // Which map it is, and how far this console is with it
    const uint32_t map = Shared(shared + 256);
    if (map == 0)
        return kGoesOn;
    bool fails = Load32(map + 4) == kNone || Load8(map + 8) == 0;
    if (!fails)
    {
        const uint32_t members = session + 32, own = members + Load32(members + 19060) * kConsoleSize;
        bool isReady = false;
        bool wentWrong = false;
        // Does this console load the same map? 3 and 4 mean that it is there
        if (Load32(own + 188) == Load32(map + 4))
        {
            const uint32_t progress = Load32(own + 192);
            isReady = progress == 3 || progress == 4;
            wentWrong = progress == 1 || progress > 4;
        }
        if (isReady && True(Call(ctx, base, loading_picture_may_end)))
        {
            SetAnswer(ctx, base, task, 2, 0, 0);
            return kAnswered;
        }
        if (!wentWrong)
            return kGoesOn;
    }
    Call(ctx, base, session_leave, session, 0u);
    return kNothing;
})

// The console that leads the lobby chooses a map again when the one that was chosen can't be played.
//   In:  r3 the lobby
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823E0B70, lobby_choose_default_map, {
    constexpr uint32_t kCampaign = 1, kFirstMap = 3005;  // 005_intro
    const uint32_t shared = Load32(Load32(ctx.r3.u32 + 12) + 80) + 20232, map = shared + 256;
    GuestFrame frame(ctx, base, 1136);
    const uint32_t mode = Shared(shared + 204), chosen = frame.Address(0), known = frame.Address(256);
    if (mode == 0 || Load32(mode) != 0 || Shared(map) == 0)
        return ctx.r3.u32;
    if (!True(Call(ctx, base, setting_may_be_asked_for, map)))
        return ctx.r3.u32;
    const uint32_t now = Shared(map);
    if (!True(Call(ctx, base, level_table_find, Load32(kCampaignLevels), Load32(now + 4), known)) || Bit(Load16(known + 2), 2))
        return ctx.r3.u32;
    // {+0 campaign, +4 the map's number, +8 its file}
    Call(ctx, base, memory_fill, chosen, 0u, 256u);
    Store32(chosen, kCampaign);
    Store32(chosen + 4, kFirstMap);
    Call(ctx, base, map_get_file_name, kCampaign, kFirstMap, chosen + 8, 128u);
    return Call(ctx, base, map_choice_set_or_ask, map, chosen);
})

// How large something of one kind is: always 256 bytes.
//   In:  nothing
//   Out: r3 = 256
// (name unconfirmed)
H3_REPLACE_INT(823FC2B8, message_get_size_256, { return 256; })

// The same for another kind: always 4 bytes.
//   In:  nothing
//   Out: r3 = 4
// (name unconfirmed)
H3_REPLACE_INT(823FC550, message_get_size_4, { return 4; })

// Gives eight bytes that belong to the profile of a player at this console, if they are known.
//   In:  r3 player: which player, or -1
//        r4 out: where to put them, or 0
//   Out: r3 = 1, or 0 if they aren't known (then they are 0)
// (name unconfirmed)
H3_REPLACE_INT(823FE418, system_session_get_id, {
    constexpr uint32_t kIsKnown = 4, kId = 992;
    const uint32_t player = ctx.r3.u32, out = ctx.r4.u32, profile = kSystemSessions + player * kProfileSize;
    for (uint32_t i = 0; i < 8 && out != 0; ++i)
        Store8(out + i, 0);
    // Not known, so the eight zeros stay
    if (player == kNone || !Bit(Load32(profile + 8), kIsKnown))
        return 0;
    for (uint32_t i = 0; i < 8 && out != 0; ++i)
        Store8(out + i, Load8(profile + kId + i));
    return 1;
})
