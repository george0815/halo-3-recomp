// widget_kinds.h: the kinds of parts that a menu page is made of. Pages look for their parts by kind and name.
#pragma once

#include <cstdint>

namespace h3::native::interface::widgets
{
    inline constexpr uint32_t kText = 0;
    inline constexpr uint32_t kPicture = 1;
    inline constexpr uint32_t kModel = 2;      // a figure, such as the player on the page with the armor
    inline constexpr uint32_t kGroup = 3;      // several parts that are shown and hidden together
    inline constexpr uint32_t kButtonKey = 4;  // the line at the bottom that tells what each button does
    inline constexpr uint32_t kLine = 5;       // one line of a list
    inline constexpr uint32_t kList = 7;
    inline constexpr uint32_t kScreen = 8;  // a whole page
}
