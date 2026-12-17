# Type database

The game's data structures as C++ (docs/ROADMAP.md 6.0), one source of
truth for decompiled code, tools and Ghidra:

- `game_state_slots.h`: every game state TLS slot with its allocation
  name, data array geometry and registry entry. Generated:
  `python3 -I tools/re/type_db.py slots <snapshot.mem> --out
  H3Native/types/game_state_slots.h` (a call recording snapshot; needs
  `tools/re/port.py index` first).
- `data_array.h`: data array and object headers, datum handles.

Fields confirmed by the retail code only; unknown ones are `unknownNN`.
Per-structure field names still live where they were found
(`game/game_state_layout.h`, the `k...` offset constants in each
subsystem's natives) and move here as structures get complete.
