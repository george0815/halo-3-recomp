// Two places where vectors are moved from one system of axes to another.
//
// These versions keep what they want to change in "stores", and it is written at the end. The original calls small
// functions that are ported already; here their code is written out, with the same rounding after each step.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealEpsilon = 0x8202490C;  // 0.0001
    constexpr uint32_t kAxisMinusZ = 0x8203AB18;  // (0, 0, -1): down
    constexpr uint32_t kIndexTriples = 0x8203AB54;  // which axis comes after which (6 bytes for each)
    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")

    constexpr uint32_t kTlsObjects = 168;     // 16-byte object headers (+12 data)
    constexpr uint32_t kTlsObjectMarkers = 524;  // 8-byte entries, +0 an object handle

    // Works with numbers of 32 bits, like the original, and notes whether any of them was "not a number" (NaN).
    // Then the original function has to run itself
    struct Math
    {
        StoreOverlay& memory;
        bool nan = false;

        // Notes it, and gives the number back
        double Check(double value)
        {
            if (std::isnan(value))
                nan = true;
            return value;
        }
        // Reads a number (L), rounds one to 32 bits (S), and writes one
        double L(uint32_t address) { return Check(double(memory.LoadFloat(address))); }
        double S(double value) { return Check(Single(value)); }
        void Store(uint32_t address, double value) { memory.Store32(address, SingleBits(value)); }
    };

    // Moves a point by a matrix: turn it, make it larger or smaller, and add the matrix's own place. (The code of
    // matrix4x3_transform_point)
    void TransformPoint(Math& m, uint32_t matrix, uint32_t point, uint32_t out)
    {
        double y = m.L(point + 4), z = m.L(point + 8), x = m.L(point + 0);
        // Make it larger or smaller
        double scale = m.L(matrix + 0);
        y = m.S(y * scale);
        z = m.S(z * scale);
        x = m.S(x * scale);
        for (uint32_t o = 0; o < 12; o += 4)
        {
            // How far forward, left and up; then add where the matrix itself is
            double v = m.S(m.L(matrix + 16 + o) * y);
            v = m.S(m.L(matrix + 28 + o) * z + v);
            v = m.S(m.L(matrix + 4 + o) * x + v);
            v = m.S(v + m.L(matrix + 40 + o));
            m.Store(out + o, v);
        }
    }
}

// Fills in a record: from here, in this direction, to there.
//   In:  r3 record {+0 from, +12 direction, +24 to, +36 value}; r4 from; r5 direction; r6 to; r7 value
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82314810, point_pair_record_build, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t out = ctx.r3.u32, a = ctx.r4.u32, direction = ctx.r5.u32, b = ctx.r6.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    Math m{ memory };
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(frame + 80 + o, memory.Load32(direction + o));
    uint32_t v = frame + 80;
    double y = m.L(v + 4), x = m.L(v + 0), z = m.L(v + 8);
    // Make the direction 1 long. First by Pythagoras how long it is
    double squared = m.S(y * y);
    squared = m.S(x * x + squared);
    squared = m.S(z * z + squared);
    double length = m.S(std::sqrt(squared));
    if (m.nan)
        return std::nullopt;
    // As good as 0 long: straight down
    if (std::fabs(length) < double(objects::LoadFloat(kRealEpsilon)))
    {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(v + o, memory.Load32(kAxisMinusZ + o));
    }
    else
    {
        // Divide by the length
        double inverse = m.S(double(objects::LoadFloat(kRealOne)) / length);
        double nx = m.S(x * inverse), ny = m.S(y * inverse), nz = m.S(z * inverse);
        if (m.nan)
            return std::nullopt;
        m.Store(v + 0, nx);
        m.Store(v + 4, ny);
        m.Store(v + 8, nz);
    }
    // Now fill in the answer: first the point, then the direction. It is in the original's order, because the places
    // may overlap
    memory.Store16(out + 36, uint16_t(ctx.r7.u32));
    uint32_t a0 = memory.Load32(a + 0);
    uint32_t f0 = memory.Load32(v + 0), f1 = memory.Load32(v + 4), f2 = memory.Load32(v + 8);
    memory.Store32(out + 0, a0);
    uint32_t a1 = memory.Load32(a + 4);
    memory.Store32(out + 4, a1);
    uint32_t a2 = memory.Load32(a + 8);
    // The second vector goes behind the first, and the third one behind that
    memory.Store32(out + 12, f0);
    memory.Store32(out + 16, f1);
    memory.Store32(out + 20, f2);
    memory.Store32(out + 8, a2);
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(out + 24 + o, memory.Load32(b + o));
    return a1;
})

// Gives where a point is that belongs to a moving system of axes: one that is fixed to an object, like a ship on
// which actors walk.
//   In:  r3 which system (from the level's file), or NONE; r4 point; r5 where to put it
//   Out: r3 = 1, or 0 when the object isn't there (then it is the same point)
// (name unconfirmed)
H3_REPLACE_STORES(8250CCC8, object_marker_point_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t vectors = ctx.r4.u32, out = ctx.r5.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    Math m{ memory };
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    auto copy = [&](uint32_t result) -> std::optional<uint32_t> {
        for (uint32_t o = 0; o < 12; o += 4)
            memory.Store32(out + o, memory.Load32(vectors + o));
        return result;
    };
    // Which of the level's own systems is meant?
    int32_t marker = int16_t(uint16_t(ctx.r3.u32));
    uint32_t scenario = memory.Load32(kScenario);
    // No such system: the world's own
    if (marker < 0 || marker >= int32_t(memory.Load32(scenario + 1808)))
        return copy(1);
    uint32_t entry = memory.Load32(scenario + 1812) + (uint32_t(marker) << 4);
    // To which object does it belong, and to which of its nodes?
    uint32_t handle = memory.Load32(objects::TlsSlot(ctx, kTlsObjectMarkers) + (uint32_t(marker) << 3));
    if (handle == 0xFFFFFFFF)
        return copy(0);
    uint32_t data = memory.Load32(memory.Load32(objects::TlsSlot(ctx, kTlsObjects) + 68) + ((handle << 4) & 0x000FFFF0) + 12);
    int32_t node = int16_t(memory.Load16(entry + 8));
    if (node < 0)
        return copy(0);
    // How many nodes has it? 52 bytes each; the multiplication is a trick for dividing
    uint32_t extended = uint32_t(int32_t(int16_t(memory.Load16(data + 314))));
    uint32_t nodes = uint32_t((uint64_t(extended) * 0x4EC4EC4Fu) >> 32) >> 4;
    if (node >= int32_t(nodes))
        return copy(0);
    uint32_t matrix = uint32_t(int32_t(int16_t(memory.Load16(data + 316)))) + uint32_t(node) * 52 + data;
    // Which way is up there? The axes are swapped to match
    int32_t pick = int32_t(int16_t(memory.Load16(entry + 10))) * 2 + (memory.Load16(entry + 12) & 1);
    uint32_t triple = uint32_t(pick * 6);
    for (uint32_t i = 0; i < 3; i++)
    {
        int32_t index = int16_t(memory.Load16(kIndexTriples + triple + 2 * i));
        uint32_t bits = objects::FloatRegisterBits(memory.Load32(vectors + uint32_t(index) * 4));
        memory.Store32(frame + 80 + 4 * i, bits);
    }
    // And move it to where the node is now
    TransformPoint(m, matrix, frame + 80, out);
    if (m.nan)
        return std::nullopt;
    return 1u;
})
