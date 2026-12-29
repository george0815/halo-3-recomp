// Going through the lists of objects that scripts use, such as "all units of this squad".
//
//   using namespace h3::native::object_lists;

#pragma once

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"

#include <cstdint>

PPC_EXTERN_FUNC(sub_82120570);  // object_list_get_next

namespace h3::native::object_lists
{
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Calls each(object) for all objects of a list. A list is a chain of entries: {.., +4 the object, +8 the next entry}.
    // list: its handle, or kNone. cursor: 4 bytes on the stack for the search
    template <typename Each>
    void ForEachObject(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t cursor, Each each)
    {
        constexpr uint32_t kListSize = 12, kFirstEntry = 8, kObject = 4, kNext = 8;
        constexpr uint32_t kEntrySize = 36, kEntries = 68;  // in the table of all entries: the size of one, and where they are
        if (list == kNone)
            return;
        Store32(cursor, Load32(TlsElement(ctx, game::tls::kObjectLists, list, kListSize) + kFirstEntry));
        uint32_t object = Call(ctx, base, sub_82120570, list, cursor), next = Load32(cursor);
        while (object != kNone)
        {
            each(object);
            if (next == kNone)
                break;
            const uint32_t table = TlsSlot(ctx, game::tls::kObjectListEntries);
            const uint32_t entry = Load32(table + kEntries) + uint32_t(uint16_t(next)) * Load32(table + kEntrySize);
            next = Load32(entry + kNext);
            object = Load32(entry + kObject);
        }
    }

    // The data of a unit (a character, a vehicle or a giant), or 0 if the object no longer exists or is something else
    inline uint32_t FindUnit(const PPCContext& ctx, uint32_t object)
    {
        constexpr uint32_t kCount = 56, kEntrySize = 36, kEntries = 68, kUnitTypes = 0x1003;  // one bit for each type: 0, 1 and 12
        const uint32_t table = TlsSlot(ctx, game::tls::kObjects), index = uint16_t(object);
        if (object == kNone || int32_t(index) >= int32_t(Load32(table + kCount)))
            return 0;
        // The upper half of a handle is a mark. The place may have been given to another object since
        const uint32_t entry = Load32(table + kEntries) + index * Load32(table + kEntrySize), mark = SignedShort(entry);
        if (mark == 0 || mark != uint32_t(int32_t(object) >> 16) || (ShiftBit(Load8(entry + 3)) & kUnitTypes) == 0)
            return 0;
        return Load32(entry + 12);
    }
}
