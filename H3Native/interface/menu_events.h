// What happened, for the pages of the menus: an event is a small record that goes from the page to its lit part and back, until somebody uses it
// (screen_handle_event). menu_event_construct_button (82483130) makes one for each press of a button and each push of a stick:
//   {.., +16 which controller, +20 the place on the screen, +24 what was done, +28 which button, +32 how far}
// The names are not the game's own; the numbers come from what the pages do with them.

#pragma once

#include <cstdint>

namespace h3::native::interface::menu_events
{
    inline constexpr uint32_t kController = 16, kInput = 24, kButton = 28;

    // What was done (+24). The first four are the cross and the left stick; the same four follow for the right stick (5 to 8)
    inline constexpr uint32_t kUp = 1;
    inline constexpr uint32_t kLeft = 2;
    inline constexpr uint32_t kDown = 3;
    inline constexpr uint32_t kRight = 4;
    inline constexpr uint32_t kButtonPressed = 13;

    // Which button (+28), after kButtonPressed
    inline constexpr uint32_t kA = 0;
    inline constexpr uint32_t kB = 1;
    inline constexpr uint32_t kX = 2;
    inline constexpr uint32_t kY = 3;
    inline constexpr uint32_t kLeftBumper = 4;
    inline constexpr uint32_t kRightBumper = 5;
    inline constexpr uint32_t kLeftTrigger = 6;   // a page of a list back
    inline constexpr uint32_t kRightTrigger = 7;  // a page forward
    inline constexpr uint32_t kStart = 12;
    inline constexpr uint32_t kBack = 13;
}
