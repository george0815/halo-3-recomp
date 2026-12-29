// Finding the triangles of a level that can be seen: walks through the tree in which the physics library (Havok) keeps them.
//
// It calls other functions of the game or changes its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "cseries/whole_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(82157AF0, triangle_tree_find_inside_planes);
H3_GAME_FUNCTION(8260C210, havok_array_grow);  // makes a list of the library larger
PPC_EXTERN_FUNC(sub_8260BF00);  // makes a text that can be written into, bit by bit
PPC_EXTERN_FUNC(sub_8260C8F8);  // writes behind such a text
PPC_EXTERN_FUNC(sub_8260CEE0);  // ends it
PPC_EXTERN_FUNC(sub_826A7B58);  // adds the number of the last triangle of a branch to a list
PPC_EXTERN_FUNC(sub_826A8068);  // adds the number of the first one

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::AllOf;
    using h3::native::AllX;
    using h3::native::AllY;
    using h3::native::AllZ;
    using h3::native::Call;
    using h3::native::Dot4;
    using h3::native::Four;
    using h3::native::FourMode;
    using h3::native::FourZeros;
    using h3::native::GuestFrame;
    using h3::native::IsGreater;
    using h3::native::LoadFour;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    // The tree is a small program ("MOPP code"): commands of one byte with the numbers that they need. A command cuts the present box into two,
    // makes it smaller, or names a triangle. So only the boxes that matter have to be looked at.
    namespace command
    {
        enum : uint32_t
        {
            kEnd = 0,
            kFiner1 = 1, kFiner4 = 4,               // from here on the numbers are 1 to 4 bits finer. Three bytes: where that begins
            kSkip1 = 5, kSkip2 = 6, kSkip3 = 7,     // goes on so many bytes further on; how many is a number of 1, 2 or 3 bytes
            kAdd1 = 9, kAdd2 = 10, kSet4 = 11,      // changes the number that is added to those of all triangles
            kSplitX = 16, kSplitZ = 18,             // two halves along x, y or z: {where the first ends, where the second begins, where it goes on}
            kSlanted1 = 19, kSlanted10 = 28,        // two halves along a slanted plane: both are looked at with the whole box
            kSplitOnceX = 32, kSplitOnceZ = 34,     // as kSplitX, but both halves meet: {where, where it goes on}
            kSplitFarX = 35, kSplitFarZ = 37,       // as kSplitX, but with 2 bytes for where each of the halves goes on
            kCutX = 38, kCutZ = 40,                 // makes the box smaller along x, y or z: {from, to}
            kCutExactX = 41, kCutExactZ = 43,       // the same with 3 bytes for each number, counted from the beginning of the whole tree
            kTriangle0 = 48, kTriangle31 = 79,      // a triangle with a small number
            kTriangle1 = 80, kTriangle4 = 83,       // or with a number of 1 to 4 bytes
            kNote1 = 96, kNote2 = 100, kNote4 = 104, kLast = 107,  // sets a number that belongs to all triangles of the branch
        };
    }

    // Where in the tree a branch is
    namespace branch
    {
        enum : uint32_t { kFirstNumber = 0, kNote = 4, kCorner = 8, kSteps = 20, kSize = 24 };  // kCorner: x, y, z; a step has 1 << kSteps units
    }
    constexpr uint32_t kBoxEnd = 16, kBoxSize = 32;  // a box: {the smallest x, y, z, .., +16 the largest ones, ..}

    // The one who asks: {where the triangles are put, .., +16 how long a unit is, .., +32 where whole branches are put, .., +48 how many groups
    // of planes, +64 the planes, .., +576 the same with all directions made positive}. Four planes at once: {x, y, z, distance} of each
    constexpr uint32_t kUnit = 16, kWholeBranches = 32, kPlaneGroups = 48, kPlanes = 64, kPositivePlanes = 576, kGroupSize = 64;

    // A number of 1 to 4 bytes
    uint32_t NumberAt(uint32_t at, uint32_t bytes)
    {
        uint32_t number = 0;
        for (uint32_t i = 0; i < bytes; ++i)
            number = number << 8 | Load8(at + i);
        return number;
    }
    // Where a step lies along x, y or z (axis 0 to 2)
    float PlaceOfStep(uint32_t asker, uint32_t place, uint32_t axis, uint32_t step)
    {
        const uint32_t units = ShiftLeft(step, Load32(place + branch::kSteps)) + Load32(place + branch::kCorner + axis * 4);
        return float(Single(Single(ToReal(units)) * Real(asker + kUnit)));
    }

    // Makes a box smaller as long as the commands say so. Gives where it goes on
    bool IsCut(uint32_t code) { return code >= command::kCutX && code <= command::kCutExactZ; }
    uint32_t CutOnce(uint32_t asker, uint32_t place, uint32_t at, uint32_t box)
    {
        const uint32_t code = Load8(at);
        if (code < command::kCutExactX)
        {
            const uint32_t axis = code - command::kCutX;
            StoreFloat(box + axis * 4, PlaceOfStep(asker, place, axis, Load8(at + 1)));
            StoreFloat(box + kBoxEnd + axis * 4, PlaceOfStep(asker, place, axis, Load8(at + 2)));
            return at + 3;
        }
        const uint32_t axis = code - command::kCutExactX;
        StoreFloat(box + axis * 4, Single(Single(ToReal(NumberAt(at + 1, 3))) * Real(asker + kUnit)));
        StoreFloat(box + kBoxEnd + axis * 4, Single(Single(ToReal(NumberAt(at + 4, 3))) * Real(asker + kUnit)));
        return at + 7;
    }
    uint32_t CutAll(uint32_t asker, uint32_t place, uint32_t at, uint32_t box)
    {
        while (IsCut(Load8(at)))
            at = CutOnce(asker, place, at, box);
        return at;
    }

    // Where a box is, compared with all planes: the space that is looked for lies behind each of them
    enum class Where { kOutside, kInside, kPartly };
    Where CompareWithPlanes(PPCContext& ctx, uint32_t asker, uint32_t box)
    {
        const Four from = LoadFour(box), to = LoadFour(box + kBoxEnd);
        bool isInside = true;
        uint32_t i = 0;
        for (int32_t left = int32_t(Load32(asker + kPlaneGroups) - 1); left >= 0; --left, ++i)
        {
            const uint32_t planes = asker + kPlanes + i * kGroupSize, positive = asker + kPositivePlanes + i * kGroupSize;
            const FourMode fourMode(ctx);
            // Twice the distance of the middle of the box from each of the four planes, and twice how far the box reaches towards them
            const auto Along = [](uint32_t group, Four vector) {
                const Four xy = LoadFour(group + 16) * AllY(vector) + LoadFour(group) * AllX(vector);
                return LoadFour(group + 32) * AllZ(vector) + xy + LoadFour(group + 48);
            };
            const Four middle = Along(planes, from + to), reach = Along(positive, to - from);
            // Is something true for all four?
            const auto IsNegative = [](Four numbers) {
                const Four isTrue = IsGreater(FourZeros(), numbers) & AllOf(1.0f);
                return Dot4(isTrue, AllOf(1.0f))[0] == 4.0f;
            };
            if (!IsNegative(middle - reach))
                return Where::kOutside;
            isInside = isInside && IsNegative(middle + reach);
        }
        return isInside ? Where::kInside : Where::kPartly;
    }

    // Takes a whole branch without looking at it: a list gets its first and its last triangle
    uint32_t TakeBranch(PPCContext& ctx, uint8_t* base, uint32_t asker, uint32_t place, uint32_t at)
    {
        Call(ctx, base, sub_826A8068, asker + kWholeBranches, place, at);
        return Call(ctx, base, sub_826A7B58, asker + kWholeBranches, place, at);
    }

    // Tells the programmers that the tree can't be right
    uint32_t ReportWrongCommand(PPCContext& ctx, uint8_t* base, uint32_t text, uint32_t letters)
    {
        constexpr uint32_t kMessages = 0x827CE568, kIsAnError = 3, kNumberOfError = 0x1298FEDD, kLine = 301;
        constexpr uint32_t kWrongCommand = 0x82017600, kFile = 0x82017698;  // "Unknown command - This mopp data has been corrupted ..", ..
        Call(ctx, base, sub_8260BF00, text, letters, 512u);
        Call(ctx, base, sub_8260C8F8, text, kWrongCommand);
        const uint32_t messages = Load32(kMessages);
        CallMethod(ctx, base, messages, 8, kIsAnError, kNumberOfError, letters, kFile, kLine);
        return Call(ctx, base, sub_8260CEE0, text);
    }
}

// Finds the triangles of a tree that can lie in a space with flat sides, such as what a camera sees.
//   In:  r3 asker: what is looked for, and two lists for the answers: single triangles, and branches that lie inside with all their triangles
//          (see "The one who asks" above)
//        r4 place: which branch this is (see "branch" above)
//        r5 at: where the commands for it begin
//        r6 box: the box around it; it is used up
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82157AF0, triangle_tree_find_inside_planes, {
    using namespace command;
    const uint32_t asker = ctx.r3.u32, box = ctx.r6.u32;
    uint32_t place = ctx.r4.u32, at = ctx.r5.u32, last = asker;
    GuestFrame frame(ctx, base, 1344 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t ownPlace = frame.Address(0), secondBox = frame.Address(32);
    // The caller's place in the tree must stay as it is: change only a copy
    const auto CopyPlace = [&] {
        if (place != ownPlace)
            Copy(ownPlace, place, branch::kSize);
        place = ownPlace;
    };

    // Goes through the commands. It ends with a triangle, with a branch that is taken as a whole, or with nothing
    uint32_t triangle = 0;
    for (;;)
    {
        const uint32_t code = Load8(at);
        uint32_t first = 0, second = 0;  // after a cut into two halves: where each of them goes on
        if (code == kEnd)
            return last;

        // ---- where it goes on, and how the numbers are meant ----
        if (code >= kFiner1 && code <= kFiner4)
        {
            const uint32_t steps = Load32(place + branch::kSteps);
            for (uint32_t axis = 0; axis < 3; ++axis)
            {
                const uint32_t corner = branch::kCorner + axis * 4;
                Store32(ownPlace + corner, ShiftLeft(Load8(at + 1 + axis), steps) + Load32(place + corner));
            }
            Store32(ownPlace + branch::kSteps, steps - code);
            Store32(ownPlace + branch::kNote, Load32(place + branch::kNote));
            Store32(ownPlace + branch::kFirstNumber, Load32(place + branch::kFirstNumber));
            place = ownPlace;
            at += 4;
            continue;
        }
        if (code >= kSkip1 && code <= kSkip3)
        {
            const uint32_t bytes = code - kSkip1 + 1;
            at += NumberAt(at + 1, bytes) + 1 + bytes;
            continue;
        }
        if (code == kAdd1 || code == kAdd2 || code == kSet4)
        {
            const uint32_t bytes = code == kAdd1 ? 1 : code == kAdd2 ? 2 : 4, number = NumberAt(at + 1, bytes);
            CopyPlace();
            Store32(place + branch::kFirstNumber, code == kSet4 ? number : number + Load32(place + branch::kFirstNumber));
            at += 1 + bytes;
            continue;
        }
        if (code >= kNote1 && code <= kLast)
        {
            const uint32_t bytes = code < kNote2 ? 1 : code < kNote4 ? 2 : 4;
            Store32(ownPlace + branch::kNote + (code & 3) * 4, NumberAt(at + 1, bytes));
            const uint32_t note = Load32(ownPlace + branch::kNote);
            CopyPlace();
            Store32(place + branch::kNote, note);
            at += 1 + bytes;
            continue;
        }

        // ---- a triangle ----
        if (code >= kTriangle0 && code <= kTriangle31)
        {
            triangle = code - kTriangle0;
            break;
        }
        if (code >= kTriangle1 && code <= kTriangle4)
        {
            triangle = NumberAt(at + 1, code - kTriangle1 + 1);
            break;
        }

        // ---- a smaller box ----
        if (IsCut(code))
        {
            at = CutOnce(asker, place, at, box);
            // (Look at it only after the last cut)
            if (IsCut(Load8(at)))
                continue;
            const Where where = CompareWithPlanes(ctx, asker, box);
            if (where == Where::kOutside)
                return last;
            if (where == Where::kInside)
                return TakeBranch(ctx, base, asker, place, at);
            continue;
        }

        // ---- two halves ----
        if (code >= kSlanted1 && code <= kSlanted10)
        {
            const uint32_t skip = Load8(at + 3);
            Copy(secondBox, box, kBoxSize);
            last = Call(ctx, base, triangle_tree_find_inside_planes, asker, place, at + 4, secondBox);
            at += skip + 4;
            continue;
        }
        // The first half gets another end, and the second one another beginning
        if (code >= kSplitX && code <= kSplitZ)
        {
            const uint32_t axis = code - kSplitX;
            Copy(secondBox, box, kBoxSize);
            StoreFloat(box + kBoxEnd + axis * 4, PlaceOfStep(asker, place, axis, Load8(at + 1)));
            StoreFloat(secondBox + axis * 4, PlaceOfStep(asker, place, axis, Load8(at + 2)));
            first = at + 4;
            second = first + Load8(at + 3);
        }
        else if (code >= kSplitOnceX && code <= kSplitOnceZ)
        {
            const uint32_t axis = code - kSplitOnceX, step = Load8(at + 1);
            Copy(secondBox, box, kBoxSize);
            const float from = PlaceOfStep(asker, place, axis, step), to = PlaceOfStep(asker, place, axis, step + 1);
            StoreFloat(secondBox + axis * 4, from);
            StoreFloat(box + kBoxEnd + axis * 4, to);
            first = at + 3;
            second = first + Load8(at + 2);
        }
        else if (code >= kSplitFarX && code <= kSplitFarZ)
        {
            const uint32_t axis = code - kSplitFarX;
            Copy(secondBox, box, kBoxSize);
            StoreFloat(box + kBoxEnd + axis * 4, PlaceOfStep(asker, place, axis, Load8(at + 1)));
            StoreFloat(secondBox + axis * 4, PlaceOfStep(asker, place, axis, Load8(at + 2)));
            first = at + 7 + NumberAt(at + 3, 2);
            second = at + 7 + NumberAt(at + 5, 2);
        }
        else
        {
            // Not a command. (The original goes on with the same one again and again, and so never comes to an end)
            last = ReportWrongCommand(ctx, base, frame.Address(512), frame.Address(560));
            continue;
        }

        // Each half may begin with commands that make its box smaller. Then: is it in view?
        first = CutAll(asker, place, first, box);
        second = CutAll(asker, place, second, secondBox);
        const Where whereSecond = CompareWithPlanes(ctx, asker, secondBox);
        if (whereSecond == Where::kInside)
            last = TakeBranch(ctx, base, asker, place, second);
        const Where whereFirst = CompareWithPlanes(ctx, asker, box);
        if (whereFirst == Where::kInside)
            last = TakeBranch(ctx, base, asker, place, first);

        // Go on with what lies partly in view. For two halves this function calls itself
        if (whereFirst == Where::kPartly)
        {
            if (whereSecond == Where::kPartly)
                last = Call(ctx, base, triangle_tree_find_inside_planes, asker, place, second, secondBox);
            at = first;
        }
        else if (whereSecond == Where::kPartly)
        {
            Copy(box, secondBox, kBoxSize);
            at = second;
        }
        else
        {
            return last;
        }
    }

    // Put the triangle's number behind the others: {the numbers, +4 how many, +8 for how many there is room}
    const uint32_t list = Load32(asker), number = Load32(place + branch::kFirstNumber) + triangle;
    if (Load32(list + 4) == (Load32(list + 8) & 0x3FFFFFFF))
        last = Call(ctx, base, havok_array_grow, list, 4u);
    Store32(Load32(list) + Load32(list + 4) * 4, number);
    Store32(list + 4, Load32(list + 4) + 1);
    return last;
})
