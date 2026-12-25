# What the objects of the game consist of

Everything that stands, lies or moves on a map is an "object": a character, a weapon, a door, a crate. There are 14 kinds of them, and
the game has a list of those at `0x8273E2DC`.

A kind is put together from **parts**, from the general to the special:

| Kind | Parts |
|---|---|
| biped (a character on two legs) | object, motor, unit, biped |
| vehicle | object, motor, unit, vehicle |
| giant (the Scarab) | object, motor, unit, giant |
| creature (an infection form) | object, motor, creature |
| weapon / equipment | object, item, weapon / equipment |
| machine (a door, a lift) / control / terminal | object, device, machine / control / terminal |
| projectile, scenery, sound scenery, crate, effect scenery | object, and one of their own |

So what is true for every weapon stands in the part "weapon", and what a weapon has in common with a piece of equipment stands in "item".

## What can happen to an object

Each part has a place for a function for everything that can happen. When it does, the game goes through the parts of that object and
calls the function of each; a part that doesn't care has none. Our functions are called `<part>_<what happens>`, such as `biped_new`:

| Place | Name | When |
|---|---|---|
| +28, +32 | `initialize`, `dispose` | the program starts, or ends |
| +36, +40 | `initialize_for_new_map`, `dispose_from_old_map` | a map begins, or is left |
| +52 | `adjust_placement` | before an object is made: corrects where and how it shall be |
| +56 | `new` | it is made. If one part answers 0, it can't be |
| +60 | `place` | it was placed by whoever made the level; it gets those settings |
| +68 | `create_children` | right after `new`: makes what is attached to it |
| +72 | `delete` | it goes away |
| +76, +80 | `update`, `update_late` | each tick; `update_late` goes through the parts from the last one to the first |
| +88 | `is_in_clusters` | is it in one of these rooms of the map? |
| +92 | `get_function_value` | a light, a sound or an animation asks for one of its numbers by name, such as "speed" |
| +96, +100 | `network_attach`, `network_detach` | the other consoles shall know about it, or not any more |
| +104, +108 | `attach`, `detach` | it is fastened to another object, or comes off |
| +116 | `forget_object` | another object is about to be deleted: nobody may remember it |
| +136 | `correct_orientation` | it is turned: a character has to stay upright |
| +148, +152 | `move_bones`, `move_matrices` | changes its pose before it is drawn |
| +160 | `teleported` | it was put somewhere else at once |

What some other places are for isn't known yet. The names of the parts come from the game; what a place means comes from the functions
that call it, so those words are ours. `tools/re/name_tables.py <snapshot> --objects` prints the whole table. What the part "motor" does is
explained in `motor_names.h`.
