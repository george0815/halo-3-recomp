// Functions for the bodies of the physics library: the joints between them, chains of joints, one shape for many parts, and places where
// something has room. Also breaking glass, and walls that only stop cameras.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209E7E0, place_is_blocked);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(821C0D78, physics_model_joint_get);
H3_GAME_FUNCTION(82227F30, scenario_soft_ceiling_get_enabled);
H3_GAME_FUNCTION(82227FB0, plane_with_ball_is_near);
H3_GAME_FUNCTION(82250320, body_joint_get_pivots);
H3_GAME_FUNCTION(822510D0, body_joint_add);
H3_GAME_FUNCTION(82251388, group_place_body);
H3_GAME_FUNCTION(82253E90, joint_motor_create);
H3_GAME_FUNCTION(82254928, body_update_part_and_neighbors);
H3_GAME_FUNCTION(82257268, body_shape_add);
H3_GAME_FUNCTION(822575A8, object_links_note_intact);
H3_GAME_FUNCTION(82257690, broken_pieces_collect);
H3_GAME_FUNCTION(82259190, body_joint_get_ends);
H3_GAME_FUNCTION(82259678, body_get_piece_matrix);
H3_GAME_FUNCTION(8225BFB0, line_hits_nearby);
H3_GAME_FUNCTION(8225D8F8, ball_touches_triangle);
H3_GAME_FUNCTION(8225E550, memory_region_contains);
H3_GAME_FUNCTION(8225EEB8, physics_shape_get_group);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8260A298, havok_memory_allocate);
H3_GAME_FUNCTION(8260A380, havok_memory_free);
H3_GAME_FUNCTION(82612650, havok_transform_multiply);
H3_GAME_FUNCTION(82622BE8, physics_capsule_construct);
PPC_EXTERN_FUNC(sub_82611A10);
PPC_EXTERN_FUNC(sub_82614468);
PPC_EXTERN_FUNC(sub_82620320);
H3_GAME_FUNCTION(8263AC60, havok_reference_remove);
H3_GAME_FUNCTION(8263D638, havok_world_remove_phantom);
H3_GAME_FUNCTION(8263E6F0, havok_world_add_phantom);
H3_GAME_FUNCTION(826439D8, physics_world_add_joint);
H3_GAME_FUNCTION(8264ACA0, havok_shape_phantom_new);
H3_GAME_FUNCTION(8264B350, havok_shape_phantom_set_transform);
H3_GAME_FUNCTION(8264BC58, havok_box_phantom_new);
PPC_EXTERN_FUNC(sub_8264C9E0);
PPC_EXTERN_FUNC(sub_8264CCD8);
PPC_EXTERN_FUNC(sub_8264CDC8);
PPC_EXTERN_FUNC(sub_8264D0E8);
PPC_EXTERN_FUNC(sub_8264D260);
PPC_EXTERN_FUNC(sub_8264D380);
PPC_EXTERN_FUNC(sub_8264D5F0);
PPC_EXTERN_FUNC(sub_8264D708);
PPC_EXTERN_FUNC(sub_8264D7B0);
PPC_EXTERN_FUNC(sub_8264D9A8);
PPC_EXTERN_FUNC(sub_8264DC30);
PPC_EXTERN_FUNC(sub_8264E158);
PPC_EXTERN_FUNC(sub_8264E580);
PPC_EXTERN_FUNC(sub_8264E6D0);
PPC_EXTERN_FUNC(sub_8264F228);
PPC_EXTERN_FUNC(sub_8264F300);
PPC_EXTERN_FUNC(sub_82677858);
PPC_EXTERN_FUNC(sub_82683198);
PPC_EXTERN_FUNC(sub_82683260);
PPC_EXTERN_FUNC(sub_82683278);
PPC_EXTERN_FUNC(sub_82683290);
PPC_EXTERN_FUNC(sub_826832B8);
PPC_EXTERN_FUNC(sub_82683718);
PPC_EXTERN_FUNC(sub_826837B0);
PPC_EXTERN_FUNC(sub_82684F90);
PPC_EXTERN_FUNC(sub_826850E0);
PPC_EXTERN_FUNC(sub_82686610);
PPC_EXTERN_FUNC(sub_826876B8);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    using h3::native::AllOf;
    using h3::native::AllW;
    using h3::native::Arrange;
    using h3::native::Dot3;
    using h3::native::Four;
    using h3::native::FourMode;
    using h3::native::FourZeros;
    using h3::native::LoadFour;
    using h3::native::MakeFour;
    using h3::native::StoreFour;
    using h3::native::With;
    using objects::LoadFloat;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kSigns = 0x82000F00;  // the bits to change for the opposite direction
    constexpr uint32_t kDegree = 0x82024FD4;  // 0.017453292: one degree
    constexpr uint32_t kFour = 0x8202A1A4;  // 4
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kLeastFriction = 0x820334A8;  // 0.01
    constexpr uint32_t kLittle = 0x8203AA78;  // 0.001
    constexpr uint32_t kNoteHit = 0x82040450;  // the functions of something that only notes that there was a hit
    constexpr uint32_t kWays = 0x82040480;  // 27 directions, 12 bytes each: the first 18 go to the side and up, the others down
    constexpr uint32_t kNearlyFlat = 0x82058604;  // 1.4835298: 1.48 (85 degrees)
    constexpr uint32_t kSamePlace = 0x82058A10;  // 0.000001: places that are nearer than this are the same
    constexpr uint32_t kIsWorldClosed = 0x8274B965;  // (byte) 1 while nothing may be added to the world
    constexpr uint32_t kThinnest = 0x8275DD10;  // how thin a shape may get
    constexpr uint32_t kSkin = 0x8275DD20;  // how far shapes are kept from each other
    constexpr uint32_t kPhysicsMemory = 0x827CE55C;  // which of a thread's values is its memory for the physics library
    constexpr uint32_t kSolidKinds = 0x827CF64C;  // for each thread and part of the level: the kinds of its built-in things
    constexpr uint32_t kScenario = 0x827CFF08;  // the tag that everything else is reached from
    constexpr uint32_t kLoadedParts = 0x828A1ECC;  // which parts of the level are loaded, one bit for each
    constexpr uint32_t kWorld = 0x828A1F04;  // the world of the physics library
    // the loaded level's file: whether it is loaded, +4 where its definitions are, +40 how large that is
    constexpr uint32_t kLevelFile = 0x82945F50;
    constexpr uint32_t kWhatBlocks = 0x82F03BAC;  // what counts as being in the way, 64 bits

    // What the memory of the physics library is used for
    enum MemoryUse { kForLists = 21, kForShapes = 37, kForJoints = 42, kForStandIns = 47 };
    // The bodies of an object: 72 bytes each, {.., +12 its parts (a byte each), +16 how many, .., +64 the library's body}
    constexpr uint32_t kBodySize = 72, kPartSize = 176, kLinkSize = 16;

    // Memory for an object of the library {.., +4 (2 bytes) its size, +6 (2 bytes) how many use it, ..}
    uint32_t NewShared(PPCContext& ctx, uint8_t* base, uint32_t size, uint32_t use)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemory));
        const uint32_t object = Call(ctx, base, havok_memory_allocate, memory, size, use);
        Store16(object + 4, size);
        return object;
    }
    // One less uses an object of the library. Was it the last one? What has no size isn't counted
    bool WasLastUse(uint32_t object)
    {
        if (Load16(object + 4) == 0)
            return false;
        const uint32_t left = Load16(object + 6) - 1u;
        Store16(object + 6, left);
        return uint16_t(left) == 0;
    }
    // Does an object lie in the loaded level? Such objects are never deleted. While no level is loaded, all count as such
    uint32_t IsFromLevel(uint32_t object)
    {
        const bool isLoaded = Load8(kLevelFile) != 0;
        const uint32_t start = isLoaded ? Load32(kLevelFile + 4) : 0, size = isLoaded ? Load32(kLevelFile + 40) : 0;
        return object >= start && object <= start + size - 1;
    }
    uint32_t DeleteShared(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t staysForever)
    {
        if (!True(staysForever))
            return CallMethod(ctx, base, object, 0, 1u);
        Store16(object + 6, 1);
        return staysForever;
    }
    // The memory of a list {where it is, how many, how many it has room for}. The highest bit: it belongs to somebody else
    void FreeList(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t size)
    {
        const uint32_t room = Load32(list + 8);
        if ((room & 0x80000000) == 0)
            Call(ctx, base, havok_memory_free, Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemory)), Load32(list),
                (room & 0x3FFFFFFF) * size, kForLists);
    }

    // ---- places ----

    // A row of four numbers from three; the fourth is 0
    void StoreRow(uint32_t row, uint32_t from)
    {
        StoreFour(row, MakeFour(LoadFloat(from), LoadFloat(from + 4), LoadFloat(from + 8), LoadFloat(kZero)));
    }
    // Where something is and how it is turned, as four rows {forward, left, up, place}
    void StoreRows(uint32_t rows, uint32_t from, uint32_t step)
    {
        for (uint32_t i = 0; i < 4; i++)
            StoreRow(rows + i * 16, from + i * step);
    }
    // Where one end of a joint is, seen from its body. The model only says where it is on its bone, and the body may belong to another
    //   bone. room: for two places {size, forward, left, up, place}, 116 bytes
    uint32_t PlaceEnd(PPCContext& ctx, uint8_t* base, uint32_t bodies, uint32_t body, uint32_t firstBone, uint32_t bone, uint32_t onBone,
        uint32_t rows, uint32_t room, bool isSecond)
    {
        if (firstBone == bone)
        {
            StoreRows(rows, onBone + 4, 12);
            return bodies;
        }
        const uint32_t joined = room, bonePlace = room + 64;
        Call(ctx, base, body_get_piece_matrix, bodies, body, firstBone, bone, bonePlace);
        // For the second end the two are given the other way around
        const uint32_t first = isSecond ? onBone : bonePlace;
        Call(ctx, base, matrix4x3_multiply, first, isSecond ? bonePlace : onBone, joined);
        StoreRows(rows, joined + 4, 12);
        return first;
    }
    // Where a point of a body is in the world.
    //   place: where the body is {size, +4 forward, +16 left, +28 up, +40 place}; point: seen from the body
    void PlaceOnBody(uint32_t place, uint32_t point, double* out)
    {
        const double size = Real(place), x = Single(size * Real(point)), y = Single(Real(point + 4) * size),
            z = Single(Real(point + 8) * size);
        for (uint32_t i = 0; i < 3; i++)
        {
            const uint32_t at = place + 4 + i * 4;
            const double side = Single(Real(at + 24) * z + Single(Real(at + 12) * y));
            out[i] = Single(Single(Real(at) * x + side) + Real(at + 36));
        }
    }

    // ---- joints ----

    // The two ends of a joint, as rows
    struct Ends
    {
        uint32_t one, other;

        static constexpr uint32_t kForward = 0, kLeft = 16, kUp = 32, kPlace = 48;
    };
    // The smaller or larger one of two angles in degrees
    double SmallerAngle(double a, double b) { return Single((a > b ? b : a) * Real(kDegree)); }
    double LargerAngle(double a, double b) { return Single((a > b ? a : b) * Real(kDegree)); }
    // How hard a joint is to move: as the link says, else as the model says
    double Friction(double ofLink, uint32_t ofModel)
    {
        const double friction = ofLink != Real(kZero) ? ofLink : Real(ofModel);
        const double least = Real(kLeastFriction);
        return friction > least ? friction : least;
    }

    // A hinge
    uint32_t MakeHinge(PPCContext& ctx, uint8_t* base, const Ends& ends)
    {
        const uint32_t joint = NewShared(ctx, base, 176, kForJoints);
        Call(ctx, base, sub_8264CCD8, joint);
        Call(ctx, base, sub_8264C9E0, joint, ends.one + Ends::kPlace, ends.other + Ends::kPlace, ends.one + Ends::kUp,
            ends.other + Ends::kUp);
        return joint;
    }
    // A hinge that only turns a part of the way, perhaps with a motor
    uint32_t MakeLimitedHinge(PPCContext& ctx, uint8_t* base, const Ends& ends, uint32_t model, uint32_t physics, uint32_t link,
        uint32_t angleAt, bool& hasMotor)
    {
        uint32_t motor = 0;
        if (Load32(link + 24) != 0)
            motor = Call(ctx, base, joint_motor_create, model, Load32(link + 28), angleAt);
        hasMotor = motor != 0;
        const double friction = Real(link + 8);
        const uint32_t hinge = Load32(physics + 352) + SignedShort(link + 2) * 132;
        const uint32_t joint = NewShared(ctx, base, 224, kForJoints);
        Call(ctx, base, sub_8264D380, joint);
        Call(ctx, base, sub_8264D0E8, joint, ends.one + Ends::kPlace, ends.other + Ends::kPlace, ends.one + Ends::kUp,
            ends.other + Ends::kUp, ends.one + Ends::kLeft, ends.other + Ends::kLeft);
        StoreFloat(joint + 188, Friction(friction, hinge + 120));
        // The model counts the angle the other way around
        StoreFloat(joint + 196, SmallerAngle(-Real(hinge + 124), -Real(hinge + 128)));
        StoreFloat(joint + 200, LargerAngle(-Real(hinge + 124), -Real(hinge + 128)));
        if (motor != 0)
        {
            StoreFloat(joint + 172, Real(angleAt));
            Call(ctx, base, sub_8264CDC8, joint, motor);
            if (WasLastUse(motor))
                DeleteShared(ctx, base, motor, Call(ctx, base, memory_region_contains, motor));
        }
        if (hasMotor)
            Call(ctx, base, sub_8264D260, joint, 0u, 1u);
        return joint;
    }
    // A joint as in a shoulder: it turns to all sides, but not everywhere. It can have three motors
    uint32_t MakeShoulder(PPCContext& ctx, uint8_t* base, const Ends& ends, uint32_t model, uint32_t link, uint32_t angleAt, bool& hasMotor)
    {
        const double friction = Real(link + 8);
        const uint32_t shoulder = Load32(Load32(model + 72) + 292) + SignedShort(link + 2) * 148;
        const uint32_t joint = Call(ctx, base, sub_826837B0, NewShared(ctx, base, 320, kForJoints));
        uint32_t motors[3] = { 0, 0, 0 };
        if (Load32(link + 12) != 0)
        {
            const uint32_t about = Load32(link + 16);
            for (uint32_t i = 0; i < 3; i++)
                motors[i] = Call(ctx, base, joint_motor_create, model, about + i * 4, angleAt);
        }
        hasMotor = motors[0] != 0 || motors[1] != 0 || motors[2] != 0;
        Call(ctx, base, sub_826832B8, joint, ends.one + Ends::kPlace, ends.other + Ends::kPlace, ends.one + Ends::kLeft,
            ends.other + Ends::kLeft, ends.one + Ends::kForward, ends.other + Ends::kForward);
        // How far it can turn around itself, to the side, and in the plane
        StoreFloat(joint + 260, SmallerAngle(Real(shoulder + 120), Real(shoulder + 124)));
        StoreFloat(joint + 264, LargerAngle(Real(shoulder + 120), Real(shoulder + 124)));
        StoreFloat(joint + 300, SmallerAngle(-Real(shoulder + 136), -Real(shoulder + 140)));
        StoreFloat(joint + 304, LargerAngle(-Real(shoulder + 136), -Real(shoulder + 140)));
        StoreFloat(joint + 284, LargerAngle(Real(shoulder + 128), Real(shoulder + 132)));
        ctx.f1.f64 = Friction(friction, shoulder + 144);
        Call(ctx, base, sub_82683198, joint);
        PPCFunc* const setMotor[3] = { sub_82683260, sub_82683278, sub_82683290 };
        for (uint32_t i = 0; i < 3; i++)
        {
            if (motors[i] == 0)
                continue;
            Call(ctx, base, setMotor[i], joint, motors[i]);
            if (WasLastUse(motors[i]))
                DeleteShared(ctx, base, motors[i], Call(ctx, base, memory_region_contains, motors[i]));
        }
        if (hasMotor)
            Call(ctx, base, sub_82683718, joint, 0u, 1u);
        return joint;
    }
    // A spring that doesn't give way: it keeps two places at a distance
    uint32_t MakeSpring(PPCContext& ctx, uint8_t* base, const Ends& ends, uint32_t model, uint32_t link)
    {
        const uint32_t spring = Load32(Load32(model + 72) + 376) + SignedShort(link + 2) * 124;
        const uint32_t joint = NewShared(ctx, base, 80, kForJoints);
        Call(ctx, base, sub_8264D5F0, joint);
        Call(ctx, base, sub_82611A10, joint + 32, ends.one, ends.one + Ends::kUp);
        Call(ctx, base, sub_82611A10, joint + 48, ends.other, ends.other + Ends::kUp);
        // (The original first stores how far apart they are now, but the model's distance takes its place at once)
        StoreFloat(joint + 68, Real(spring + 120));
        return joint;
    }
    // A ball in a socket: it turns to all sides
    uint32_t MakeBall(PPCContext& ctx, uint8_t* base, const Ends& ends)
    {
        const uint32_t joint = NewShared(ctx, base, 80, kForJoints);
        Call(ctx, base, sub_8264D7B0, joint);
        Call(ctx, base, sub_8264D708, joint, ends.one + Ends::kPlace, ends.other + Ends::kPlace);
        return joint;
    }
    // Something that slides along a line
    uint32_t MakeSlide(PPCContext& ctx, uint8_t* base, const Ends& ends, uint32_t model, uint32_t link)
    {
        const uint32_t slide = Load32(Load32(model + 72) + 388) + SignedShort(link + 2) * 132;
        const uint32_t joint = NewShared(ctx, base, 208, kForJoints);
        Call(ctx, base, sub_8264DC30, joint);
        Call(ctx, base, sub_8264D9A8, joint, ends.one + Ends::kPlace, ends.other + Ends::kPlace, ends.one + Ends::kUp,
            ends.other + Ends::kUp, ends.one + Ends::kLeft, ends.other + Ends::kLeft);
        // The farthest, the nearest, and how hard it is to move
        StoreFloat(joint + 204, Real(slide + 124));
        StoreFloat(joint + 200, Real(slide + 120));
        StoreFloat(joint + 180, Real(slide + 128));
        return joint;
    }

    // ---- chains ----

    // Can a chain be made? Each of its bones must still have a body, and each of its links a joint with three motors.
    //   chain: {how many bones, +4 the bones (2 bytes each), .., +12 how many links, +16 the links}
    //   last: gets what the last function gave back
    bool IsChainWhole(PPCContext& ctx, uint8_t* base, uint32_t model, uint32_t belongsTo, uint32_t chain, uint32_t& last)
    {
        constexpr uint32_t kNoKind = 0xFFFF, kNoBody = 255;
        const uint32_t links = Load32(chain + 12);
        if (Load32(chain) - 1 != links || links == 0)
            return false;
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(chain)); i++)
        {
            const uint32_t bone = SignedShort(Load32(chain + 4) + i * 2);
            if (bone == kNone || Load8(belongsTo + 4 + bone) == kNoBody)
                return false;
            if (int32_t(i) >= int32_t(Load32(chain) - 1))
                continue;
            const uint32_t link = Load32(chain + 16) + i * kLinkSize;
            if (Load16(link) == kNoKind || Load16(link + 2) == kNoKind)
                return false;
            last = Call(ctx, base, physics_model_joint_get, Load32(model + 72), link);
            if (last == 0)
                return false;
            for (uint32_t motor = link + 4; motor != link + kLinkSize; motor += 4)
                if (const uint32_t kind = SignedShort(motor); (kind != 1 && kind != 2) || Load16(motor + 2) == kNoKind)
                    return false;
        }
        return true;
    }
    // How the second body is turned, seen from the first one
    void StoreTurnBetween(PPCContext& ctx, uint32_t turn, uint32_t first, uint32_t second)
    {
        constexpr uint32_t kTurn = 288;
        const double lastOfFirst = Real(first + kTurn + 12), lastOfSecond = Real(second + kTurn + 12);
        const Four b = LoadFour(second + kTurn), back = LoadFour(first + kTurn) ^ LoadFour(kSigns);
        const Four a = With<"w">(back, AllOf(float(lastOfFirst)));
        FourMode fourMode(ctx);
        const double along = double(simde_mm_cvtss_f32(Dot3(a, b).lanes));
        const Four sum = a * AllW(b) + (b * AllW(a)
            + ((Arrange<"yzxw">(a) * Arrange<"zxyw">(b)) - Arrange<"zxyw">(a) * Arrange<"yzxw">(b)));
        StoreFour(turn, sum);
        StoreFloat(turn + 12, Single(lastOfFirst * lastOfSecond - along));
    }

    // ---- one shape for many parts ----

    // An empty entry for a part's weight {volume, +4 weight, +16 its middle, +32 how the weight is spread, +80 how the part is turned,
    // +128 its place}, 144 bytes
    void ClearWeight(uint32_t entry)
    {
        constexpr uint32_t kTurn = 80;
        StoreFloat(entry, Real(kZero));
        StoreFloat(entry + 4, Real(kZero));
        for (uint32_t at = entry + 16; at != entry + 128; at += 16)
            StoreFour(at, FourZeros());
        for (uint32_t i = 0; i < 3; i++)
            StoreFloat(entry + kTurn + i * 20, Real(kOne));
        StoreFour(entry + 128, FourZeros());
    }
    void AddUse(uint32_t object)
    {
        if (Load16(object + 4) != 0)
            Store16(object + 6, Load16(object + 6) + 1u);
    }

    // ---- free places ----

    // What something collides with depends on its kind, and on the object that it belongs to
    uint32_t CollisionGroup(uint32_t object, uint32_t kind) { return (object + 1) << 16 | kind; }

    // A stand-in for the box around a place and the point from which it must be seen. It notes what is in the box.
    //   place: +40 the middle; seenFrom: the point; offset: is added to the place, or 0; distance: how far around the place
    uint32_t MakeNearbyBox(PPCContext& ctx, uint8_t* base, uint32_t place, uint32_t seenFrom, uint32_t offset, double distance,
        uint32_t group, uint32_t box)
    {
        const double little = Real(kLittle), around = Single(distance + little);
        float low[4], high[4];
        for (uint32_t i = 0; i < 3; i++)
        {
            const double middle = Real(place + 40 + i * 4), seen = Real(seenFrom + i * 4);
            double from = Single(middle - around), to = Single(middle + around);
            if (seen < Single(from + little))
                from = Single(seen - little);
            if (seen > Single(to - little))
                to = Single(seen + little);
            if (offset != 0)
            {
                const double more = std::fabs(Real(offset + i * 4));
                from = Single(from - more);
                to = Single(more + to);
            }
            low[i] = float(from);
            high[i] = float(to);
        }
        low[3] = high[3] = LoadFloat(kZero);
        StoreFour(box, MakeFour(low[0], low[1], low[2], low[3]));
        StoreFour(box + 16, MakeFour(high[0], high[1], high[2], high[3]));
        const uint32_t nearby = Call(ctx, base, havok_box_phantom_new, NewShared(ctx, base, 160, kForStandIns), box, group);
        Call(ctx, base, havok_world_add_phantom, Load32(kWorld), nearby);
        return nearby;
    }
    // The point in one direction from a place, `ring` of the way level. Up and down have no level part: they don't count then
    bool GoWay(uint32_t place, uint32_t way, double ring, double distance, uint32_t point)
    {
        const double zero = Real(kZero), x = Real(way), y = Real(way + 4);
        const double all[3] = { x, y, Real(way + 8) }, level[3] = { x, y, zero };
        if (!(ring > zero))
        {
            for (uint32_t i = 0; i < 3; i++)
                StoreFloat(point + i * 4, Single(all[i] * distance + Real(place + 40 + i * 4)));
            return true;
        }
        const double length = Single(std::sqrt(Single(y * y + Single(x * x))));
        if (std::fabs(length) < Real(kAlmostNothing) || length == zero)
            return false;
        const double share = Single(Single(distance - ring) / distance), over = Single(Real(kOne) / length);
        for (uint32_t i = 0; i < 3; i++)
        {
            const double part = Single(Single(all[i] * share) + Single(Single(over * level[i]) * ring));
            StoreFloat(point + i * 4, Single(part * distance + Real(place + 40 + i * 4)));
        }
        return true;
    }
    // Can something of this kind be at a point? It is enough if there is room either there or at the height of its middle
    bool HasRoom(PPCContext& ctx, uint8_t* base, uint32_t point, uint32_t kind, uint32_t object, uint32_t higher)
    {
        constexpr uint32_t kHeights = 1920;  // of five groups of shapes
        const uint64_t what = Load64(kWhatBlocks);
        Copy(higher, point, 12);
        const uint32_t group = Call(ctx, base, physics_shape_get_group, kind);
        StoreFloat(higher + 8, Single(Real(Load32(Load32(kScenario) + kHeights) + group * 4) + Real(point + 8)));
        if (!True(Call(ctx, base, place_is_blocked, h3::native::Whole{what}, point, object, kNone, 0u)))
            return true;
        return !True(Call(ctx, base, place_is_blocked, h3::native::Whole{what}, higher, object, kNone, 0u));
    }
    // Is there nothing between a point and the place from which it must be seen?
    bool IsSeen(PPCContext& ctx, uint8_t* base, uint32_t nearby, uint32_t from, uint32_t point, uint32_t ignored, uint32_t line)
    {
        for (uint32_t i = 0; i < 12; i += 4)
        {
            Store32(line + i, Load32(from + i));
            StoreFloat(line + 12 + i, Single(Real(point + i) - Real(line + i)));
        }
        return !True(Call(ctx, base, line_hits_nearby, nearby, line, ignored));
    }

    // ---- glass ----

    // A surface of glass whose edges are being followed. Surfaces are 12 bytes: {.., +2 (2 bytes) its first edge, .., +6 (2 bytes) its
    // place in the list of broken ones, +8 (2 bytes) to which piece it belongs, ..}. Edges are 12 bytes, six numbers of 2 bytes: {its two
    // corners, the next edge of the surface on the left and of the one on the right, the surface on the left, the one on the right}
    struct Followed
    {
        uint32_t surface, address, edge;
        bool isRight;
    };

    // ---- walls for cameras ----

    // The nearest piece of a wall
    struct NearWall
    {
        double distance, abovePlane = 0, angle = 0;
        uint32_t part = kNone, way[3] = {}, plane[4] = {};
    };

    // Is a piece of a wall nearer than the nearest one so far? Notes it then.
    //   walls: the kind of wall; piece: {plane, .., +32, +44, +56 its three corners}, 68 bytes; radius: how near the point may get to it;
    //   room: {how far the point is above the plane, .., +32 the way to the piece, +44 how far that is}
    void LookAtPiece(PPCContext& ctx, uint8_t* base, uint32_t part, uint32_t definition, uint32_t wall, uint32_t piece, uint32_t point,
        double radius, double reach, uint32_t room, NearWall& nearest)
    {
        constexpr uint32_t kCamerasMayPass = 4;
        const uint32_t abovePlaneAt = room, way = room + 32, distanceAt = room + 44;
        ctx.f1.f64 = reach;
        if (!True(Call(ctx, base, plane_with_ball_is_near, definition, piece, point, 0u, abovePlaneAt)))
            return;
        // Scripts can switch the walls on and off
        const uint32_t about = Call(ctx, base, scenario_soft_ceiling_get_enabled, Load32(wall));
        if (about == 0 || (Load16(about) & kCamerasMayPass) != 0)
            return;
        ctx.f1.f64 = reach;
        if (!True(Call(ctx, base, ball_touches_triangle, point, 0u, piece + 32, piece + 44, piece + 56, way, distanceAt)))
            return;
        const double zero = Real(kZero), distance = Real(distanceAt), further = Single(Single(distance + reach) - radius);
        if (!(Single(distance - radius) < zero) || !(further < nearest.distance))
            return;

        // The angle between the wall and the way to it
        const double normal[3] = { Real(piece), Real(piece + 4), Real(piece + 8) }, to[3] = { Real(way), Real(way + 4), Real(way + 8) };
        const double along = Single(normal[0] * to[0] + Single(normal[2] * to[2] + Single(normal[1] * to[1])));
        const double x = Single(to[0] - Single(normal[0] * along)), z = Single(to[2] - Single(normal[2] * along)),
            y = Single(to[1] - Single(normal[1] * along));
        const double abovePlane = Real(abovePlaneAt);
        ctx.f1.f64 = along < zero ? -along : along;
        ctx.f2.f64 = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
        Call(ctx, base, game_atan2);
        nearest.angle = Single(ctx.f1.f64);
        nearest.abovePlane = abovePlane;
        nearest.distance = further;
        nearest.part = part;
        for (uint32_t i = 0; i < 3; i++)
            nearest.way[i] = Load32(way + i * 4);
        for (uint32_t i = 0; i < 4; i++)
            nearest.plane[i] = Load32(piece + i * 4);
    }
    // Looks at all pieces of a part of the level that a point can reach.
    //   definition: {.., +4 how many walls, +8 a tree of their pieces, .., +20 the walls, 20 bytes each {its name, +4 (2 bytes) its kind,
    //   .., +12 its pieces}}; room: {for each piece, +64 a ball, +80 a list of pieces {which wall, which piece} (2 bytes each)}
    void LookAtWalls(PPCContext& ctx, uint8_t* base, uint32_t part, uint32_t definition, uint32_t point, double radius, double reach,
        uint32_t room, NearWall& nearest)
    {
        constexpr uint32_t kWallSize = 20, kPieceSize = 68;
        const uint32_t ball = room + 64, hits = room + 80;
        Store32(hits + 4, 0);
        Store32(hits + 8, 0x80002000);
        Store32(hits, hits + 12);
        StoreFour(ball, MakeFour(LoadFloat(point), LoadFloat(point + 4), LoadFloat(point + 8), float(reach)));
        Call(ctx, base, sub_82677858, Load32(definition + 8), ball, hits);
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(hits + 4)); i++)
        {
            const uint32_t hit = Load32(Load32(hits) + i * 4);
            const uint32_t wall = Load32(definition + 20) + (hit >> 16) * kWallSize;
            if (Load16(wall + 4) == 0)
                LookAtPiece(ctx, base, part, definition, wall, Load32(wall + 12) + (hit & 0xFFFF) * kPieceSize, point, radius, reach, room,
                    nearest);
        }
        FreeList(ctx, base, hits, 4);
    }
}

// Makes an empty entry for the weight of a part of a body: no weight, not turned, not moved.
//   In:  r3 the entry: {volume, +4 weight, +16 the middle, +32 how the weight is spread, +80 how it is turned, +128 its place},
//          144 bytes
//   Out: r3 = the same as r3
// (name unconfirmed)
H3_REPLACE_INT(822504E8, body_weight_clear, {
    const uint32_t entry = ctx.r3.u32;
    ClearWeight(entry);
    return entry;
})

// Finds how far two shapes are apart, and in which direction.
//   In:  r3 one: the first shape {its functions, .., +16 its radius}
//        r4 other: the second one; its place is seen from the first one
//        r6 wayAt: gets the direction, three numbers, or 0
//        r7 distanceAt: gets the distance, below 0 if they overlap, or 0
//        f1 limit: how near counts
//   Out: r3 = (byte) 1 if they are nearer than the limit
// (name unconfirmed)
H3_REPLACE_INT(8225DAC0, shapes_get_distance, {
    const uint32_t one = ctx.r3.u32, other = ctx.r4.u32, wayAt = ctx.r6.u32, distanceAt = ctx.r7.u32;
    const double limit = ctx.f1.f64;
    GuestFrame frame(ctx, base, 624);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t turn = frame.Address(32), corners = frame.Address(0), counts = frame.Address(8), search = frame.Address(176),
        nearest = frame.Address(16), contact = frame.Address(96);
    // Both are turned and placed the same way
    StoreFour(frame.Address(80), FourZeros());
    for (uint32_t i = 0; i < 3; i++)
    {
        StoreFour(turn + i * 16, FourZeros());
        StoreFloat(turn + i * 20, Real(kOne));
    }
    // Begin with one corner of each shape
    Call(ctx, base, sub_826876B8, corners, one, other, turn);
    const uint32_t cornersOfOne = Load8(counts);
    Store32(search + 4, Load8(counts + 1));
    Store32(search, cornersOfOne);
    Store32(search + 16, 0);
    Store32(search + 20, 0);
    Store32(search + 8, Load8(counts + 2));
    Store32(search + 12, Load8(counts + 3));
    // Where are these corners?
    CallMethod(ctx, base, one, 48, corners, cornersOfOne, frame.Address(208));
    CallMethod(ctx, base, other, 48, corners + (Load32(search) << 1), Load32(search + 4), frame.Address(400));
    // Go from corner to corner until nothing is nearer
    Call(ctx, base, sub_82686610, search, one, other, turn, nearest);
    Call(ctx, base, sub_82684F90, search, corners);
    Call(ctx, base, sub_826850E0, search, nearest, contact);
    // That was between the corners; a shape is thicker than them by its radius
    const double distance = Single(Single(Real(contact + 32) - Real(one + 16)) - Real(other + 16));
    if (distanceAt != 0)
        StoreFloat(distanceAt, distance);
    if (wayAt != 0)
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(wayAt + i, Real(contact + i));
    return distance < limit;
})

// Finds where the two ends of a joint are, each seen from its body, and which bodies these are.
//   In:  r3 bodies: the bodies of an object {.., +32 the bodies}
//        r4 model: {.., +72 the model's physics {.., +92 the parts, 176 bytes each {(2 bytes) its bone, ..}}}
//        r5 belongsTo: {.., +4 to which body each bone belongs (a byte each), .., +260 the one for no bone}
//        r6 one: gets where the first end is: {forward, left, up, place}, 16 bytes each
//        r7 other: gets the same for the second end
//        r8 bodyAt: gets the first body
//        r9 otherBodyAt: gets the second one; that is the world's own body if the joint doesn't hang on another part
//        r10 joint: the joint in the model {.., +4 and +6 (2 bytes each) its two bones, +8 and +60 its places on them {size, forward,
//          left, up, place}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82259190, body_joint_get_ends, {
    const uint32_t bodies = ctx.r3.u32, model = ctx.r4.u32, belongsTo = ctx.r5.u32, one = ctx.r6.u32, other = ctx.r7.u32, bodyAt = ctx.r8.u32;
    const uint32_t otherBodyAt = ctx.r9.u32, joint = ctx.r10.u32;
    constexpr uint32_t kFixed = 36;
    const uint32_t parts = Load32(Load32(model + 72) + 92);
    const auto BodyOf = [&](uint32_t bone) { return Signed8(Load8(bone == kNone ? belongsTo + 260 : belongsTo + 4 + bone)); };
    const auto EntryOf = [&](uint32_t body) { return Load32(bodies + 32) + body * kBodySize; };
    GuestFrame frame(ctx, base, 304);
    const uint32_t room = frame.Address(64);
    // The first part of a body gives it its bone
    const auto BoneOf = [&](uint32_t entry) { return SignedShort(parts + Signed8(Load8(Load32(entry + 12))) * kPartSize); };

    // The first end. The model knows it from its bone, but here it is needed from the body
    const uint32_t bone = SignedShort(joint + 4), body = BodyOf(bone), entry = EntryOf(body);
    const uint32_t last = PlaceEnd(ctx, base, bodies, body, BoneOf(entry), bone, joint + 8, one, room, false);
    const uint32_t shape = Load32(EntryOf(body) + 64);
    Store32(bodyAt, shape);

    // The second end in the same way, if there is another part
    const uint32_t otherBone = SignedShort(joint + 6);
    if (otherBone != kNone)
        if (const uint32_t otherBody = BodyOf(otherBone); otherBody != kNone)
        {
            const uint32_t otherEntry = EntryOf(otherBody), firstBone = BoneOf(otherEntry);
            const uint32_t lastOne = PlaceEnd(ctx, base, bodies, otherBody, firstBone, otherBone, joint + 60, other, room, true);
            Store32(otherBodyAt, Load32(EntryOf(otherBody) + 64));
            return firstBone == otherBone ? last : lastOne;
        }
    // It hangs on the world: at the place where the first end is now
    Call(ctx, base, havok_transform_multiply, other, shape + 176, one);
    Store32(otherBodyAt, Load32(Load32(kWorld) + kFixed));
    return other;
})

// Makes a joint between two bodies of an object, and puts it into the world.
//   In:  r3 bodies: the bodies of an object {.., +4 bits, +8 the object, .., +32 the bodies, .., +116 the joints}
//        r4 model: {.., +72 the model's physics}
//        r5 belongsTo: to which body each bone belongs
//        r6 link: which joint: {(2 bytes) its kind, (2 bytes) which of these, +4 bits, +8 how hard it is to move, +12 its motors, ..,
//          +24 the motor of a hinge, ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82253FC8, body_joint_make, {
    const uint32_t bodies = ctx.r3.u32, model = ctx.r4.u32, belongsTo = ctx.r5.u32, link = ctx.r6.u32;
    enum { kHinge, kLimitedHinge, kShoulder, kSpring, kBall, kSlide };
    constexpr uint32_t kIsNotMade = 4, kAreInWorld = 8;
    if ((Load32(link + 4) & kIsNotMade) != 0)
        return bodies;
    GuestFrame frame(ctx, base, 272);
    ppc::FlushModeOff flushModeOff(ctx);
    // The joint in the model, and where its ends are
    const uint32_t physics = TagData(Load32(TagData(Load32(TagData(Load32(Data(ctx, Load32(bodies + 8)))) + 64)) + 60));
    const uint32_t about = Call(ctx, base, physics_model_joint_get, physics, link);
    const uint32_t body = frame.Address(8), otherBody = frame.Address(12), angle = frame.Address(4);
    const Ends ends = { frame.Address(16), frame.Address(80) };
    Call(ctx, base, body_joint_get_ends, bodies, model, belongsTo, ends.one, ends.other, body, otherBody, about);
    bool hasMotor = false;
    uint32_t joint = 0;
    // Each kind is made in its own way
    switch (SignedShort(link))
    {
    case kHinge: joint = MakeHinge(ctx, base, ends); break;
    case kLimitedHinge: joint = MakeLimitedHinge(ctx, base, ends, model, physics, link, angle, hasMotor); break;
    case kShoulder: joint = MakeShoulder(ctx, base, ends, model, link, angle, hasMotor); break;
    case kSpring: joint = MakeSpring(ctx, base, ends, model, link); break;
    case kBall: joint = MakeBall(ctx, base, ends); break;
    default: joint = MakeSlide(ctx, base, ends, model, link); break;
    }

    // Hang the two bodies on it, and note it in the object's list
    const uint32_t memory = NewShared(ctx, base, 44, kForJoints);
    const uint32_t holder = Call(ctx, base, sub_8264E158, memory, Load32(body), Load32(otherBody), joint, 1u);
    uint32_t last = Call(ctx, base, body_joint_add, bodies, holder, SignedShort(link), SignedShort(link + 2), uint32_t(hasMotor));
    // The holder has it now
    if (WasLastUse(joint))
        last = DeleteShared(ctx, base, joint, Call(ctx, base, memory_region_contains, joint));
    // An object that is in the world already needs its joint there at once
    if ((Load32(bodies + 4) & kAreInWorld) != 0 && Load8(kIsWorldClosed) == 0)
        return Call(ctx, base, physics_world_add_joint, Load32(kWorld), holder);
    return last;
})

// Makes the chains of an object: rows of bodies whose joints are calculated together, each with motors. A chain is only made if none of
// its parts is missing.
//   In:  r3 bodies: the bodies of an object {.., +4 bits, .., +32 the bodies, ..}
//        r4 model: {.., +72 the model's physics {.., +64 how many chains, +68 the chains, 24 bytes each}}
//        r5 belongsTo: to which body each bone belongs {.., +4 a byte for each, .., +260 for no bone}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82258890, body_chains_make, {
    const uint32_t bodies = ctx.r3.u32, model = ctx.r4.u32, belongsTo = ctx.r5.u32;
    constexpr uint32_t kChain = 6, kChainSize = 24, kAreInWorld = 8;
    uint32_t last = bodies;
    for (uint32_t which = 0; int32_t(which) < int32_t(Load32(Load32(model + 72) + 64)); which++)
    {
        const uint32_t chain = Load32(Load32(model + 72) + 68) + which * kChainSize;
        if (!IsChainWhole(ctx, base, model, belongsTo, chain, last))
            continue;
        GuestFrame frame(ctx, base, 368);
        // The chain holds a list of joints. From now on only the chain uses that list
        const uint32_t motors = frame.Address(32), one = frame.Address(144), other = frame.Address(80), body = frame.Address(20),
            otherBody = frame.Address(24), turn = frame.Address(48);
        const uint32_t joints = Call(ctx, base, sub_8264E6D0, NewShared(ctx, base, 64, kForJoints));
        const uint32_t holder = Call(ctx, base, sub_8264F300, NewShared(ctx, base, 60, kForJoints), joints);
        if (WasLastUse(joints))
            DeleteShared(ctx, base, joints, IsFromLevel(joints));

        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(chain)); i++)
        {
            // The next body
            const uint32_t bone = SignedShort(Load32(chain + 4) + i * 2);
            const uint32_t its = Signed8(Load8(bone == kNone ? belongsTo + 260 : belongsTo + 4 + bone));
            Call(ctx, base, sub_8264F228, holder, Load32(Load32(bodies + 32) + its * kBodySize + 64));
            if (int32_t(i) >= int32_t(Load32(chain) - 1))
                continue;
            // The joint to the one behind it, with its three motors
            const uint32_t link = Load32(chain + 16) + i * kLinkSize;
            const uint32_t about = Call(ctx, base, physics_model_joint_get, Load32(model + 72), link);
            for (uint32_t k = 0; k < 12; k += 4)
                Store32(motors + k, Call(ctx, base, joint_motor_create, model, link + 4 + k, frame.Address(44)));
            // Where it is on both bodies, and how these are turned to each other
            Call(ctx, base, body_joint_get_ends, bodies, model, belongsTo, one, other, body, otherBody, about);
            StoreTurnBetween(ctx, turn, Load32(body), Load32(otherBody));
            Call(ctx, base, sub_8264E580, joints, one + Ends::kPlace, other + Ends::kPlace, turn, Load32(motors), Load32(motors + 4),
                Load32(motors + 8));
            // The joint holds its motors now, so our own hold on them ends
            for (uint32_t k = 0; k < 12; k += 4)
                if (const uint32_t motor = Load32(motors + k); WasLastUse(motor))
                    DeleteShared(ctx, base, motor, IsFromLevel(motor));
        }
        // Note the chain in the object's list. If the object is in the world already, the chain goes there, too
        last = Call(ctx, base, body_joint_add, bodies, holder, kChain, which, 1u);
        if ((Load32(bodies + 4) & kAreInWorld) != 0 && Load8(kIsWorldClosed) == 0)
            last = Call(ctx, base, physics_world_add_joint, Load32(kWorld), holder);
    }
    return last;
})

// Collects the parts of an object that move together, joins their shapes into one, and finds how heavy it is and where its middle is.
//   In:  r3 bodies: the bodies of an object
//        r4 model: {.., +68 the object's model, +72 its physics {.., +92 the parts, 176 bytes each}}
//        r5 kinds: for each part how it moves (a byte): 6 only by the game, 7 not at all, ..
//        r6 parts: gets the numbers of the parts, a byte each
//        r7 countAt: gets how many
//        r8 whole: is handed on
//        r9 choice: is handed on
//        r10 which: is handed on
//        r1 + 84 weightAt: gets the weight
//        r1 + 92 middleAt: gets the middle, 16 bytes
//        r1 + 100 spreadAt: gets how the weight is spread, 48 bytes
//        r1 + 108 staysAt: gets (byte) 0
//        r1 + 116 materialAt: gets the highest number of a material
//        r1 + 124 noteAt: gets (byte) 1 if one of the parts has bit 4 not set
//        r1 + 132 specialAt: (byte) becomes 1 if one of the parts is special
//        r1 + 140 hasNoteAt: (byte) becomes 1 if the first part has bit 8
//   Out: r3 = the shape, or 0 if there are no parts
// (name unconfirmed)
H3_REPLACE_INT(82256C90, body_make_shape, {
    const uint32_t bodies = ctx.r3.u32, model = ctx.r4.u32, kinds = ctx.r5.u32, parts = ctx.r6.u32, countAt = ctx.r7.u32, whole = ctx.r8.u32;
    const uint32_t choice = ctx.r9.u32, which = ctx.r10.u32;
    enum { kByGame = 6, kNotAtAll = 7 };  // how a body moves
    constexpr uint32_t kWeightSize = 144, kMostParts = 64;
    const uint32_t caller = ctx.r1.u32;
    const uint32_t weightAt = Load32(caller + 84), middleAt = Load32(caller + 92), spreadAt = Load32(caller + 100),
        staysAt = Load32(caller + 108);
    const uint32_t materialAt = Load32(caller + 116), noteAt = Load32(caller + 124), specialAt = Load32(caller + 132),
        hasNoteAt = Load32(caller + 140);
    GuestFrame frame(ctx, base, 14224);
    ppc::FlushModeOff flushModeOff(ctx);
    Store8(noteAt, 0);
    Store32(countAt, 0);
    Store8(staysAt, 0);

    // Which parts hang together? First which links still hold (a bit for each), then what can be reached over them
    const uint32_t intactLinks = frame.Address(224);
    Call(ctx, base, object_links_note_intact, bodies, model, intactLinks);
    Store32(frame.Address(36), staysAt);
    Store32(frame.Address(28), which);
    Store32(frame.Address(12), countAt);
    Store32(frame.Address(4), parts);
    Store32(frame.Address(20), kMostParts);
    Call(ctx, base, broken_pieces_collect, bodies, model, kinds, intactLinks, whole, choice, 0u, choice);
    const uint32_t count = Load32(countAt);
    if (int32_t(count) <= 0)
        return 0;
    const uint32_t first = Signed8(Load8(parts)), moves = Signed8(Load8(kinds + first));
    const uint32_t keepsTree = moves == kNotAtAll || moves == kByGame ? 1u : 0u;
    const auto PartAt = [&](uint32_t i) { return Load32(Load32(model + 72) + 92) + Signed8(Load8(parts + i)) * kPartSize; };

    // How many parts have bit 4
    uint32_t withBit = 0, shape = 0;
    if (count == 1)
    {
        // A single part is easy: the model has everything
        const uint32_t part = PartAt(0), bits = Load16(part + 24);
        StoreFour(middleAt, LoadFour(part + 96));
        StoreFloat(weightAt, Real(part + 92));
        for (uint32_t i = 0; i < 48; i += 16)
            StoreFour(spreadAt + i, LoadFour(part + 112 + i));
        Store32(materialAt, SignedShort(part + 30));
        shape = Load32(part + 88);
        AddUse(shape);
        Store8(specialAt, Load8(specialAt) | (Load16(part + 174) & 1));
        Store8(hasNoteAt, Load8(hasNoteAt) | ((bits >> 3) & 1));
        withBit = (bits >> 2) & 1;
    }
    else
    {
        // A list of the weights {where it is, how many, how many it has room for}, and what comes out of it
        const uint32_t weights = frame.Address(736), sum = frame.Address(80), place = frame.Address(160), shapes = frame.Address(9968),
            shapeCount = frame.Address(48);
        const uint32_t firstPart = Load32(Load32(model + 72) + 92) + first * kPartSize;
        const uint32_t pose = TagData(Load32(Load32(model + 68) + 12));
        Store32(shapeCount, 0);
        Store32(weights + 4, count);
        Store32(weights, frame.Address(752));
        Store32(weights + 8, 0x80000000 | kMostParts);
        for (uint32_t i = 0; i < kMostParts; i++)
            ClearWeight(frame.Address(752) + i * kWeightSize);
        StoreFloat(sum, Real(kZero));
        StoreFloat(sum + 4, Real(kZero));
        for (uint32_t i = 16; i < 80; i += 16)
            StoreFour(sum + i, FourZeros());
        Store32(materialAt, 0);
        Store8(hasNoteAt, Load8(hasNoteAt) | ((Load16(firstPart + 24) >> 3) & 1));
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(countAt)); i++)
        {
            // The shape of this part, and where it is on the bone of the first part
            const uint32_t part = PartAt(i);
            Call(ctx, base, body_shape_add, SignedShort(firstPart), keepsTree, part, pose, place, shapes, shapeCount);
            const uint32_t entry = Load32(weights) + i * kWeightSize;
            for (uint32_t k = 0; k < 64; k += 16)
                StoreFour(entry + 80 + k, LoadFour(place + k));
            StoreFloat(entry, Real(kZero));
            StoreFloat(entry + 4, Real(part + 92));
            for (uint32_t k = 0; k < 64; k += 16)
                StoreFour(entry + 16 + k, LoadFour(part + 96 + k));
            Store8(specialAt, Load8(specialAt) | (Load16(part + 174) & 1));
            Store32(materialAt, uint32_t(std::max(int32_t(Load32(materialAt)), int32_t(SignedShort(part + 30)))));
            withBit += (Load16(part + 24) >> 2) & 1;
        }
        // The weight of all together
        const uint32_t madeCount = Load32(shapeCount);
        Call(ctx, base, sub_82614468, weights, sum);
        StoreFour(middleAt, LoadFour(sum + 16));
        for (uint32_t i = 0; i < 48; i += 16)
            StoreFour(spreadAt + i, LoadFour(sum + 32 + i));
        StoreFloat(weightAt, Real(sum + 4));
        // One shape of many; it keeps the single ones now
        shape = Call(ctx, base, sub_82620320, NewShared(ctx, base, 80, kForShapes), shapes, madeCount);
        for (uint32_t i = 0; int32_t(i) < int32_t(madeCount); i++)
            if (const uint32_t single = Load32(shapes + i * 4); WasLastUse(single))
                DeleteShared(ctx, base, single, IsFromLevel(single));
        FreeList(ctx, base, weights, kWeightSize);
    }
    // Is there one without that bit?
    Store8(noteAt, Load32(countAt) != withBit);
    return shape;
})

// Closes the gaps at the joints of a body: moves each body that hangs on this one so that the two ends of the joint meet, and goes on
// with that one.
//   In:  r3 bodies: the bodies of an object {.., +32 the bodies, .., +116 its joints, 12 bytes each {.., +8 the joint {.., +20 and +24
//          its two bodies}}, +120 how many}
//        r4 which: the body that stays where it is
//        r5 done: one bit for each body that was already here
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82254928, body_update_part_and_neighbors, {
    const uint32_t bodies = ctx.r3.u32, which = ctx.r4.u32, done = ctx.r5.u32;
    constexpr uint32_t kWhichBody = 0x2002, kWhichObject = 0x2001;
    const auto WordOf = [&](uint32_t body) { return done + uint32_t(int32_t(body) >> 5) * 4; };
    Store32(WordOf(which), ShiftBit(which & 31) | Load32(WordOf(which)));
    // A body has a list of notes {which, .., +8 the note (8 bytes)}
    const auto Note = [](uint32_t body, uint32_t wanted) -> uint32_t {
        const uint32_t count = Load32(body + 80), notes = Load32(body + 76);
        for (uint32_t i = 0; int32_t(i) < int32_t(count); i++)
            if (Load32(notes + i * 16) == wanted)
                return uint32_t(Load64(notes + i * 16 + 8));
        return 0;
    };
    const auto IsWaiting = [&](uint32_t body) { return body != kNone && (ShiftBit(body & 31) & Load32(WordOf(body))) == 0; };
    uint32_t last = bodies;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(bodies + 120)); i++)
    {
        const uint32_t joint = Load32(Load32(bodies + 116) + i * 12 + 8), one = Load32(joint + 20), other = Load32(joint + 24);
        const uint32_t first = Note(one, kWhichBody), object = Note(other, kWhichObject);
        const uint32_t second = object != 0 && object != kNone ? Note(other, kWhichBody) : kNone;  // else it hangs on the world
        const bool isFirst = first == which && IsWaiting(second);
        if (!isFirst && !(second == which && IsWaiting(first)))
            continue;

        // Where is the joint, seen from each of the two bodies?
        GuestFrame frame(ctx, base, 464);
        ppc::FlushModeOff flushModeOff(ctx);
        const uint32_t next = isFirst ? second : first, here = frame.Address(16), there = frame.Address(0), place = frame.Address(160),
            nextPlace = frame.Address(32), rows = frame.Address(224);
        Call(ctx, base, body_joint_get_pivots, bodies, i, isFirst ? here : there, isFirst ? there : here);
        Call(ctx, base, body_part_get_place, bodies, which, place);
        Call(ctx, base, body_part_get_place, bodies, next, nextPlace);
        double from[3], to[3];
        PlaceOnBody(place, here, from);
        PlaceOnBody(nextPlace, there, to);
        // Is there a gap between the two? Then move the next one
        const double x = Single(to[0] - from[0]), y = Single(to[1] - from[1]), z = Single(to[2] - from[2]);
        if (Single(x * x + Single(z * z + Single(y * y))) > Real(kSamePlace))
        {
            StoreFloat(nextPlace + 40, Single(Real(nextPlace + 40) - x));
            StoreFloat(nextPlace + 44, Single(Real(nextPlace + 44) - y));
            StoreFloat(nextPlace + 48, Single(Real(nextPlace + 48) - z));
            StoreRows(rows, nextPlace + 4, 12);
            Call(ctx, base, group_place_body, bodies, next, rows);
        }
        last = Call(ctx, base, body_update_part_and_neighbors, bodies, next, done);
    }
    return last;
})

// Moves a body that is stuck in something up. Begins at the height that the steps so far give, and goes down step by step as long as
// something is in the way.
//   In:  r3 bodies: the bodies of an object {.., +8 the object, .., +32 the bodies}
//        r4 which: which body
//        r6 shape: its shape {.., +12 its kind, +16 its radius, .., +32 and +48 its two ends}
//        r8 steps: how many steps up at most; below 0 it goes down first
//        r9 stepsOut: gets how many steps there are left
//        f1 height: how high a step is
//   Out: r3 = 1 if it was moved, 0 if there is no room
// (name unconfirmed)
H3_REPLACE_INT(822554F8, body_push_up_step_by_step, {
    const uint32_t bodies = ctx.r3.u32, which = ctx.r4.u32, shape = ctx.r6.u32, steps = ctx.r8.u32, stepsOut = ctx.r9.u32;
    const double height = ctx.f1.f64;
    constexpr uint32_t kCapsule = 7, kCharacter = 11;
    GuestFrame frame(ctx, base, 832);
    ppc::FlushModeOff flushModeOff(ctx);
    // Where the body is now, but that many steps higher
    const uint32_t rows = frame.Address(16), highest = rows + 56, hits = frame.Address(0), placed = frame.Address(144);
    const uint32_t body = Load32(Load32(bodies + 32) + which * kBodySize + 64), kind = Load32(shape + 12);
    for (uint32_t i = 0; i < 64; i += 16)
        StoreFour(rows + i, LoadFour(body + 176 + i));
    StoreFloat(highest, Single(ToReal(steps) * height + Real(highest)));
    // The shape of a character is tested a bit thinner
    uint32_t tested = shape;
    if (kind == kCapsule)
    {
        const double thinner = -Single(Real(kSkin) * Real(kFour) - Real(shape + 16)), thinnest = Real(kThinnest);
        ctx.f1.f64 = thinner > thinnest ? thinner : thinnest;
        tested = frame.Address(208);
        Call(ctx, base, physics_capsule_construct, tested, shape + 32, shape + 48);
    }
    const uint32_t memory = NewShared(ctx, base, 320, kForStandIns);
    const uint32_t standIn = Call(ctx, base, havok_shape_phantom_new, memory, tested, rows, CollisionGroup(Load32(bodies + 8), kCharacter));
    Call(ctx, base, havok_world_add_phantom, Load32(kWorld), standIn);
    Store32(hits, kNoteHit);

    const bool isUp = int32_t(steps) > 0;
    const int32_t step = isUp ? -1 : 1;
    uint32_t wasMoved = 0;
    for (int32_t left = int32_t(steps) + step; isUp ? left >= 0 : left <= 0; left += step)
    {
        Store8(hits + 4, 0);
        Call(ctx, base, havok_shape_phantom_set_transform, standIn, rows);
        CallMethod(ctx, base, standIn, 56, hits);
        if (Load8(hits + 4) != 0)
        {
            // Something is there: one step on
            StoreFloat(highest, Single(Real(isUp ? kMinusOne : kOne) * height + Real(highest)));
            continue;
        }
        // There is room: put the body there
        Store32(stepsOut, steps - uint32_t(left));
        StoreRows(placed, rows, 16);
        Call(ctx, base, group_place_body, bodies, which, placed);
        wasMoved = 1;
        break;
    }
    Call(ctx, base, havok_world_remove_phantom, Load32(kWorld), standIn);
    Call(ctx, base, havok_reference_remove, standIn);
    return wasMoved;
})

// Looks around a place for a point where a shape has room: first at the place itself, then in 17 directions, or in 26. If wanted, the
// point must also be seen from another one.
//   In:  r3 the shape
//        r4 object: the object that it belongs to: that one doesn't count, or kNone
//        r5 kind: what kind of thing it is, for the collisions
//        r6 place: {size, forward, left, up, +40 the place}
//        r7 offset: what is added to the point before looking whether it is in a wall, three numbers
//        r8 found: gets the point, three numbers
//        r9 room: gets in which room of the level that is, or a byte kNone
//        f1 ring: how much of the distance is level
//        f2 distance: how far from the place
//        r1 + 95 goesDown: (byte) 1 for the directions down as well
//        r1 + 100 seenFrom: from where it must be seen, or 0
//        r1 + 108 ignored: an object that may be between the two, or kNone
//   Out: r3 = 1 if there is such a point
// (name unconfirmed)
H3_REPLACE_INT(8225D210, shape_find_room_around, {
    const uint32_t shape = ctx.r3.u32, object = ctx.r4.u32, kind = ctx.r5.u32, place = ctx.r6.u32, offset = ctx.r7.u32, found = ctx.r8.u32;
    const uint32_t room = ctx.r9.u32;
    const double ring = ctx.f1.f64;
    const double distance = ctx.f2.f64;
    const uint32_t caller = ctx.r1.u32, goesDown = Load8(caller + 95), seenFrom = Load32(caller + 100), ignored = Load32(caller + 108);
    GuestFrame frame(ctx, base, 464);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t rows = frame.Address(208), hits = frame.Address(112), point = frame.Address(0), higher = frame.Address(96),
        line = frame.Address(160), group = CollisionGroup(object, kind);
    uint32_t nearby = 0, ignoredBodies = kNone;
    // It has to be seen: collect what could be in between
    if (seenFrom != 0)
    {
        nearby = MakeNearbyBox(ctx, base, place, seenFrom, offset, distance, group, frame.Address(64));
        if (ignored != kNone)
            ignoredBodies = Load32(Data(ctx, ignored) + 160);
    }
    // A stand-in for the shape, which is put from point to point
    StoreRows(rows, place + 4, 12);
    const uint32_t memory = NewShared(ctx, base, 320, kForStandIns);
    const uint32_t standIn = Call(ctx, base, havok_shape_phantom_new, memory, shape, rows, group);
    Call(ctx, base, havok_world_add_phantom, Load32(kWorld), standIn);
    Store32(hits, kNoteHit);

    // Try the place itself first, then one direction after the other
    const uint32_t count = goesDown != 0 ? 27 : 18;
    uint32_t wasFound = 0;
    for (uint32_t i = 0; i < count && wasFound == 0; i++)
    {
        if (!GoWay(place, kWays + i * 12, ring, distance, found))
            continue;
        // Does the shape touch something there?
        StoreRow(rows + 48, found);
        Store8(hits + 4, 0);
        Call(ctx, base, havok_shape_phantom_set_transform, standIn, rows);
        CallMethod(ctx, base, standIn, 56, hits);
        if (Load8(hits + 4) != 0)
            continue;
        // Is there a wall, or something that blocks the view?
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(point + k, Single(Real(found + k) + Real(offset + k)));
        if (!HasRoom(ctx, base, point, kind, object, higher)
            || (nearby != 0 && !IsSeen(ctx, base, nearby, seenFrom, point, ignoredBodies, line)))
            continue;
        // This is the point, if it is inside of the level
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(found + k, Real(rows + 48 + k));
        Call(ctx, base, cluster_reference_from_point, room, point);
        wasFound = Load8(room) != 255;
    }
    // Take the helpers out of the world again
    Call(ctx, base, havok_world_remove_phantom, Load32(kWorld), standIn);
    Call(ctx, base, havok_reference_remove, standIn);
    if (nearby != 0)
    {
        Call(ctx, base, havok_world_remove_phantom, Load32(kWorld), nearby);
        Call(ctx, base, havok_reference_remove, nearby);
    }
    return wasFound;
})

// Goes over a piece of glass from surface to surface, and lists those that are still whole.
//   In:  r3 part: which part of the level
//        r4 thing: which of the things that are built into it, or kNone for the level itself
//        r5 piece: the number of the piece
//        r6 surface: where to begin
//        r7 mesh: its surfaces {.., +60 how many, +64 the surfaces, .., +76 the edges}
//        r8 countOut: gets how many are in the list
//        r9 list: gets their numbers, 1,024 at most
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8222A230, glass_piece_collect_surfaces, {
    const uint32_t part = ctx.r3.u32, thing = ctx.r4.u32, piece = ctx.r5.u32, surface = ctx.r6.u32, mesh = ctx.r7.u32, countOut = ctx.r8.u32;
    const uint32_t list = ctx.r9.u32;
    constexpr uint32_t kMost = 1024, kSurfaceSize = 12, kEdgeSize = 12, kThingSize = 120, kKindSize = 184;
    const uint32_t definition = TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12));
    // For each piece 256 bits: which of its surfaces are whole
    uint32_t whole = 0;
    if (thing == kNone)
        whole = Load32(definition + 232);
    else
    {
        const uint32_t kinds = Load32(kSolidKinds + (TlsSlot(ctx, tls::kThreadIndex) << 8) + part * 12);
        whole = Load32(kinds + SignedShort(Load32(definition + 436) + thing * kThingSize + 52) * kKindSize + 144);
    }
    whole += piece * 32;
    GuestFrame frame(ctx, base, 24688);
    const uint32_t seen = frame.Address(20496), surfaces = Load32(mesh + 64), edges = Load32(mesh + 76);
    Store32(countOut, 0);
    Call(ctx, base, memory_fill, seen, 0u, uint32_t(int32_t(Load32(mesh + 60) + 31) >> 5) * 4);

    const auto SurfaceAt = [&](uint32_t which) { return surfaces + which * kSurfaceSize; };
    const auto IsSet = [](uint32_t bits,
        uint32_t which) { return (ShiftBit(which & 31) & Load32(bits + uint32_t(int32_t(which) >> 5) * 4)) != 0; };
    // Begins with a surface: notes that it was here, and lists it if it is whole
    const auto Visit = [&](uint32_t which) {
        const uint32_t address = SurfaceAt(which), word = seen + uint32_t(int32_t(which) >> 5) * 4;
        Store32(word, ShiftBit(which & 31) | Load32(word));
        if (const uint32_t count = Load32(countOut); IsSet(whole, SignedShort(address + 6)) && int32_t(count) < int32_t(kMost))
        {
            Store32(countOut, count + 1);
            Store32(list + count * 4, which);
        }
        return Followed{ which, address, Load16(address + 2), false };
    };
    // Walks around each surface. At an edge to one that wasn't visited yet, that one comes first
    std::array<Followed, kMost> path;
    path[0] = Visit(SignedShort(uint32_t(uint16_t(surface))));
    uint32_t depth = 1;
    while (depth != 0)
    {
        Followed& now = path[depth - 1];
        // The surface on the other side of this edge
        const uint32_t edge = edges + now.edge * kEdgeSize;
        now.isRight = SignedShort(edge + 10) == now.surface;
        const uint32_t neighbor = SignedShort(now.isRight ? edge + 8 : edge + 10);
        if (!IsSet(seen, neighbor) && SignedShort(SurfaceAt(neighbor) + 8) == piece && depth < kMost)
        {
            path[depth++] = Visit(neighbor);
            continue;
        }
        // The next edge. Once around: back to the surface before this one
        for (; depth != 0; --depth)
        {
            Followed& last = path[depth - 1];
            last.edge = Load16(edges + last.edge * kEdgeSize + (last.isRight ? 6 : 4));
            if (last.edge != Load16(last.address + 2))
                break;
        }
    }
    return part;
})

// Pushes a point away from the invisible walls and ceilings of a level, which only stop cameras and what flies. Scripts can switch them
// on and off.
//   In:  r3 the point, three numbers; it is changed
//        f1 radius: how near it may get to them
//        f2 reach: how far to look
//   Out: r3 = 1 if it was moved
// (name unconfirmed)
H3_REPLACE_INT(82226918, point_push_out_of_camera_walls, {
    const uint32_t point = ctx.r3.u32;
    const double radius = ctx.f1.f64;
    const double reach = ctx.f2.f64;
    constexpr uint32_t kPartSizeOfLevel = 108;
    GuestFrame frame(ctx, base, 33056);
    ppc::FlushModeOff flushModeOff(ctx);
    NearWall nearest;
    nearest.distance = Real(kLargest);
    for (uint32_t part = 0; part < 32; part++)
    {
        if ((Load32(kLoadedParts) >> part & 1) == 0)
            continue;
        // Each part of the level that is loaded may have such walls. Keep the nearest one
        const uint32_t tag = Load32(Load32(Load32(kScenario) + 24) + part * kPartSizeOfLevel + 28);
        if (tag == kNone)
            continue;
        if (const uint32_t definition = TagData(tag); definition != 0 && Load32(definition + 4) != 0)
            LookAtWalls(ctx, base, part, definition, point, radius, reach, frame.Address(0), nearest);
    }
    // Only a point behind the wall's plane is pushed back
    if (nearest.part == kNone || !(nearest.abovePlane < Real(kZero)))
        return 0;

    // Seen from the edge of the wall the way to it is of no use: then straight away from its plane
    const bool isAtEdge = (nearest.angle < Real(kZero) ? -nearest.angle : nearest.angle) > Real(kNearlyFlat);
    const uint32_t* const way = isAtEdge ? nearest.plane : nearest.way;
    const double distance = isAtEdge ? nearest.abovePlane : nearest.distance;
    // Move it by that much
    for (uint32_t i = 0; i < 3; i++)
        StoreFloat(point + i * 4, Single(double(std::bit_cast<float>(way[i])) * -distance + Real(point + i * 4)));
    return 1;
})
