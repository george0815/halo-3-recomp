// The way back from the screen to the world, the camera of the loading picture, and drawing a movie.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8214D9D0, device_set_constants);
H3_GAME_FUNCTION(8214DE98, device_begin_command_list);
H3_GAME_FUNCTION(8217F118, textures_clear_all);
H3_GAME_FUNCTION(8218B4D0, real_argb_color_to_pixel32);
H3_GAME_FUNCTION(8218F648, draw_depth_corners);
H3_GAME_FUNCTION(8218FF60, screen_area_draw_color);
H3_GAME_FUNCTION(8220F778, water_choose_shaders_and_textures);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(824549E8, angle_get_sine_and_cosine);
H3_GAME_FUNCTION(82454B58, matrix_look_along);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using h3::native::AllOf;
    using h3::native::Arrange;
    using h3::native::Choose;
    using h3::native::Dot4;
    using h3::native::FirstHalves;
    using h3::native::Four;
    using h3::native::FourMode;
    using h3::native::IsEqual;
    using h3::native::LoadFour;
    using h3::native::MakeFour;
    using h3::native::OneOver;
    using h3::native::SecondHalves;
    using h3::native::StoreFour;
    using h3::native::ToRegister;
    using h3::native::With;
    using objects::LoadFloat;

    using namespace h3::native;
    using h3::native::cseries::atomics::Exchange;


    // ---- matrices ----

    // {the four rows}, or the four columns
    struct Matrix
    {
        Four rows[4];
    };

    // The columns become the rows
    Matrix TurnOver(const Matrix& m)
    {
        const Four a = FirstHalves(m.rows[0], m.rows[2]), b = FirstHalves(m.rows[1], m.rows[3]);
        const Four c = SecondHalves(m.rows[0], m.rows[2]), d = SecondHalves(m.rows[1], m.rows[3]);
        return {{FirstHalves(a, b), SecondHalves(a, b), FirstHalves(c, d), SecondHalves(c, d)}};
    }

    // First `first`, then `second`
    Matrix Together(const Matrix& first, const Matrix& second)
    {
        const Matrix columns = TurnOver(second);
        Matrix result;
        for (uint32_t i = 0; i < 4; ++i)
        {
            const auto Number = [&](uint32_t column) { return Dot4(first.rows[i], columns.rows[column]); };
            result.rows[i] = FirstHalves(FirstHalves(Number(0), Number(2)), FirstHalves(Number(1), Number(3)));
        }
        return result;
    }

    // The four numbers one by one
    struct Numbers
    {
        float x, y, z, w;
        explicit Numbers(Four four)
        {
            alignas(16) float all[4];
            simde_mm_store_ps(all, four.lanes);
            x = all[0], y = all[1], z = all[2], w = all[3];
        }
    };

    // c - a * b
    Four Less(Four c, Four a, Four b) { return -(a * b - c); }

    // Two registers with 8 bytes each
    Four FromTwo(uint64_t first, uint64_t second)
    {
        return Four::FromBits(simde_mm_setr_epi32(int(first >> 32), int(first), int(second >> 32), int(second)));
    }

    // {a.x, a.z, b.x, b.z}, and the others {a.y, a.w, b.y, b.w}
    Four Even(Four a, Four b) { return With<"zw">(Arrange<"xzxz">(a), Arrange<"xzxz">(b)); }
    Four Odd(Four a, Four b) { return With<"zw">(Arrange<"ywyw">(a), Arrange<"ywyw">(b)); }

    // One of the four rows, from the other columns. one: one of them; near, far, both: products of the two others, taken apart.
    // The first and the third row need the numbers in another order than the second and the fourth one
    Four OddRow(Four one, const Numbers& near, float bothFirst, float bothSecond)
    {
        const Four minus = MakeFour(0.0f, -0.0f, 0.0f, -0.0f);
        const Four begin = Arrange<"yzxy">(one) * MakeFour(bothSecond, near.y, near.w, near.x);
        const Four middle = Less(begin, Arrange<"zwyz">(one), MakeFour(near.w, near.x, near.y, bothFirst));
        return (Arrange<"wxwx">(one) ^ minus) * MakeFour(near.z, bothSecond, bothFirst, near.z) + middle;
    }
    Four EvenRow(Four one, const Numbers& near, float bothFirst, float bothSecond)
    {
        const Four minus = MakeFour(-0.0f, 0.0f, -0.0f, 0.0f);
        const Four begin = Arrange<"zxyx">(one) * MakeFour(near.w, bothSecond, near.y, near.z);
        const Four middle = Less(begin, Arrange<"wzwy">(one), MakeFour(near.z, near.y, bothFirst, near.x));
        return (Arrange<"ywxz">(one) ^ minus) * MakeFour(bothSecond, near.x, near.w, bothFirst) + middle;
    }
}

// Makes the matrix that undoes another one. The matrix comes in six registers and on the stack, 64 bytes.
//   In:  r3 to: gets the result, four rows of four numbers
//        r4 determinantAt: gets the determinant, four times. If it is 0, there is no such matrix
//   Out: r3 = where the result is
H3_REPLACE_INT(8244C9C8, matrix4x4_inverse, {
    const uint32_t to = ctx.r3.u32, determinantAt = ctx.r4.u32;
    FourMode fourMode(ctx);
    // The last row is on the stack
    const Matrix columns = TurnOver({{FromTwo(ctx.r5.u64, ctx.r6.u64), FromTwo(ctx.r7.u64, ctx.r8.u64), FromTwo(ctx.r9.u64, ctx.r10.u64),
                                      LoadFour(ctx.r1.u32 + 80)}});
    const Four x = columns.rows[0], y = columns.rows[1], z = columns.rows[2], w = columns.rows[3];

    // Products of two columns, crosswise
    const Numbers zw(Less(Arrange<"xxyy">(z) * Arrange<"zwzw">(w), Arrange<"zwzw">(z), Arrange<"xxyy">(w)));
    const Numbers xy(Less(Arrange<"xxyy">(x) * Arrange<"zwzw">(y), Arrange<"zwzw">(x), Arrange<"xxyy">(y)));
    const Numbers both(Less(Even(z, x) * Odd(w, y), Odd(z, x), Even(w, y)));
    const Four first = OddRow(y, zw, both.x, both.y), second = EvenRow(x, zw, both.x, both.y);
    const Four third = OddRow(w, xy, both.z, both.w), fourth = EvenRow(z, xy, both.z, both.w);

    const Four determinant = Dot4(first, x), one = AllOf(1.0f);
    StoreFour(determinantAt, determinant);
    // 1 / determinant. The console only knows it roughly, so the original makes it better twice
    const Four rough = OneOver(determinant);
    const Four better = rough * Less(one, determinant, rough) + rough;
    const Four best = better * Less(one, determinant, better) + better;
    const Four share = Choose(rough, best, IsEqual(better, better));
    StoreFour(to, first * share);
    StoreFour(to + 16, second * share);
    StoreFour(to + 32, third * share);
    StoreFour(to + 48, fourth * share);
    return to;
})

// Sets the camera for the ring that is drawn while a level loads, and gives it to the shaders.
//   In:  r3 ring: isn't used
//        r4 from: where the camera is
//        r5 to: what it looks at
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82451878, loading_ring_set_camera, {
    constexpr uint32_t kHalfAngle = 0x82000974, kDepth = 0x8205884C, kDepthAdded = 0x82058848;  // 30 degrees
    constexpr uint32_t kNormalScreen = 0x82025888, kWideScreen = 0x8202588C;                     // 4:3 and 16:9
    constexpr uint32_t kFirstRow = 4, kRows = 4, kCameraPlace = 2080;
    const uint32_t from = ctx.r4.u32, to = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400 - 80);
    const auto Vector = [](uint32_t at) { return MakeFour(LoadFloat(at), LoadFloat(at + 4), LoadFloat(at + 8), 0.0f); };
    const Four place = Vector(from), target = Vector(to);
    Four direction;
    {
        FourMode fourMode(ctx);
        direction = target - place;
    }
    const uint32_t placeAt = frame.Address(48), matrixAt = frame.Address(64), sineAt = frame.Address(24), cosineAt = frame.Address(28);
    StoreFour(placeAt, place);
    ToRegister(ctx.v1, place);
    ToRegister(ctx.v2, direction);
    ToRegister(ctx.v3, MakeFour(0.0f, 1.0f, 0.0f, 0.0f));
    const uint32_t view = Call(ctx, base, matrix_look_along, matrixAt);
    const Matrix look = {{LoadFour(view), LoadFour(view + 16), LoadFour(view + 32), LoadFour(view + 48)}};

    // How things that are far away get smaller
    const bool isWide = Load32(Call(ctx, base, video_mode_get) + 12) != 0;
    const double shape = Real(isWide ? kWideScreen : kNormalScreen);
    ctx.f1.f64 = Real(kHalfAngle);
    Call(ctx, base, angle_get_sine_and_cosine, sineAt, cosineAt);
    const double height = Single(Real(cosineAt) / Real(sineAt)), width = Single(height / shape);
    const Matrix picture = {{MakeFour(float(width), 0.0f, 0.0f, 0.0f), MakeFour(0.0f, float(height), 0.0f, 0.0f),
                             MakeFour(0.0f, 0.0f, LoadFloat(kDepth), 1.0f), MakeFour(0.0f, 0.0f, LoadFloat(kDepthAdded), 0.0f)}};
    {
        // The ring itself stands where it is: the first matrix changes nothing
        FourMode fourMode(ctx);
        const Matrix same = {{MakeFour(1.0f, 0.0f, 0.0f, 0.0f), MakeFour(0.0f, 1.0f, 0.0f, 0.0f), MakeFour(0.0f, 0.0f, 1.0f, 0.0f),
                              MakeFour(0.0f, 0.0f, 0.0f, 1.0f)}};
        const Matrix all = TurnOver(Together(Together(same, look), picture));
        for (uint32_t i = 0; i < 4; ++i)
            StoreFour(matrixAt + i * 16, all.rows[i]);
    }
    const uint32_t result = Call(ctx, base, device_set_constants, Load32(kDevice), kFirstRow, matrixAt, kRows,
        h3::native::Whole{uint64_t(1) << 62});
    const uint32_t device = Load32(kDevice);
    Copy(device + kCameraPlace, placeAt, 16);
    Store64(device, Load64(device) | uint64_t(1) << 61);
    return result;
})

// Draws the present picture of a movie into an area of the screen.
//   In:  r3 area: {top, left, bottom, right}, 2 bytes each
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8220FA18, movie_draw_picture, {
    // {(byte) it runs, +1 (byte) it has a picture, .., +32 options, .., +320 how much is seen, .., +360 (byte) for each of the two
    // pictures: it is in use, .., +572 for each picture 216 bytes, .., +816 which picture is shown, .., +952 which one is free}
    constexpr uint32_t kMovie = 0x829E7980, kShowsKept = 1 << 8, kIsNotFaded = 1 << 10, kPictureSize = 216;
    constexpr uint32_t kScreenWidth = 0x8273A248, kScreenHeight = 0x8273A24C, kTwo = 0x820242D8, kShift = 0x82000AA8;
    constexpr uint32_t kScaleX = 0x82737504, kScaleY = 0x82737508, kMoveX = 0x828C4830, kMoveY = 0x828C4834;
    enum { kTop = 0, kLeft = 2, kBottom = 4, kRight = 6 };
    const uint32_t area = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304 - 80);
    const uint32_t shown = (Load32(kMovie + 32) & kShowsKept) != 0 ? Load32(kMovie + 816) : Load32(TlsSlot(ctx, tls::kBinkGameState));
    if (Load8(kMovie + 1) == 0 || Load8(kMovie) == 0 || shown == kNone)
        return area;
    // The other picture can be filled again
    for (uint32_t i = 0; i < 2; ++i)
        if (Load8(kMovie + 360 + i) == 0 && i != shown)
        {
            std::atomic_thread_fence(std::memory_order_seq_cst);
            Exchange(base, kMovie + 952, i);
        }

    // The corners {x, y, u, v, color}
    const uint32_t corners = frame.Address(48);
    const double one = Real(kOne), zero = Real(kZero), half = Real(kHalf);
    for (uint32_t i = 0; i < 4; ++i)
    {
        const bool isRight = i == 1 || i == 2, isBottom = i > 1;
        const uint32_t corner = corners + i * 20;
        StoreFloat(corner, Single(double(Short(area + (isRight ? kRight : kLeft)))));
        StoreFloat(corner + 4, Single(double(Short(area + (isBottom ? kBottom : kTop)))));
        StoreFloat(corner + 8, isRight ? one : zero);
        StoreFloat(corner + 12, isBottom ? one : zero);
        Store32(corner + 16, 0xFFFFFFFF);
    }
    Call(ctx, base, water_choose_shaders_and_textures, shown);
    const double width = Single(double(Short(kScreenWidth + 2))), height = Single(double(Short(kScreenHeight + 2)));
    uint32_t wide = 640, high = 480;
    if (Load32(Call(ctx, base, video_mode_get) + 12) != 0)
    {
        wide = SignedShort(kScreenWidth + 2);
        high = SignedShort(kScreenHeight + 2);
    }
    // From the points of the screen to -1..1, as the graphics chip wants it
    const double perWidth = Single(one / width), perHeight = Single(one / height), two = Real(kTwo), shift = Real(kShift);
    const auto ToScreen = [&](double at, uint32_t scale, uint32_t move, double perPoint) {
        const double moved = Single(Single(std::fma(at, Real(scale), Real(move))) - half);
        return Single(std::fma(moved, Single(perPoint * two), -one));
    };
    for (uint32_t i = 4; i-- > 0;)
    {
        const uint32_t corner = corners + i * 20;
        const double x = ToScreen(Real(corner), kScaleX, kMoveX, perWidth), y = ToScreen(Real(corner + 4), kScaleY, kMoveY, perHeight);
        StoreFloat(corner, Single(x + Single(perWidth * shift)));
        StoreFloat(corner + 4, Single(Single(perHeight * zero) - y));
    }
    Call(ctx, base, draw_depth_corners, corners);
    // Fading in and out: black over the whole picture
    if ((Load32(kMovie + 32) & (kShowsKept | kIsNotFaded)) == 0)
    {
        const uint32_t color = frame.Address(16), screen = frame.Address(32);
        const double black = Single(one - Real(kMovie + 320));
        StoreFloat(color + 4, zero);
        StoreFloat(color + 8, zero);
        StoreFloat(color + 12, zero);
        StoreFloat(color, black);
        const uint32_t points[8] = { 0, 0, wide, 0, wide, high, 0, high };
        for (uint32_t i = 0; i < 8; ++i)
            Store16(screen + i * 2, points[i]);
        const uint32_t packed = Call(ctx, base, real_argb_color_to_pixel32, color);
        Call(ctx, base, screen_area_draw_color, screen, packed);
    }
    Call(ctx, base, textures_clear_all);
    // Until here the chip has to be before the picture can be changed
    const uint32_t list = Call(ctx, base, device_begin_command_list, Load32(kDevice)), picture = kMovie + shown * kPictureSize;
    Store32(picture + 572, list);
    Store8(picture + 576, 1);
    return list;
})
