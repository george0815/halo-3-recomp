// What the definition of a unit (a biped, vehicle or giant) says about its seats.
//
// These functions read the definition ("tag") from the copy that this project has unpacked into C++ structures, so its
// fields have names. The definitions of all three kinds contain the same part, 'unit'. When our copy can't answer, they
// let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "objects/object_access.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kUnitGroup = 0x756E6974;  // 'unit'

    // The unit part of an object's definition, or nullptr.
    const host::unit_struct_definition* UnitDefinition(const PPCContext& ctx, uint32_t object)
    {
        uint32_t definition = h3::native::objects::ObjectDefinition(ctx, object);
        return h3::native::tags::TagPartBySlot<host::unit_struct_definition>(definition & 0xFFFF, kUnitGroup);
    }
}

// Whether a seat of a unit has a certain flag: for the driver, for the gunner, and so on.
//   In:  r3 unit; r4 seat; r5 which flag (number of the bit)
//   Out: r3 = 1 or 0; 0 for a seat that doesn't exist
// (name unconfirmed)
H3_REPLACE_INT(82327B38, unit_seat_test_flag, {
    const host::unit_struct_definition* unit = UnitDefinition(ctx, ctx.r3.u32);
    if (!unit)
        return std::nullopt;
    int32_t seat = int16_t(ctx.r4.u32);
    if (seat < 0 || seat >= unit->seats.storedCount)
        return 0u;
    // Our copy doesn't have this one
    if (seat >= unit->seats.count)
        return std::nullopt;
    // The PowerPC gives 0 for a shift of 32 or more; C++ doesn't promise that
    uint32_t shift = ctx.r5.u32 & 63;  // slw: shifts of 32-63 give 0
    uint32_t bit = shift < 32 ? 1u << shift : 0u;
    return (unit->seats[seat].flags & bit) ? 1u : 0u;
})

// Finds the driver's seat of a vehicle.
//   In:  r3 unit
//   Out: r3 = the first seat with the driver flag, or -1
// (name unconfirmed)
H3_REPLACE_INT(82327AB0, unit_find_driver_seat, {
    const host::unit_struct_definition* unit = UnitDefinition(ctx, ctx.r3.u32);
    if (!unit)
        return std::nullopt;
    constexpr uint32_t kSeatDriver = 1u << 2;
    const auto& seats = unit->seats;
    if (seats.storedCount <= 0)
        return 0xFFFFFFFFu;
    // Our copy doesn't have them all
    if (seats.storedCount > seats.count)
        return std::nullopt;
    // The original counts with a 16-bit index: fine for any real block.
    for (int32_t i = 0; i < seats.count; i++)
        if (seats[i].flags & kSeatDriver)
            return uint32_t(i);
    return 0xFFFFFFFFu;
})

#endif
