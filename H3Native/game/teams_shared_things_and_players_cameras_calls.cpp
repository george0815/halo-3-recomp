// Functions for matches over the network: teams that are equally strong, the state of shared things, what players do, the playlists of a
// lobby and a stream for the internet. Also the cameras after loading a game, the layout of particles and the look of objects.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/random_seeds.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209F748, object_get_node_counts);
H3_GAME_FUNCTION(821BE450, object_versions_changed);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82262F60, model_find_region);
H3_GAME_FUNCTION(8231C050, object_compute_node_mask);
H3_GAME_FUNCTION(8231FA68, object_move_attached_effects);
H3_GAME_FUNCTION(823B6E28, network_memory_free);
H3_GAME_FUNCTION(8240F458, player_input_read);
H3_GAME_FUNCTION(8240FE48, motion_read);
H3_GAME_FUNCTION(824409A0, team_add_player);
H3_GAME_FUNCTION(82440AF0, team_add_party);
H3_GAME_FUNCTION(82440B68, team_remove_party);
H3_GAME_FUNCTION(82440CB0, team_take_strongest_party);
H3_GAME_FUNCTION(82440D50, teams_get_largest_skill_difference);
H3_GAME_FUNCTION(824416A0, teams_are_allowed);
H3_GAME_FUNCTION(824417A8, teams_fill_from_waiting);
H3_GAME_FUNCTION(82441930, teams_find_party_to_split);
H3_GAME_FUNCTION(8257EAD8, heap_get_or_make_room);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using namespace h3::native::cseries::whole_numbers;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    // what chooses the cameras of the four users, 352 bytes each, and behind them the kinds, 12 bytes each: {what chooses, .., +8 the
    // camera}

    // Places in the game's memory
    constexpr uint32_t kGameDirector = 0x82001440;  // the functions of what chooses a player's camera in the game
    constexpr uint32_t kEyesCamera = 0x82001494;  // of the character's eyes
    constexpr uint32_t kUseOfPart = 0x82024A0C;  // what each of the parts of a particle is used for by the shaders
    constexpr uint32_t kFilmDirector = 0x82040B50;  // the same while a film is watched
    constexpr uint32_t kScriptCamera = 0x82040DD0;  // of one that a script moves
    constexpr uint32_t kFreeDirector = 0x82040E0C;  // the same for one who can fly
    constexpr uint32_t kWatchingDirector = 0x82040E30;  // the same for somebody who watches others
    constexpr uint32_t kScriptDirector = 0x82040E58;  // the same while a script does it
    constexpr uint32_t kBehindCamera = 0x82040E7C;  // the functions of a camera behind the character
    constexpr uint32_t kAroundCamera = 0x82040EB0;  // of one that turns around something
    constexpr uint32_t kFlyingCamera = 0x82040EE4;  // of one that flies
    constexpr uint32_t kDeadCamera = 0x82040F18;  // of one that looks at a dead character
    constexpr uint32_t kStillCamera = 0x82040F4C;  // of one that doesn't move
    constexpr uint32_t kFollowingCamera = 0x82040F80;  // of one that follows somebody in a film
    constexpr uint32_t kLayoutEnd = 0x8204B994;  // the entry that ends a layout, 12 bytes
    // where the parts of a particle are that last: {how many parts can be there, then 4 bytes for each part: {its kind, how it is
    // stored, its use, its number}, and 255 at the end}
    constexpr uint32_t kLastingLayout = 0x827308D0;
    // the layouts of all kinds of corners, 64 entries of 12 bytes each: {(2 bytes) which stream, (2 bytes) where, how it is stored, ..,
    // +9 its use, +10 its number}
    constexpr uint32_t kVertexLayouts = 0x827316F8;
    constexpr uint32_t kNetworkMemory = 0x828087A0;  // the store for the network's memory

    // A group of players that stay together: {its number, +4 how many, +8 the sum of their skill, +12 the players: {which console, +4
    // skill, +8 who}}
    constexpr uint32_t kGroup = 204;
    // A team: {how many groups, +4 the groups, .., +3272 how many players, +3276 the sum of their skill, ..}
    constexpr uint32_t kTeam = 3472;
    // All teams: {how many, +4 the teams}
    constexpr uint32_t kAllTeams = 4 + 16 * kTeam;

    // An empty group
    void BeginGroup(uint32_t group, uint32_t number)
    {
        for (uint32_t i = 0; i < 16; i++)
        {
            Store32(group + 16 + i * 12, kNone);
            Store32(group + 20 + i * 12, kNone);
        }
        Store32(group + 4, 0);
        Store32(group + 8, 0);
        Store32(group, number);
    }

    // Takes a group out of its team and parts it, so that the teams can get even. The parts wait for a team then.
    //   byPlayer: 1 to make a group for each player, 0 for one for each console
    void SplitGroup(PPCContext& ctx, uint8_t* base, uint32_t from, uint32_t group, uint32_t part, uint32_t waiting, uint32_t byPlayer)
    {
        Call(ctx, base, team_remove_party, from, group);
        const int32_t count = int32_t(Load32(group + 4));
        if (byPlayer != 0)
        {
            for (int32_t i = 0; i < count; i++)
            {
                BeginGroup(part, Load32(waiting));
                Call(ctx, base, team_add_player, part, group + 12 + uint32_t(i) * 12);
                Call(ctx, base, team_add_party, waiting, part);
            }
            return;
        }
        for (uint32_t console = 0; console < 16; console++)
        {
            BeginGroup(part, Load32(waiting));
            for (int32_t i = 0; i < count; i++)
            {
                const uint32_t player = group + 12 + uint32_t(i) * 12;
                if (Load32(player) == console)
                    Call(ctx, base, team_add_player, part, player);
            }
            if (int32_t(Load32(part + 4)) > 0)
                Call(ctx, base, team_add_party, waiting, part);
        }
    }

    // Two groups of different teams change places.
    //   one, other: the teams; group, otherGroup: the groups; memory: room for two groups, one after the other at 208 bytes
    void SwapGroups(PPCContext& ctx, uint8_t* base, uint32_t one, uint32_t other, uint32_t groupCopy, uint32_t otherCopy)
    {
        Call(ctx, base, team_remove_party, one, groupCopy);
        Call(ctx, base, team_remove_party, other, otherCopy);
        Call(ctx, base, team_add_party, other, groupCopy);
        Call(ctx, base, team_add_party, one, otherCopy);
    }

    // Reads a text of 32 letters at most from a message. A longer one is a mistake
    void ReadText32(PPCContext& ctx, uint8_t* base, uint32_t stream, uint32_t text)
    {
        for (uint32_t i = 0; i < 32; i++)
        {
            const uint32_t letter = Call(ctx, base, bitstream_read_bits, stream, 8u) & 0xFF;
            Store8(text + i, letter);
            if (letter == 0)
                return;
        }
        Store8(text + 31, 0);
        Store8(stream + 20, 1);
    }

    // Whether two entries of a layout are the same
    bool AreSameEntries(uint32_t one, uint32_t other) { return CompareBytes(one, other, 12) == 0; }
}

// Puts groups of players into teams. First the strongest groups go to one team after the other, then the rest to the teams with the
// fewest players. If the rules don't allow the result, groups are split. At the end, groups can change places to make the teams equally
// strong, or by chance.
//   In:  r3 answer: gets the teams: {(byte) 1 if the rules allow them, +4 how many teams, +8 the teams, 3,472 bytes each}
//        r4 allGroups: the groups, in the same form as a team
//        r5 teamCount: how many teams
//        r6 fewest: how many players a team must have
//        r7 most: how many it can have
//        r8 maxDifference: how many players more one team can have than another
//        r9 keepsGroups: (byte) 1 if groups must not be split
//        r10 isShuffled: (byte) 1 if groups change places by chance
//   Out: r3 = 1 if the rules allow the teams
// (name unconfirmed)
H3_REPLACE_INT(82440E60, teams_fill, {
    const uint32_t answer = ctx.r3.u32, allGroups = ctx.r4.u32, teamCount = ctx.r5.u32, fewest = ctx.r6.u32, most = ctx.r7.u32;
    const uint32_t maxDifference = ctx.r8.u32, keepsGroups = ctx.r9.u32, isShuffled = ctx.r10.u32;
    // Two more arguments are on the stack: must the teams have the same number of players, and do groups change places by their skill?
    // The original keeps the other ones there, too, in the part that belongs to the caller
    const uint32_t home = ctx.r1.u32;
    GuestFrame frame(ctx, base, 59824);
    Store8(home + 79, isShuffled);
    Store32(home + 20, answer);
    Store32(home + 36, teamCount);
    Store32(home + 44, fewest);
    Store32(home + 52, most);
    Store32(home + 60, maxDifference);
    const uint32_t teams = answer + 4;
    const uint32_t part = frame.Address(16);
    const uint32_t otherGroup = frame.Address(224);
    const uint32_t group = frame.Address(432);
    const uint32_t waiting = frame.Address(640);
    const uint32_t copy = frame.Address(4112);
    const uint32_t mustBeEven = Load8(home + 87);
    const auto AreAllowed = [&](uint32_t which) { return Call(ctx, base, teams_are_allowed, which, fewest, most, maxDifference,
        mustBeEven); };
    const auto TeamAt = [&](uint32_t which, uint32_t number) { return which + 4 + number * kTeam; };
    Call(ctx, base, memory_copy, waiting, allGroups, kTeam);
    Store8(answer, 0);
    Store32(teams, teamCount);
    for (uint32_t i = 0; int32_t(i) < int32_t(teamCount); i++)
    {
        const uint32_t team = TeamAt(teams, i);
        Store32(team, 0);
        Store32(team + 3272, 0);
        Store32(team + 3276, 0);
        Store32(team + 3268, 0);
    }
    // The strongest groups first, one for each team. Chance decides which team is the first
    // (All consoles have the same seed for this, so they come to the same teams)
    NextRandom(NetworkRandomSeed());
    uint32_t number = Signed16((Signed16(teamCount) * uint32_t(Load16(NetworkRandomSeed()))) >> 16);
    for (uint32_t i = 0; int32_t(i) < int32_t(teamCount) && int32_t(Load32(waiting)) > 0; i++)
    {
        BeginGroup(part, kNone);
        Call(ctx, base, team_take_strongest_party, waiting, part);
        Call(ctx, base, team_add_party, TeamAt(teams, number), part);
        // The next group goes into the next team
        number = Remainder(number + 1, teamCount);
    }
    Call(ctx, base, teams_fill_from_waiting, answer, 0u, waiting);
    // Is that allowed? If not, split a group and try again: first those with players at several consoles, then all others
    if (!True(AreAllowed(teams)) && !True(keepsGroups))
    {
        uint32_t byPlayer = 0;
        while (!True(AreAllowed(teams)))
        {
            Store32(frame.Address(4), kNone);
            Store32(frame.Address(0), kNone);
            while (byPlayer < 2 && !True(Call(ctx, base, teams_find_party_to_split, answer, byPlayer, frame.Address(4), frame.Address(0))))
                byPlayer++;
            if (byPlayer == 2)
                break;
            const uint32_t team = TeamAt(teams, Load32(frame.Address(4)));
            Call(ctx, base, memory_copy, group, team + 4 + Load32(frame.Address(0)) * kGroup, kGroup);
            // Its parts have to wait again, and are given to the teams anew
            SplitGroup(ctx, base, team, group, byPlayer != 0 ? otherGroup : part, waiting, byPlayer);
            Call(ctx, base, teams_fill_from_waiting, answer, 0u, waiting);
        }
    }
    // Try to swap each group with each one of another team, in a copy. Keep it if the teams' skill differs less then
    if (Load8(home + 95) != 0 && True(AreAllowed(teams)))
    {
        for (uint32_t i = 0; int32_t(i) < int32_t(teamCount); i++)
        {
            for (uint32_t k = 0; int32_t(k) < int32_t(teamCount); k++)
            {
                if (i == k)
                    continue;
                const int32_t count = int32_t(Load32(TeamAt(teams, i)));
                const int32_t otherCount = int32_t(Load32(TeamAt(teams, k)));
                for (int32_t g = 0; g < count; g++)
                {
                    for (int32_t h = 0; h < otherCount; h++)
                    {
                        Call(ctx, base, memory_copy, copy, teams, kAllTeams);
                        const uint32_t difference = Call(ctx, base, teams_get_largest_skill_difference, teams);
                        Call(ctx, base, memory_copy, group, TeamAt(teams, i) + 4 + uint32_t(g) * kGroup, kGroup);
                        Call(ctx, base, memory_copy, otherGroup, TeamAt(teams, k) + 4 + uint32_t(h) * kGroup, kGroup);
                        SwapGroups(ctx, base, TeamAt(copy, i), TeamAt(copy, k), group, otherGroup);
                        // Better than before, and allowed?
                        if (int32_t(Call(ctx, base, teams_get_largest_skill_difference, copy)) < int32_t(difference)
                            && True(AreAllowed(copy))) Call(ctx, base, memory_copy, teams, copy, kAllTeams);
                    }
                }
            }
        }
    }
    // The same, but chance decides whether two groups change places
    if (Load8(home + 79) != 0 && True(AreAllowed(teams)))
    {
        const auto IsLucky = [] { return int32_t(NextRandom(NetworkRandomSeed())) < 0; };
        for (uint32_t i = 0; int32_t(i) < int32_t(teamCount); i++)
        {
            for (uint32_t k = 0; int32_t(k) < int32_t(teamCount); k++)
            {
                if (i == k)
                    continue;
                const int32_t count = int32_t(Load32(TeamAt(teams, i)));
                const int32_t otherCount = int32_t(Load32(TeamAt(teams, k)));
                for (int32_t g = 0; g < count; g++)
                {
                    // It is thrown a coin for the first group and for the second one
                    if (!IsLucky())
                        continue;
                    for (int32_t h = 0; h < otherCount; h++)
                    {
                        if (!IsLucky())
                            continue;
                        Call(ctx, base, memory_copy, copy, teams, kAllTeams);
                        Call(ctx, base, memory_copy, group, TeamAt(teams, i) + 4 + uint32_t(g) * kGroup, kGroup);
                        Call(ctx, base, memory_copy, otherGroup, TeamAt(teams, k) + 4 + uint32_t(h) * kGroup, kGroup);
                        SwapGroups(ctx, base, TeamAt(copy, i), TeamAt(copy, k), group, otherGroup);
                        if (True(AreAllowed(copy)))
                            Call(ctx, base, memory_copy, teams, copy, kAllTeams);
                    }
                }
            }
        }
    }
    // Swapping hasn't changed whether the rules allow it, but splitting may have
    const uint32_t isAllowed = AreAllowed(teams);
    Store8(answer, isAllowed);
    return isAllowed;
})

// Gives a shared thing another state for one of the other consoles, and counts again how many things there are news about.
//   In:  r3 sender: the shared things for one console: {.., +12 which console, .., +24 the list of things, .., +40 the things, 16 bytes
//          each: {(2 bytes) bits, +2 (2 bytes) the state, +4 the thing, +8 what has changed, +12 a number}, .., +16424 a bit for each
//          thing with news, .., +16556 how many are new, +16564 how many have changed, +16572 how many the console must be told about in
//          another way}
//        r4 the thing
//        r5 state: 0 unused, 1 new, 2 on its way, 3 known, 4 deleted
//   Out: r3 = the same as r3
// (name unconfirmed)
H3_REPLACE_INT(8241BAC8, thing_set_state, {
    const uint32_t sender = ctx.r3.u32, thing = ctx.r4.u32, state = ctx.r5.u32;
    const uint32_t number = thing & 0x3FF;
    const uint32_t entry = sender + 40 + number * 16;
    const uint32_t oldState = SignedShort(entry + 2);
    if (state == oldState)
        return sender;
    const uint32_t list = Load32(sender + 24);
    // Where things with this state are counted, or 0 if there is no news about them
    const auto CounterFor = [&](uint32_t which) {
        if (which == 1)
            return sender + 16556;
        if (which == 3 && (ShiftBit(Load32(sender + 12)) & uint32_t(Load16(list + (number + 17) * 4 + 2))) != 0)
            return sender + 16572;
        if (which == 3 && Load32(entry + 8) != 0)
            return sender + 16564;
        return 0u;
    };
    const uint32_t newsAt = sender + 16424 + (number >> 6) * 8;
    const uint64_t newsBit = ppc::Sld(1, number & 63);
    // It is no longer counted where it was
    if (const uint32_t oldCounter = CounterFor(oldState); oldCounter != 0)
    {
        Store32(oldCounter, Load32(oldCounter) - 1);
        Store64(newsAt, Load64(newsAt) & ~newsBit);
    }
    if (const uint32_t counter = CounterFor(state); counter != 0)
    {
        Store32(counter, Load32(counter) + 1);
        Store64(newsAt, Load64(newsAt) | newsBit);
    }
    // An unused entry forgets its thing
    if (state == 0)
    {
        Store32(entry + 4, kNone);
        Store16(entry, 0);
    }
    else if (Load16(entry + 2) == 0)
    {
        // The entry was free
        Store32(entry + 4, thing);
        Store32(entry + 8, 0);
        Store32(entry + 12, 0);
    }
    Store16(entry + 2, state);
    return sender;
})

// Reads from a message what players do and how their characters move. For both, memory is taken from the network's store; it belongs to
// the entries then.
//   In:  r5 stream: the message
//        r6 most: how many entries fit
//        r7 entries: gets them, 92 bytes each: {.., +4 which player, .., +24 how many pieces, +28 the pieces: {(2 bytes) size, (2 bytes)
//          kind, address}}
//        r8 countOut: gets how many there are
//   Out: r3 = 0 if it worked, 2 if there wasn't enough memory, 3 if the message is wrong
// (name unconfirmed)
H3_REPLACE_INT(8241BF88, input_receiver_read, {
    const uint32_t stream = ctx.r5.u32, most = ctx.r6.u32, entries = ctx.r7.u32, countOut = ctx.r8.u32;
    GuestFrame frame(ctx, base, 144);
    uint32_t answer = 0;
    uint32_t count = 0;
    while (answer == 0 && True(Call(ctx, base, bitstream_read_bool, stream)))
    {
        // 5 bits for the number of the player, 0 to 31. If there are too many, the message is wrong
        const uint32_t player = Call(ctx, base, bitstream_read_bits, stream, 5u);
        if (player > 31 || int32_t(count) >= int32_t(most))
        {
            answer = 3;
            break;
        }
        // What they do with their controller
        uint32_t input = 0;
        const uint32_t hasInput = Call(ctx, base, bitstream_read_bool, stream);
        if (True(hasInput))
        {
            input = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkMemory), 76u);
            if (input == 0)
                answer = 2;
            else if (!True(Call(ctx, base, player_input_read, stream, input)))
                answer = 3;
        }
        // Where their character is and how it moves
        uint32_t motion = 0;
        const uint32_t hasMotion = Call(ctx, base, bitstream_read_bool, stream);
        if (True(hasMotion))
        {
            motion = Call(ctx, base, heap_get_or_make_room, Load32(kNetworkMemory), 72u);
            if (motion == 0)
                answer = 2;
            else if (!True(Call(ctx, base, motion_read, stream, motion, 1u)))
                answer = 3;
        }
        // One of them must be there
        if (answer == 0 && !True(hasInput) && !True(hasMotion))
            answer = 3;
        if (answer != 0)
        {
            // Something went wrong: give the memory back
            if (input != 0)
                Call(ctx, base, network_memory_free, input);
            if (motion != 0)
                Call(ctx, base, network_memory_free, motion);
            break;
        }
        // Both pieces belong to the entry now: number 9 is the controller, 10 the movement
        const uint32_t entry = entries + count * 92;
        Store32(entry + 4, player);
        Store32(entry, kNone);
        Store32(entry + 24, 2);
        Store16(entry + 28, input != 0 ? 76 : 0);
        Store16(entry + 30, 9);
        Store32(entry + 32, input);
        Store16(entry + 36, motion != 0 ? 72 : 0);
        Store16(entry + 38, 10);
        Store32(entry + 40, motion);
        count++;
    }
    Store32(countOut, count);
    return answer;
})

// Reads the list of the playlists that a lobby can choose from a message.
//   In:  r3 stream: the message {.., +8 its size, .., +20 (byte) 1 after a mistake, +24 how many bits were read}
//        r4 lists: gets it: {a state, +4 and +8 numbers that belong to it, +12 how many groups, +16 the groups, 36 bytes each, .., +160
//          how many playlists, +164 the playlists, 48 bytes each}
//   Out: r3 = 1 if it is good
// (name unconfirmed)
H3_REPLACE_INT(82413D20, session_value_playlists_read, {
    const uint32_t stream = ctx.r3.u32, lists = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    Store32(lists, Call(ctx, base, bitstream_read_bits, stream, 2u));
    Store32(lists + 4, Call(ctx, base, bitstream_read_bits, stream, 32u));
    Store32(lists + 8, Call(ctx, base, bitstream_read_bits, stream, 16u));
    // The groups: {(2 bytes) its number, (2 bytes) another number, +4 its name}
    Store32(lists + 12, Call(ctx, base, bitstream_read_bits, stream, 3u));
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(lists + 12)); i++)
    {
        const uint32_t group = lists + 16 + i * 36;
        Store16(group, Call(ctx, base, bitstream_read_bits, stream, 16u));
        ReadText32(ctx, base, stream, group + 4);
        Store16(group + 2, Call(ctx, base, bitstream_read_bits, stream, 6u));
    }
    // The playlists: {(2 bytes) its number, (2 bytes) another number, +4 (byte) one more, +8 how many players, +12 four times yes or no,
    // +16 its name}
    Store32(lists + 160, Call(ctx, base, bitstream_read_bits, stream, 6u));
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(lists + 160)); i++)
    {
        const uint32_t playlist = lists + 164 + i * 48;
        Store16(playlist, Call(ctx, base, bitstream_read_bits, stream, 16u));
        Store16(playlist + 2, Call(ctx, base, bitstream_read_bits, stream, 16u));
        Store8(playlist + 4, Call(ctx, base, bitstream_read_bits, stream, 16u));
        Store32(playlist + 8, Call(ctx, base, bitstream_read_bits, stream, 6u));
        for (uint32_t answerAt = 12; answerAt < 16; answerAt++)
            Store8(playlist + answerAt, Call(ctx, base, bitstream_read_bool, stream));
        ReadText32(ctx, base, stream, playlist + 16);
    }
    // Good if the state is a possible one, nothing was wrong, and the message wasn't too short
    if (int32_t(Load32(lists)) < 0 || int32_t(Load32(lists)) >= 4)
        return 0;
    return Load8(stream + 20) == 0 && int32_t(Load32(stream + 24)) <= int32_t(Load32(stream + 8) << 3) ? 1u : 0u;
})

// Gives the next part of what is sent to a server to ask for a file. All of it is the head of the request.
//   In:  r3 stream: the stream {its functions, .., +260 the text, .., +1796 how long it is, .., +2824 how much of it was read}
//        r4 out: where the text goes
//        r5 size: how much fits
//        r6 countOut: gets how much it was
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(823C4718, http_get_stream_read, {
    const uint32_t stream = ctx.r3.u32, out = ctx.r4.u32, size = ctx.r5.u32, countOut = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    // Are the arguments all right?
    if (!True(CallMethod(ctx, base, stream, 4, out, size, countOut)))
        return 0;
    // At the beginning, make the text
    if (Load32(stream + 2824) == 0)
        CallMethod(ctx, base, stream, 0);
    uint32_t answer = 1;
    uint32_t to = out;
    while (!True(CallMethod(ctx, base, stream, 16)))
    {
        // As much as fits, or as much as is left
        const uint32_t room = out + size - to;
        if (int32_t(room) <= 0)
            break;
        const uint32_t done = Load32(stream + 2824);
        const uint32_t length = Load32(stream + 1796);
        if (int32_t(done) >= int32_t(length))
        {
            // There should be more, but there isn't
            answer = 0;
            break;
        }
        const uint32_t count = int32_t(room) > int32_t(length - done) ? length - done : room;
        Call(ctx, base, memory_copy, to, stream + 260 + done, count);
        Store32(stream + 2824, Load32(stream + 2824) + count);
        to += count;
    }
    Store32(countOut, to - out);
    return answer;
})

// Changes how one part of an object's model looks, or all parts: for example with or without a helmet.
//   In:  r3 the object
//        r4 region: the name of the part, or 0 for all
//        r5 look: the name of the look, or 0 for the usual one
//   Out: r3 = a leftover
H3_REPLACE_INT(8231BC10, object_set_permutation, {
    const uint32_t object = ctx.r3.u32, region = ctx.r4.u32, look = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t definition = TagData(Load32(Data(ctx, object)));
    // Not every object has a model
    const uint32_t model = Load32(definition + 64);
    if (model == kNone)
        return model;
    const uint32_t wanted = Call(ctx, base, model_find_region, model, region);
    // What the object has now: for each part of the model the look (1 byte), and 8 bytes about what is broken
    Call(ctx, base, object_get_node_counts, object, frame.Address(0), frame.Address(4), 0u, frame.Address(8));
    const uint32_t count = Load32(frame.Address(0));
    const uint32_t looks = Load32(frame.Address(4));
    const uint32_t states = Load32(frame.Address(8));
    const uint32_t oldLooks = frame.Address(16);
    Call(ctx, base, memory_copy, oldLooks, looks, count);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); i++)
    {
        if (i != wanted && region != 0)
            continue;
        // Find the look by its name: {how many, the looks, 8 bytes each}. A part that doesn't have it stays as it is
        uint32_t number = kNone;
        const uint32_t modelNow = Load32(definition + 64);
        if (modelNow != kNone && look != 0)
        {
            const uint32_t part = Load32(TagData(modelNow) + 164) + i * 20;
            for (uint32_t k = 0; number == kNone && int32_t(k) < int32_t(Load32(part + 8)); k++)
            {
                if (Load32(Load32(part + 12) + k * 8) == look)
                    number = k;
            }
        }
        if (number == kNone && look != 0)
            continue;
        // The new look. What was broken is whole again
        Store8(looks + i, number);
        Store8(states + i * 8, kNone);
        Store8(states + i * 8 + 1, 0);
        Store8(states + i * 8 + 2, 0);
        Store32(states + i * 8 + 4, kNone);
    }
    // Other bones may be needed now, and effects and the body in the physics may be somewhere else
    Call(ctx, base, object_compute_node_mask, object);
    Call(ctx, base, object_move_attached_effects, object);
    return Call(ctx, base, object_versions_changed, object, 0u, oldLooks);
})

// After a game was loaded: the tables of functions of the players' cameras are at other addresses perhaps, so they are set again. The
// cameras begin new; only their kinds were stored.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82200E38, directors_restore_functions, {
    GuestFrame frame(ctx, base, 112);
    const uint32_t directors = TlsSlot(ctx, tls::kDirectors);
    for (uint32_t user = 0; user < 4; user++)
    {
        const uint32_t director = directors + user * 352;
        const uint32_t camera = director + 4;
        // Behind the four directors: for each user 12 bytes {the kind of director, .., +8 the kind of camera}
        const uint32_t kinds = directors + 1408 + user * 12;
        // There is no 4: with it, the original would never end
        constexpr uint32_t kDirectorFunctions[] = { kGameDirector, kFilmDirector, kWatchingDirector, kFreeDirector, 0, kScriptDirector };
        Store32(director, kDirectorFunctions[Load32(kinds) % 6]);
        constexpr uint32_t kCameraFunctions[] = { kBehindCamera, kAroundCamera, kFlyingCamera, kEyesCamera,
                                                  kDeadCamera, kStillCamera, kScriptCamera, kFollowingCamera };
        const uint32_t kind = Load32(kinds + 8);
        // A camera that looks at nobody yet
        Store32(camera, kCameraFunctions[kind & 7]);
        Store32(camera + 4, kNone);
        Store32(camera + 8, 0);
        Store32(camera + 12, 0);
        if (kind != 7)
            continue;
        // This one has a second camera inside, which looks through the eyes of somebody
        Store8(camera + 16, 0);
        Store8(camera + 17, 0);
        Store32(camera + 20, kEyesCamera);
        Store32(camera + 24, kNone);
        Store32(camera + 28, 0);
        Store32(camera + 32, 0);
        StoreFloat(camera + 36, Real(kZero));
        StoreFloat(camera + 40, Real(kZero));
        StoreFloat(camera + 44, Real(kZero));
        Store8(camera + 48, 0);
    }
    return kScriptCamera;
})

// Gives the eleven parts of a particle that last (such as its position, speed and color) their places in the graphics chip's memory, one
// after the other, and adds them to a layout of corners, so that the shaders can read them.
//   In:  r3 tables: {the eleven parts, .., +64 for each part 32 bytes, which begin with its two numbers}; a part: {its functions, +4 its
//          kind, +8 its number, +12 the corners, .., +32 and +36 how many there are}
//        r4 layout: which layout gets them
//        r5 corners: where the corners are
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(824606A8, particle_layout_make, {
    const uint32_t tables = ctx.r3.u32, layout = ctx.r4.u32, corners = ctx.r5.u32;
    constexpr uint32_t kParts = 11;
    GuestFrame frame(ctx, base, 144);
    const auto PartAt = [&](uint32_t number) { return Load32(Load32(tables) + number * 4); };
    const auto Ask = [&](uint32_t part, uint32_t function) { return CallMethod(ctx, base, part, function); };
    // All parts together, filled up so that the largest part fits a whole number of times
    uint32_t largest = 0;
    uint32_t sum = 0;
    for (uint32_t i = 0; i < kParts; i++)
    {
        const uint32_t part = PartAt(i);
        sum += Ask(part, 8);
        if (largest <= Ask(part, 8))
            largest = Ask(part, 8);
    }
    // Each part gets its place, and tells the shaders its two numbers
    uint32_t used = 0;
    for (uint32_t i = 0; i < kParts; i++)
    {
        const uint32_t part = PartAt(i);
        const uint32_t functions = Load32(part);
        Store32(part + 12, corners);
        CallIndirect(ctx, base, Load32(functions), part, DivideUnsigned(sum + largest - 1, largest) * largest, used);
        const uint32_t size = Ask(part, 8);
        StoreFloat(tables + 64 + i * 32, Single(double(Load32(part + 32))));
        StoreFloat(tables + 68 + i * 32, Single(double(Load32(part + 36))));
        used += size;
    }
    // What is left over at the end becomes a part of its own, of one to three numbers
    const uint32_t left = DivideUnsigned(sum + largest - 1, largest) * largest - used;
    const uint32_t leftStored = left < 4 ? 18 : left < 8 ? 0 : left < 12 ? 1 : 2;
    const uint32_t leftFormat = left < 4 ? kNone : left < 8 ? 0x2C83A4 : left < 12 ? 0x2C23A5 : 0x2A23B9;
    const uint32_t entryCount = left != 0 ? kParts + 1 : kParts;
    // Write down what is where
    const uint32_t entries = kLastingLayout + 1;
    Store8(kLastingLayout, 16);
    uint32_t answer = 0;
    for (uint32_t i = 0; i < kParts; i++)
    {
        const uint32_t part = PartAt(i);
        // 4 bytes for each part: {what it is, how it is stored, what the shader uses it for, its number}
        Store8(entries + i * 4, Load32(part + 4));
        answer = Ask(part, 12);
        Store8(entries + i * 4 + 1, answer);
        Store8(entries + i * 4 + 2, Load32(kUseOfPart + (Load32(part + 4) << 2)));
        Store8(entries + i * 4 + 3, Load32(part + 8));
    }
    if (left != 0)
    {
        Store8(entries + kParts * 4, 0);
        Store8(entries + kParts * 4 + 1, leftStored);
        Store8(entries + kParts * 4 + 2, 0);
        Store8(entries + kParts * 4 + 3, 15);
    }
    Store8(entries + entryCount * 4, 255);
    // Find the end of the layout. If its last entry comes from another stream than the first, this was done already
    const uint32_t first = kVertexLayouts + layout * 768;
    uint32_t end = first;
    while (!AreSameEntries(end, kLayoutEnd))
        end += 12;
    if (int32_t(64 - uint32_t(int32_t(end - first) / 12)) < 64 && Load16(end - 12) >= 1)
        return answer;
    for (uint32_t i = 0; i < kParts; i++)
    {
        const uint32_t part = PartAt(i);
        const uint32_t entry = end + i * 12;
        // 12 bytes for each part: {(2 bytes) which stream: 1, (2 bytes) where in it, the format, .., +9 what for, +10 its number}
        Store16(entry, 1);
        Store16(entry + 2, Ask(part, 8) * Load32(part + 36));
        answer = Ask(part, 16);
        Store32(entry + 4, answer);
        Store8(entry + 8, 0);
        Store8(entry + 9, Load32(kUseOfPart + (Load32(part + 4) << 2)));
        Store8(entry + 10, Load32(part + 8));
    }
    if (left != 0)
    {
        const uint32_t entry = end + kParts * 12;
        Store16(entry, 1);
        Store16(entry + 2, used);
        Store32(entry + 4, leftFormat);
        Store8(entry + 8, 0);
        Store8(entry + 9, 0);
        Store8(entry + 10, 15);
    }
    // And the mark for the end behind it
    Copy(end + entryCount * 12, kLayoutEnd, 12);
    return answer;
})
