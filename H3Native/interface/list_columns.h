// A small helper for the lists in the menus. The game asks each list which columns it has. A column is the name (string id) of
// something that every line can tell: its title, its picture, whether it is locked, and so on.
//
//   using h3::native::menu_lists::AddColumns;

#pragma once

#include "objects/call_helpers.h"

#include <cstdint>
#include <initializer_list>

namespace h3::native::menu_lists
{
    // Writes some more columns behind those that are already there.
    // columns: where the game wants the names; countAt: where it keeps how many there are
    inline void AddColumns(uint32_t columns, uint32_t countAt, std::initializer_list<uint32_t> names)
    {
        using objects::Load32;
        for (const uint32_t name : names)
        {
            // The count is read again after the name was written, as in the original
            objects::call_helpers::Store32(columns + Load32(countAt) * 4, name);
            objects::call_helpers::Store32(countAt, Load32(countAt) + 1);
        }
    }
}
