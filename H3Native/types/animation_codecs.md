# How animations are packed ("codecs")

An animation says for each bone and each picture how the bone is turned, where it is, and how big it is. That would be far too much data, so it is packed, in one of
nine ways. The first byte of the packed data says which one; the game calls these "codecs", like the programs that pack sound and video.

The table is at `0x8279D838`, 52 bytes for each:

| No. | Name in the game | What is kept |
| --- | --- | --- |
| 0 | `_no_compression_codec` | nothing (it has no functions) |
| 1 | `_uncompressed_static_data_codec` | one pose only, for bones that don't move during the animation |
| 2 | `_uncompressed_animated_data_codec` | each picture |
| 3 | `_8byte_quantized_rotation_only_codec` | each picture, with the rotations as four 16-bit numbers |
| 4 | `byte_keyframe_lightly_quantized` | only some pictures ("keys"), and what is between them is worked out; one byte says at which picture a key is |
| 5 | `word_keyframe_lightly_quantized` | the same with two bytes, for animations longer than 256 pictures |
| 6, 7 | `reverse_byte_..`, `reverse_word_..` | the same functions as 4 and 5 |
| 8 | `_blend_screen_codec` | poses for directions (aiming, looking), not for points in time |

Each record: `+0` its name, then these functions:

| Place | Gives | Name of the function in our lists |
| --- | --- | --- |
| +12, +16, +20 | the rotation, position or size of one bone in one picture | `animation_codec_<name>_get_rotation`, `_get_position`, `_get_scale` |
| +24, +28, +32 | the same between two pictures | `.._get_rotation_between` and so on |
| +36, +40 | the pose of all bones, in one picture or between two | `.._get_pose`, `.._get_pose_between` |

They write a bone as 32 bytes: the rotation (a quaternion, 4 numbers), the position (3 numbers) and the size.

The packed data begins with a header: `+0` the codec, `+12` and `+16` where the positions and sizes begin, `+20`, `+24` and `+28` how many bytes of rotations, positions
and sizes there are for each bone. The keyframe codecs use their headers differently.

All of them are rewritten: see `objects/packed_animations*.cpp` and `objects/packed_animations.h`. They work on four numbers at once, like the console's vector unit
(`cseries/four_numbers.h`).
