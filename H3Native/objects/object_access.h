// Getting at the game's objects and players.
//
// Both are in arrays, and the current thread's list of addresses says where these are (guest_call.h and README.md
// explain that). For each object the array has 16 bytes, and at +12 the address of its data; the data begins with
// the handle of its definition. A player has 880 bytes; at +40 is the unit that they play.
//
// A handle has two halves: the lower one is the number in the array. Like the game's own functions, these only use
// that, and don't check whether the object still exists.

#pragma once

#include "memory.h"

#include <ppc_recomp_shared.h>

#include <cstdint>

namespace h3::native::objects
{
    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kTlsObjects = 168;
    constexpr uint32_t kTlsPlayers = 96;
    constexpr uint32_t kDataArrayElements = 68;  // data array header: guest address of the elements
    constexpr uint32_t kObjectHeaderBytes = 16;
    constexpr uint32_t kObjectHeaderData = 12;
    constexpr uint32_t kPlayerBytes = 880;
    constexpr uint32_t kPlayerUnit = 40;
    // A unit's four weapons (handles, NONE for an empty place)
    constexpr uint32_t kUnitWeapons = 608;
    constexpr uint32_t kUnitWeaponSlots = 4;

    // Reads 32 bits; the bytes are turned round on the way
    inline uint32_t Load32(uint32_t address) { return GuestRef<uint32_t>(address); }

    // Where an element of one of the game's arrays is, by its number
    inline uint32_t DataArrayElement(const PPCContext& ctx, uint32_t tlsSlot, uint32_t index, uint32_t elementBytes)
    {
        uint32_t array = Load32(Load32(ctx.r13.u32) + tlsSlot);
        return Load32(array + kDataArrayElements) + (index & 0xFFFF) * elementBytes;
    }

    // Where an object's data is, from its handle
    inline uint32_t ObjectData(const PPCContext& ctx, uint32_t object)
    {
        return Load32(DataArrayElement(ctx, kTlsObjects, object, kObjectHeaderBytes) + kObjectHeaderData);
    }
    // The handle of an object's definition: the first word of its data
    inline uint32_t ObjectDefinition(const PPCContext& ctx, uint32_t object) { return Load32(ObjectData(ctx, object)); }

    // Where a player's data is, by the player's number
    inline uint32_t PlayerAddress(const PPCContext& ctx, uint32_t player)
    {
        return DataArrayElement(ctx, kTlsPlayers, player, kPlayerBytes);
    }
}
