// The lists of playlists, which console this one is, the choice of a new host, and the blows and shots that other consoles report.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"

#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82087AF0, tag_get);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820D8058, unit_set_aiming_and_looking);
H3_GAME_FUNCTION(82100858, weapon_barrel_start_recovery);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(821F7290, player_set_local_place);
H3_GAME_FUNCTION(821F7370, player_mapping_set_controller);
H3_GAME_FUNCTION(821F7568, controller_set_player);
H3_GAME_FUNCTION(821F7648, player_mapping_forget_player);
H3_GAME_FUNCTION(822153B8, player_control_begin);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(8222B628, structure_collision_surface_is_breakable_surface);
H3_GAME_FUNCTION(8232B298, melee_check_clash);
H3_GAME_FUNCTION(8232B440, melee_apply_damage);
H3_GAME_FUNCTION(8232B820, unit_note_hit_time);
H3_GAME_FUNCTION(8232C598, unit_show_melee_result);
H3_GAME_FUNCTION(82349888, weapon_fire_marked_barrels);
H3_GAME_FUNCTION(8234A1D8, weapon_barrel_grow_error);
H3_GAME_FUNCTION(8234BCF0, weapon_shot_is_too_early);
H3_GAME_FUNCTION(8234D410, weapon_barrel_discharge);
H3_GAME_FUNCTION(823A0ED8, address_get_machine_address);
H3_GAME_FUNCTION(823A0FD8, network_addresses_are_same_console);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(823AF198, simulation_entity_get_object_of_kind);
H3_GAME_FUNCTION(823C9C78, session_find_console_by_address);
H3_GAME_FUNCTION(823D0670, session_election_forget_console);
H3_GAME_FUNCTION(823D9568, connection_send);
H3_GAME_FUNCTION(823D9D58, connection_is_quiet);
H3_GAME_FUNCTION(823F7A68, shared_values_forget_peer);
H3_GAME_FUNCTION(823FE230, system_session_get_description);
H3_GAME_FUNCTION(823FE418, system_session_get_id);
H3_GAME_FUNCTION(82424C78, session_choose_new_host_begin);
H3_GAME_FUNCTION(8243A638, weapon_stop_for_event);
H3_GAME_FUNCTION(8258DEF0, memory_move);  // memmove
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kAddressSize = 36;  // the address of a console in the network

    namespace actions = h3::native::actions;  // what units do, with the game's own names
}

// Reads the list of all playlists from the file that the server gives.
//   In:  r3 stream: the bits of the file {.., +20 (byte) 1 if something in it can't be right, ..}
//        r4 lists: where to put it: {how many playlists, +4 how many groups, +8 the groups, 36 bytes each {(2 bytes) number, +2 (2 bytes) in
//        which picture, +4 the name}, +152 the playlists, 608 bytes each}
//   Out: r3 = 1 if everything in it is possible
// (name unconfirmed)
H3_REPLACE_INT(8257CF88, playlists_read, {
    constexpr uint32_t kGroups = 8, kGroupSize = 36, kMostGroups = 4, kPlaylists = 152, kPlaylistSize = 608, kMostPlaylists = 32;
    constexpr uint32_t kNameLetters = 32, kHasMistake = 20;
    enum Kind : uint32_t { kSocial = 0, kRanked = 1, kSocialTeams = 2, kRankedTeams = 3 };
    const uint32_t stream = ctx.r3.u32, lists = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const auto Bits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    // A name ends with 0. The last letter must be that, or the file isn't right
    const auto ReadName = [&](uint32_t name) {
        for (uint32_t i = 0; i < kNameLetters; ++i)
        {
            const uint32_t letter = Bits(8);
            Store8(name + i, letter);
            if ((letter & 0xFF) == 0)
                return;
        }
        Store8(name + kNameLetters - 1, 0);
        Store8(stream + kHasMistake, 1);
    };
    const uint32_t groupCount = Bits(3);
    Store32(lists + 4, groupCount);
    bool isGood = groupCount <= kMostGroups;
    for (uint32_t i = 0; isGood && int32_t(i) < int32_t(Load32(lists + 4)); ++i)
    {
        const uint32_t group = lists + kGroups + i * kGroupSize;
        Store16(group, Bits(16));
        Store16(group + 2, Bits(6));
        ReadName(group + 4);
    }
    const uint32_t playlistCount = Bits(6);
    Store32(lists, playlistCount);
    isGood = isGood && playlistCount <= kMostPlaylists;

    for (uint32_t i = 0; isGood && int32_t(i) < int32_t(Load32(lists)); ++i)
    {
        const uint32_t playlist = lists + kPlaylists + i * kPlaylistSize;
        // Reads one value. Some of them can't be 0, so the file has one less
        const auto Read = [&](uint32_t place, uint32_t bits, uint32_t more = 0) { Store32(playlist + place, Bits(bits) + more); };
        const auto ReadYesNo = [&](uint32_t place) { Store8(playlist + place, Call(ctx, base, bitstream_read_bool, stream)); };
        const auto Check = [&](uint32_t place, int32_t least, int32_t most) {
            const int32_t value = int32_t(Load32(playlist + place));
            isGood = isGood && value >= least && value <= most;
        };
        // Its name, its number, the version of its rules, and how it is weighed
        ReadName(playlist);
        Call(ctx, base, bitstream_read_raw, stream, playlist + 32, 160u);
        Store16(playlist + 52, Bits(16));
        Read(56, 16);
        Read(60, 2);  // which Kind
        Read(64, 6);
        Read(68, 5);
        Store8(playlist + 72, Bits(16));
        Call(ctx, base, bitstream_read_raw, stream, playlist + 80, 64u);  // from when to when it is there
        Call(ctx, base, bitstream_read_raw, stream, playlist + 88, 64u);
        // Who may play it: from which countries, how much experience, how many matches, how large a party
        Read(96, 32);
        Check(60, 0, 3);
        for (const uint32_t limit : { 100, 104, 108, 112 })
            Read(limit, 17);
        Read(116, 4, 1);
        Read(120, 4, 1);
        Read(124, 4, uint32_t(-1));  // what must be bought for it, or -1
        Read(128, 2);                // guests: 0 no, 1 only with them, 2 yes
        Check(124, -1, 7);
        Check(128, 0, 2);
        for (uint32_t place = 132; place <= 140; ++place)
            ReadYesNo(place);
        for (const uint32_t place : { 560, 564, 568 })
            Read(place, 2);
        ReadYesNo(572);
        for (const uint32_t place : { 560, 564, 568 })
            Check(place, 0, 3);
        for (uint32_t place = 141; place <= 144; ++place)
            ReadYesNo(place);
        Read(148, 2);
        Check(148, 0, 2);
        for (const uint32_t place : { 152, 156, 160 })
            Read(place, 2);
        for (const uint32_t place : { 152, 156, 160 })
            Check(place, 0, 2);
        Read(164, 7);
        Read(168, 4);
        Check(164, 0, 100);
        Read(172, 10);
        Read(176, 2);
        Read(180, 7);
        for (const uint32_t place : { 184, 188, 192 })
            Read(place, 4);
        Check(172, 0, 1000);
        Check(176, 0, 2);
        // How long to search, in seconds: before it takes what is there, for one more player, and in all
        for (const uint32_t place : { 196, 200, 204 })
            Read(place, 10);
        // With which chance (in percent) a console becomes the host, for each number of players
        for (uint32_t place = 208; place < 224; ++place)
        {
            const uint32_t percent = Bits(7) & 0xFF;
            Store8(playlist + place, percent);
            isGood = isGood && percent <= 100;
        }
        Read(224, 2);
        Read(228, 2);
        // From which value on a skill has the levels 2 to 50, and how far the others' levels may be from each level
        for (uint32_t place = 232; place < 428; place += 4)
            Read(place, 32);
        for (uint32_t place = 428; place < 478; ++place)
            Store8(playlist + place, Bits(6));
        for (const uint32_t place : { 480, 484, 488 })
            Read(place, 32);  // (fractions: how unsure a skill counts, how much luck there is, ..)
        ReadYesNo(492);
        // 16 numbers in percent: +500 and +516 two curves (see skill_values_to_percent), +540 five factors (see playlist_scale_by_quality)
        for (uint32_t place = 496; place < 560; place += 4)
            Read(place, 7);
        for (uint32_t place = 496; place < 560; place += 4)
            Check(place, 0, 100);

        const uint32_t kind = Load32(playlist + 60);
        if (kind == kSocial || kind == kRanked)
        {
            // How many players: at least, at most
            Read(576, 4, 1);
            Read(580, 4, 1);
            Check(576, 2, 16);
            Check(580, 2, 16);
            continue;
        }
        // How many teams, and how many players each has at least and at most
        Read(576, 3, 1);
        Read(580, 3, 1);
        Read(584, 3, 1);
        if (kind == kRankedTeams)
        {
            // How different the teams may be, from which size on a party is big, and how different those may be
            Read(588, 3);
            Read(592, 4, 1);
            Read(596, 3);
            ReadYesNo(600);
        }
        else
        {
            ReadYesNo(588);
            ReadYesNo(589);
        }
        Check(576, 2, 8);
        Check(580, 1, 8);
        // (The original looks at the smallest size once more here, not at the largest)
        isGood = isGood && int32_t(Load32(playlist + 584)) >= 1 && int32_t(Load32(playlist + 580)) <= 8;
        if (kind == kRankedTeams)
        {
            Check(592, 1, 16);
            Check(596, 0, 6);
        }
        isGood = isGood && int32_t(Load32(playlist + 580)) <= int32_t(Load32(playlist + 584));
        isGood = isGood && int32_t(Load32(playlist + 584) * Load32(playlist + 576)) <= 16;
    }
    return isGood ? 1 : 0;
})

// Notes which of the consoles in the game this one is, and gives its places at the screen to its players. (Not while a film plays.)
//   In:  r3 address: this console's address, 6 bytes, or 0 if it isn't one of them
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D8E38, game_set_own_console, {
    // The consoles {.., +8 which of the 16 places have one, +12 their addresses, 6 bytes each, +108 (byte) 1 if this one is known, +109 its
    // address, +116 its place}
    constexpr uint32_t kUsedPlaces = 8, kAddresses = 12, kIsKnown = 108, kOwnAddressAt = 109, kOwnPlace = 116, kPlaces = 16, kBytes = 6;
    // Who sits where {(2 bytes) how many users, +2 (2 bytes) how many controllers, +4 the player of each user, +20 their character, +36 the
    // player of each controller, +52 the controller of each player, +116 the user of each player}
    constexpr uint32_t kUserPlayer = 4, kUserUnit = 20, kControllerPlayer = 36, kPlayerController = 52, kPlayerUser = 116;
    constexpr uint32_t kConsoleOfPlayer = 26, kSeatOfPlayer = 28, kControllerOfPlayer = 32;  // in the data of a player
    constexpr uint32_t kIsFilm = 320;                                                         // in the state of the game
    const uint32_t address = ctx.r3.u32;
    const bool isKnown = address != 0;
    GuestFrame frame(ctx, base, 144);
    const auto Consoles = [&] { return TlsSlot(ctx, tls::kPlayersGlobals); };
    const auto Mapping = [&] { return TlsSlot(ctx, tls::kPlayerMappingGlobals); };
    uint32_t place = kNone;
    for (uint32_t i = 0; isKnown && i < kPlaces; ++i)
        if ((Load32(Consoles() + kUsedPlaces) >> i & 1) != 0 && CompareBytes(address, Consoles() + kAddresses + i * kBytes, kBytes) == 0)
            place = i;
    // Is that known already?
    if ((isKnown ? 1u : 0u) == Load8(Consoles() + kIsKnown) && (!isKnown || CompareBytes(address, Consoles() + kOwnAddressAt, kBytes) == 0)
        && Load32(Consoles() + kOwnPlace) == place)
        return ctx.r3.u32;

    const auto IsFilm = [&] {
        const uint32_t game = TlsSlot(ctx, kGame);
        return game != 0 && (Load8(game) != 0 || Load8(game + 1) != 0) && Load16(game + kIsFilm) != 0;
    };
    // Goes through all players
    const uint32_t playerAt = frame.Address(0), walk = frame.Address(4);
    const auto ForEachPlayer = [&](auto function) {
        BeginTableSearch(walk, TlsSlot(ctx, kPlayers));
        for (;;)
        {
            const uint32_t player = Call(ctx, base, data_iterator_next, walk);
            Store32(playerAt, player);
            if (player == 0)
                break;
            function(player, Load32(walk + 4));
        }
    };
    if (!IsFilm())
        ForEachPlayer([&](uint32_t, uint32_t player) {
            // Nobody has a screen or a controller any more
            const uint32_t entry = (player & 0xFFFF) * 4;
            if (const uint32_t user = Load32(Mapping() + kPlayerUser + entry); user != kNone)
            {
                if (Load32(Mapping() + kUserUnit + user * 4) != kNone)
                {
                    Call(ctx, base, player_control_begin, user, kNone);
                    Store32(Mapping() + kUserUnit + user * 4, kNone);
                }
                Store32(Mapping() + kUserPlayer + user * 4, kNone);
                Store32(Mapping() + kPlayerUser + entry, kNone);
                Store16(Mapping(), Load16(Mapping()) - 1);
            }
            if (const uint32_t controller = Load32(Mapping() + kPlayerController + entry); controller != kNone)
            {
                Store32(Mapping() + kControllerPlayer + controller * 4, kNone);
                Store32(Mapping() + kPlayerController + entry, kNone);
                Store16(Mapping() + 2, Load16(Mapping() + 2) - 1);
            }
            Call(ctx, base, player_mapping_forget_player, player);
        });

    Store8(Consoles() + kIsKnown, isKnown ? 1 : 0);
    Store32(Consoles() + kOwnPlace, place);
    if (isKnown)
        CopyBytes(Consoles() + kOwnAddressAt, address, kBytes);
    else
        for (uint32_t i = 0; i < kBytes; ++i)
            Store8(Consoles() + kOwnAddressAt + i, 0);
    if (!IsFilm() && Load32(Consoles() + kOwnPlace) != kNone)
        ForEachPlayer([&](uint32_t data, uint32_t player) {
            // The players of this console get theirs
            if (uint32_t(Short(data + kConsoleOfPlayer)) != Load32(Consoles() + kOwnPlace))
                return;
            Call(ctx, base, player_set_local_place, player, uint32_t(Short(data + kSeatOfPlayer)));
            Call(ctx, base, player_mapping_set_controller, player, Load32(data + kControllerOfPlayer));
            Call(ctx, base, controller_set_player, uint32_t(Short(data + kSeatOfPlayer)), player);
        });
    return ctx.r3.u32;
})

// Another console says that the host is lost, and that all shall choose a new one ("election"): takes part in that if this console sees it
// the same way, and notes what the other one knows.
//   In:  r3 session: {.., +8 the connections, .., +32 its members {.., +16 who is the host, .., +40 280 bytes for each console, beginning with
//        its address, .., +19072 12 bytes for each {its connection, ..}}, .., +424440 its state, .., +424448 the choice, .., +426736 its number
//        in the system}
//        r4 sender: the address that the message came from
//        r5 message: {8 bytes, +8 the address of the lost host, +44 how many consoles, +48 their addresses, 36 bytes each, +624 which of them
//        have lost it, +628 with which others each one is connected, one bit each}
//        r6 reasonAt: gets why not, see Reason; r7 hasHostAt: (byte) gets 1 if the address of the host is told; r8 hostAt: gets that
//   Out: r3 = 1 if the message was taken, or if there is nothing to say to it
// (name unconfirmed)
H3_REPLACE_INT(824434C0, session_take_election, {
    enum Reason : uint32_t
    {
        kNoSession = 1,
        kIsNotReady = 2,
        kIsLeaving = 3,
        kHostIsThere = 4,
        kIsNoMember = 5,  // this console is the host
        kOtherHost = 6,
        kIsNotInList = 9,
    };
    enum SessionState : uint32_t { kNotThere = 0, kFirstReady = 4, kStateWithHosts = 8, kIsHostNow = 9, kElects = 10 };
    constexpr uint32_t kState = 424440, kSystemNumber = 426736, kWereTold = 424468;
    constexpr uint32_t kConsoleSize = 280, kConnectionSize = 4328, kConnectionState = 2728, kIsConnected = 7, kIsEstablished = 8;
    // The choice {when it began, .., +8 this console's place in the list, +12 the message for the others: +48 how many consoles, +52 their
    // addresses, +628 which of them have lost the host, +632 with which others each one is connected, .., +696 who knows the same as this
    // console, +700 who is gone, +704 when each one has answered}
    constexpr uint32_t kOwnPlace = 8, kCount = 48, kAddresses = 52, kHaveLost = 628, kConnected = 632, kAgree = 696, kAreGone = 700;
    constexpr uint32_t kAnswered = 704;
    constexpr uint32_t kMessageCount = 44, kMessageAddresses = 48, kMessageHaveLost = 624, kMessageConnected = 628, kMostConsoles = 16;
    const uint32_t session = ctx.r3.u32, sender = ctx.r4.u32, message = ctx.r5.u32;
    const uint32_t reasonAt = ctx.r6.u32, hasHostAt = ctx.r7.u32, hostAt = ctx.r8.u32;
    const uint32_t members = session + 32, choice = session + 424448;
    GuestFrame frame(ctx, base, 288);
    const uint32_t console = Call(ctx, base, session_find_console_by_address, members, sender);
    const auto State = [&] { return Load32(session + kState); };
    const auto IsConnected = [&](uint32_t connection) {
        return Load32(Load32(session + 8) + connection * kConnectionSize + kConnectionState) == kIsConnected;
    };
    // "No, for this is the host"
    const auto TellHost = [&](uint32_t reason, uint32_t address) {
        Store8(hasHostAt, 1);
        Store32(reasonAt, reason);
        Call(ctx, base, memory_copy, hostAt, address, kAddressSize);
    };

    bool takesPart = false, isDone = false, mustTellNewSession = false;
    const uint32_t state = State();
    if (state == kNotThere)
        Store32(reasonAt, kNoSession);
    else if (state == kElects)
        takesPart = true;
    else if (state < kFirstReady || state > kElects || Load32(session + 40) == kNone || int32_t(Load32(session + 64)) <= 1
        || Load32(session + Load32(session + 19092) * kConsoleSize + 108) != kIsEstablished)
        Store32(reasonAt, kIsNotReady);
    else if (True(Call(ctx, base, session_is_leaving, session)) && !True(Call(ctx, base, session_is_host, session)))
        Store32(reasonAt, kIsLeaving);
    else if (state == kIsHostNow)
    {
        // This console is the new host already. The other one hasn't heard of it: it must be told once more
        isDone = true;
        if (console != kNone)
            Store32(session + kWereTold, Load32(session + kWereTold) & ~ShiftBit(console));
    }
    else if (state == kFirstReady && (Load32(choice) == 1 || Load32(choice) == 2))
        TellHost(kOtherHost, members + Load32(members + 16) * kConsoleSize + 40);
    else
    {
        // Is the host lost here as well?
        const uint32_t host = Load32(members + 16), address = members + host * kConsoleSize + 40;
        const uint32_t connection = Load32(members + host * 12 + 19072);
        const bool isSameHost = True(Call(ctx, base, network_addresses_are_same_console, address, message + 8));
        if (True(Call(ctx, base, session_is_host, session)))
        {
            if (console == kNone)
                TellHost(kIsNoMember, address);
            else
                isDone = mustTellNewSession = true;
        }
        else if (True(Call(ctx, base, connection_is_quiet, Load32(session + 8), Load32(session + 16), connection)))
            TellHost(isSameHost ? kHostIsThere : kOtherHost, address);
        else if (!IsConnected(connection) || isSameHost)
            takesPart = true;
        else
            isDone = true;
    }

    bool isTaken = false;
    if (takesPart)
    {
        if (State() != kElects)
            Call(ctx, base, session_choose_new_host_begin, session);
        const auto Count = [&] { return Load32(choice + kCount); };
        const auto AddressOf = [&](uint32_t i) { return choice + kAddresses + i * kAddressSize; };
        const uint32_t messageCount = Load32(message + kMessageCount);
        if (Count() != messageCount || CompareBytes(AddressOf(0), message + kMessageAddresses, Count() * kAddressSize) != 0)
        {
            // The other one has another list: add those that aren't in this one. It is sorted, so that all consoles get the same
            uint32_t own = kNone;
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(message + kMessageCount)); ++i)
            {
                const uint32_t other = message + kMessageAddresses + i * kAddressSize, count = Count();
                if (int32_t(count) <= 0)
                    continue;
                uint32_t to = 0;
                int32_t difference = 0;
                do
                {
                    difference = int32_t(CompareBytes(other, AddressOf(to), kAddressSize));
                    if (difference <= 0)
                        break;
                    ++to;
                } while (int32_t(to) < int32_t(Count()));
                if (difference == 0)
                    continue;
                if (int32_t(to) < int32_t(count))
                    Call(ctx, base, memory_move, AddressOf(to + 1), AddressOf(to), (count - to) * kAddressSize);
                Call(ctx, base, memory_copy, AddressOf(to), other, kAddressSize);
                Store32(choice + kCount, Count() + 1);
            }
            // The places have changed, so all has to be asked again
            for (uint32_t i = 0; int32_t(i) < int32_t(Count()); ++i)
                if (True(Call(ctx, base, network_addresses_are_same_console, kTransportAddress, AddressOf(i))))
                {
                    own = i;
                    break;
                }
            Call(ctx, base, memory_fill, choice + kConnected, 0u, kMostConsoles * 4);
            Store32(choice + kOwnPlace, own);
            Store32(choice + kHaveLost, 0);
            Store32(choice + kConnected + own * 4, Load32(choice + kConnected + own * 4) | ShiftBit(own));
        }

        // Which place in the list has the sender?
        constexpr uint32_t kSystemSessionSize = 1592, kIsAtService = 1 << 4;
        const uint32_t number = Load32(session + kSystemNumber), entry = number * kSystemSessionSize, senderAddress = frame.Address(16);
        uint32_t place = kNone;
        if (number != kNone && (Load32(kSystemSessionFlags + entry) & kIsAtService) != 0
            && True(Call(ctx, base, address_get_machine_address, sender, Load32(kSystemSessionUser + entry), senderAddress)))
            for (uint32_t i = 0; place == kNone && int32_t(i) < int32_t(Count()); ++i)
                if (True(Call(ctx, base, network_addresses_are_same_console, senderAddress, AddressOf(i))))
                    place = i;
        if (place == kNone)
            Store32(reasonAt, kIsNotInList);
        else if (place == Load32(choice + kOwnPlace))
            isDone = true;  // (its own message)
        else
        {
            const uint32_t bit = ShiftBit(place);
            if (Count() == Load32(message + kMessageCount))
            {
                // Take over what the other one knows. If there was something new, it hasn't heard the same as this console
                Store32(choice + kHaveLost, Load32(message + kMessageHaveLost) | Load32(choice + kHaveLost));
                bool isNew = false;
                for (uint32_t i = 0; int32_t(i) < int32_t(Count()); ++i)
                {
                    if ((Load32(choice + kAreGone) & ShiftBit(i)) != 0 || i == Load32(choice + kOwnPlace))
                        continue;
                    const uint32_t known = Load32(choice + kConnected + i * 4), told = Load32(message + kMessageConnected + i * 4);
                    if ((told & ~known) == 0)
                        continue;
                    isNew = true;
                    Store32(choice + kConnected + i * 4, told | known);
                }
                const uint32_t agree = Load32(choice + kAgree);
                Store32(choice + kAgree, isNew ? agree & ~bit : agree | bit);
            }
            // This console hears the other one, so it is there
            const uint32_t ownBits = choice + kConnected + Load32(choice + kOwnPlace) * 4;
            if ((Load32(ownBits) & bit) == 0)
                Store32(ownBits, Load32(ownBits) | bit);
            Store32(choice + kAreGone, Load32(choice + kAreGone) & ~bit);
            const uint32_t now = Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
            Store32(choice + kAnswered + place * 4, now);
            isTaken = true;
        }
    }

    if (mustTellNewSession)
    {
        // The other one is a member, and this console is the host: tell it how to come back ("host-reestablish")
        constexpr uint32_t kHostReestablish = 19, kMessageSize = 72, kToConsole = 12, kConnections = 19104, kValues = 20232;
        const uint32_t answer = frame.Address(64), systemNumber = Load32(session + kSystemNumber), entry = session + console * kToConsole;
        SetToZero(answer, kMessageSize);
        Call(ctx, base, system_session_get_id, systemNumber, answer);
        Call(ctx, base, system_session_get_description, systemNumber, 0u, answer + 8, answer + 68);
        const auto Send = [&](uint32_t connection, uint32_t isSingle) {
            Call(ctx, base, connection_send, Load32(session + 8), Load32(session + 16), connection, isSingle, kHostReestablish, kMessageSize,
                answer);
        };
        if (const uint32_t connection = Load32(entry + kConnections); connection != kNone)
        {
            if (IsConnected(connection))
                Send(connection, 0);
            Send(connection, 1);
        }
        // It begins from anew
        Store32(entry + kConnections + 4, kNone);
        Call(ctx, base, shared_values_forget_peer, session + kValues, console);
        Store8(entry + kConnections - 4, 1);
        if (State() == kStateWithHosts)
            Call(ctx, base, session_election_forget_console, session, console);
    }
    return isTaken || isDone ? 1 : 0;
})

// Another console tells that a character's blow has hit: the same happens here, if it is possible.
//   In:  r5 things: the shared things {the character, +4 what it has hit, or -1}
//        r7 event: {where, +12 in which direction, +24 the damage, +28 the damage if two blows meet, or -1, +32 (2 bytes) the breakable surface
//        on the map, +34 (2 bytes) its set, +36 the instance, +40 the surface, +44 which material, +48 the bone, +52 how strong, +56 (byte)
//        bits}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82432678, unit_melee_damage_apply, {
    constexpr uint32_t kCharacters = 1 << 0, kDamageKind = 0x6A707421;  // a kind of object, as a bit; "jpt!"
    constexpr uint32_t kDataBits = 276, kIsDead = 1 << 2, kTaskOffset = 362, kTaskHasHit = 71, kTaskBegan = 104;
    constexpr uint32_t kSide = 376, kPlayer = 380, kFormerPlayer = 384, kMiddle = 32, kRadius = 44;
    constexpr uint32_t kMaterials = 380, kMaterialSize = 368;  // in the tag with the game's rules
    constexpr uint32_t kUsualMaterial = 0x827832DC, kMargin = 0x820242D8, kLeastSeconds = 0x82022518;  // the last two: 2 and 0.3
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    GuestFrame frame(ctx, base, 256);
    const uint32_t unit = Call(ctx, base, simulation_entity_get_object_of_kind, Load32(things), kCharacters);
    const uint32_t victimThing = Load32(things + 4);
    const uint32_t victim = victimThing != kNone ? Call(ctx, base, simulation_entity_get_object, victimThing) : kNone;

    // Is the surface on the map still there?
    const uint32_t parts = Load32(kActiveParts);
    uint32_t part = parts != 0 ? uint32_t(__builtin_ctz(parts)) : kNone;
    uint32_t breakable = uint32_t(Short(event + 32)), breakableSet = uint32_t(Short(event + 34));
    uint32_t instance = Load32(event + 36), surface = Load32(event + 40);
    if (breakableSet != kNone
        && !True(Call(ctx, base, structure_collision_surface_is_breakable_surface, part, instance, breakable, breakableSet, surface)))
        breakableSet = breakable = instance = surface = part = kNone;
    uint32_t bits = Load8(event + 56);
    if ((bits & ~3u) >= 244)
        bits &= 3;
    // Of what is the thing that was hit? If that isn't known, it is the usual material
    const auto MaterialEntry = [](int32_t number) {
        const uint32_t rules = Load32(kGameGlobalsTag);
        return number >= 0 && number < int32_t(Load32(rules + kMaterials)) ? number * kMaterialSize + Load32(rules + kMaterials + 4) : 0;
    };
    uint32_t material = uint32_t(int32_t(int16_t(Load32(event + 44))));
    if (MaterialEntry(int32_t(material)) == 0)
        material = Load16(kUsualMaterial);
    if (unit == kNone)
        return 0;

    const uint32_t victimData = victim != kNone ? Data(ctx, victim) : 0, data = Data(ctx, unit);
    const uint32_t task = data + uint32_t(Short(data + kTaskOffset));
    // Can it be? The character lives, both damages exist, the two are close to each other, and its blow has lasted long enough
    const uint32_t firstDamage = Load32(event + 24);
    uint32_t secondDamage = kNone;
    const auto Exists = [&](uint32_t damage) { return damage == kNone || Call(ctx, base, tag_get, kDamageKind, damage) != 0; };
    const auto IsPossible = [&] {
        if ((Load32(data + kDataBits) & kIsDead) != 0)
            return false;
        if (!Exists(firstDamage))
            return false;
        secondDamage = Load32(event + 28);
        if (!Exists(secondDamage))
            return false;
        if (victim != kNone)
        {
            const double reach = Single(Real(victimData + kRadius) + Real(kMargin));
            const auto Way = [&](uint32_t axis) { return Single(Real(victimData + kMiddle + axis) - Real(data + kMiddle + axis)); };
            const double x = Way(0), y = Way(4), z = Way(8);
            if (Single(x * x + Single(y * y + Single(z * z))) > Single(reach * reach))
                return false;
        }
        // Its blow hasn't done its work already
        if (True(Call(ctx, base, unit_does_action, unit, actions::kMeleePlayer)) && Load8(task + kTaskHasHit) != 0)
            return false;
        const uint32_t beganAt = Load32(task + kTaskBegan);
        if (beganAt == kNone)
            return true;
        const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals);
        const double ticks = Single(double(Short(time + 4)) * Real(kLeastSeconds) + Real(kHalf));
        return int32_t(Load32(time + 12) - beganAt) >= int32_t(ToWhole(ticks));
    };
    if (IsPossible())
    {
        // Who is responsible: the player, or the one whom the character belonged to
        const uint32_t isSameAt = frame.Address(0), isClashAt = frame.Address(1), owner = frame.Address(8), hit = frame.Address(32);
        SetToZero(hit, 60);
        Store8(isClashAt, 0);
        Store8(isSameAt, 0);
        if (Load32(data + kPlayer) == kNone && Load32(data + kFormerPlayer) != kNone)
        {
            SetToZero(owner, 12);
            Store32(owner + 4, unit);
            Store32(owner, Load32(data + kFormerPlayer));
            Store8(owner + 8, Load32(data + kSide));
        }
        else
            Call(ctx, base, unit_get_damage_owner, unit, owner);
        // What was hit
        Copy(hit, event, 24);
        Store32(hit + 24, part);
        Store32(hit + 28, victim);
        Store16(hit + 32, breakable);
        Store16(hit + 34, breakableSet);
        Store32(hit + 36, instance);
        Store32(hit + 40, surface);
        Store32(hit + 44, Load32(event + 48));
        Store16(hit + 48, material);
        StoreFloat(hit + 52, Real(event + 52));
        Store8(hit + 56, bits);
        Call(ctx, base, melee_check_clash, unit, firstDamage, secondDamage, owner, hit, isClashAt, isSameAt);
        const bool isKnown = MaterialEntry(int16_t(material)) != 0;
        const uint32_t isSame = Load8(isSameAt), response = Load32(event + (isSame != 0 ? 28 : 24));
        if (isKnown && response != kNone)
            Call(ctx, base, unit_show_melee_result, unit, response, kNone, victim, material, 0u, 0u);
        Call(ctx, base, melee_apply_damage, unit, Load32(event + 24), Load32(event + 28), owner, hit, uint32_t(Load8(isClashAt)), isSame);
    }
    Call(ctx, base, unit_note_hit_time, unit);
    return 0;
})

// Another console tells that a weapon has fired: it fires here as well, and its shots hit the same things.
//   In:  r5 things: the shared things {who fires: a character, or the weapon itself}
//        r7 event: {the place of the weapon with the character, +4 the kind of weapon, +8 which barrel, +12 (byte) 1 if it was the last shot
//        for now, +16 how many things were hit, +20 those, 12 bytes each {.., +8 the shared thing}, +212 how many shots, +216 those, 32 bytes
//        each, see below, +728 the direction, .., +772 at what it aims, 36 bytes, +808 (byte) 1 if the shots fly to a thing: +816 which, +820
//        which part of it, +824 (byte) 1 if only the shots shall be made}
//   Out: r3 = 1 if it fires
// (name unconfirmed)
H3_REPLACE_INT(82438E60, weapon_fire_apply, {
    constexpr uint32_t kUnits = 0x1003, kWeaponType = 2, kDataBits = 276, kIsDead = 1 << 2, kHeldNow = 602, kGunner = 668, kWeapons = 608;
    constexpr uint32_t kPlaces = 4, kHands = 2, kTargetSize = 12, kShotSize = 32, kFoundSize = 24, kMostFound = 4, kAim = 532;
    constexpr uint32_t kBarrelTags = 1116, kBarrelTagSize = 308, kFollows = 1 << 13;                    // of a weapon's tag
    constexpr uint32_t kFollowedPart = 382, kFollowedThing = 420, kBarrels = 436, kBarrelSize = 52;  // of a weapon
    constexpr uint32_t kBoneMatrices = 314, kMatrixSize = 52;                                         // of any object
    constexpr uint32_t kSimulationKind = 20, kFilmOrClient = 4;                                       // of the game
    const uint32_t things = ctx.r5.u32, event = ctx.r7.u32;
    GuestFrame frame(ctx, base, 272);
    const auto ObjectOf = [&](uint32_t thing) { return thing != kNone ? Call(ctx, base, simulation_entity_get_object, thing) : kNone; };
    const uint32_t holder = ObjectOf(Load32(things));
    if (holder == kNone)
        return 0;

    // Which weapon is it, and who holds it?
    uint32_t weapon = holder, unit = kNone;
    if (const uint32_t type = Load8(ObjectEntry(ctx, holder) + 3); type != kWeaponType)
    {
        const uint32_t place = Load32(event);
        if ((ShiftBit(type) & kUnits) == 0 || place >= kPlaces)
            return 0;
        // The character must live, and have this weapon in one of its hands
        const uint32_t data = Data(ctx, holder);
        if ((Load32(data + kDataBits) & kIsDead) != 0)
            return 0;
        bool isInHand = false;
        for (uint32_t i = 0; i < kHands && !isInHand; ++i)
            isInHand = uint32_t(Byte(data + kHeldNow + i)) == place;
        if (!isInHand)
            return 0;
        // The weapon of a vehicle is fired by the gunner
        const uint32_t gunner = Load32(data + kGunner);
        weapon = Load32(data + kWeapons + place * 4);
        unit = gunner != kNone ? gunner : holder;
    }
    if (weapon == kNone)
        return 0;
    const uint32_t weaponData = Data(ctx, weapon), kind = Load32(weaponData), tag = TagData(kind);
    if (Load32(event + 4) != kind || int32_t(Load32(event + 8)) < 0 || int32_t(Load32(event + 8)) >= int32_t(Load32(tag + kBarrelTags)))
        return 0;

    // Where the shots hit in the world: {which shot, +4 (byte) 1 the place is known, +8 the place, +20 (byte) 1 it breaks up, +22 (2 bytes)
    // with which number the chance begins for that}
    const uint32_t found = frame.Address(32);
    uint32_t foundCount = 0;
    SetToZero(found, kMostFound * kFoundSize);
    if (unit != kNone)
    {
        if (Load32(event + 776) != kNone)
            Copy(Data(ctx, unit) + kAim, event + 772, 36);
        // Some shots follow a thing
        if ((Load32(Load32(tag + kBarrelTags + 4) + Load32(event + 8) * kBarrelTagSize) & kFollows) != 0 && Load8(event + 808) != 0)
            if (const uint32_t thing = Call(ctx, base, simulation_entity_get_object, Load32(event + 816)); thing != kNone)
                if (const uint32_t part = Load32(event + 820); part != kNone)
                {
                    Store8(weaponData + kFollowedPart, part);
                    Store32(weaponData + kFollowedThing, thing);
                }
        const int32_t shotCount = int32_t(Load32(event + 212));
        for (int32_t i = 0; i < shotCount; ++i)
        {
            // {which shot, +4 (byte) 1 it hit something, +8 where on the bone, +20 which bone, +24 which of the things, +28 (byte) 1 it
            // breaks up, +30 ..}
            const uint32_t shot = event + 216 + uint32_t(i) * kShotSize, number = Load32(shot);
            const bool breaksUp = Load8(shot + 28) != 0;
            if (foundCount >= kMostFound || number >= kPlaces || (!breaksUp && Load8(shot + 4) == 0))
                continue;
            const uint32_t to = found + foundCount * kFoundSize;
            const uint32_t target = Load32(shot + 24);
            if (Load8(shot + 4) != 0 && int32_t(target) >= 0 && int32_t(target) < int32_t(Load32(event + 16)))
                if (const uint32_t object = ObjectOf(Load32(event + 20 + target * kTargetSize + 8)); object != kNone)
                {
                    // {.., (2 bytes) how many bytes, (2 bytes) where the bones begin}
                    const uint32_t matrices = Data(ctx, object) + kBoneMatrices, bone = Load32(shot + 20);
                    if (int32_t(bone) >= 0 && int32_t(bone) < int32_t(uint32_t(Short(matrices)) / kMatrixSize))
                    {
                        const uint32_t matrix = matrices - kBoneMatrices + uint32_t(Short(matrices + 2)) + bone * kMatrixSize;
                        Call(ctx, base, matrix4x3_transform_point, matrix, shot + 8, to + 8);
                        Store8(to + 4, 1);
                    }
                }
            if (breaksUp)
            {
                Store8(to + 20, 1);
                Store16(to + 22, Load16(shot + 30));
            }
            if (Load8(to + 4) != 0 || Load8(to + 20) != 0)
            {
                Store32(to, number);
                ++foundCount;
            }
        }
        Call(ctx, base, unit_set_aiming_and_looking, unit, event + 728, event + 728);
    }
    Call(ctx, base, weapon_stop_for_event, weapon, 1u, 1u);

    const auto Barrel = [&] { return uint32_t(int32_t(int16_t(Load32(event + 8)))); };
    if (Load8(event + 824) == 0)
    {
        const uint32_t isForced = Load8(TlsSlot(ctx, kGame) + kSimulationKind) == kFilmOrClient ? 1 : 0, barrel = Barrel();
        const uint32_t shots = frame.Address(0), waited = frame.Address(4), wait = frame.Address(8), since = frame.Address(12);
        const uint32_t between = frame.Address(16);
        Store32(shots, 0);
        for (const uint32_t place : { waited, wait, since, between })
            Store32(place, kNone);
        if (!True(Call(ctx, base, weapon_shot_is_too_early, weapon, barrel, shots, waited, wait, since, between)))
            return 0;
        Call(ctx, base, weapon_barrel_discharge, weapon, barrel, isForced);
        // Is the barrel still in the middle of a row of shots? Then it goes on for half a second, unless another shot is told
        bool goesOn = false;
        if (Load8(event + 12) == 0)
        {
            const uint32_t barrelNow = Barrel(), data = Data(ctx, weapon), barrelData = data + kBarrels + barrelNow * kBarrelSize;
            const int32_t inOneRow = Short(Load32(TagData(Load32(data)) + kBarrelTags + 4) + barrelNow * kBarrelTagSize + 30);
            goesOn = inOneRow == 0 || int32_t(Load16(barrelData + 6)) < inOneRow;
            if (goesOn)
            {
                const double half = Real(kHalf);
                const int32_t ticks = int32_t(ToWhole(Single(double(Short(TlsSlot(ctx, tls::kGameTimeGlobals) + 4)) * half + half)));
                Store8(barrelData + 47, uint32_t(ticks > 255 ? 255 : ticks));
            }
        }
        if (!goesOn)
            Call(ctx, base, weapon_barrel_start_recovery, weapon, Barrel(), 0u);
    }
    // Now the shots themselves
    Call(ctx, base, weapon_barrel_grow_error, weapon, Load32(event + 8));
    const uint32_t inAnyCase = Load8(event + 824) != 0 ? Load32(event + 8) : kNone;
    Call(ctx, base, weapon_fire_marked_barrels, weapon, found, foundCount, 1u, inAnyCase);
    return 1;
})
