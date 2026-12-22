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

Fields confirmed by the retail code only; unknown ones are `unknownNN`.
Per-structure field names still live where they were found
(`game/game_state_layout.h`, the `k...` offset constants in each
subsystem's natives) and move here as structures get complete.
