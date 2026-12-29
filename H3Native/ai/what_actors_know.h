// What the characters of the computer ("actors") know about others, and small helpers that many of their behaviors need.
//
// For everybody whom an actor has noticed there is an entry of 60 bytes ("prop"): whom it is about, how sure it is, how far away they are.
// What is known about their place comes from one of two records: from the actor's own one, if it watches them itself, or else from the one
// that all actors of its side share.
#pragma once

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <cstdint>

namespace h3::native::ai::knowledge
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // In an actor: the first entry of the list of all that it knows about, the one of its enemy, and the one of whom it flees from
    constexpr uint32_t kFirstKnown = 100, kEnemyKnown = 1196, kFearedKnown = 1204;
    // In such an entry: what all share, the object that it is about, the actor's own record, the next entry of the list, how far away
    constexpr uint32_t kShared = 12, kObject = 16, kOwnRecord = 20, kNextKnown = 36, kDistance = 52;
    constexpr uint32_t kKnownSize = 60, kSharedSize = 196, kOwnSize = 256;

    // The entry with this handle
    inline uint32_t Known(const PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, kProps, handle, kKnownSize); }
    // What all actors of a side know together about the same one
    inline uint32_t SharedOf(const PPCContext& ctx, uint32_t known)
    {
        return TlsElement(ctx, kTargets, Load32(known + kShared), kSharedSize);
    }

    // Where they were seen last: {on what they stand, +4 the place, +28 the speed, .., +92 when, .., +100 (byte) dead, ..}
    inline uint32_t LastSeen(const PPCContext& ctx, uint32_t known)
    {
        const uint32_t own = Load32(known + kOwnRecord);
        return own != kNone ? TlsElement(ctx, kTrackings, own, kOwnSize) + 4 : SharedOf(ctx, known) + 84;
    }

    // What only an actor has that watches them itself, or 0: {.., +2 how well it sees them, .., +8 what it thinks that they do: 3 hide, ..,
    // +16 their place among those where one can stand, .., +24 where they hide, 16 bytes, ..}
    inline uint32_t OwnView(const PPCContext& ctx, uint32_t known)
    {
        const uint32_t own = Load32(known + kOwnRecord);
        const uint32_t record = own != kNone ? TlsElement(ctx, kTrackings, own, kOwnSize) : 0;
        return record != 0 ? record + 116 : 0;
    }

    // Skulls that the campaign's players have switched on
    enum Skull : uint32_t
    {
        kToughLuck = 2,  // enemies always get away: they dodge and hide each time, and not only by chance
        kCatch = 3,      // they throw grenades all the time
    };
    inline bool SkullIsOn(const PPCContext& ctx, Skull skull)
    {
        constexpr uint32_t kKindOfGame = 16, kCampaign = 1, kSkulls = 340;
        const uint32_t game = TlsSlot(ctx, kGame);
        return Load32(game + kKindOfGame) == kCampaign && (Load32(game + kSkulls) >> skull & 1) != 0;
    }

    // So many seconds in ticks of the game, rounded. (Call it with the rounding mode of the original: ppc::FlushModeOff)
    inline uint32_t Ticks(const PPCContext& ctx, double seconds)
    {
        return ToWhole(Single(ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4)) * seconds + Real(kHalf)));
    }
    // The time of the game in ticks
    inline uint32_t Now(const PPCContext& ctx) { return Load32(TlsSlot(ctx, kGameTime) + 12); }

    // The next of the game's own random numbers, from 0 to 1. They are the same each time a film is played
    inline double Random(const PPCContext& ctx) { return NextRandomUnit(TlsSlot(ctx, game::tls::kRandomState)); }
    // Something between two numbers of a tag, which stand next to each other. random: from 0 to 1
    inline double Between(double random, uint32_t from)
    {
        const double least = Real(from), most = Real(from + 4);
        return Single(random * Single(most - least) + least);
    }
}
