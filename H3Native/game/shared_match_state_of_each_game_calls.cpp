// What all consoles of a match share about the game that is played (Slayer, Capture the Flag, Oddball and so on), about each player and
// about the points: how it is written into packets and read again.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/change_writer.h"
#include "game/forge.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_matches.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821D9B70, player_from_index);
H3_GAME_FUNCTION(822208B0, bits_write_axes);
H3_GAME_FUNCTION(82220C70, bits_read_axes);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82265BC8, vitality_traits_write);
H3_GAME_FUNCTION(82265C30, vitality_traits_read);
H3_GAME_FUNCTION(82266110, weapon_traits_write);
H3_GAME_FUNCTION(82266198, weapon_traits_read);
H3_GAME_FUNCTION(82266610, movement_traits_read);
H3_GAME_FUNCTION(82266780, appearance_traits_read);
H3_GAME_FUNCTION(822668A0, sensor_traits_read);
H3_GAME_FUNCTION(8229B0E0, points_shared_note_changes);
H3_GAME_FUNCTION(8229B340, points_shared_take);
H3_GAME_FUNCTION(8229F860, engine_get_shared_player_object);
H3_GAME_FUNCTION(822AFB18, vector3d_pack_19_bits);
H3_GAME_FUNCTION(822AFC18, vector3d_unpack_19_bits);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(823ADBD8, bitstream_write_point);
H3_GAME_FUNCTION(823ADDB0, bitstream_read_point);
H3_GAME_FUNCTION(823ADE48, place_is_same_when_packed);
H3_GAME_FUNCTION(8242ABE0, player_shared_find);
H3_GAME_FUNCTION(8243BA28, match_shared_common_get_fewest_bits);
H3_GAME_FUNCTION(8243BBE8, match_shared_common_write_state);
H3_GAME_FUNCTION(8243BE48, match_shared_common_read_state);
H3_GAME_FUNCTION(82446E88, change_writer_begin);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::game::change_writer::WriteValue;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kPlayerRolesExistName = 0x8204740C;
    constexpr uint32_t kEditedObjectIdsExistName = 0x82047420;
    constexpr uint32_t kTotalBudgetExistsName = 0x82047438;
    constexpr uint32_t kVariantObjectCountExistsName = 0x8204744C;
    constexpr uint32_t kGameTypeExistsName = 0x82047468;
    constexpr uint32_t kDefensiveTeamExistsName = 0x82047580;
    constexpr uint32_t kFlagSwapTimerName = 0x82047598;
    constexpr uint32_t kTouchReturnTimersName = 0x820475A8;
    constexpr uint32_t kFlagResetTimersName = 0x820475BC;
    constexpr uint32_t kFlagWeaponFlagsName = 0x820475D0;
    constexpr uint32_t kHelperFlagsExistName = 0x820475E4;
    constexpr uint32_t kBombResetTimersName = 0x820476B8;
    constexpr uint32_t kBombArmingTimersName = 0x820476CC;
    constexpr uint32_t kBombWeaponFlagsName = 0x820476E0;
    constexpr uint32_t kPlayerThatPlacedBombsName = 0x820476F4;
    constexpr uint32_t kSpawnTimersExistName = 0x820477D0;
    constexpr uint32_t kSpawnPositionsExistName = 0x820477E4;
    constexpr uint32_t kResetTimersExistName = 0x820477FC;
    constexpr uint32_t kOwnershipExistsName = 0x82047810;
    constexpr uint32_t kPlayersInHillExistsName = 0x820478E0;
    constexpr uint32_t kHillTimerExistsName = 0x820478F8;
    constexpr uint32_t kTerritoryExistsName = 0x820479D8;
    constexpr uint32_t kTerritoriesDefendingTeamExistsName = 0x820479EC;
    constexpr uint32_t kTerritoriesSuddenDeathTimeExistsName = 0x82047A10;
    constexpr uint32_t kTerritoriesGracePeriodTimeExistsName = 0x82047A38;
    constexpr uint32_t kJuggernautPlayerExistsName = 0x82047B28;
    constexpr uint32_t kJuggernautTimerExistsName = 0x82047B44;
    constexpr uint32_t kJuggernautVisitedZoneExistsName = 0x82047B5C;
    constexpr uint32_t kZombieBitvectorExistsName = 0x82047C44;
    constexpr uint32_t kFirstZombieBitvectorExistsName = 0x82047C5C;
    constexpr uint32_t kPlayersInSafeHavenBitvectorExistsName = 0x82047C7C;
    constexpr uint32_t kSafeHavenTimerExistsName = 0x82047CA4;
    constexpr uint32_t kZombieTeamBitvectorExistsName = 0x82047CBC;
    constexpr uint32_t kVipTeamVipExistsName = 0x82047D98;
    constexpr uint32_t kVipZoneDataExistsName = 0x82047DAC;
    constexpr uint32_t kVipDefendingTeamExistsName = 0x82047DC4;
    constexpr uint32_t kRespawnTimerExistsName = 0x82047EEC;
    constexpr uint32_t kShieldTraitsExistName = 0x82047F04;
    constexpr uint32_t kWeaponTraitsExistName = 0x82047F18;
    constexpr uint32_t kMovementTraitsExistName = 0x82047F2C;
    constexpr uint32_t kAppearanceTraitsExistName = 0x82047F44;
    constexpr uint32_t kSensorTraitsExistName = 0x82047F5C;
    constexpr uint32_t kWaypointActionExistsName = 0x82047F70;
    constexpr uint32_t kBlockingTeleporterExistsName = 0x82047F88;
    constexpr uint32_t kNetdebugExistsName = 0x82047FA4;
    constexpr uint32_t kLivesRemainingExistsName = 0x82047FB4;
    constexpr uint32_t kLastBetrayerExistsName = 0x82047FCC;
    constexpr uint32_t kVehicleEntranceBanExistsName = 0x82047FE4;
    constexpr uint32_t kActiveInGameExistsName = 0x82048000;
    constexpr uint32_t kSittingOutExistsName = 0x82048018;
    constexpr uint32_t kDesiredRespawnPlayerExistsName = 0x8204802C;
    constexpr uint32_t kPlayerControlAimingExistsName = 0x8204804C;
    constexpr uint32_t kPlayerUpdateExistsName = 0x82048238;
    constexpr uint32_t kTeamUpdateExistsName = 0x82048250;
    constexpr uint32_t kFinalizedExistsName = 0x82048264;

    // The points of the game that is played, or 0 if there is none
    uint32_t PointsOfTheGame(PPCContext& ctx)
    {
        const uint32_t engine = TlsSlot(ctx, tls::kGameEngineGlobals);
        return EngineOfMatch(ctx) != 0 ? engine + 0xFEA8 : 0;
    }

    // Writes the values that belong to one kind of game into a packet.
    struct ValueWriter
    {
        PPCContext& ctx;
        uint8_t* base;
        uint32_t stream, writer;

        // A number, with as many bits as it needs
        void Bits(uint32_t value, uint32_t bits) const { Call(ctx, base, bitstream_write_bits, stream, value, bits); }
        void Bit(bool isSet) const { Call(ctx, base, bitstream_write_bool, stream, isSet ? 1u : 0u); }
        // One value, if it has changed. (number: which one, name: the address of its name)
        template <class Write>
        void Value(uint32_t number, uint32_t name, const Write& write) const
        {
            WriteValue(ctx, base, writer, number, name, write);
        }
    };

    constexpr uint32_t kCommonValues = 6;  // so many values have all kinds of games; the ones that belong to one kind begin with number 6

    // The frame of all functions that write the changed values of one kind of game into a packet. They get
    //   r5 changes: which values have changed, one bit for each; r6 writtenAt: the ones that were written are added here; r8 state: the values;
    //   r10 stream: the packet; r1 + 84: how many bits the rest of the packet needs.
    //   stackBytes: what the original takes from the stack; ownValues: how many values the kind of game has; writeOwn(state, to): writes them
    template <class WriteOwn>
    uint32_t WriteGameValues(PPCContext& ctx, uint8_t* base, uint32_t stackBytes, uint32_t ownValues, const WriteOwn& writeOwn)
    {
        const uint32_t bitsToKeep = Load32(ctx.r1.u32 + 84), changes = ctx.r5.u32, writtenAt = ctx.r6.u32, state = ctx.r8.u32,
                       stream = ctx.r10.u32;
        GuestFrame frame(ctx, base, stackBytes);
        // First the values that all kinds of games have. They must leave room for one bit for each of the values below
        constexpr uint32_t kCommonChanges = (1 << kCommonValues) - 1;
        if (!True(Call(ctx, base, match_shared_common_write_state, changes & kCommonChanges, writtenAt, state, stream, bitsToKeep + ownValues)))
            return 0;
        const uint32_t writer = frame.Address(0);  // {.., +20 what was written, one bit for each value}
        const uint32_t ownChanges = changes & ((1u << ownValues) - 1) << kCommonValues;
        Store32(writer, 0);
        if (!True(Call(ctx, base, change_writer_begin, writer, stream, bitsToKeep, kCommonValues, ownValues, ownChanges)))
            return 0;
        writeOwn(state, ValueWriter{ctx, base, stream, writer});
        Store32(writtenAt, Load32(writer + 20) | Load32(writtenAt));
        return 1;
    }
}

// Gives the name of the values that all consoles share about the Forge.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82426E78, forge_shared_get_name, {
    constexpr uint32_t kTextSandboxEngineGlobals = 0x820473C4;
    return kTextSandboxEngineGlobals;
})

// Gives the size of the values that all consoles share about the Forge, in bytes.
H3_REPLACE_INT(82426E88, forge_shared_get_size, {
    return 136;
})

// Gives the number 11. Several kinds of shared things use it for how many values they have.
H3_REPLACE_INT(82426E90, number_get_11, {
    return 11;
})

// Gives a number with one bit for each of the values that all consoles share about the Forge.
H3_REPLACE_INT(82426E98, forge_shared_get_all_changes, {
    return 2047;
})

// Tells how many bits the smallest of the changed values about the Forge takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82426EA0, forge_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    // The common values have a function of their own; one bit more for each of the five values below, whether it is there or not
    const uint32_t commonBits = Call(ctx, base, match_shared_common_get_fewest_bits, changesAt);
    const uint32_t mostBits = commonBits + 5;
    uint32_t fewest = mostBits;
    // Each value has its own size
    if ((changes & 0x40) != 0 && int32_t(mostBits) >= 27)
        fewest = 27;
    if ((changes & 0x80) != 0 && int32_t(fewest) >= 171)
        fewest = 171;
    if ((changes & 0x100) != 0 && int32_t(fewest) >= 27)
        fewest = 27;
    if ((changes & 0x200) != 0 && int32_t(fewest) >= 43)
        fewest = 43;
    if ((changes & 0x400) == 0)
        return fewest;
    if (int32_t(fewest) < 43)
        return fewest;
    return 43;
})

// Writes the changed values about the Forge into a packet, each with a bit in front of it that says whether it is there.
//   In:  r5, r6, r8, r10 and r1 + 84: see WriteGameValues. The values: {.., +52 (2 bytes) the budget, +54 (2 bytes) one bit for
//        each player who edits, +56 for each player: the object that the player holds, or -1, .., +128 how many objects there are, +132 the
//        kind of game}
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(82426FD0, forge_shared_write_state, {
    return WriteGameValues(ctx, base, 112, 5, [&](uint32_t state, const ValueWriter& to) {
        constexpr uint32_t kPlayers = 16;
        to.Value(6, kPlayerRolesExistName, [&] { to.Bits(Load16(state + 54), 16); });
        to.Value(7, kEditedObjectIdsExistName, [&] {
            // A bit in front says whether the player holds something
            for (uint32_t held = state + 56; held < state + 56 + kPlayers * 4; held += 4)
            {
                const bool isHolding = Load32(held) != kNone;
                to.Bit(isHolding);
                if (isHolding)
                    to.Bits(Load32(held), 10);
            }
        });
        to.Value(8, kTotalBudgetExistsName, [&] { to.Bits(SignedShort(state + 52), 16); });
        to.Value(9, kVariantObjectCountExistsName, [&] { to.Bits(Load32(state + 128), 32); });
        to.Value(10, kGameTypeExistsName, [&] { to.Bits(Load32(state + 132), 32); });
    });
})

// Reads the changed values about the Forge from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
H3_REPLACE_INT(824271C8, forge_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    constexpr uint32_t kPlayers = 16;
    GuestFrame frame(ctx, base, 80);
    const auto IsThere = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    // First the values that all kinds of games have
    const uint32_t common = frame.Address(0);
    Store32(common, 0);
    const bool isGood = True(Call(ctx, base, match_shared_common_read_state, common, state, stream));
    uint32_t changes = Load32(common);
    if (isGood)
    {
        // The value "player-roles": one bit for each player: does this player edit, or play?
        if (IsThere())
        {
            Store16(state + 54, Read(kPlayers));
            changes |= ShiftBit(6);
        }
        // "edited-object-ids": which thing each player holds, with a bit in front: does this one hold something?
        if (IsThere())
        {
            for (uint32_t player = 0; player < kPlayers; ++player)
                Store32(state + 56 + player * 4, IsThere() ? Read(10) : kNone);
            changes |= ShiftBit(7);
        }
        // "total-budget": how much may still be spent
        if (IsThere())
        {
            Store16(state + 52, Read(16));
            changes |= ShiftBit(8);
        }
        // "variant-object-count": how many things there are
        if (IsThere())
        {
            Store32(state + 128, Read(32));
            changes |= ShiftBit(9);
        }
        // "game-type"
        if (IsThere())
        {
            Store32(state + 132, Read(32));
            changes |= ShiftBit(10);
        }
    }
    Store32(changesAt, changes);
    return isGood && changes != 0;
})

// Gives the name of the values that all consoles share about Slayer.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82427350, slayer_shared_get_name, {
    constexpr uint32_t kTextSlayerEngineGlobals = 0x8204747C;
    return kTextSlayerEngineGlobals;
})

// Gives the size of the values that all consoles share about Slayer, in bytes.
H3_REPLACE_INT(82427360, slayer_shared_get_size, {
    return 44;
})

// Gives a number with one bit for each of the values that all consoles share about Slayer.
H3_REPLACE_INT(82427368, slayer_shared_get_all_changes, {
    return 63;
})

// Tells how many bits the smallest of the changed values about Slayer takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82427370, slayer_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    return Call(ctx, base, match_shared_common_get_fewest_bits, changesAt);
})

// Writes the changed values about Slayer into a packet: only the ones that all kinds of games have.
//   In:  r5 changes: which values have changed, one bit for each
//        r6 writtenAt: the ones that were written are added here
//        r8 state: the values
//        r10 stream: the packet
//        r1 + 84 bitsToKeep: how many bits the rest of the packet needs
H3_REPLACE_INT(82427400, slayer_shared_write_state, {
    const uint32_t bitsToKeep = Load32(ctx.r1.u32 + 84);
    const uint32_t changes = ctx.r5.u32, writtenAt = ctx.r6.u32, state = ctx.r8.u32, stream = ctx.r10.u32;
    return Call(ctx, base, match_shared_common_write_state, changes, writtenAt, state, stream, bitsToKeep);
})

// Reads the changed values about Slayer from a packet: only the ones that all kinds of games have.
//   In:  r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//   Out: r3 = 1 if it is good and at least one value was there
H3_REPLACE_INT(82427418, slayer_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(frame.Address(0), 0);
    const uint32_t isCommonGood = Call(ctx, base, match_shared_common_read_state, frame.Address(0), state, stream);
    // Good only if something was in it
    const uint32_t changes = Load32(frame.Address(0));
    const uint32_t isGood = !True(isCommonGood) || changes == 0 ? 0u : 1u;
    Store32(changesAt, changes);
    return isGood;
})

// Gives the name of the values that all consoles share about Capture the Flag.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82427480, flag_game_shared_get_name, {
    constexpr uint32_t kTextCtfEngineGlobals = 0x82047540;
    return kTextCtfEngineGlobals;
})

// Gives the size of the values that all consoles share about Capture the Flag, in bytes.
H3_REPLACE_INT(82427490, flag_game_shared_get_size, {
    return 176;
})

// Gives a number with one bit for each of the values that all consoles share about Capture the Flag.
H3_REPLACE_INT(82427498, flag_game_shared_get_all_changes, {
    return 127;
})

// Tells how many bits the smallest of the changed values about Capture the Flag takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(824274A0, flag_game_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    // The common values have a function of their own; one bit more for each of the six values below, whether it is there or not
    const uint32_t commonBits = Call(ctx, base, match_shared_common_get_fewest_bits, changesAt);
    const uint32_t mostBits = commonBits + 6;
    uint32_t fewest = mostBits;
    // Each value has its own size
    if ((changes & 0x40) != 0 && int32_t(mostBits) >= 16)
        fewest = 16;
    if ((changes & 0x80) != 0 && int32_t(fewest) >= 28)
        fewest = 28;
    if ((changes & 0x100) != 0 && int32_t(fewest) >= 156)
        fewest = 156;
    if ((changes & 0x200) != 0 && int32_t(fewest) >= 84)
        fewest = 84;
    if ((changes & 0x400) != 0 && int32_t(fewest) >= 30)
        fewest = 30;
    if ((changes & 0x800) == 0)
        return fewest;
    if (int32_t(fewest) < 15)
        return fewest;
    return 15;
})

// Writes the changed values about Capture the Flag into a packet, each with a bit in front of it that says whether it is there.
//   In:  r5, r6, r8, r10 and r1 + 84: see WriteGameValues. The values: {.., +44 the team that defends, +48 when the sides
//        change, then for each of nine teams (the last one stands for nobody): +52 for how long one must touch the flag, +88 (2 bytes) when it
//        goes home, +124 (byte) bits; +172 (2 bytes) helpers}
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(824275E8, flag_game_shared_write_state, {
    return WriteGameValues(ctx, base, 112, 6, [&](uint32_t state, const ValueWriter& to) {
        constexpr uint32_t kTeams = 9;
        // Which team defends now, and when the sides change
        to.Value(6, kDefensiveTeamExistsName, [&] { to.Bits(Load32(state + 44) + 1, 4); });
        to.Value(7, kFlagSwapTimerName, [&] { to.Bits(Load32(state + 48), 16); });
        // For each team one bit says whether there is a number at all
        to.Value(8, kTouchReturnTimersName, [&] {
            for (uint32_t at = state + 52; at < state + 52 + kTeams * 4; at += 4)
            {
                to.Bit(Load32(at) != kNone);
                if (const uint32_t time = Load32(at); time != kNone)
                    to.Bits(time, 16);
            }
        });
        to.Value(9, kFlagResetTimersName, [&] {
            for (uint32_t at = state + 88; at < state + 88 + kTeams * 2; at += 2)
            {
                to.Bit(Short(at) != -1);
                if (const uint32_t time = SignedShort(at); time != kNone)
                    to.Bits(time, 8);
            }
        });
        // Two bits about the flag of each team, but only if they aren't both 0
        to.Value(10, kFlagWeaponFlagsName, [&] {
            for (uint32_t at = state + 124; at < state + 124 + kTeams; ++at)
            {
                to.Bit(Load8(at) != 0);
                if (const uint32_t bits = Load8(at); bits != 0)
                    to.Bits(bits, 2);
            }
        });
        // Which flags have a helper
        to.Value(11, kHelperFlagsExistName, [&] { to.Bits(Load16(state + 172), 3); });
    });
})

// Reads the changed values about Capture the Flag from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
H3_REPLACE_INT(82427888, flag_game_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kTeams = 8, kFlags = 9;  // one flag for each team, and one that belongs to nobody
    // Bits: what has changed. The lower ones are the values that all kinds of games have
    enum : uint32_t { kDefenders = 0x40, kSwapTime = 0x80, kTouchTimes = 0x100, kResetTimes = 0x200, kWeaponFlags = 0x400, kHelperFlags = 0x800 };
    const uint32_t commonChanges = frame.Address(0);
    Store32(commonChanges, 0);
    bool isGood = True(Call(ctx, base, match_shared_common_read_state, commonChanges, state, stream));
    uint32_t changes = 0;
    // Each number is read with as many bits as it was written with
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    const auto HasNext = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto Has = [&](uint32_t value) {
        const bool has = HasNext();
        changes |= has ? value : 0;
        return has;
    };
    // "defensive-team": the team that defends. It is sent with 1 added, so that -1 (nobody) becomes 0
    if (Has(kDefenders))
    {
        const uint32_t team = Read(4) - 1;
        Store32(state + 44, team);
        isGood = isGood && (team == kNone || team < kTeams);
    }
    // "flag-swap-timer": how long until the teams change sides
    if (Has(kSwapTime))
    {
        const uint32_t time = Read(16);
        Store32(state + 48, time);
        isGood = isGood && int32_t(time) >= 0;
    }
    // "touch-return-timers": how long somebody of its team has stood at each flag; "flag-reset-timers": when a lost flag goes home. -1 when no
    // time runs
    if (Has(kTouchTimes))
        for (uint32_t i = 0; i < kFlags; ++i)
            Store32(state + 52 + i * 4, HasNext() ? Read(16) : kNone);
    if (Has(kResetTimes))
        for (uint32_t i = 0; i < kFlags; ++i)
            Store16(state + 88 + i * 2, HasNext() ? Read(8) : kNone);
    // "flag-weapon-flags": two switches for each flag
    if (Has(kWeaponFlags))
        for (uint32_t i = 0; i < kFlags; ++i)
            Store8(state + 124 + i, HasNext() ? Read(2) : 0);
    // "helper-flags"
    if (Has(kHelperFlags))
        Store16(state + 172, Read(3));
    changes |= Load32(commonChanges);
    Store32(changesAt, changes);
    return isGood && changes != 0 ? 1 : 0;
})

// Gives the name of the values that all consoles share about Assault.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82427AF0, assault_shared_get_name, {
    constexpr uint32_t kTextAssaultEngineGlobals = 0x82047670;
    return kTextAssaultEngineGlobals;
})

// Tells how many bits the smallest of the changed values about Assault takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82427B88, assault_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    // The common values have a function of their own; then one bit for each further value, whether it is there or not
    const uint32_t commonBits = Call(ctx, base, match_shared_common_get_fewest_bits, changesAt);
    const uint32_t mostBits = commonBits + 10;
    uint32_t fewest = mostBits;
    // Each value has its own size
    if ((changes & 0x40) != 0 && int32_t(mostBits) >= 20)
        fewest = 20;
    if ((changes & 0x2000) != 0 && int32_t(fewest) >= 88)
        fewest = 88;
    if ((changes & 0x1000) != 0 && int32_t(fewest) >= 106)
        fewest = 106;
    if ((changes & 0x4000) != 0 && int32_t(fewest) >= 43)
        fewest = 43;
    if ((changes & 0x8000) != 0 && int32_t(fewest) >= 61)
        fewest = 61;
    if ((changes & 0x800) == 0)
        return fewest;
    if (int32_t(fewest) < 15)
        return fewest;
    return 15;
})

// Writes the changed values about Assault into a packet, each with a bit in front of it that says whether it is there.
//   In:  r5, r6, r8, r10 and r1 + 84: see WriteGameValues. The values: {.., +44 the team that defends, then for each of nine
//        bombs (one for each team, and one that belongs to nobody): +48 (2 bytes) when a lost one goes home, +66 (2 bytes) how far it is
//        armed, +84 (byte) bits, +96 the player who has put it down; +132 (2 bytes) helpers}
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(82427C48, assault_shared_write_state, {
    return WriteGameValues(ctx, base, 112, 10, [&](uint32_t state, const ValueWriter& to) {
        constexpr uint32_t kBombs = 9;
        // A time for each bomb. A bit in front says whether one runs (-1: none does)
        const auto WriteTimes = [&](uint32_t times, uint32_t bits) {
            for (uint32_t i = 0; i < kBombs; ++i)
            {
                const uint32_t time = SignedShort(times + i * 2);
                to.Bit(time != kNone);
                if (time != kNone)
                    to.Bits(time, bits);
            }
        };
        // Numbers of teams and players are sent with 1 added, so that -1 (nobody) becomes 0
        to.Value(6, kDefensiveTeamExistsName, [&] { to.Bits(Load32(state + 44) + 1, 4); });
        to.Value(13, kBombResetTimersName, [&] { WriteTimes(state + 48, 8); });
        to.Value(12, kBombArmingTimersName, [&] { WriteTimes(state + 66, 10); });
        to.Value(14, kBombWeaponFlagsName, [&] {
            for (uint32_t i = 0; i < kBombs; ++i)
            {
                const uint32_t bits = Load8(state + 84 + i);
                to.Bit(bits != 0);
                if (bits != 0)
                    to.Bits(bits, 3);
            }
        });
        to.Value(15, kPlayerThatPlacedBombsName, [&] {
            for (uint32_t i = 0; i < kBombs; ++i)
                to.Bits(Load32(state + 96 + i * 4) + 1, 5);
        });
        to.Value(11, kHelperFlagsExistName, [&] { to.Bits(Load16(state + 132), 3); });
    });
})

// Reads the changed values about Assault from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
H3_REPLACE_INT(82427F08, assault_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kTeams = 8, kBombs = 9;  // one bomb for each team, and one that belongs to nobody
    // Bits: what has changed. The lower ones are the values that all kinds of games have
    enum : uint32_t { kDefenders = 0x40, kHelperFlags = 0x800, kArmingTimes = 0x1000, kResetTimes = 0x2000, kWeaponFlags = 0x4000,
        kWhoPlaced = 0x8000 };
    const uint32_t commonChanges = frame.Address(0);
    Store32(commonChanges, 0);
    bool isGood = True(Call(ctx, base, match_shared_common_read_state, commonChanges, state, stream));
    uint32_t changes = 0;
    // Each number is read with as many bits as it was written with
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    const auto HasNext = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto Has = [&](uint32_t value) {
        const bool has = HasNext();
        changes |= has ? value : 0;
        return has;
    };
    // "defensive-team": the team that defends. It is sent with 1 added, so that -1 (nobody) becomes 0
    if (Has(kDefenders))
    {
        const uint32_t team = Read(4) - 1;
        Store32(state + 44, team);
        isGood = isGood && (team == kNone || team < kTeams);
    }
    // "bomb-reset-timers": when each bomb goes home; "bomb-arming-timers": for how long it has been armed already. -1 when no time runs
    const auto ReadTimes = [&](uint32_t at, uint32_t bits) {
        for (uint32_t i = 0; i < kBombs; ++i)
            Store16(at + i * 2, HasNext() ? Read(bits) : kNone);
    };
    if (Has(kResetTimes))
        ReadTimes(state + 48, 8);
    if (Has(kArmingTimes))
        ReadTimes(state + 66, 10);
    // "bomb-weapon-flags": three switches for each bomb
    if (Has(kWeaponFlags))
        for (uint32_t i = 0; i < kBombs; ++i)
            Store8(state + 84 + i, HasNext() ? Read(3) : 0);
    // "player-that-placed-bombs", again with 1 added
    if (Has(kWhoPlaced))
        for (uint32_t i = 0; i < kBombs; ++i)
            Store32(state + 96 + i * 4, Read(5) - 1);
    // "helper-flags"
    if (Has(kHelperFlags))
        Store16(state + 132, Read(3));
    changes |= Load32(commonChanges);
    Store32(changesAt, changes);
    return isGood && changes != 0 ? 1 : 0;
})

// Gives the name of the values that all consoles share about Oddball.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82428168, oddball_shared_get_name, {
    constexpr uint32_t kTextOddballEngineGlobals = 0x82047788;
    return kTextOddballEngineGlobals;
})

// Gives the size of the values that all consoles share about Oddball, in bytes.
H3_REPLACE_INT(82428178, oddball_shared_get_size, {
    return 152;
})

// Tells how many bits the smallest of the changed values about Oddball takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82428180, oddball_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    // The common values have a function of their own; one bit more for each of the four values below, whether it is there or not
    const uint32_t commonBits = Call(ctx, base, match_shared_common_get_fewest_bits, changesAt);
    const uint32_t mostBits = commonBits + 4;
    uint32_t fewest = mostBits;
    // Each value has its own size
    if ((changes & 0x40) != 0 && int32_t(mostBits) >= 50)
        fewest = 50;
    if ((changes & 0x80) != 0 && int32_t(fewest) >= 255)
        fewest = 255;
    if ((changes & 0x100) != 0 && int32_t(fewest) >= 50)
        fewest = 50;
    if ((changes & 0x200) == 0)
        return fewest;
    if (int32_t(fewest) < 70)
        return fewest;
    return 70;
})

// Writes the changed values about Oddball into a packet, each with a bit in front of it that says whether it is there.
//   In:  r5, r6, r8, r10 and r1 + 84: see WriteGameValues. The values: {.., then for each of five balls: +44 when it appears,
//        +64 where, 12 bytes, +124 (2 bytes) when a lost one goes back, +134 (2 bytes) the player who holds it, +144 (byte) for how long}
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(82428298, oddball_shared_write_state, {
    ppc::FlushModeOff flushModeOff(ctx);
    return WriteGameValues(ctx, base, 112, 4, [&](uint32_t state, const ValueWriter& to) {
        constexpr uint32_t kBalls = 5;
        constexpr uint32_t kNearlyZero = 0x8202490C;  // 0.0001
        // For each ball one bit says whether there is a time at all
        to.Value(6, kSpawnTimersExistName, [&] {
            for (uint32_t at = state + 44; at < state + 44 + kBalls * 4; at += 4)
            {
                to.Bit(Load32(at) != 0);
                if (const uint32_t time = Load32(at); time != 0)
                    to.Bits(time, 12);
            }
        });
        // The original has it the wrong way round: only a place at the zero point is written, and that is the one that means none
        to.Value(7, kSpawnPositionsExistName, [&] {
            const auto IsNearZero = [](uint32_t numberAt) { return std::fabs(Real(numberAt)) < Real(kNearlyZero); };
            for (uint32_t place = state + 64; place < state + 64 + kBalls * 12; place += 12)
            {
                const bool isZero = IsNearZero(place) && IsNearZero(place + 4) && IsNearZero(place + 8);
                to.Bit(isZero);
                if (isZero)
                    Call(ctx, base, bitstream_write_point, to.stream, place, 16u, 0u, 0u);
            }
        });
        to.Value(8, kResetTimersExistName, [&] {
            for (uint32_t at = state + 124; at < state + 124 + kBalls * 2; at += 2)
            {
                to.Bit(Short(at) != 0);
                if (const uint32_t time = SignedShort(at); time != 0)
                    to.Bits(time, 12);
            }
        });
        // The player is sent with 1 added, so that -1 (nobody) becomes 0
        to.Value(9, kOwnershipExistsName, [&] {
            for (uint32_t i = 0; i < kBalls; ++i)
            {
                to.Bits(SignedShort(state + 134 + i * 2) + 1, 5);
                to.Bits(Signed8(Load8(state + 144 + i)), 7);
            }
        });
    });
})

// Reads the changed values about Oddball from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
H3_REPLACE_INT(82428530, oddball_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kBalls = 5;
    // Bits: what has changed. The lower ones are the values that all kinds of games have
    enum : uint32_t { kSpawnTimes = 0x40, kSpawnPlaces = 0x80, kResetTimes = 0x100, kOwners = 0x200 };
    const uint32_t commonChanges = frame.Address(0);
    Store32(commonChanges, 0);
    const bool isGood = True(Call(ctx, base, match_shared_common_read_state, commonChanges, state, stream));
    uint32_t changes = 0;
    // Each number is read with as many bits as it was written with
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    const auto HasNext = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto Has = [&](uint32_t value) {
        const bool has = HasNext();
        changes |= has ? value : 0;
        return has;
    };
    // "spawn-timers": how long until each ball comes back
    if (Has(kSpawnTimes))
        for (uint32_t i = 0; i < kBalls; ++i)
            Store32(state + 44 + i * 4, HasNext() ? Read(12) : 0);
    // "spawn-positions": where each ball appears; without a place it is the zero point
    if (Has(kSpawnPlaces))
        for (uint32_t i = 0; i < kBalls; ++i)
        {
            const uint32_t place = state + 64 + i * 12;
            if (HasNext())
                Call(ctx, base, bitstream_read_point, stream, place, 16u, 0u);
            else
                Copy(place, kZeroVector, 12);
        }
    // "reset-timers": when a lost ball goes back
    if (Has(kResetTimes))
        for (uint32_t i = 0; i < kBalls; ++i)
            Store16(state + 124 + i * 2, HasNext() ? Read(12) : 0);
    // "ownership": who holds each ball, sent with 1 added, and for how long
    if (Has(kOwners))
        for (uint32_t i = 0; i < kBalls; ++i)
        {
            Store16(state + 134 + i * 2, Read(5) - 1);
            Store8(state + 144 + i, Read(7));
        }
    changes |= Load32(commonChanges);
    Store32(changesAt, changes);
    return isGood && changes != 0 ? 1 : 0;
})

// Tells whether the places where the balls appear are near enough to each other in two states. They are set to 0 afterwards, so that the
// rest can be compared byte by byte.
//   In:  r4 one: the first state {.., +64 the places of five balls, 12 bytes each}
//        r5 other: the second one
//   Out: r3 = 1 if they are
// (name unconfirmed)
H3_REPLACE_INT(82428740, oddball_shared_compare_states, {
    const uint32_t one = ctx.r4.u32, other = ctx.r5.u32;
    constexpr uint32_t kBalls = 5, kPlaces = 64;
    GuestFrame frame(ctx, base, 48);
    bool isSame = true;
    for (uint32_t ball = 0; ball < kBalls; ++ball)
    {
        const uint32_t place = one + kPlaces + ball * 12, otherPlace = other + kPlaces + ball * 12;
        isSame = isSame && True(Call(ctx, base, place_is_same_when_packed, place, otherPlace, 0u, 0u));
        Copy(place, kZeroVector, 12);
        Copy(otherPlace, kZeroVector, 12);
    }
    return isSame ? 1 : 0;
})

// Gives the name of the values that all consoles share about King of the Hill.
//   Out: r3 = the address of the text
H3_REPLACE_INT(824287F0, king_shared_get_name, {
    constexpr uint32_t kTextKingEngineGlobals = 0x820478A0;
    return kTextKingEngineGlobals;
})

// Gives a number with one bit for each of the values that all consoles share about King of the Hill.
H3_REPLACE_INT(82428800, king_shared_get_all_changes, {
    return 255;
})

// Tells how many bits the smallest of the changed values about King of the Hill takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82428808, king_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    const uint32_t commonBits = Call(ctx, base, match_shared_common_get_fewest_bits, changesAt);
    const uint32_t mostBits = commonBits + 2;
    const uint32_t answer = (changes & 0x40) != 0 && int32_t(mostBits) >= 24 ? 24 : mostBits;
    // Each value has its own size
    if ((changes & 0x80) == 0)
        return answer;
    if (int32_t(answer) < 24)
        return answer;
    return 24;
})

// Writes the changed values about King of the Hill into a packet, each with a bit in front of it that says whether it is there.
//   In:  r5, r6, r8, r10 and r1 + 84: see WriteGameValues. The values: {.., +44 (2 bytes) until the hill moves, +46 (2 bytes) one
//        bit for each player on the hill}
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(824288F0, king_shared_write_state, {
    return WriteGameValues(ctx, base, 112, 2, [&](uint32_t state, const ValueWriter& to) {
        to.Value(6, kPlayersInHillExistsName, [&] { to.Bits(Load16(state + 46), 16); });
        to.Value(7, kHillTimerExistsName, [&] { to.Bits(SignedShort(state + 44), 16); });
    });
})

// Reads the changed values about King of the Hill from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r5 changesAt: gets which values were in the packet, one bit for each
//        r7 state: filled in here {.., +44 (2 bytes) until the hill moves, +46 (2 bytes) one bit for each player on the hill}
//        r8 stream: the packet
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
H3_REPLACE_INT(82428A00, king_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    constexpr uint32_t kPlayersInHill = 1 << 6, kHillTimer = 1 << 7;
    GuestFrame frame(ctx, base, 64);
    // First the values that all kinds of games have
    const uint32_t commonAt = frame.Address(0);
    Store32(commonAt, 0);
    const bool isCommonGood = True(Call(ctx, base, match_shared_common_read_state, commonAt, state, stream));
    // "players-in-hill"
    uint32_t changes = 0;
    if (True(Call(ctx, base, bitstream_read_bool, stream)))
    {
        Store16(state + 46, Call(ctx, base, bitstream_read_bits, stream, 16u));
        changes = kPlayersInHill;
    }
    changes |= Load32(commonAt);
    // "hill-timer"
    if (True(Call(ctx, base, bitstream_read_bool, stream)))
    {
        Store16(state + 44, Call(ctx, base, bitstream_read_bits, stream, 16u));
        changes |= kHillTimer;
    }
    Store32(changesAt, changes);
    return isCommonGood && changes != 0 ? 1 : 0;
})

// Gives the number 5. Several lists of functions use it.
H3_REPLACE_INT(82428AD0, number_get_5, {
    return 5;
})

// Gives the name of the values that all consoles share about Territories.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82428AD8, territories_shared_get_name, {
    constexpr uint32_t kTextTerritoriesEngineGlobals = 0x82047988;
    return kTextTerritoriesEngineGlobals;
})

// Gives the size of the values that all consoles share about Territories, in bytes.
H3_REPLACE_INT(82428AE8, territories_shared_get_size, {
    return 160;
})

// Gives a number with one bit for each of the values that all consoles share about Territories.
H3_REPLACE_INT(82428AF0, territories_shared_get_all_changes, {
    return 0x1FFFF;
})

// Tells how many bits the smallest of the changed values about Territories takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82428B00, territories_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    // The common values have a function of their own; one bit more for each of the eleven values below, whether it is there or not
    const uint32_t commonBits = Call(ctx, base, match_shared_common_get_fewest_bits, changesAt);
    uint32_t fewest = commonBits + 11;
    // Each of the eight territories
    for (uint32_t territory = 0; territory < 8; ++territory)
    {
        if ((ShiftBit(territory + 6) & changes) != 0 && int32_t(fewest) >= 79)
            fewest = 79;
    }
    if ((changes & 0x4000) != 0 && int32_t(fewest) >= 21)
        fewest = 21;
    if ((changes & 0x8000) != 0 && int32_t(fewest) >= 41)
        fewest = 41;
    if ((changes & 0x10000) == 0)
        return fewest;
    if (int32_t(fewest) < 33)
        return fewest;
    return 33;
})

// Writes the changed values about Territories into a packet, each with a bit in front of it that says whether it is there.
//   In:  r5, r6, r8, r10 and r1 + 84: see WriteGameValues. The values: {.., then for each of the 8 territories: +44 the team
//        that owns it, +76 how far each of the 8 teams is, a byte each, +140 a byte; +148 the team that defends, +152 and +156 two times, or
//        -1}
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(82428C30, territories_shared_write_state, {
    return WriteGameValues(ctx, base, 128, 11, [&](uint32_t state, const ValueWriter& to) {
        constexpr uint32_t kTerritories = 8, kTeams = 8;
        for (uint32_t territory = 0; territory < kTerritories; ++territory)
            to.Value(kCommonValues + territory, kTerritoryExistsName, [&] {
                to.Bits(Load32(state + 44 + territory * 4), 4);
                for (uint32_t team = 0; team < kTeams; ++team)
                    to.Bits(Load8(state + 76 + territory * kTeams + team), 7);
                to.Bits(Signed8(Load8(state + 140 + territory)), 2);
            });
        to.Value(14, kTerritoriesDefendingTeamExistsName, [&] { to.Bits(Load32(state + 148) & 0xF, 4); });
        // The times are sent with 1 added, so that -1 (none) becomes 0
        to.Value(15, kTerritoriesSuddenDeathTimeExistsName, [&] { to.Bits(Load32(state + 152) + 1, 24); });
        to.Value(16, kTerritoriesGracePeriodTimeExistsName, [&] { to.Bits(Load32(state + 156) + 1, 16); });
    });
})

// Reads the changed values about Territories from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
H3_REPLACE_INT(82428E18, territories_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    constexpr uint32_t kTerritories = 8, kTeams = 8;
    GuestFrame frame(ctx, base, 96);
    const auto IsThere = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    // First the values that all kinds of games have
    const uint32_t common = frame.Address(0);
    Store32(common, 0);
    bool isGood = True(Call(ctx, base, match_shared_common_read_state, common, state, stream));
    uint32_t changes = Load32(common);
    for (uint32_t i = 0; i < kTerritories; ++i)
    {
        if (!IsThere())
            continue;
        // Which team owns it (8 = nobody), how far each team has come with taking it, and what happens there now
        const uint32_t owner = Read(4);
        Store32(state + 44 + i * 4, owner);
        if (owner > kTeams)
            isGood = false;
        for (uint32_t team = 0; team < kTeams; ++team)
            Store8(state + 76 + i * 8 + team, Read(7));
        Store8(state + 140 + i, Read(2));
        changes |= ShiftBit(6 + i);
    }
    if (IsThere())
    {
        // The team that defends: 4 bits with a sign, so that 15 is -1 (nobody)
        const uint32_t bits = Read(4), team = (bits & 8) != 0 ? bits | ~0xFu : bits;
        Store32(state + 148, team);
        if (int32_t(team) < -1 || int32_t(team) >= int32_t(kTeams))
            isGood = false;
        changes |= ShiftBit(14);
    }
    // Two times, each sent with 1 added so that -1 (none) becomes 0: for the sudden death, and what is added at the end
    if (IsThere())
    {
        Store32(state + 152, Read(24) - 1);
        changes |= ShiftBit(15);
    }
    if (IsThere())
    {
        Store32(state + 156, Read(16) - 1);
        changes |= ShiftBit(16);
    }
    Store32(changesAt, changes);
    return isGood && changes != 0;
})

// Gives the name of the values that all consoles share about Juggernaut.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82428FC0, juggernaut_shared_get_name, {
    constexpr uint32_t kTextJuggernautEngineGlobals = 0x82047AD8;
    return kTextJuggernautEngineGlobals;
})

// Gives a number with one bit for each of the values that all consoles share about Juggernaut.
H3_REPLACE_INT(82428FD0, juggernaut_shared_get_all_changes, {
    return 511;
})

// Tells how many bits the smallest of the changed values about Juggernaut takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82428FD8, juggernaut_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    // The common values have a function of their own; one bit more for each of the three values below, whether it is there or not
    const uint32_t commonBits = Call(ctx, base, match_shared_common_get_fewest_bits, changesAt);
    const uint32_t mostBits = commonBits + 3;
    uint32_t fewest = mostBits;
    // Each value has its own size
    if ((changes & 0x40) != 0 && int32_t(mostBits) >= 14)
        fewest = 14;
    if ((changes & 0x80) != 0 && int32_t(fewest) >= 13)
        fewest = 13;
    if ((changes & 0x100) == 0)
        return fewest;
    if (int32_t(fewest) < 10)
        return fewest;
    return 10;
})

// Writes the changed values about Juggernaut into a packet, each with a bit in front of it that says whether it is there.
//   In:  r5, r6, r8, r10 and r1 + 84: see WriteGameValues. The values: {.., +44 (2 bytes) the player who is the juggernaut, or -1,
//        +46 (byte) a time, +47 (byte) 1 = the juggernaut was in the zone}
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(824290D8, juggernaut_shared_write_state, {
    return WriteGameValues(ctx, base, 112, 3, [&](uint32_t state, const ValueWriter& to) {
        to.Value(6, kJuggernautPlayerExistsName, [&] { to.Bits(SignedShort(state + 44) + 1, 5); });
        to.Value(7, kJuggernautTimerExistsName, [&] { to.Bits(Load8(state + 46), 4); });
        to.Value(8, kJuggernautVisitedZoneExistsName, [&] {
            Call(ctx, base, bitstream_write_bool, to.stream, uint32_t(Load8(state + 47)));
        });
    });
})

// Reads the changed values about Juggernaut from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
H3_REPLACE_INT(82429220, juggernaut_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    constexpr uint32_t kPlayerIsThere = 1 << 6, kTimeIsThere = 1 << 7, kVisitIsThere = 1 << 8;  // bits of the changes
    constexpr int32_t kMostPlayers = 16;
    constexpr uint32_t kLongestTime = 10;
    GuestFrame frame(ctx, base, 64);
    const auto IsThere = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    // First the values that all kinds of games have
    const uint32_t commonChanges = frame.Address(0);
    Store32(commonChanges, 0);
    bool isGood = True(Call(ctx, base, match_shared_common_read_state, commonChanges, state, stream));
    uint32_t changes = 0;
    // Who is the juggernaut? ("juggernaut-player") Sent with 1 added, so that -1 (nobody) becomes 0
    if (IsThere())
    {
        const int32_t player = int16_t(Call(ctx, base, bitstream_read_bits, stream, 5u) - 1);
        Store16(state + 44, uint32_t(player));
        isGood = isGood && player >= -1 && player < kMostPlayers;
        changes |= kPlayerIsThere;
    }
    // A time ("juggernaut-timer")
    if (IsThere())
    {
        const uint32_t time = Call(ctx, base, bitstream_read_bits, stream, 4u) & 0xFF;
        Store8(state + 46, time);
        isGood = isGood && time <= kLongestTime;
        changes |= kTimeIsThere;
    }
    // Has the juggernaut been in the zone? ("juggernaut-visited-zone")
    if (IsThere())
    {
        Store8(state + 47, Call(ctx, base, bitstream_read_bool, stream));
        changes |= kVisitIsThere;
    }
    changes |= Load32(commonChanges);
    Store32(changesAt, changes);
    return isGood && changes != 0 ? 1 : 0;
})

// Gives the name of the values that all consoles share about Infection.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82429370, infection_shared_get_name, {
    constexpr uint32_t kTextInfectionEngineGlobals = 0x82047BF8;
    return kTextInfectionEngineGlobals;
})

// Tells how many bits the smallest of the changed values about Infection takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82429380, infection_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    // The common values have a function of their own; one bit more for each of the five values below, whether it is there or not
    const uint32_t commonBits = Call(ctx, base, match_shared_common_get_fewest_bits, changesAt);
    const uint32_t mostBits = commonBits + 5;
    uint32_t fewest = mostBits;
    // Each value has its own size
    if ((changes & 0x40) != 0 && int32_t(mostBits) >= 27)
        fewest = 27;
    if ((changes & 0x80) != 0 && int32_t(fewest) >= 27)
        fewest = 27;
    if ((changes & 0x100) != 0 && int32_t(fewest) >= 27)
        fewest = 27;
    if ((changes & 0x200) != 0 && int32_t(fewest) >= 43)
        fewest = 43;
    if ((changes & 0x400) == 0)
        return fewest;
    if (int32_t(fewest) < 27)
        return fewest;
    return 27;
})

// Writes the changed values about Infection into a packet, each with a bit in front of it that says whether it is there.
//   In:  r5, r6, r8, r10 and r1 + 84: see WriteGameValues. The values: {.., one bit for each player: +44 (2 bytes) zombies, +46
//        (2 bytes) the first ones, +52 (2 bytes) those in the safe place, +54 (2 bytes) the team of the zombies; +48 a time}
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(824294B0, infection_shared_write_state, {
    return WriteGameValues(ctx, base, 112, 5, [&](uint32_t state, const ValueWriter& to) {
        to.Value(6, kZombieBitvectorExistsName, [&] { to.Bits(Load16(state + 44), 16); });
        to.Value(7, kFirstZombieBitvectorExistsName, [&] { to.Bits(Load16(state + 46), 16); });
        to.Value(8, kPlayersInSafeHavenBitvectorExistsName, [&] { to.Bits(Load16(state + 52), 16); });
        to.Value(9, kSafeHavenTimerExistsName, [&] { to.Bits(Load32(state + 48), 32); });
        to.Value(10, kZombieTeamBitvectorExistsName, [&] { to.Bits(Load16(state + 54), 16); });
    });
})

// Reads the changed values about Infection from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
H3_REPLACE_INT(82429668, infection_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    // The values: which players are zombies ("zombie-bitvector", one bit for each), who was one first ("first-zombie-bitvector"), who stands
    // in the safe zone ("players-in-safe-haven-bitvector"), how long that zone stays ("safe-haven-timer"), and which teams are zombies
    // ("zombie-team-bitvector")
    struct Value { uint32_t at, bits; };
    constexpr Value kValues[] = { { 44, 16 }, { 46, 16 }, { 52, 16 }, { 48, 32 }, { 54, 16 } };
    constexpr uint32_t kFirstChange = 64;  // the bits before belong to the values that all kinds of games have
    GuestFrame frame(ctx, base, 64);
    const uint32_t common = frame.Address(0);
    Store32(common, 0);
    const bool isGood = True(Call(ctx, base, match_shared_common_read_state, common, state, stream));
    uint32_t changes = Load32(common), change = kFirstChange;
    for (const Value& value : kValues)
    {
        if (True(Call(ctx, base, bitstream_read_bool, stream)))
        {
            const uint32_t number = Call(ctx, base, bitstream_read_bits, stream, value.bits);
            if (value.bits == 32)
                Store32(state + value.at, number);
            else
                Store16(state + value.at, number);
            changes |= change;
        }
        change <<= 1;
    }
    Store32(changesAt, changes);
    return isGood && changes != 0 ? 1 : 0;
})

// Gives the name of the values that all consoles share about VIP.
//   Out: r3 = the address of the text
H3_REPLACE_INT(824297B0, vip_shared_get_name, {
    constexpr uint32_t kTextVipEngineGlobals = 0x82047D58;
    return kTextVipEngineGlobals;
})

// Gives a number with one bit for each of the values that all consoles share about VIP.
H3_REPLACE_INT(824297C0, vip_shared_get_all_changes, {
    return 0x1FFFFFFF;
})

// Tells how many bits the smallest of the changed values about VIP takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(824297D0, vip_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t changes = Load32(changesAt);
    // The common values have a function of their own; then one bit for each further value, whether it is there or not
    const uint32_t commonBits = Call(ctx, base, match_shared_common_get_fewest_bits, changesAt);
    uint32_t mostBits = commonBits + 23;
    // The VIP of each team
    for (uint32_t team = 0; team < 8; ++team)
    {
        if ((ShiftBit(team + 6) & changes) != 0 && int32_t(mostBits) >= 34)
            mostBits = 34;
    }
    uint32_t fewest = mostBits;
    // The zones
    for (uint32_t zone = 0; zone < 12; ++zone)
    {
        if ((ShiftBit(zone + 15) & changes) != 0 && int32_t(fewest) >= 37)
            fewest = 37;
    }
    if ((changes & 0x10000000) == 0)
        return fewest;
    if (int32_t(fewest) < 33)
        return fewest;
    return 33;
})

// Writes the changed values about VIP into a packet, each with a bit in front of it that says whether it is there.
//   In:  r5, r6, r8, r10 and r1 + 84: see WriteGameValues. The values: {.., +44 for each of the 8 teams: its VIP (2 bytes), or -1, +60
//        for each of 12 zones a byte, +72 the team that defends, or -1}
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(82429900, vip_shared_write_state, {
    return WriteGameValues(ctx, base, 112, 23, [&](uint32_t state, const ValueWriter& to) {
        constexpr uint32_t kTeams = 8, kZones = 12, kFirstZone = 15;  // (number 14 is never written)
        // Players and teams are sent with 1 added, so that -1 (nobody) becomes 0
        for (uint32_t team = 0; team < kTeams; ++team)
            to.Value(kCommonValues + team, kVipTeamVipExistsName, [&] { to.Bits(SignedShort(state + 44 + team * 2) + 1, 5); });
        for (uint32_t zone = 0; zone < kZones; ++zone)
            to.Value(kFirstZone + zone, kVipZoneDataExistsName, [&] { to.Bits(Load8(state + 60 + zone), 8); });
        to.Value(28, kVipDefendingTeamExistsName, [&] { to.Bits(Load32(state + 72) + 1, 4); });
    });
})

// Reads the changed values about VIP from a packet. Each has a bit in front of it that says whether it is there.
//   In:  r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
H3_REPLACE_INT(82429A88, vip_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kTeams = 8, kZones = 12, kPlayers16 = 16;
    const uint32_t commonChanges = frame.Address(0);
    Store32(commonChanges, 0);
    // First the values that all kinds of games have
    bool isGood = True(Call(ctx, base, match_shared_common_read_state, commonChanges, state, stream));
    uint32_t changes = Load32(commonChanges);
    // Each number is read with as many bits as it was written with. A bit in front of each value says whether it was sent
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    const auto Has = [&](uint32_t value) {
        const bool has = True(Call(ctx, base, bitstream_read_bool, stream));
        changes |= has ? ShiftBit(value) : 0;
        return has;
    };
    // The VIP of each team: a player's number. Numbers are sent with 1 added, so that -1 (nobody) becomes 0
    for (uint32_t team = 0; team < kTeams; ++team)
    {
        if (!Has(team + 6))
            continue;
        const int32_t player = int32_t(Read(5) - 1);
        Store16(state + 44 + team * 2, uint32_t(player));
        isGood = isGood && int16_t(player) >= -1 && int16_t(player) < int32_t(kPlayers16);
    }
    // The zones
    for (uint32_t zone = 0; zone < kZones; ++zone)
    {
        if (Has(zone + 15))
            Store8(state + 60 + zone, Read(8));
    }
    // The team that defends
    if (Has(28))
    {
        const int32_t team = int32_t(Read(4) - 1);
        Store32(state + 72, uint32_t(team));
        isGood = isGood && team >= -1 && team < int32_t(kTeams);
    }
    Store32(changesAt, changes);
    return isGood && changes != 0 ? 1 : 0;
})

// Gives the number 28. Several kinds of events use it for the size of their bytes.
H3_REPLACE_INT(82429C18, number_get_28, {
    return 28;
})

// Gives the name of the values that all consoles share about a player's wish to come back into the match.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82429C20, respawn_request_get_name, {
    constexpr uint32_t kTextPlayerRespawnRequest = 0x82047E58;
    return kTextPlayerRespawnRequest;
})

// Tells that this event may always be sent, and that it takes 11 bits.
//   In:  r3 answerAt: the answer goes here: the lowest 23 bits how many bits it takes, bit 23 that it may be sent
// (name unconfirmed)
H3_REPLACE_INT(82429C30, respawn_request_get_importance, {
    const uint32_t answerAt = ctx.r3.u32;
    Store32(answerAt, 0x80000B);
    return ctx.r3.u32;
})

// Gives the number 33. Several kinds of shared things and events use it.
H3_REPLACE_INT(82429C40, number_get_33, {
    return 33;
})

// Gives the name of the values that all consoles share about what a player does in the Forge.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82429C48, editor_request_get_name, {
    constexpr uint32_t kTextPlayerEditorRequest = 0x82047E70;
    return kTextPlayerEditorRequest;
})

// Gives the name of the values that all consoles share about each player of a match.
//   Out: r3 = the address of the text
H3_REPLACE_INT(82429CA8, player_shared_get_name, {
    constexpr uint32_t kTextGameEnginePlayer = 0x82047E88;
    return kTextGameEnginePlayer;
})

// Gives the size of the values that all consoles share about each player of a match, in bytes.
H3_REPLACE_INT(82429CB8, player_shared_get_size, {
    return 92;
})

// Another console becomes responsible for the values of a player: is that possible?
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for the player
//   Out: r3 = 1 if there is such a player
// (name unconfirmed)
H3_REPLACE_INT(82429CC0, player_shared_change_owner, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t player = Call(ctx, base, player_shared_find, part);
    if (player == kNone)
        return 0;
    // The kind has the last word
    const uint32_t isThere = CallMethod(ctx, base, kind, 32, part);
    if (True(isThere))
        return 1;
    return 0;
})

// Tells whether a player still has their shared values.
//   In:  r4 part: what stands for the player
//   Out: r3 = 1 if they have
// (name unconfirmed)
H3_REPLACE_INT(82429D30, player_shared_exists, {
    const uint32_t part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t player = Call(ctx, base, player_shared_find, part);
    if (player == kNone)
        return 0;
    // Is it still the same one?
    const uint32_t partNow = Call(ctx, base, engine_get_shared_player_object, Signed16(player));
    if (partNow == part)
        return 1;
    return 0;
})

// Tells how many bits the smallest of the changed values about each player of a match takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(82429DF0, player_shared_get_fewest_bits, {
    // How many bits each of the 17 values takes
    static constexpr uint8_t kBits[17] = {45, 33, 45, 26, 29, 23, 20, 18, 66, 24, 22, 27, 18, 18, 18, 34, 36};
    const uint32_t changes = Load32(ctx.r5.u32);
    uint32_t fewest = 0x7FFFFFFF;
    for (uint32_t value = 0; value < 17; ++value)
    {
        if ((changes & ShiftBit(value)) != 0 && kBits[value] < fewest)
            fewest = kBits[value];
    }
    return fewest;
})

// Fills in the description of a player's shared values: which player it is.
//   In:  r4 part: what stands for the player
//        r6 description: the player's number goes here
// (name unconfirmed)
H3_REPLACE_INT(8242A010, player_shared_describe, {
    const uint32_t part = ctx.r4.u32, description = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t player = Call(ctx, base, player_shared_find, part);
    Store16(description, player);
    return player;
})

// Writes into a packet to which player the values belong.
//   In:  r5 description: the player's number
//        r7 stream: the packet
H3_REPLACE_INT(8242A048, player_shared_write_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r7.u32;
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(description), 5u);
    return stream;
})

// Reads from a packet to which player the values belong.
//   In:  r5 description: the player's number goes here
//        r6 stream: the packet
//   Out: r3 = 1 if there can be such a player
H3_REPLACE_INT(8242A060, player_shared_read_description, {
    const uint32_t description = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t player = Call(ctx, base, bitstream_read_bits, stream, 5u);
    Store16(description, uint32_t(uint16_t(player)));
    return int16_t(uint32_t(uint16_t(player))) < 0 || int16_t(uint32_t(uint16_t(player))) >= 16 ? 0 : 1;
})

// Another console has made the shared values of a player: notes what stands for them.
//   In:  r4 part: what stands for the player
//        r6 description: the player's number
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(8242A0C0, player_shared_make, {
    const uint32_t part = ctx.r4.u32, description = ctx.r6.u32;
    Store32(((SignedShort(description) + 13) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), part);
    return 1;
})

// The shared values of a player are gone: nothing stands for them any more.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for the player
//   Out: r3 = 1 if there was such a player
// (name unconfirmed)
H3_REPLACE_INT(8242A0E8, player_shared_delete, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t player = Call(ctx, base, player_shared_find, part);
    if (player == kNone)
        return 0;
    const uint32_t mayBeDone = CallMethod(ctx, base, kind, 32, part);
    if (True(mayBeDone))
    {
        // Forget it
        Store32(((Signed16(player) + 13) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), kNone);
        return 1;
    }
    return 0;
})

// Lets the kind of game fill in the values that a player has at the beginning.
//   In:  r5 description: the player's number
//        r6 size: how many bytes the state has
//        r7 state: the values
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(8242A168, player_shared_begin_state, {
    const uint32_t description = ctx.r5.u32, size = ctx.r6.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t game = EngineOfMatch(ctx);
    // One of the functions of the game that is played
    CallMethod(ctx, base, game, 272, uint32_t(Load16(description)), size, state);
    return 1;
})

// Lets the kind of game write down which values of a player have changed.
//   In:  r4 entry: the entry of the shared values, +12 what stands for the player
//        r5 changesAt: which values have changed
//        r6 size: how many bytes the state has
//        r7 state: the values
//   Out: r3 = 1 if there is such a player
// (name unconfirmed)
H3_REPLACE_INT(8242A1E8, player_shared_collect_changes, {
    const uint32_t entry = ctx.r4.u32, changesAt = ctx.r5.u32, size = ctx.r6.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t player = Call(ctx, base, player_shared_find, Load32(entry + 12));
    if (player == kNone)
        return 0;
    const uint32_t game = EngineOfMatch(ctx);
    // One of the functions of the game that is played
    CallMethod(ctx, base, game, 276, Signed16(player), changesAt, size, state);
    return 1;
})

// Lets the kind of game take over new values of a player from another console.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for the player
//        r5 changes: which values are new
//        r6 size: how many bytes the state has
//        r7 state: the values
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8242A290, player_shared_take_changes, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32, changes = ctx.r5.u32, size = ctx.r6.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t player = Call(ctx, base, player_shared_find, part);
    if (player == kNone)
        return 0;
    // May the values be taken over at the moment?
    const uint32_t mayBeDone = CallMethod(ctx, base, kind, 32, part);
    if (!True(mayBeDone))
        return 0;
    const uint32_t game = EngineOfMatch(ctx);
    // One of the functions of the game that is played
    const uint32_t isDone = CallMethod(ctx, base, game, 280, Signed16(player), changes, size, state);
    return !True(isDone) ? 0u : 1u;
})

// Writes the changed values about each player of a match into a packet, each with a bit in front of it that says whether it is there. The
// names of the values are the game's own; player_shared_read_state reads them in the same order.
//   In:  r5 changes: which values have changed, one bit for each
//        r6 writtenAt: the ones that were written are added here
//        r8 state: the values
//        r10 stream: the packet
//        r1 + 84 bitsToKeep: how many bits the rest of the packet needs
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(8242A360, player_shared_write_state, {
    const uint32_t bitsToKeep = Load32(ctx.r1.u32 + 84), changes = ctx.r5.u32, writtenAt = ctx.r6.u32, state = ctx.r8.u32, stream = ctx.r10.u32;
    constexpr uint32_t kValues = 17;
    GuestFrame frame(ctx, base, 96);
    const uint32_t writer = frame.Address(0);  // {.., +20 what was written, one bit for each value}
    Store32(writer, 0);
    if (!True(Call(ctx, base, change_writer_begin, writer, stream, bitsToKeep, 0u, kValues, changes)))
        return 0;
    const ValueWriter to{ctx, base, stream, writer};
    const auto WriteSwitch = [&](uint32_t offset) { Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(state + offset))); };
    uint32_t number = 0;
    const auto WriteNext = [&](uint32_t name, const auto& write) { to.Value(number++, name, write); };
    // The game calls this one "respawn-timer", like number 11, but it is a number of 16 bits and 12 bytes behind it
    WriteNext(kRespawnTimerExistsName, [&] {
        to.Bits(Load32(state + 4), 16);
        Call(ctx, base, bitstream_write_memory, stream, state + 8, 96u);
    });
    // What the rules of the game make of the player
    WriteNext(kShieldTraitsExistName, [&] { Call(ctx, base, vitality_traits_write, state + 20, stream); });
    WriteNext(kWeaponTraitsExistName, [&] { Call(ctx, base, weapon_traits_write, state + 28, stream); });
    WriteNext(kMovementTraitsExistName, [&] {
        to.Bits(Load8(state + 36), 4);
        to.Bits(Load8(state + 37), 3);
        to.Bits(Load8(state + 38), 2);
    });
    WriteNext(kAppearanceTraitsExistName, [&] {
        to.Bits(Load8(state + 40), 3);
        to.Bits(Load8(state + 41), 2);
        to.Bits(Load8(state + 42), 3);
        to.Bits(Load8(state + 43), 4);
    });
    WriteNext(kSensorTraitsExistName, [&] {
        to.Bits(Load16(state + 44), 3);
        to.Bits(Load16(state + 46), 3);
    });
    WriteNext(kWaypointActionExistsName, [&] { to.Bits(Signed8(Load8(state)), 3); });
    WriteNext(kBlockingTeleporterExistsName, [&] { WriteSwitch(48); });
    // "netdebug": how good the player's connection is. Three of the numbers are only sent if the switch is on
    WriteNext(kNetdebugExistsName, [&] {
        WriteSwitch(76);
        if (Load8(state + 76) != 0)
            for (uint32_t offset = 78; offset < 84; offset += 2)
                to.Bits(Load16(state + offset), 16);
        for (uint32_t offset = 84; offset < 90; offset += 2)
            to.Bits(Load16(state + offset), 16);
        to.Bits(Load16(state + 90), 7);
    });
    // These two are sent with 1 added, so that -1 (none) becomes 0
    WriteNext(kLivesRemainingExistsName, [&] { to.Bits(SignedShort(state + 50) + 1, 7); });
    WriteNext(kLastBetrayerExistsName, [&] { to.Bits(Load32(state + 52) + 1, 5); });
    WriteNext(kRespawnTimerExistsName, [&] { to.Bits(Load16(state + 56), 10); });
    WriteNext(kVehicleEntranceBanExistsName, [&] { WriteSwitch(58); });
    WriteNext(kActiveInGameExistsName, [&] { WriteSwitch(59); });
    WriteNext(kSittingOutExistsName, [&] { WriteSwitch(60); });
    // At whom the player wants to come back, and which way the player looks: a direction, packed into 19 bits
    WriteNext(kDesiredRespawnPlayerExistsName, [&] {
        const uint32_t player = Load16(state + 62);
        to.Bits((player == 0xFFFF ? kNone : player) + 1, 16);
    });
    WriteNext(kPlayerControlAimingExistsName, [&] { to.Bits(Call(ctx, base, vector3d_pack_19_bits, state + 64), 19); });
    Store32(writtenAt, Load32(writer + 20) | Load32(writtenAt));
    return 1;
})

// Reads the changed values about each player of a match from a packet. Each has a bit in front of it that says whether it is there. The
// names of the values are the game's own; player_shared_write_state writes them in the same order.
//   In:  r5 changesAt: which values were in the packet goes here, one bit for each
//        r7 state: filled in here
//        r8 stream: the packet
//   Out: r3 = 1 if at least one value was there
H3_REPLACE_INT(8242A858, player_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t changes = 0;
    const auto readBool = [&]() { return Call(ctx, base, bitstream_read_bool, stream); };
    const auto readBits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    // Is the value with this number in the packet? Then its bit is set
    const auto comes = [&](uint32_t number)
    {
        if (!True(readBool()))
            return false;
        changes |= 1u << number;
        return true;
    };

    // The game calls this one "respawn-timer", like number 11, but it is a number of 16 bits and 12 bytes behind it
    if (comes(0))
    {
        Store32(state + 4, readBits(16));
        Call(ctx, base, bitstream_read_raw, stream, state + 8, 96u);
    }
    // "shield-traits", "weapon-traits", "movement-traits", "appearance-traits", "sensor-traits": what the rules of the game make of them
    if (comes(1))
        Call(ctx, base, vitality_traits_read, state + 20, stream);
    if (comes(2))
        Call(ctx, base, weapon_traits_read, state + 28, stream);
    if (comes(3))
        Call(ctx, base, movement_traits_read, state + 36, stream);
    if (comes(4))
        Call(ctx, base, appearance_traits_read, state + 40, stream);
    if (comes(5))
        Call(ctx, base, sensor_traits_read, state + 44, stream);
    // "waypoint-action"
    if (comes(6))
        Store8(state, readBits(3));
    // "blocking-teleporter"
    if (comes(7))
        Store8(state + 48, readBool());
    // "netdebug": how good their connection is. Three of the numbers only come if the first bit says so
    if (comes(8))
    {
        for (uint32_t offset = 76; offset < 92; offset += 4)
            Store32(state + offset, 0);
        const uint32_t hasFirstNumbers = readBool();
        Store8(state + 76, hasFirstNumbers);
        if (True(hasFirstNumbers))
        {
            Store16(state + 78, readBits(16));
            Store16(state + 80, readBits(16));
            Store16(state + 82, readBits(16));
        }
        Store16(state + 84, readBits(16));
        Store16(state + 86, readBits(16));
        Store16(state + 88, readBits(16));
        Store16(state + 90, readBits(7));
    }
    // "lives-remaining" and "last-betrayer" come as one more, so that 0 can mean none
    if (comes(9))
        Store16(state + 50, readBits(7) - 1);
    if (comes(10))
        Store32(state + 52, readBits(5) - 1);
    // "respawn-timer"
    if (comes(11))
        Store16(state + 56, readBits(10));
    // "vehicle-entrance-ban"
    if (comes(12))
        Store8(state + 58, readBool());
    // "active-in-game"
    if (comes(13))
        Store8(state + 59, readBool());
    // "sitting-out"
    if (comes(14))
        Store8(state + 60, readBool());
    // "desired-respawn-player": at whom they want to come back. Their short number becomes the full one of this console
    if (comes(15))
    {
        const uint32_t player = readBits(16) - 1;
        Store16(state + 62, player);
        if (int16_t(player) != -1)
            Store16(state + 62, Call(ctx, base, player_from_index, Signed16(player)));
    }
    // "player-control-aiming": a direction, packed into 19 bits
    if (comes(16))
        Call(ctx, base, vector3d_unpack_19_bits, readBits(19), state + 64);
    Store32(changesAt, changes);
    return changes != 0 ? 1 : 0;
})

// Finds the player whose shared values are meant.
//   In:  r3 part: what stands for them
//   Out: r3 = the player's number, or -1
// (name unconfirmed)
H3_REPLACE_INT(8242ABE0, player_shared_find, {
    const uint32_t part = ctx.r3.u32;
    // One of the 16 players
    for (uint32_t player = 0; player < 16; ++player)
    {
        // +52 on is a list with one entry for each player; without a game the list isn't valid
        const uint32_t partOfPlayer = EngineOfMatch(ctx) != 0 ? Load32(((Signed16(player) + 13) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals)) : kNone;
        if (partOfPlayer == part)
            return player;
    }
    return kNone;
})

// Writes a player's wish to come back into the match into a packet.
//   In:  r5 request: +0 the player, +2 the one at whose side they want to appear
//        r6 stream: the packet
// (name unconfirmed)
H3_REPLACE_INT(8242ACC0, respawn_request_write, {
    const uint32_t request = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, bitstream_write_bits, stream, SignedShort(request), 5u);
    const uint32_t other = Load16(request + 2);
    // Nobody
    if (other == 0xFFFF)
    {
        Call(ctx, base, bitstream_write_bits, stream, 0u, 16u);
        return stream;
    }
    Call(ctx, base, bitstream_write_bits, stream, other + 1, 16u);
    return stream;
})

// Reads a player's wish to come back into the match from a packet.
//   In:  r5 request: filled in here: +0 the player, +2 the one at whose side they want to appear
//        r6 stream: the packet
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(8242AD20, respawn_request_read, {
    const uint32_t request = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t player = Call(ctx, base, bitstream_read_bits, stream, 5u);
    Store16(request, player);
    const uint32_t otherAndOne = Call(ctx, base, bitstream_read_bits, stream, 16u);
    Store16(request + 2, otherAndOne - 1);
    return 1;
})

// A player at another console wants to come back into the match at the side of somebody: notes it, if they are dead.
//   In:  r7 request: +0 the player, +2 the one at whose side they want to appear
//   Out: r3 = 1 if it was noted
// (name unconfirmed)
H3_REPLACE_INT(8242AD88, respawn_request_apply, {
    const uint32_t request = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t player = SignedShort(request);
    // Are both possible players, and not the same one?
    if (int32_t(player) < 0)
        return 0;
    if (int32_t(player) >= 16)
        return 0;
    const uint32_t other = SignedShort(request + 2);
    if (other != kNone)
    {
        if (int32_t(other) < 0)
            return 0;
        if (int32_t(other) >= 16)
            return 0;
    }
    if (other == player)
        return 0;
    if (player == kNone)
        return 0;
    if (int32_t(player) >= int32_t(Load32(TlsSlot(ctx, kPlayers) + 56)))
        return 0;
    const uint32_t playerSize = Load32(TlsSlot(ctx, kPlayers) + 36);
    const uint32_t players = Load32(TlsSlot(ctx, kPlayers) + 68);
    const uint32_t offset = playerSize * player;
    const uint32_t playerData = offset + players;
    if (Load16(playerData) == 0)
        return 0;
    const uint32_t body = Load32(playerData + 40);
    // They are alive
    if (body != kNone)
        return 0;
    // The whole handle has the round of the entry in its upper half
    const uint32_t otherHandle = other != kNone ? std::rotl(uint32_t(Load16(playerSize * other + Load32(TlsSlot(ctx, kPlayers) + 68))),
        16) | other : body;
    Store32(playerData + 760, otherHandle);
    Call(ctx, base, player_rules_changed, uint32_t(Load16(request)), 0x8000u);
    return 1;
})

// Gives the size of the values that all consoles share about what a player does in the Forge, in bytes.
H3_REPLACE_INT(8242AE68, editor_request_get_size, {
    return 120;
})

// Tells how many bits an event about what a player does in the Forge takes in a packet.
//   In:  r4 the event, +24 its bytes: +0 what they do
// (name unconfirmed)
H3_REPLACE_INT(8242AE70, editor_request_get_fewest_bits, {
    const uint32_t event = ctx.r4.u32;
    const uint32_t request = Load32(event + 24);
    const uint32_t action = Load32(request);
    if (action > 7)
        return 11;
    // It depends on what they do
    if (action != 0)
    {
        if (action == 1 || action == 3)
            return 43;
        if (action == 2)
            return 105;
        // 6: the settings of a thing, 7: how many of a kind there may be
        if (action == 4 || action == 5)
            return 11;
        if (action == 6)
            return 219;
        return 59;
    }
    if (Load8(request + 94) == 0)
        return 184;
    return 12;
})

// Writes into a packet what a player does in the Forge. editor_request_read reads it.
//   In:  r5 request: which kind of request, the player, the thing, then places, directions and settings (see game/forge.h)
//        r6 stream: the packet
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8242AF58, editor_request_write, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t request = ctx.r5.u32, stream = ctx.r6.u32;
    GuestFrame frame(ctx, base, 128);
    namespace ask = h3::native::game::forge::request;
    constexpr uint32_t kMostMeasure = 0x82022BA4;  // 100
    const auto Write = [&](uint32_t number, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, number, bits); };
    const auto WriteSwitch = [&](uint32_t isOn) { Call(ctx, base, bitstream_write_bool, stream, isOn); };
    const auto WritePlace = [&](uint32_t at) { Call(ctx, base, bitstream_write_point, stream, at, 16u, 1u, 0u); };
    const auto WriteDirections = [&](uint32_t at) { Call(ctx, base, bits_write_axes, stream, 0u, at, at + 12); };  // forward and up
    // A number between 0 and the largest one, as steps of equal size. The packet counts the bits of such numbers (+48)
    const auto WritePart = [&](uint32_t at, uint32_t largest, uint32_t bits, uint32_t last) {
        ctx.f1.f64 = Real(at);
        ctx.f2.f64 = Real(kZero);
        ctx.f3.f64 = Real(largest);
        Write(Call(ctx, base, real_quantize, 0u, 0u, 0u, bits, last, 0u), bits);
        Store32(stream + 48, Load32(stream + 48) + bits);
    };
    Write(SignedShort(request + ask::kPlayer), 5);
    Write(Load32(request + ask::kKind), 5);
    switch (Load32(request + ask::kKind))
    {
    case ask::kChangeMode:
    {
        WriteSwitch(uint32_t(Load8(request + ask::kBuilds)));
        if (Load8(request + ask::kBuilds) != 0)
            break;
        // Back to playing: where the player's body is and where it looks, and the same for a second object, if its directions make sense
        WritePlace(request + ask::kUnitPlace);
        WriteDirections(request + ask::kUnitForward);
        WritePlace(request + ask::kObjectPlace);
        const bool hasDirections = True(Call(ctx, base, vectors_are_perpendicular_units, request + ask::kObjectForward, request + ask::kObjectUp));
        WriteSwitch(hasDirections ? 1 : 0);
        if (hasDirections)
            WriteDirections(request + ask::kObjectForward);
        break;
    }
    case ask::kHold:
    case ask::kDelete:
        Write(Load32(request + ask::kNumber), 32);
        break;
    case ask::kLetGo:
        // Where the thing is now, how it is turned, and how fast it flies on
        WritePlace(request + ask::kObjectPlace);
        WriteDirections(request + ask::kObjectForward);
        WritePart(request + ask::kSpeed, kOne, 8, 0);
        break;
    case ask::kSetMapSetting:
        Write(Load32(request + ask::kMapSetting), 32);
        break;
    case ask::kPlace:
        WritePlace(request + ask::kObjectPlace);
        Write(Load32(request + ask::kNumber), 32);
        break;
    case ask::kSetObject:
    {
        // Only the settings that have changed. +60 of a placement are the settings as they are now
        const uint32_t placement = frame.Address(0), settings = request + ask::kSettings, now = placement + 60;
        Write(Load32(request + ask::kNumber), 32);
        Call(ctx, base, map_placement_construct, placement);
        Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, Load32(request + ask::kNumber), placement);
        // The shape of its zone and four measures
        const bool hasSameZone = CompareBytes(settings + 8, now + 8, 16) == 0 && Load8(settings + 7) == Load8(now + 7);
        WriteSwitch(hasSameZone ? 0 : 1);
        if (!hasSameZone)
        {
            Write(uint32_t(Byte(settings + 7)), 4);
            for (uint32_t at : { 8u, 16u, 20u, 12u })
                WritePart(settings + at, kMostMeasure, 16, 1);
        }
        // The other values, each with a bit in front of it: its team, how long until it comes back, its switches, and one more
        for (uint32_t at : { 5u, 4u, 2u, 3u })
        {
            const bool isSame = Load8(settings + at) == Load8(now + at);
            WriteSwitch(isSame ? 0 : 1);
            if (!isSame)
                Write(uint32_t(Load8(settings + at)), 8);
        }
        break;
    }
    case ask::kSetQuota:
        // How many of a kind there may be
        Write(Load32(request + ask::kNumber), 32);
        Write(uint32_t(Load8(request + ask::kLeast)), 8);
        Write(uint32_t(Load8(request + ask::kMost)), 8);
        break;
    default:
        break;
    }
    return ctx.r3.u32;
})

// Reads from a packet what a player does in the Forge.
//   In:  r5 request: filled in here (see game/forge.h): which kind of request, the player, the thing, then places, directions and settings
//        r6 stream: the packet
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(8242B3C0, editor_request_read, {
    const uint32_t request = ctx.r5.u32, stream = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    namespace ask = h3::native::game::forge::request;
    constexpr uint32_t kMostMeasure = 0x82022BA4;  // 100
    // Each number is read with as many bits as it was written with
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    const auto Has = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto ReadPlace = [&](uint32_t to) { Call(ctx, base, bitstream_read_point, stream, to, 16u, 0u); };
    const auto ReadDirections = [&](uint32_t to) { Call(ctx, base, bits_read_axes, stream, 0u, to, to + 12); };  // forward and up
    // A number between 0 and the largest one, as steps of equal size
    const auto ReadPart = [&](uint32_t to, uint32_t largest, uint32_t bits, uint32_t last) {
        const uint32_t steps = Read(bits);
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(largest);
        Call(ctx, base, real_dequantize, steps, 0u, 0u, bits, last);
        StoreFloat(to, ctx.f1.f64);
    };
    Store16(request + ask::kPlayer, Read(5));
    const uint32_t kind = Read(5);
    Store32(request + ask::kKind, kind);
    switch (kind)
    {
    case ask::kChangeMode:
    {
        const uint32_t builds = Call(ctx, base, bitstream_read_bool, stream);
        Store8(request + ask::kBuilds, builds);
        if (True(builds))
            break;
        // Back to playing: where the player's body is and where it looks, and the same for a second object (probably what flew around in its place)
        ReadPlace(request + ask::kUnitPlace);
        ReadDirections(request + ask::kUnitForward);
        ReadPlace(request + ask::kObjectPlace);
        if (Has())
            ReadDirections(request + ask::kObjectForward);
        else
            SetToZero(request + ask::kObjectForward, 24);
        break;
    }
    case ask::kHold:
    case ask::kDelete:
        Store32(request + ask::kNumber, Read(32));
        break;
    case ask::kLetGo:
        // Where the thing is now, how it is turned, and how fast it flies on
        ReadPlace(request + ask::kObjectPlace);
        ReadDirections(request + ask::kObjectForward);
        ReadPart(request + ask::kSpeed, kOne, 8, 0);
        break;
    case ask::kSetMapSetting:
        Store32(request + ask::kMapSetting, Read(32));
        break;
    case ask::kPlace:
        ReadPlace(request + ask::kObjectPlace);
        Store32(request + ask::kNumber, Read(32));
        break;
    case ask::kSetObject:
    {
        // Only the settings that have changed: first take everything as it is now, then read the changes over it
        const uint32_t number = Read(32), placement = frame.Address(0), settings = request + ask::kSettings;
        Store32(request + ask::kNumber, number);
        Call(ctx, base, map_placement_construct, placement);
        Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, Load32(request + ask::kNumber), placement);
        Copy(settings, placement + 60, 24);
        if (Has())
        {
            // The shape of its zone and four measures
            Store8(settings + 7, Read(4));
            for (uint32_t at : { 8u, 16u, 20u, 12u })
                ReadPart(settings + at, kMostMeasure, 16, 1);
        }
        // The other values, each with a bit in front of it: its team, how long until it comes back, its switches, and one more
        for (uint32_t at : { 5u, 4u, 2u, 3u })
            if (Has())
                Store8(settings + at, Read(8));
        break;
    }
    case ask::kSetQuota:
        // How many of a kind there may be
        Store32(request + ask::kNumber, Read(32));
        Store8(request + ask::kLeast, Read(8));
        Store8(request + ask::kMost, Read(8));
        break;
    default:
        break;
    }
    return 1;
})

// A player at another console does something in the Forge: lets the Forge do it, if they may.
//   In:  r3 kind: the functions of its kind
//        r4 second: this and the next two are only handed on
//        r5 third
//        r6 fourth
//        r7 request: +4 the player
H3_REPLACE_INT(8242B768, editor_request_apply, {
    const uint32_t kind = ctx.r3.u32, second = ctx.r4.u32, third = ctx.r5.u32, fourth = ctx.r6.u32, request = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr int32_t kMostPlayers = 16;
    // Is there such a player, and have they a body?
    const int32_t player = Short(request + 4);
    const uint32_t players = TlsSlot(ctx, kPlayers);  // {.., +36 how large an entry is, .., +56 how many are in use, .., +68 the entries}
    if (player < 0 || player >= kMostPlayers || player >= int32_t(Load32(players + 56)))
        return 0;
    const uint32_t data = Load32(players + 68) + Load32(players + 36) * uint32_t(player);
    if (Load16(data) == 0 || Load32(data + 40) == kNone)
        return 0;
    // The kind takes the request out of what was sent, and the present game (the Forge) does it
    const uint32_t game = Call(ctx, base, multiplayer_engine_get), functions = Load32(game);
    const uint32_t wish = CallMethod(ctx, base, kind, 0, second, third, fourth, request);
    return CallIndirect(ctx, base, Load32(functions + 288), game, wish, request);
})

// Gives the name of the values that all consoles share about the points of all players and teams.
//   Out: r3 = the address of the text
H3_REPLACE_INT(8242B820, points_shared_get_name, {
    constexpr uint32_t kTextGameEngineStatborg = 0x820481D0;
    return kTextGameEngineStatborg;
})

// Gives the size of the values that all consoles share about the points of all players and teams, in bytes.
H3_REPLACE_INT(8242B830, points_shared_get_size, {
    return 578;
})

// Tells whether the points of the match still have their shared values.
//   In:  r4 part: what stands for them
//   Out: r3 = 1 if they have
// (name unconfirmed)
H3_REPLACE_INT(8242B838, points_shared_exists, {
    const uint32_t part = ctx.r4.u32;
        // Is a game played at all?
if (EngineOfMatch(ctx) == 0)
        return 0;
    const uint32_t partNow = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 48);
    if (partNow == kNone)
        return 0;
    if (partNow != part)
        return 0;
    return 1;
})

// Tells how many bits the smallest of the changed values about the points of all players and teams takes in a packet.
//   In:  r5 changesAt: which values have changed, one bit for each
H3_REPLACE_INT(8242B908, points_shared_get_fewest_bits, {
    const uint32_t changesAt = ctx.r5.u32;
    constexpr uint32_t kOfPlayersAndTeams = 0x00FFFFFF, kOther = 0x01000000;  // 16 players and 8 teams, one bit each; one more value
    constexpr uint32_t kBitsForPoints = 23, kBitsForOther = 1, kBitsForAll = 25;
    const uint32_t changes = Load32(changesAt);
    if ((changes & kOther) != 0)
        return kBitsForOther;
    return (changes & kOfPlayersAndTeams) != 0 ? kBitsForPoints : kBitsForAll;
})

// Another console has made the shared points: notes what stands for them, and takes over the first values.
//   In:  r3 kind: the functions of its kind
//        r4 part: what stands for them
//        r7 changes: which values are there
//        r8 size: how many bytes the state has
//        r9 state: the values
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(8242BA10, points_shared_make, {
    const uint32_t kind = ctx.r3.u32, part = ctx.r4.u32, changes = ctx.r7.u32, size = ctx.r8.u32, state = ctx.r9.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 48, part);
    // There are values already
    if (changes != 0)
        CallMethod(ctx, base, kind, 104, part, changes, size, state);
    return 1;
})

// The shared points are gone: nothing stands for them any more.
//   In:  r3 kind: the functions of its kind
//   Out: r3 = 1 if that was possible
H3_REPLACE_INT(8242BA68, points_shared_delete, {
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t mayBeDone = CallMethod(ctx, base, kind, 32);
    if (True(mayBeDone))
    {
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 48, kNone);
        return 1;
    }
    return 0;
})

// Fills in the points as they are at the beginning: all 0.
//   In:  r7 state: the points, 578 bytes
//   Out: r3 = always 1
H3_REPLACE_INT(8242BAE0, points_shared_begin_state, {
    const uint32_t state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, memory_fill, state, 0u, 578u);
    return 1;
})

// Writes down which points have changed.
//   In:  r5 changesAt: which ones
//        r7 state: the points
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(8242BB10, points_shared_collect_changes, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, points_shared_note_changes, PointsOfTheGame(ctx), changesAt, 0u, state);
    return 1;
})

// Takes over new points from another console.
//   In:  r3 kind: the functions of its kind
//        r5 changes: which ones are new
//        r7 state: the points
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(8242BB90, points_shared_take_changes, {
    const uint32_t kind = ctx.r3.u32, changes = ctx.r5.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    // May they be changed at the moment?
    if (!True(CallMethod(ctx, base, kind, 32)))
        return 0;
    return True(Call(ctx, base, points_shared_take, PointsOfTheGame(ctx), changes, 0u, state)) ? 1 : 0;
})

// Writes the changed values about the points of all players and teams into a packet, each with a bit in front of it that says whether it
// is there.
//   In:  r5 changes: which values have changed, one bit for each
//        r6 writtenAt: the ones that were written are added here
//        r8 state: the values
//        r10 stream: the packet
//        r1 + 84 bitsToKeep: how many bits the rest of the packet needs
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(8242BC40, points_shared_write_state, {
    const uint32_t bitsToKeep = Load32(ctx.r1.u32 + 84), changes = ctx.r5.u32, writtenAt = ctx.r6.u32, state = ctx.r8.u32, stream = ctx.r10.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t writer = frame.Address(0);  // {.., +20 what was written, one bit for each value}
    Store32(writer, 0);
    if (!True(Call(ctx, base, change_writer_begin, writer, stream, bitsToKeep, 0u, 25u, changes)))
        return 0;
    // The points of one player or team, 24 bytes: eleven numbers of 2 bytes, and a switch
    const auto WritePoints = [&](uint32_t number, uint32_t name, uint32_t points) {
        WriteValue(ctx, base, writer, number, name, [&] {
            for (uint32_t i = 0; i < 11; ++i)
                Call(ctx, base, bitstream_write_bits, stream, uint32_t(Load16(points + i * 2)), 16u);
            Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(points + 22)));
        });
    };
    for (uint32_t player = 0; player < 16; ++player)
        WritePoints(player, kPlayerUpdateExistsName, state + player * 24);
    for (uint32_t team = 0; team < 8; ++team)
        WritePoints(team + 16, kTeamUpdateExistsName, state + 384 + team * 24);
    // Whether these are the last ones
    WriteValue(ctx, base, writer, 24u, kFinalizedExistsName, [&] {
        Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(state + 576)));
    });
    Store32(writtenAt, Load32(writer + 20) | Load32(writtenAt));
    return 1;
})

// Reads the changed values about the points of all players and teams from a packet. Each has a bit in front of it that says whether it
// is there.
//   In:  r5 changesAt: which values were in the packet goes here
//        r7 state: filled in here
//        r8 stream: the packet
//   Out: r3 = 1 if everything in it makes sense and at least one value was there
// (name unconfirmed)
H3_REPLACE_INT(8242BDD0, points_shared_read_state, {
    const uint32_t changesAt = ctx.r5.u32, state = ctx.r7.u32, stream = ctx.r8.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t changes = 0;
    // A bit in front of each value says whether it was sent
    const auto Has = [&](uint32_t value) {
        const bool has = True(Call(ctx, base, bitstream_read_bool, stream));
        changes |= has ? ShiftBit(value) : 0;
        return has;
    };
    // The points of one player or team, 24 bytes: eleven numbers of 2 bytes, and a switch
    const auto ReadPoints = [&](uint32_t points) {
        for (uint32_t i = 0; i < 11; ++i)
            Store16(points + i * 2, Call(ctx, base, bitstream_read_bits, stream, 16u));
        Store8(points + 22, Call(ctx, base, bitstream_read_bool, stream));
    };
    for (uint32_t player = 0; player < 16; ++player)
    {
        if (Has(player))
            ReadPoints(state + player * 24);
    }
    for (uint32_t team = 0; team < 8; ++team)
    {
        if (Has(team + 16))
            ReadPoints(state + 384 + team * 24);
    }
    // Whether these are the last ones
    if (Has(24))
        Store8(state + 576, Call(ctx, base, bitstream_read_bool, stream));
    Store32(changesAt, changes);
    return changes != 0 ? 1 : 0;
})
