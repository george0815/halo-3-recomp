// The game's own variables: controllers, cameras and what the players see.
// One name for each variable, used by all natives. The value is the variable's address in the game's memory: Load32(kName) reads it.
//
// Comments: "+4" is the place of something in the variable (4 bytes behind its beginning), {a, b, .., +8 c} what lies there one after the
// other. "In it" means: a part of the variable above, with a name of its own because functions use its address directly.
// "(name unconfirmed)": we aren't sure what it is.

#pragma once

#include <cstdint>

namespace h3::native::vars
{
    inline constexpr uint32_t kFlyingCameraSpeed = 0x82744608;  // how fast the free camera flies, 1 = as usual

    inline constexpr uint32_t kCameraGroupSizes = 0x82745EB0;  // (shorts) how many numbers each of the six groups of a camera's movement has

    // what the controllers do: {(byte) it is ready, +1 (byte) replaced by a test, .., +18 (bytes) is it there, +22 the buttons, 60 bytes for each
    // controller, +280 those of the test}
    inline constexpr uint32_t kInputState = 0x827D1DA0;
    inline constexpr uint32_t kInputIsReplaced = 0x827D1DA1;  // in it (byte): 1 if a test gives the input
    inline constexpr uint32_t kInputIsThere = 0x827D1DB2;  // in it: a byte for each controller, whether there is one
    inline constexpr uint32_t kInputButtons = 0x827D1DB6;  // in it: buttons and sticks, 60 bytes for each controller
    inline constexpr uint32_t kInputReplacement = 0x827D1EB8;  // in it: the buttons and sticks from the test
    // how fast the two motors of each controller turn, two shorts for each: the first's left one
    inline constexpr uint32_t kRumbleSpeeds = 0x827D1EF4;
    inline constexpr uint32_t kRumbleSpeeds0Right = 0x827D1EF6;  // the first controller's right motor
    inline constexpr uint32_t kRumbleSpeeds1Left = 0x827D1EF8;  // the second's left one
    inline constexpr uint32_t kRumbleSpeeds1Right = 0x827D1EFA;  // the second's right one
    inline constexpr uint32_t kRumbleSpeeds2Left = 0x827D1EFC;  // the third's left one
    inline constexpr uint32_t kRumbleSpeeds2Right = 0x827D1EFE;  // the third's right one
    inline constexpr uint32_t kRumbleSpeeds3Left = 0x827D1F00;  // the fourth's left one
    inline constexpr uint32_t kRumbleSpeeds3Right = 0x827D1F02;  // the fourth's right one

    inline constexpr uint32_t kWatchedPlayers = 0x827E7BFC;  // for each user the player that the camera follows, or -1
    inline constexpr uint32_t kNewestDirections = 0x827E7C10;  // for each user where they look right now, for the drawing: {(byte) it is new, ..}
    inline constexpr uint32_t kPictureNoise = 0x827E7CB0;  // four numbers for the noise in the picture

    inline constexpr uint32_t kFadeWasSent = 0x827F18B4;  // (bytes) for each user: their fade was given to the console

    // camera_fov_scale: how wide the cameras look; the settings of the cameras follow, 144 bytes
    inline constexpr uint32_t kCameraFovScale = 0x828C42A0;
    inline constexpr uint32_t kCameraTurnAround = 0x828C42A4;  // how fast the free camera turns to the sides
    inline constexpr uint32_t kCameraTurnUp = 0x828C42A8;  // how fast it turns up and down
    inline constexpr uint32_t kCameraSpeedAhead = 0x828C42AC;  // how fast it flies ahead
    inline constexpr uint32_t kCameraSpeedAside = 0x828C42B0;  // how fast it flies to the sides
    inline constexpr uint32_t kCameraSpeedUp = 0x828C42B4;  // how fast it rises
    inline constexpr uint32_t kDeadCameraTime = 0x828C42B8;  // the camera on a dead player: how long it takes from its first distance to the last one
    inline constexpr uint32_t kDeadCameraFirstDistance = 0x828C42C0;  // how far away it is in the first picture after the death
    inline constexpr uint32_t kDeadCameraDistance = 0x828C42C4;  // how far away it is in the end
    inline constexpr uint32_t kDeadCameraHeight = 0x828C42C8;  // how far above the body it looks
    inline constexpr uint32_t kDeadCameraHighest = 0x828C42CC;  // the highest angle that it can rise to, in radians
    inline constexpr uint32_t kDeadCameraDelay = 0x828C42D0;  // how many seconds later it follows the one who killed the player
    inline constexpr uint32_t kDeadCameraSeconds = 0x828C42D4;  // how long the camera shows a dead player before it circles around them
    inline constexpr uint32_t kDeadBodyFast = 0x828C42D8;  // a body that is faster than this still falls or slides
    inline constexpr uint32_t kCameraFaster = 0x828C42DC;  // how many times faster the free camera is with the button for speed
    inline constexpr uint32_t kCameraFasterTime = 0x828C42E0;  // how long it takes until it is that fast
    inline constexpr uint32_t kCameraFasterCurve = 0x828C42E4;  // (2 bytes) which way it goes there
    inline constexpr uint32_t kCameraZoomAngle = 0x828C42E8;  // how wide it looks with a zoom, in degrees
    inline constexpr uint32_t kCameraZoomTurn = 0x828C42EC;  // how much slower it turns then
    inline constexpr uint32_t kCameraRadius = 0x828C42F0;  // how much room the free camera needs around it
    inline constexpr uint32_t kCameraDelay = 0x828C42F4;  // how quickly the free camera does what the player wants, in seconds
    inline constexpr uint32_t kCameraZoomTime = 0x828C42F8;  // how long it takes to zoom in or out
    inline constexpr uint32_t kCameraRiseTime = 0x828C42FC;  // how long it takes until it rises with full speed
    inline constexpr uint32_t kFollowCameraNearest = 0x828C4304;  // the camera that follows somebody: how near it may be
    inline constexpr uint32_t kFollowCameraFarthest = 0x828C4308;  // how far away
    inline constexpr uint32_t kFollowCameraDelay = 0x828C430C;  // how quickly it does what the player wants, in seconds
    inline constexpr uint32_t kFollowCameraMinElevation = 0x828C4314;  // the lowest angle that it can move to, in radians
    inline constexpr uint32_t kFollowCameraMaxElevation = 0x828C4318;  // the highest one
    inline constexpr uint32_t kFilmFadeInTime = 0x828C4324;  // after a jump in a film: how long the picture takes to come back from black

    inline constexpr uint32_t kButtonMessages = 0x829E7480;  // a list for several threads: messages about buttons that wait
    inline constexpr uint32_t kButtonMessagesFree = 0x829E7488;  // the ones that aren't used
    inline constexpr uint32_t kButtonSettings = 0x829E74A0;  // for each controller what its buttons do and how fast its sticks turn, 52 bytes each
    // the buttons and sticks of each controller, 256 bytes each: 16 entries of 12 bytes {how long, .., (byte) since when ..}, .., +236 and +240 how
    // fast the sticks turn
    inline constexpr uint32_t kButtons = 0x829E7570;
    inline constexpr uint32_t kButtonLayouts = 0x829E7579;  // in it (byte): which button of the controller each entry is, or 255
    inline constexpr uint32_t kButtonUp = 0x829E7588;  // in it: entry 2: up on the cross
    inline constexpr uint32_t kLeftStickPress = 0x829E75D0;  // in it: entry 8: the left stick is pressed in
    inline constexpr uint32_t kRightStickPress = 0x829E75DC;  // in it: entry 9: the right stick is pressed in
    inline constexpr uint32_t kButtonA = 0x829E75E8;  // in it: entry 10
    inline constexpr uint32_t kButtonAIsUsed = 0x829E75EB;  // in it (byte): bit 0: somebody has already used this press
    inline constexpr uint32_t kButtonY = 0x829E760C;  // in it: entry 13

    inline constexpr uint32_t kButtonsReadTime = 0x829E7970;  // when the buttons were read last, in milliseconds
    inline constexpr uint32_t kControllerWasThere = 0x829E7974;  // (bytes) for each controller whether it was there the last time
}
