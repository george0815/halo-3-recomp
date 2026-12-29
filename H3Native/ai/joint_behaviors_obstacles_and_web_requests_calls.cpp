// Requests to other consoles, who may talk and be muted, what stands in the way of a walking actor, warnings about shots, creatures that
// come out of others, and command scripts: scripts of a level that tell an actor step by step what to do.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(820A8BF0, ai_iterator_next_marked);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820FAF30, object_tell_groups_nearby);
H3_GAME_FUNCTION(821E9240, stored_kind_get_group);
H3_GAME_FUNCTION(821E9AE0, stored_head_make_long);
H3_GAME_FUNCTION(8224D250, level_script_start);
H3_GAME_FUNCTION(823C02F0, voice_player_speaks);
H3_GAME_FUNCTION(823C04B0, network_user_has_mark);
H3_GAME_FUNCTION(823C0510, network_player_is_muted_here);
H3_GAME_FUNCTION(823C0DF8, controller_may_speak_to_player);
H3_GAME_FUNCTION(823C0E60, network_peer_is_usable);
H3_GAME_FUNCTION(824F85F0, biped_obstacle_initialize);
H3_GAME_FUNCTION(824FB860, command_script_new);
H3_GAME_FUNCTION(824FCD58, command_script_ask_orders);
H3_GAME_FUNCTION(825277C8, swarm_spawner_new);
H3_GAME_FUNCTION(82527B10, swarm_spawner_make_first);
H3_GAME_FUNCTION(82528238, creature_second_list_iterator_next);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::wishes::ForgetDestination;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kRecordSize = 392;  // of a command script that an actor follows
    constexpr uint32_t kObstacles = 32, kObstacleSize = 40;

    // A byte that the caller left on the stack: its ninth argument
    uint32_t NinthByte(const PPCContext& ctx) { return Load8(ctx.r1.u32 + 87); }

    // Is the AI switched on?
    bool ActorsAreOn(const PPCContext& ctx) { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; }
}

// Adds an entry to a menu's list of players, unless the list is full.
//   In:  r3 the list: {.., +280 the entries, 360 bytes each, 16 at most, .., +6040 how many}
//        r4 kind: the kind of entry: 0 for a player
//        r5 playerIndex: which player of the session, or -1
//        r6 playerId: their number (8 bytes), or 0
//        r7 playerData: what is known about them (272 bytes), or 0
//        r8 controller: their controller, or -1
//        r9 voiceMark: what is shown about their voice, see player_get_voice_mark
//        r10 specialStatus: whether they are joining, leaving and so on
//        on the stack: 1 to show how good they are (byte)
//   Out: r3 = the entry, or 0
// (name unconfirmed)
H3_REPLACE_INT(824E9028, player_list_add_entry, {
    constexpr uint32_t kMost = 16, kSize = 360, kEntries = 280, kCount = 6040;
    const uint32_t list = ctx.r3.u32, kind = ctx.r4.u32, playerIndex = ctx.r5.u32, playerId = ctx.r6.u32, playerData = ctx.r7.u32;
    const uint32_t controller = ctx.r8.u32, voiceMark = ctx.r9.u32, specialStatus = ctx.r10.u32;
    const bool withSkill = NinthByte(ctx) != 0;
    const int32_t count = int32_t(Load32(list + kCount));
    if (count >= int32_t(kMost))
        return 0;
    GuestFrame frame(ctx, base, 96);
    const uint32_t entry = list + kEntries + uint32_t(count) * kSize;
    // Begin with everything 0
    Call(ctx, base, memory_fill, entry, 0u, kSize);
    Store32(entry, kind);
    Store32(entry + 4, playerIndex);
    Store32(entry + 300, 0);
    Store32(entry + 304, 0);
    // Who it is, with a mark that this is known
    if (playerId != 0)
    {
        Copy(entry + 8, playerId, 8);
        Store8(entry + 16, 1);
    }
    if (playerData != 0)
    {
        Call(ctx, base, memory_copy, entry + 24, playerData, 272u);
        Store8(entry + 296, 1);
        if (withSkill)
        {
            // Their skill, and a second number of that kind; kNone if it isn't known
            Store32(entry + 300, Load8(playerData + 256) != 0 ? Load32(playerData + 264) : kNone);
            Store32(entry + 304, Load8(playerData + 240) != 0 ? Load32(playerData + 244) : kNone);
        }
    }
    // And what the list shows beside the name
    Store32(entry + 332, controller);
    Store32(entry + 336, voiceMark);
    Store32(entry + 340, 0);
    Store32(entry + 348, specialStatus);
    Store32(list + kCount, Load32(list + kCount) + 1);
    return entry;
})

// What the list of players shows behind a name about the voice of that player.
//   In:  r3 viewer: who looks: which user of this console, 255 for all, or -1
//        r4 player: which player of the session
//   Out: r3 = 0 nothing, 1 has a headset, 2 talks, 3 talks to the own team, 4 is muted
// (name unconfirmed)
H3_REPLACE_INT(824E9898, player_get_voice_mark, {
    constexpr uint32_t kIsReady = kVoices + 953, kState = kVoices + 20, kEveryone = 255;
    constexpr uint32_t kPlayersAt = kVoices + 192, kPlayerSize = 36, kUsersAt = kVoices + 740, kUserEntrySize = 20, kBit = 1 << 3;
    const uint32_t viewer = ctx.r3.u32, player = ctx.r4.u32, entry = kPlayersAt + player * kPlayerSize;
    GuestFrame frame(ctx, base, 48);
    // Only while voices are sent at all, and if this player can be heard here
    const uint32_t state = Load32(kState);
    if (Load8(kIsReady) == 0 || (state != 1 && state != 2))
        return 0;
    bool isReached = false;
    if (viewer == kEveryone)
        isReached = True(Call(ctx, base, network_peer_is_usable, player));
    else if (viewer != kNone)
        isReached = True(Call(ctx, base, controller_may_speak_to_player, viewer, player));
    if (!isReached)
        return 0;

    const bool isReady = Load8(kIsReady) != 0;
    // Of each player: {marks: bit 0 = is there, bit 3 = has a headset, .., +6 to whom they talk}
    uint32_t mark = isReady && (Load8(entry) & 1) != 0 && (Load16(entry + 6) & kBit) != 0 ? 3 : 0;
    if (!isReady || (Load8(entry) & kBit) == 0)
        return mark;
    if (mark == 0)
        mark = True(Call(ctx, base, voice_player_speaks, player)) ? 2 : 1;
    // Muted by the one who looks, or by everyone here
    bool isMuted = false;
    if (viewer == kEveryone)
        isMuted = True(Call(ctx, base, network_player_is_muted_here, player));
    else if (viewer != kNone && Load8(kIsReady) != 0)
        if (const uint32_t user = kUsersAt + viewer * kUserEntrySize; (Load8(user + 16) & 1) != 0 && Load32(user) != kNone)
            isMuted = True(Call(ctx, base, network_user_has_mark, Load32(user), player));
    return isMuted ? 4 : mark;
})

// Notes for each player of a menu's list the best skill of all who play at the same console, so that they stay together when the list is
// sorted.
//   In:  r3 the list, see player_list_add_entry. Of an entry: {the kind, 0 for a player, .., +256 the team, .., +300 the skill, +304 a
//                 second number of that kind, .., +320 their console (8 bytes), .., +345 (byte) there are teams, .., +352 and +356 the best
//                 of both on their console}
//   Out: r3 = the list
// (name unconfirmed)
H3_REPLACE_INT(824EA1D8, player_list_find_best_of_consoles, {
    constexpr uint32_t kSize = 360, kEntries = 280, kCount = 6040;
    const uint32_t list = ctx.r3.u32;
    // Replaces a number if the other one is larger
    const auto TakeLarger = [](uint32_t to, uint32_t from) {
        Store32(to, uint32_t(std::max(int32_t(Load32(to)), int32_t(Load32(from)))));
    };
    for (int32_t i = 0; i < int32_t(Load32(list + kCount)); ++i)
    {
        const uint32_t entry = list + kEntries + uint32_t(i) * kSize;
        // Only players count, not the other kinds of entries
        Store32(entry + 352, 0);
        if (Load32(entry) != 0)
            continue;
        // Compare with all players of the same console, but with teams only those of the same team
        for (int32_t j = 0; j < int32_t(Load32(list + kCount)); ++j)
        {
            const uint32_t other = list + kEntries + uint32_t(j) * kSize;
            if (Load32(other) != 0 || Load32(entry) != 0)
                continue;
            bool belongsTogether = Load64(entry + 320) == Load64(other + 320);
            if (Load8(other + 345) != 0)
                belongsTogether = belongsTogether && Load32(entry + 256) == Load32(other + 256);
            if (!belongsTogether)
                continue;
            TakeLarger(entry + 352, other + 300);
            TakeLarger(entry + 356, other + 304);
        }
    }
    return list;
})

// Makes an entry of a menu's list for a stored film: what is known about it, and where its file is.
//   In:  r3 entry: where to make it, 696 bytes: {functions, +8 what kind of entry, .., +16 where it is, +20 three yes or no, +24 what is known
//                  about it (376 bytes), +400 the user, +404 its file (272 bytes), .., +688 the group}
//        r4 head: what is known about the film, in the short form
//        r5 group: which group of films the list shows, see file_belongs_to_list
//        r6 place: where the film is: 1 stored here, 2 found elsewhere
//        r7 user: whose film it is
//        r8 file: where its file is, 264 bytes
//        r10 isDamaged: 1 if it can't be shown (byte)
//        on the stack isNew: 1 if nobody has seen it yet (byte)
//   Out: r3 = the entry
// (name unconfirmed)
H3_REPLACE_INT(824EE330, film_file_entry_make, {
    constexpr uint32_t kBaseFunctions = 0x82056C64, kFunctions = 0x820567F4, kFilm = 5;
    const uint32_t entry = ctx.r3.u32, head = ctx.r4.u32, group = ctx.r5.u32, place = ctx.r6.u32, user = ctx.r7.u32;
    const uint32_t file = ctx.r8.u32, isDamaged = ctx.r10.u32, isNew = NinthByte(ctx);
    GuestFrame frame(ctx, base, 64);
    // What every entry of such a list has
    Store32(entry + 16, place);
    Store32(entry + 8, kFilm);
    Store8(entry + 21, isDamaged);
    Store32(entry, kBaseFunctions);
    Store32(entry + 12, kNone);
    Store8(entry + 20, 1);
    Store8(entry + 22, isNew);
    // Begin with everything 0
    Call(ctx, base, memory_fill, entry + 24, 0u, 376u);
    // About the film
    Call(ctx, base, stored_head_make_long, entry + 24, head);
    Store32(entry + 400, user);
    Store32(entry, kFunctions);
    // Its file. For films the entry has functions of its own
    Call(ctx, base, memory_fill, entry + 404, 0u, 272u);
    Store32(entry + 688, group);
    Store64(entry + 680, 0);
    Call(ctx, base, memory_copy, entry + 404, file, 264u);
    return entry;
})

// Does a stored film belong into the group that the list of films shows now?
//   In:  r3: the list: {.., +105372 the group: 1 all, 2 pieces of films, 3 of the campaign, 4 of multiplayer matches, 5 of the level editor}
//        r4 file: what is known about the film: {.., +184 its kind, .., +220 which campaign, or -1, .., +228 the kind of match}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(824EF650, file_belongs_to_list, {
    constexpr uint32_t kGroup = 105372, kFileKind = 184, kCampaign = 220, kMatchKind = 228, kForge = 5;
    const uint32_t group = Load32(ctx.r3.u32 + kGroup), file = ctx.r4.u32;
    enum : uint32_t { kAll = 1, kPieces = 2, kOfCampaign = 3, kOfEditor = 5 };  // groups
    enum : uint32_t { kWholeFilm = 0, kPieceOfFilm = 1 };                     // kinds of files
    GuestFrame frame(ctx, base, 16);
    if (group == kAll)
        return 1;
    // Pieces of films are a group of their own
    const uint32_t kind = Call(ctx, base, stored_kind_get_group, Load32(file + kFileKind));
    if (group == kPieces)
        return kind == kPieceOfFilm ? 1 : 0;
    if (kind != kWholeFilm)
        return 0;
    const bool isCampaign = Load32(file + kCampaign) != kNone, isForge = Load32(file + kMatchKind) == kForge;
    if (group == kOfCampaign)
        return isCampaign ? 1 : 0;
    return !isCampaign && isForge == (group == kOfEditor) ? 1 : 0;
})

// Makes the list of the living things that an actor has to walk around: its friends, those that it knows of, and the players.
//   In:  r3 actor: who
//        r5 list: where to put them, 40 bytes each, 32 at most
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(824F86A8, actor_list_obstacles, {
    constexpr uint32_t kFollowedSize = 256;
    const uint32_t actor = ctx.r3.u32, list = ctx.r5.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 96);
    int32_t count = 0;
    // Describes one of them: where it stands, how high and how wide it is
    const auto Add = [&](uint32_t object, uint32_t prop) {
        Call(ctx, base, biped_obstacle_initialize, object, prop, list + uint32_t(count) * kObstacleSize);
        count = int16_t(count + 1);
    };

    // The others of the squad, unless they ride in something or are switched off
    if (const uint32_t squad = Load32(data + 108); squad != kNone)
        for (uint32_t next = Load32(TlsElement(ctx, kActorSquads, squad, 264) + 32); next != kNone;)
        {
            const uint32_t other = next, entry = Actor(ctx, other);
            next = Load32(entry + 112);
            // Riders move with their vehicle, and only characters on foot count
            if (other == actor || count >= int32_t(kObstacles))
                continue;
            const uint32_t object = Load32(entry + 20);
            if (object == kNone || Load32(entry + 904) != kNone || Load8(ObjectEntry(ctx, object) + 3) != 0)
                continue;
            Add(object, kNone);
        }

    // Those that the actor knows of: not dead, not in something, and a biped
    for (uint32_t next = Load32(Actor(ctx, actor) + 100); next != kNone;)
    {
        const uint32_t prop = next, entry = TlsElement(ctx, kProps, prop, 60), target = TlsElement(ctx, kTargets, Load32(entry + 12), 196);
        next = Load32(entry + 36);
        // What it knows last: either from watching them, or what its friends have told
        const uint32_t follows = Load32(entry + 20);
        const uint32_t state = follows != kNone ? TlsElement(ctx, tls::kTrackings, follows, kFollowedSize) + 4 : target + 84;
        // No enemies, nobody dead, nobody in a vehicle, and it must be sure about the place
        if (Load8(target + 43) != 0 || Load8(state + 100) != 0 || Load8(entry + 28) != 1 || Load32(state + 68) != kNone)
            continue;
        const uint32_t object = Load32(entry + 16);
        if ((ShiftBit(uint32_t(Byte(Data(ctx, object) + 154))) & 1) == 0 || count >= int32_t(kObstacles))
            continue;
        Add(object, prop);
    }

    // In the campaign, a friend of the players also takes care of the players, whether it knows of them or not
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1)
    {
        const int32_t team = Short(data + 32);
        bool isEnemy = true;
        if (team == 1)
            isEnemy = false;
        else if (team >= 0 && team <= 15)
        {
            const uint32_t bit = uint32_t(team) * 16 + 1;
            isEnemy = (Load32(TlsSlot(ctx, tls::kAllegiances) + (bit / 32 + 89) * 4) & ShiftBit(bit % 32)) == 0;
        }
        if (isEnemy)
            return uint32_t(count);
    }
    const uint32_t playerAt = frame.Address(0), search = frame.Address(4);
    // All players who aren't enemies
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    for (;;)
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(playerAt, player);
        if (player == 0)
            return uint32_t(count);
        if (True(Call(ctx, base, teams_are_enemies, uint32_t(Short(data + 32)), Load32(player + 312))))
            continue;
        const uint32_t object = Load32(player + 40);
        if (object == kNone || Load8(ObjectEntry(ctx, object) + 3) != 0)
            continue;
        // Not those who sit in the actor's own vehicle
        if (const uint32_t carrier = Load32(Data(ctx, object) + 16); carrier != kNone)
            if (Call(ctx, base, object_or_carrying_vehicle, carrier) == Load32(data + 904))
                continue;
        const uint32_t prop = Call(ctx, base, actor_find_prop_of_object, actor, object, 0u, 0u);
        Add(Load32(player + 40), prop);
    }
})

// Tells every AI character near an object that it was damaged, but at most once in half a second. For a vehicle, its riders count as damaged.
//   In:  r3 object: what was damaged
//        r5 amount: how much it matters (2 bytes)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824FA238, object_tell_of_damage, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kBiped = 0, kVehicle = 1, kTold = 648, kToldAt = 388;
    const uint32_t object = ctx.r3.u32, amount = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    // Nobody is there who could notice it
    if (!ActorsAreOn(ctx) || object == kNone || int32_t(amount) <= 0)
        return ctx.r3.u32;
    const uint32_t clock = TlsSlot(ctx, kGameTime), data = Data(ctx, object), now = Load32(clock + 12);
    if (Short(data + kTold) >= 1)
    {
        const uint32_t halfSecond = ToWhole(Single(Single(double(Short(clock + 4))) + LoadFloat(kHalf)));
        if (int32_t(now) <= int32_t(Load32(data + kToldAt) + halfSecond))
            return ctx.r3.u32;
    }
    // Describe what happened: kind 1 is damage
    const uint32_t message = frame.Address(16);  // {kind, how much, ..}
    Store16(message + 2, amount);
    Store16(message, 1);
    for (uint32_t i = 4; i < 28; i += 4)
        Store32(message + i, 0);
    const uint32_t type = Load8(data + 154);
    // Remember that it was told, and when
    Store16(data + kTold, 1);
    Store32(data + kToldAt, now);
    if (type == kBiped)
        Call(ctx, base, object_tell_groups_nearby, Load32(data + 364), object, 2u, 1u, message);
    else if (type == kVehicle)
        // Go through everything that is attached to the vehicle
        for (uint32_t rider = Load32(data + 12); rider != kNone;)
        {
            const uint32_t riderData = Data(ctx, rider);
            if (Load8(riderData + 154) == kBiped)
                Call(ctx, base, object_tell_groups_nearby, Load32(riderData + 364), rider, 2u, 1u, message);
            rider = Load32(riderData + 8);
        }
    return ctx.r3.u32;
})

// An effect lets small creatures come out of an object, such as the infection forms out of a carrier that bursts. Makes a swarm spawner for
// them, and the first one right away. Does nothing for characters that don't live in swarms.
//   In:  f1 slowest, f2 fastest: how fast they fly out
//        r3 character: the tag of the creatures
//        r4 count: how many (2 bytes)
//        r5 object: where they come out
//        r6 bone: which part of the object, or -1 (2 bytes)
//        r9 place: the place there, a matrix
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824FA480, swarm_spawner_new_for_effect, {
    constexpr uint32_t kSpawnerSize = 120, kLivesInSwarms = 1, kFromEffect = 1;
    constexpr uint32_t kTenth = 0x82022DBC;
    const double slowest = ctx.f1.f64, fastest = ctx.f2.f64;
    const uint32_t character = ctx.r3.u32, count = ctx.r4.u32, object = ctx.r5.u32, bone = ctx.r6.u32, place = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Without AI nobody could steer them
    if (!ActorsAreOn(ctx))
        return ctx.r3.u32;
    const uint32_t general = Call(ctx, base, character_get_general_properties, character);
    if ((Load32(general) & kLivesInSwarms) == 0)
        return general;
    // What it shall make. The angles aren't changed by chance. The next one comes after 0.1 to 0.5 seconds
    const uint32_t settings = frame.Address(0);
    Store32(settings, character);
    Store32(settings + 4, object);
    Store32(settings + 8, 0);
    Store32(settings + 12, place);
    Store16(settings + 16, bone);
    Store16(settings + 18, count);
    for (uint32_t angle : { 20, 24, 28, 32 })
        StoreFloat(settings + angle, Real(kZero));
    StoreFloat(settings + 36, slowest);
    StoreFloat(settings + 40, fastest);
    StoreFloat(settings + 44, Real(kZero));
    StoreFloat(settings + 48, Real(kZero));
    StoreFloat(settings + 52, Real(kTenth));
    StoreFloat(settings + 56, Real(kHalf));
    // Is a place free for one more?
    const uint32_t spawner = Call(ctx, base, swarm_spawner_new, settings);
    if (int16_t(spawner) == -1)
        return spawner;
    const uint32_t entry = TlsSlot(ctx, tls::kSwarmSpawners) + Signed16(spawner) * kSpawnerSize;
    Store16(entry + 8, Load16(entry + 8) | kFromEffect);
    return Call(ctx, base, swarm_spawner_make_first, spawner);
})

// Prepares that an actor follows a command script, a script of the level that tells it step by step what to do. The script itself runs in
// a thread of its own; this makes the record that ties both together.
//   In:  r3 actor: who
//        r4 script: which script of the level
//        r5 thread: the thread in which it runs already, or -1 to begin a new one
//   Out: r3 = the record, or -1
// (name unconfirmed)
H3_REPLACE_INT(824FB860, command_script_new, {
    constexpr uint32_t kCommandScript = 4, kThreadSize = 1316;                                      // a sort of script
    constexpr uint32_t kOrders = 36, kOrderSize = 44, kStates = 168, kStateSize = 36, kOrderCount = 3;  // in the record
    constexpr uint32_t kThread = 12, kNext = 16;
    constexpr uint32_t kNamesActor = 3u << 29;  // scripts name an actor by its handle with this in the upper three bits
    const uint32_t actor = ctx.r3.u32, script = ctx.r4.u32, thread = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t record = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kCommandScripts));
    if (record == kNone)
        return kNone;
    const uint32_t data = TlsElement(ctx, tls::kCommandScripts, record, kRecordSize);
    Store32(data + 4, actor);
    Store32(data + 8, script);
    if (thread == kNone)
    {
        // Begin the script, and tell its thread for whom it speaks
        const uint32_t made = Call(ctx, base, level_script_start, Signed16(script), kCommandScript, kCommandScript);
        Store32(data + kThread, made);
        if (made != kNone)
            Store32(TlsElement(ctx, tls::kScriptThreads, made, kThreadSize) + 32, (actor & 0x1FFFFFFF) | kNamesActor);
    }
    else
        Store32(data + kThread, thread);
    if (Load32(data + kThread) == kNone)
    {
        // No thread was free
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kCommandScripts), record);
        return kNone;
    }
    // No order has come yet. What most of these fields are for isn't known
    Store16(data + 32, 0);
    StoreFloat(data + 284, LoadFloat(kZero));
    Store16(data + 30, kNone);
    Store8(data + 20, 1);
    Store16(data + 26, 0);
    Store32(data + kNext, kNone);
    for (uint32_t at : { 21, 22, 23, 24, 25, 28, 276, 277, 280, 281, 288, 301, 302, 303, 312, 320, 328, 329, 331, 332, 333, 334, 335, 336, 337 })
        Store8(data + at, 0);
    Store16(data + 338, 0);
    Store32(data + 344, kNone);
    Store32(data + 348, kNone);
    Store8(data + 353, 0);
    Store16(data + 354, kNone);
    Store8(data + 372, 0);
    Store32(data + 376, kNone);
    Store8(data + 373, 0);
    Store16(data + 2, 0);
    // A script can give three orders at the same time, such as to walk, to look somewhere and to shoot. Each one has a state
    for (uint32_t i = 0; i < kOrderCount; ++i)
    {
        const uint32_t order = data + kOrders + i * kOrderSize, state = data + kStates + i * kStateSize;
        Call(ctx, base, memory_fill, order, 0u, kOrderSize);
        Store8(order, 0xFF);
        Store16(order + 2, kNone);
        for (uint32_t at = 0; at < kStateSize; at += 4)
            Store32(state + at, 0);
        Store16(state, kNone);
        Store16(state + 4, kNone);
    }
    return record;
})

// Lets an actor follow a command script now. If it follows others already, they wait until this one is over.
//   In:  r3 actor: who
//        r4: which script of the level (2 bytes)
//        r5: the thread in which it runs already, or -1 to begin a new one
//   Out: r3 = the record of the script, or -1
// (name unconfirmed)
H3_REPLACE_INT(824FBC70, actor_put_command_script_first, {
    constexpr uint32_t kClearState = 0x824FCF80, kEveryOrder = 7, kFirst = 2688, kNow = 2692, kNext = 16;
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 64);
    const uint32_t record = Call(ctx, base, command_script_new, actor, Signed16(ctx.r4.u32), ctx.r5.u32);
    if (record == kNone)
        return kNone;
    // Put it before the others
    Store32(TlsElement(ctx, tls::kCommandScripts, record, kRecordSize) + kNext, Load32(data + kFirst));
    Store32(data + kFirst, record);
    Store32(data + kNow, record);
    Call(ctx, base, command_script_ask_orders, actor, kEveryOrder, kClearState, record);
    // The actor forgets where it wanted to go
    ForgetDestination(ctx, base, Actor(ctx, actor));
    return record;
})

// Calls a function for the orders of a command script: to begin them, to see how far they are, and so on. An actor can have three orders at
// the same time. A swarm has only one, but each of its creatures follows it, so the function is called for each creature.
//   In:  r3 actor: who
//        r4 orders: which orders, one bit for each
//        r5 function: the function (actor, body, order, state of the order, script)
//        r6 script: the record of the script
//   Out: r3 = the largest answer. For a swarm: 0 or 1, what most of them have answered, or 2 if less than 80 % have answered so
// (name unconfirmed)
H3_REPLACE_INT(824FCD58, command_script_ask_orders, {
    constexpr uint32_t kIsSwarm = 7, kBody = 20, kSwarm = 24, kSwarmSize = 52, kFirstCreature = 24;           // of an actor
    constexpr uint32_t kOrders = 36, kOrderSize = 44, kStates = 168, kStateSize = 36, kOrderCount = 3;        // of the script
    constexpr uint32_t kMovedBy = 368, kAnimalPart = 374, kState = 40, kAnswer = 44, kMost = 0x82022510;      // of a creature; 0.8
    const uint32_t actor = ctx.r3.u32, orders = ctx.r4.u32, function = ctx.r5.u32, script = ctx.r6.u32;
    const uint32_t actorData = Actor(ctx, actor), data = TlsElement(ctx, tls::kCommandScripts, script, kRecordSize);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if (Load8(actorData + kIsSwarm) == 0)
    {
        // One character
        uint32_t largest = kNone;
        for (uint32_t i = 0; i < kOrderCount; ++i)
            if ((orders & (1u << i)) != 0)
            {
                const uint32_t answer = CallIndirect(ctx, base, function, actor, Load32(actorData + kBody), data + kOrders + i * kOrderSize,
                    data + kStates + i * kStateSize, script);
                if (int16_t(answer) > int16_t(largest))
                    largest = answer;
            }
        return largest;
    }
    // Go through the creatures of the swarm
    const uint32_t swarm = Load32(actorData + kSwarm);
    if (swarm == kNone)
        return 1;
    const uint32_t search = frame.Address(0);  // {the next creature, this one}
    Store32(search + 4, kNone);
    Store32(search, Load32(TlsElement(ctx, tls::kSwarms, swarm, kSwarmSize) + kFirstCreature));
    int32_t yes = 0, no = 0, all = 0;
    while (const uint32_t creature = Call(ctx, base, creature_second_list_iterator_next, search))
    {
        // Only if the swarm moves it (0). The state of the order is in the part of its data that only animals have
        if (Load32(creature + kMovedBy) != 0)
            continue;
        const uint32_t animal = creature + SignedShort(creature + kAnimalPart);
        if (animal == 0)
            continue;
        const uint32_t answer = CallIndirect(ctx, base, function, actor, Load32(search + 4), data + kOrders, animal + kState, script);
        Store16(animal + kAnswer, answer);
        if (int16_t(answer) == 1)
            yes = int16_t(yes + 1);
        else if (int16_t(answer) == 0)
            no = int16_t(no + 1);
        all = int16_t(all + 1);
    }
    // Have enough of them given a clear answer?
    if (Single(double(yes + no)) < Single(Single(double(all)) * Real(kMost)))
        return 2;
    return yes > no ? 1 : 0;
})

// Chooses how a character looks: one of the variants that its tag lists. It takes one of those that the fewest living characters have now, by
// chance, so that not all look the same.
//   In:  r3 character: the character's tag
//   Out: r3 = the name of the variant, or 0 if there is none
// (name unconfirmed)
H3_REPLACE_INT(824FE958, character_choose_variant, {
    constexpr uint32_t kParent = 16, kVariants = 84, kVariantSize = 20, kNumber = 4;  // in the tag, and in the entry of a variant
    constexpr uint32_t kLook = 186, kActorTag = 92, kBody = 20;                      // of a body, and of an actor
    constexpr uint32_t kNumbers = 64;
    const uint32_t character = ctx.r3.u32;
    GuestFrame frame(ctx, base, 208);
    // The tag may have the list from its parent, or from the parent of that one
    uint32_t variants = 0;
    for (uint32_t tag = character; tag != kNone && variants == 0; tag = Load32(TagData(tag) + kParent))
        if (int32_t(Load32(TagData(tag) + kVariants)) > 0)
            variants = TagData(tag) + kVariants;
    if (variants == 0 || int32_t(Load32(variants)) < 1)
        return 0;
    if (Load32(variants) == 1)
        return Load32(Load32(variants + 4));
    // Count how many of these characters have each look now. (One byte for each number)
    const uint32_t search = frame.Address(0), counts = frame.Address(32), rarest = frame.Address(96);
    SetToZero(counts, kNumbers);
    if (ActorsAreOn(ctx))
    {
        Store8(search + 16, 0);
        Store32(search + 12, kNone);
        Store32(search + 8, kNone);
        Store32(search + 4, TlsSlot(ctx, kActors));
    }
    while (const uint32_t actor = Call(ctx, base, ai_iterator_next_marked, search))
    {
        const uint32_t body = Load32(actor + kBody);
        if (Load32(actor + kActorTag) != character || body == kNone)
            continue;
        if (const int32_t number = Byte(Data(ctx, body) + kLook); number >= 0 && number < int32_t(kNumbers))
            Store8(counts + uint32_t(number), Load8(counts + uint32_t(number)) + 1u);
    }
    // Find the smallest number, and all variants that have it
    int32_t least = 0x7FFF, found = 0;
    const int32_t count = int32_t(Load32(variants));
    const auto Entry = [&](int32_t i) { return Load32(variants + 4) + uint32_t(i) * kVariantSize; };
    for (int32_t i = 0; i < count; i = int16_t(i + 1))
    {
        const int32_t number = Short(Entry(i) + kNumber);
        if (Load32(Entry(i)) == 0 || number < 0 || number >= int32_t(kNumbers))
            continue;
        const int32_t have = Byte(counts + uint32_t(number));
        if (have > least)
            continue;
        if (have < least)
            found = 0;
        least = have;
        Store8(rarest + uint32_t(found), uint32_t(i));
        found = int16_t(found + 1);
    }
    if (found <= 0)
        return 0;
    // One of them by chance
    return Load32(Entry(Byte(rarest + Signed16(NextRandomBelow(TlsSlot(ctx, kRandomSeed), found)))));
})
