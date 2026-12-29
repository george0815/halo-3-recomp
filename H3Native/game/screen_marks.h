// The marks that a match draws over things on a player's screen: a flag, the hill, the place where a bomb has to go.
//
// The rules of a match fill in a mark in their own memory and hand it to ShowMark. The display keeps up to 20 marks for each of the four
// parts of the screen, and draws them in every picture.

#pragma once

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"

PPC_EXTERN_FUNC(sub_82133240);  // keyed_record_store

namespace h3::native::game::marks
{
    // What is where in a mark, in bytes
    enum Field : uint32_t
    {
        kObject = 0,     // the thing or the player under the mark; 0 for a mere place
        kKind = 4,
        kPicture = 8,    // the picture, or kNone
        kWhose = 12,     // decides the color
        kBits = 16,      // what else is drawn (0x20: this player is aimed at)
        kHowClear = 20,  // 1 = seen fully, 0 = not at all
        kLetters = 24,   // up to three letters, 2 bytes each
        kPlace = 32      // x, y and z
    };

    // kKind: 0 for a friend and 1 for an enemy, or
    constexpr uint32_t kThingOrPlace = 2;

    // kPicture
    enum Picture : uint32_t
    {
        kGoal = 4,  // where somebody has to go
        kFlag = 6,
        kBall = 7,
        kHill = 8,
        kClosedTerritory = 10,
        kFirstTerritory = 11  // and the following ones: the number of the territory
    };

    // kWhose
    enum Whose : uint32_t
    {
        kOwn = 0,
        kNobodys = 1,
        kOfOthers = 2
    };

    // Puts a mark on a player's screen (0 to 3; with any other number nothing happens)
    [[gnu::always_inline]] inline void ShowMark(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t mark)
    {
        constexpr uint32_t kScreenCount = 4, kBytesOfScreen = 0x2880, kMarks = 5684;
        if (screen < kScreenCount)
        {
            const uint32_t display = objects::TlsSlot(ctx, tls::kChudUserData) + screen * kBytesOfScreen;
            Call(ctx, base, sub_82133240, display + kMarks, mark);
        }
    }
}
