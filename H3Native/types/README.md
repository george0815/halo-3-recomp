# Type database

The game's data structures as C++ (docs/ROADMAP.md 6.0), one source of
truth for decompiled code, tools and Ghidra:

- `game_state_slots.h`: every game state TLS slot with its allocation
  name, data array geometry and registry entry. Generated:
  `python3 -I tools/re/type_db.py slots <snapshot.mem> --out
  H3Native/types/game_state_slots.h` (a call recording snapshot; needs
  `tools/re/port.py index` first).
- `data_array.h`: data array and object headers, datum handles.
- `game_state_fields.h`: every data array element field the native
  replacements read or write (offset, width, float or not, how often read
  and written, one native that does). Generated: `python3 -I
  tools/re/type_db.py fields --out H3Native/types/game_state_fields.h
  --json private/re/types.json`; rerun as ports add fields. The JSON goes
  to Ghidra through `tools/re/ghidra/ApplyTypes.java`.

- `string_names.h`: the game's own names for the numbers that stand for
  texts (markers, animations, values for effects). Look new ones up with
  `tools/re/string_ids.py <file.map> <number>`.
- `network_names.h`: the states of a network game, and how sessions, messages and the simulation work together
- `game_systems.md`: the 92 systems that the game consists of (players, objects, sound, AI ..), and what happens when a map begins. A good place
  to start reading.
- `object_parts.md`: which parts the objects of the game (characters, vehicles, weapons, doors) consist of, and what can happen to them.
  Read this first if you see a function called `biped_new` or `vehicle_update`.
- `animation_codecs.md`: the nine ways in which the game packs its animations.
- `mixing_boards.h`: how several animations play on one body at the same time ("mixing board"), and the names of all its places
- `motor_names.h`: what a unit can do with its body ("motor"): the 16 states it can be in, the tasks in each state, and the actions
  that the player or the AI asks for, with how the three work together. Printed by `tools/re/name_tables.py <snapshot> --motor`.
- `behavior_names.h`: what AI characters can do ("behaviors"), with the
  game's own names, and how a behavior's functions work together.
- `graphics_names.h`: the pictures that the game draws into, its own
  shaders, the kinds of vertices and the ways of drawing. Both come from
  lists in the game (`tools/re/name_tables.py`) and the names of its tags
  (`tools/re/tag_names.py`).

Fields confirmed by the retail code only; unknown ones are `unknownNN`.
Per-structure field names still live where they were found
(`game/game_state_layout.h`, the `k...` offset constants in each
subsystem's natives) and move here as structures get complete.
