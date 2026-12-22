// What a vehicle's definition says about its size.
//
// It reads the definition (a "tag" of the group 'vehi') from the copy that this project has unpacked into C++
// structures (host::vehicle), so its fields have names.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "objects/object_access.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kVehicleGroup = 0x76656869;  // 'vehi'
}

// Gives how large a vehicle is.
//   In:  r3 vehicle
//   Out: r3 = 1 for a small one, 2 for a large one
// (name unconfirmed)
H3_REPLACE_INT(8251B568, vehicle_get_size_class, {
    // Every object knows its definition; the lower 16 bits are its place in the table
    uint32_t definition = h3::native::objects::ObjectDefinition(ctx, ctx.r3.u32);
    const host::vehicle* vehicle = h3::native::tags::TagPartBySlot<host::vehicle>(definition & 0xFFFF, kVehicleGroup);
    // Not a vehicle: let the original function handle it
    if (!vehicle)
        return std::nullopt;
    return vehicle->vehicle_size > 0 ? 2u : 1u;
})

#endif
