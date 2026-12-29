// Small helpers for functions that do something with all characters of the AI, or all squads, that a script means.
//
//   using namespace h3::native::ai::all_actors;

#pragma once

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"

#include <cstdint>

PPC_EXTERN_FUNC(sub_820D4F60);  // ai_reference_search_begin
PPC_EXTERN_FUNC(sub_820D5040);  // squad_actors_iterator_next
PPC_EXTERN_FUNC(sub_825061D8);  // ai_reference_iterator_new
PPC_EXTERN_FUNC(sub_825063C0);  // squad_iterator_next_filtered

namespace h3::native::ai::all_actors
{
    // A script names those whom it means with one number. The upper three bits say what kind of thing it is, the others which one
    enum Meaning : uint32_t { kOneSquad = 1, kSquadGroup = 2, kOneActor = 3, kStartingPlace = 4, kTaskOfObjective = 5 };
    inline uint32_t MeaningOf(uint32_t ai) { return ai >> 29; }

    // Calls each(actor) for all actors that are meant; actor is the address of its data, and its handle is the first word at room then.
    // room: 96 bytes on the stack for the search
    template <typename Each>
    void ForEachActor(PPCContext& ctx, uint8_t* base, uint32_t ai, uint32_t room, Each each)
    {
        Call(ctx, base, sub_820D4F60, ai, room);
        while (const uint32_t actor = Call(ctx, base, sub_820D5040, room))
            each(actor);
    }

    // The same for squads: each(squad, handle). room: 48 bytes on the stack {.., +24 the squad's handle, ..}
    template <typename Each>
    void ForEachSquad(PPCContext& ctx, uint8_t* base, uint32_t ai, uint32_t room, Each each)
    {
        Call(ctx, base, sub_825061D8, ai, room);
        while (const uint32_t squad = Call(ctx, base, sub_825063C0, room))
            each(squad, objects::Load32(room + 24));
    }

    // The first creature of the swarm that an actor steers, or kNone. actor: the address of its data {.., +24 the swarm}
    inline uint32_t FirstCreature(const PPCContext& ctx, uint32_t actor)
    {
        using namespace objects::call_helpers;
        constexpr uint32_t kSwarmSize = 52;
        const uint32_t swarm = objects::Load32(actor + 24);
        return swarm != kNone ? objects::Load32(TlsElement(ctx, game::tls::kSwarms, swarm, kSwarmSize) + 24) : kNone;
    }

    // The next one of the same swarm, or kNone. creature: the handle of one of them
    inline uint32_t NextCreature(const PPCContext& ctx, uint32_t creature)
    {
        using namespace objects::call_helpers;
        // +368 says who moves it: 0 its swarm. +374 is the place of the data that only animals have
        constexpr uint32_t kMovedBy = 368, kAnimalPart = 374;
        const uint32_t data = Data(ctx, creature);
        if (objects::Load32(data + kMovedBy) != 0)
            return kNone;
        const uint32_t part = SignedShort(data + kAnimalPart) + data;
        return part != 0 ? objects::Load32(part + 12) : kNone;
    }
}
