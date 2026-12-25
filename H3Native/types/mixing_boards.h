// How several animations play on one body at the same time. The game calls this a "mixing board", like the one for sound with its sliders.
//
// A brute that runs, aims to the left, flinches and talks plays four animations at once. The main one (running) is in the animation state
// itself. All others have a fixed place on the mixing board, and a weight says how much each of them counts.
//
// There are three boards: for bipeds, for vehicles and for giants (Scarabs). The animation state says at +116 which one it has. The data
// begins at +176 of the animation state, and has five kinds of entries, one kind after the other:
//
//   weights   12 bytes   how much something counts, 0 to 8192 (= all): {+0 now, +2 from, +4 and +6 how far on its way, +9 where it goes to:
//                        1 nothing, 2 half, 3 all, +10 and +11 as below}
//   overlays  52 bytes   animations on top of the main one, such as flinching or throwing a grenade: a channel like the main one
//   values    24 bytes   poses that a number leads through, and where the hands hold the weapon
//   aims      52 bytes   poses for all directions, of which the right one is chosen by two angles: {+20 to the side, +24 up, +28 and +32
//                        the angles where they go to}
//   faces     92 bytes   speaking and blinking; only bipeds have one
//
// Each entry can depend on a weight: one byte says how (0 not, 1 it counts as much as the weight, 2 as much as the rest of it), and another
// one which weight. So "weapon_up" and "weapon_down" both use the weight weapon_down, one of them the rest: when a character lowers its weapon,
// only that single number changes. A weight can depend on another one in the same way. In overlays, values, aims and faces, the two
// bytes are +16 (how) and +15 (which).
//
// The address of an entry is: animation state + 176 + where its kind begins + number * size. The compiler made that shorter in places, so the
// code has things like "(size + 44) * 4", which is 176 and four times the size: entry 4.
//
// All names of the entries are in the game's own data.

#pragma once

#include <cstdint>

namespace h3::native::mixing_boards
{
    // The three boards, 300 bytes each: {+0 its name, +4 how many bytes its data has,
    //   +8 function: sets which entry depends on which weight, +12 function: all weights go to nothing,
    //   +16 function: chooses the animations that go with how the object stands and what it holds,
    //   +20 where the weights begin, +24 how many, +28/+32 the overlays, +36/+40 the values, +44/+48 the aims, +52/+56 the faces,
    //   then the names of the entries: +60 weights, +108 overlays, +156 values, +204 aims, +252 faces}
    constexpr uint32_t kBoards = 0x8279D458;
    constexpr uint32_t kBoardSize = 300;
    // How big an entry of each of the five kinds is: {weight, overlay, value, aim, face}
    constexpr uint32_t kEntrySizes = 0x8273DDF4;
    // What the four goals of a weight mean: nothing (twice), half (4096), all (8192)
    constexpr uint32_t kWeightGoals = 0x8279D7DC;

    // The weights. All boards have the first five
    enum : uint32_t
    {
        kAimOn = 0,
        kLookOn = 1,
        kOverlayOn = 2,
        kWeaponDown = 3,    // how far the weapon is lowered
        kUseLookDown = 4,   // looks with the pose for a lowered weapon
        // Bipeds
        kWeaponIk = 5,      // the other hand holds on to the weapon ("inverse kinematics": the arm follows the hand)
        kModeIk = 6,        // the hands hold on to something of the vehicle
        kPendulumOn = 7,
        // Giants
        kGiantSpeed = 5,    // how fast it walks
        kBuckle = 6,        // how far the knees have given way
        kBuckleOverlay = 7,
    };

    // The overlays
    enum : uint32_t
    {
        kPrimary = 0,
        kSecondary = 1,
        kOverlay = 2,
        kBuckleAnimation = 3,  // giants only ("buckle_overlay")
    };

    // The values. All boards have the first three
    enum : uint32_t
    {
        kAccelX = 0,  // leans because of its acceleration
        kAccelY = 1,
        kAccelZ = 2,
        // Bipeds: where the arms and hands are for the weapon in the right (1) and left (2) hand
        kOffset1 = 3,
        kOffset2 = 4,
        kGrip1 = 5,
        kGrip2 = 6,
    };

    // The aims
    enum : uint32_t
    {
        kAimWeaponUp = 0,
        kAimWeaponDown = 1,
        kLook = 2,
        kLookWeaponDown = 3,
        kPendulum = 4,  // bipeds only: hangs and swings
    };
}
