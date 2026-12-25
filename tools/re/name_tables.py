#!/usr/bin/env python3
"""Finds the tables of names that are left in the game itself, and what the behaviors of the AI, the motor of a unit
and the kinds of objects consist of.

For its logs, the game keeps lists such as "accum_LDR, accum_HDR, post_LDR, ..": what each number of a kind is called. They tell us
what the numbers in the code mean. This looks through a memory snapshot of a film test (private/calls/<film>/calls/tick_*.mem, see
tools/films/README.md; the place in the file is the address in the game).

  name_tables.py <snapshot.mem>              print each table: address, then number:name
  name_tables.py <snapshot.mem> --behaviors  print each behavior of the AI: number, name, kind, then its functions
  name_tables.py <snapshot.mem> --symbols    a name for each function that belongs to one behavior only, as CSV. For
                                             naming/build_symbols.py: save it as private/re/behaviors.csv
  name_tables.py <snapshot.mem> --motor      print what a unit can do with its body: its states, then the tasks, then the actions
  name_tables.py <snapshot.mem> --motor-symbols  the same as --symbols for those: save it as private/re/motor.csv
  name_tables.py <snapshot.mem> --objects    print what the kinds of objects (biped, vehicle, weapon ..) consist of, with the functions
  name_tables.py <snapshot.mem> --object-symbols  the same as --symbols for those: save it as private/re/object_parts.csv
  name_tables.py <snapshot.mem> --systems    print the game's systems (players, objects, sound, AI ..) with their functions
  name_tables.py <snapshot.mem> --system-symbols  the same as --symbols for those: save it as private/re/game_systems.csv
  name_tables.py <snapshot.mem> --messages   print the messages between consoles, with their sizes and functions
  name_tables.py <snapshot.mem> --message-symbols  the same as --symbols for those: save it as private/re/network_messages.csv

What the native code uses of this is in H3Native/types/graphics_names.h, behavior_names.h and
motor_names.h.
"""
import array
import collections
import re
import struct
import sys

BASE = 0x82000000  # the game's program and its own data
SIZE = 0x880000
LEAST_NAMES = 5

# The behaviors: 196 of them, from number 1 on. The first table has their names, the second 12 bytes for each: where its description
# is, then how much memory it needs
BEHAVIOR_NAMES = 0x8272DCA0
BEHAVIORS = 0x8272D364
BEHAVIOR_COUNT = 196
# {(short) number, (short) kind; +4, +8 which characters can have it; +16 functions}
KINDS = ["impulse", "group", "behavior"]
ENDS = [20, 72, 80]  # how large a description of each kind is
PARTS = {16: "wants", 20: "check", 24: "begin", 28: "end", 68: "decide", 72: "act"}

# The motor: what a unit does with its body (types/motor_names.h explains it). 16 states, each with functions, the list of its tasks at
# +64 and how many those are at +68. The game has no names for the states themselves: these are ours, after the names of their tasks
MOTOR_STATES = 0x8273CAC8
STATE_NAMES = ["ground", "airborne", "dead", "seated", "flying", "perch", "bunker", "climb", "leap", "external", "vehicle",
               "custom_animation", "state_12", "creature_ground", "creature_airborne", "giant"]
STATE_PARTS = {0: "enter", 4: "leave", 8: "delete", 16: "move", 20: "choose_next", 28: "is_airborne", 48: "move_bones"}
# A task: {number, name, functions}. "default" is what a state does when it has no other task
TASK_PARTS = {8: "begin", 16: "update", 20: "key", 24: "interrupted", 28: "ended"}
# The actions: {name, two numbers} for each, and a list of where their functions are
ACTION_NAMES = 0x8273CD88
ACTIONS = 0x8273CC38
ACTION_COUNT = 84
ACTION_PARTS = {0: "begin", 4: "update", 8: "key", 12: "ended", 16: "interrupted"}
# The kinds of objects. Each consists of parts, from the general to the special: object, item, weapon. A part has a name and a function
# for everything that can happen to an object; what for each place is, comes from who calls it
OBJECT_KINDS = 0x8273E2DC
KIND_COUNT = 14
FIRST_PART = 172  # in a kind: the list of its parts
PART_FUNCTIONS = {28: "initialize", 32: "dispose", 36: "initialize_for_new_map", 40: "dispose_from_old_map", 52: "adjust_placement",
                  56: "new", 60: "place", 68: "create_children", 72: "delete", 76: "update", 80: "update_late", 88: "is_in_clusters",
                  92: "get_function_value", 96: "network_attach", 100: "network_detach", 104: "attach", 108: "detach",
                  116: "forget_object", 136: "correct_orientation", 148: "move_bones", 152: "move_matrices", 160: "teleported"}
EMPTY = {0x825BEC98, 0x8242D380, 0x8242D298, 0x821C1258}  # do nothing, or always give the same answer: used everywhere

# The game's systems, in the order in which they are started. Each has functions for the moments in the life of a game; what for each place
# is, comes from the nine functions that go through this list (see H3Native/types/game_systems.md). The table has no names. These are ours,
# after the names of the memory that the systems ask for; None is a system whose purpose isn't known, or one without functions
SYSTEMS, SYSTEM_SIZE = 0x820397F0, 48
SYSTEM_FUNCTIONS = {0: "initialize", 4: "dispose", 8: "initialize_for_new_map", 12: "dispose_from_old_map",
                    16: "prepare_for_new_structure_bsp", 20: "initialize_for_new_structure_bsp", 24: "dispose_from_old_structure_bsp",
                    28: "clusters_changed", 32: "clusters_changed", 36: "zones_will_change", 40: "zones_changed"}
SYSTEM_NAMES = {3: "network_transport", 7: "async_xoverlapped", 8: "random_math", 9: "networking", 10: "simulation", 17: "levels",
                22: "game_time", 24: "game_allegiance", 25: "players", 26: "player_control", 27: "player_training", 28: "game_engine",
                29: "simulation_entities", 30: "structure_seams", 31: "physics_constants", 33: "objects", 34: "object_early_movers",
                35: "object_scripting", 36: "object_schedule", 37: "object_activation_regions", 38: "kill_trigger_volumes",
                40: "soft_surfaces", 41: "campaign_metagame", 42: "autosaved_films", 43: "saved_film", 44: "rasterizer",
                45: "render_objects", 47: "breakable_surfaces", 48: "director", 49: "observer", 50: "depth_of_field", 51: "water_ripples",
                52: "render_textures", 53: "scripted_exposure", 54: "render_game_globals", 55: "decals", 56: "effects",
                57: "particle_gravity", 58: "weather", 59: "screen_effects", 60: "sound_classes", 61: "sound",
                62: "deterministic_game_sound", 63: "game_sound", 64: "game_sound_player_effects", 65: "rumble", 66: "player_effects",
                67: "user_interface", 68: "first_person_weapons", 69: "chud", 72: "cinematics", 76: "hs", 77: "recorded_animations",
                79: "object_placement", 80: "havok", 81: "object_broadphase", 82: "havok_proxies", 84: "ai",
                85: "visibility_active_portals", 86: "scenario_interpolators", 87: "game_save", 89: "bink"}
SYSTEM_COUNT = 92

# The messages between consoles. The game fills this list when it starts, 36 bytes for each: {it is used, name, flags, least and most size,
# then four functions}
MESSAGES, MESSAGE_SIZE, MESSAGE_COUNT = 0x828C4450, 36, 46
MESSAGE_FUNCTIONS = {20: "write", 24: "read", 28: "compare", 32: "dispose"}


class Memory:
    def __init__(self, path):
        # The snapshot has all of the memory, at the same addresses. Most tables are in the program's own part, which is kept here;
        # the few that the game fills in while it runs lie elsewhere and are read when they are needed
        self.file = open(path, "rb")
        self.data = self.read(BASE, SIZE)

    def read(self, address, count):
        self.file.seek(address)
        return self.file.read(count)

    def word(self, address):
        return struct.unpack(">I", self.read(address, 4))[0]

    def text(self, address):
        """The text at an address, or None if there isn't one"""
        at = address - BASE
        if not 0 < at < SIZE:
            return None
        text = self.data[at:self.data.find(b"\0", at, at + 120)]
        return text.decode() if text and all(32 <= c < 127 for c in text) else None


def print_tables(memory):
    words = array.array("I", memory.data)
    words.byteswap()
    i = 0
    while i < len(words):
        names = []
        while i + len(names) < len(words) and (text := memory.text(words[i + len(names)])) and len(text) > 2 \
                and memory.data[words[i + len(names)] - BASE - 1] == 0:  # not the middle of another text
            names.append(text)
        if len(names) >= LEAST_NAMES:
            print("%08X" % (BASE + i * 4), " ".join("%d:%s" % pair for pair in enumerate(names)))
        i += max(len(names), 1)


def behaviors(memory):
    """Gives (number, name, kind, {place in the description: function}) for each"""
    for number in range(1, BEHAVIOR_COUNT + 1):
        about = memory.word(BEHAVIORS + (number - 1) * 12)
        if not BASE < about < BASE + SIZE:
            continue  # only a headline in the list
        kind = memory.word(about) & 0xFFFF
        functions = {at: memory.word(about + at) for at in range(16, ENDS[kind], 4)}
        yield number, memory.text(memory.word(BEHAVIOR_NAMES + number * 4)), kind, \
            {at: function for at, function in functions.items() if 0x82080000 <= function < 0x82700000}


def symbol_name(name, kind, part):
    """"cover", 2, "begin" -> behavior_cover_begin; "danger cover impulse", 0, "wants" -> impulse_danger_cover"""
    name = re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_")
    name = re.sub(r"_behavior$", "", name)
    if KINDS[kind] == "impulse":
        return "impulse_" + re.sub(r"_impulse$", "", name)  # it has only one function
    return "behavior_%s_%s" % (name, part)


def print_symbols(memory):
    uses = collections.defaultdict(list)
    for number, name, kind, functions in behaviors(memory):
        for at, function in functions.items():
            if at in PARTS:
                uses[function].append((number, name, kind, PARTS[at]))
    print("address,name,note")
    for function, users in sorted(uses.items()):
        number, name, kind, part = users[0]
        if len(users) == 1:  # what several have in common isn't named after one of them
            print('%08X,%s,"behavior %d of the game\'s own list: %s"' % (function, symbol_name(name, kind, part), number, name))


def motor(memory):
    """Gives (what: "state", "task" or "action", number, name, {place: function}) for each part of the motor"""
    def functions(at, places):
        found = {place: memory.word(at + place) for place in places}
        return {place: function for place, function in found.items() if 0x82080000 <= function < 0x82700000}

    tasks = {}
    for number, state_name in enumerate(STATE_NAMES):
        state = memory.word(MOTOR_STATES + number * 4)
        yield "state", number, state_name, functions(state, range(0, 64, 4))
        for i in range(memory.word(state + 68) >> 16):
            task = memory.word(memory.word(state + 64) + i * 4)
            if name := memory.text(memory.word(task + 4)):  # one has no name
                tasks[task] = memory.word(task), name
    for task, (number, name) in sorted(tasks.items(), key=lambda pair: pair[1]):
        yield "task", number, name, functions(task, range(8, 32, 4))
    for number in range(ACTION_COUNT):
        name = memory.text(memory.word(ACTION_NAMES + number * 8)).lstrip("_")
        action = memory.word(ACTIONS + number * 4)  # 0 for the one that is only a name ("token")
        yield "action", number, name, functions(action, range(0, 20, 4)) if action else {}


MOTOR_PARTS = {"state": STATE_PARTS, "task": TASK_PARTS, "action": ACTION_PARTS}


def print_motor_symbols(memory):
    uses = collections.defaultdict(list)
    for what, number, name, functions in motor(memory):
        for at, function in functions.items():
            if at in MOTOR_PARTS[what] and function not in EMPTY:
                prefix = {"state": "motor_", "task": "motor_task_", "action": ""}[what]
                uses[function].append(("%s%s_%s" % (prefix, name, MOTOR_PARTS[what][at]), "%s %d of the motor" % (what, number)))
    print("address,name,note")
    for function, users in sorted(uses.items()):
        if len(users) == 1:
            print("%08X,%s,%s" % (function, *users[0]))


def object_parts(memory):
    """Gives (name, {place: function}) for each part that the kinds of objects consist of"""
    parts = {}
    for kind in range(KIND_COUNT):
        at = memory.word(OBJECT_KINDS + kind * 4) + FIRST_PART
        while part := memory.word(at):
            functions = {place: memory.word(part + place) for place in range(28, 168, 4)}
            parts[part] = {place: function for place, function in functions.items() if 0x82080000 <= function < 0x82700000}
            at += 4
    for part, functions in sorted(parts.items()):
        yield memory.text(memory.word(part)).replace(" ", "_"), functions


def print_object_symbols(memory):
    uses = collections.defaultdict(list)
    for name, functions in object_parts(memory):
        for place, function in functions.items():
            if place in PART_FUNCTIONS and function not in EMPTY:
                uses[function].append("%s_%s" % ("object_base" if name == "object" else name, PART_FUNCTIONS[place]))
    print("address,name,note")
    for function, users in sorted(uses.items()):
        if len(users) == 1:
            print("%08X,%s,from the table of what objects consist of" % (function, users[0]))


def systems(memory):
    """Gives (number, name or None, {place: function}) for each of the game's systems"""
    for number in range(SYSTEM_COUNT):
        at = SYSTEMS + number * SYSTEM_SIZE
        functions = {place: memory.word(at + place) for place in range(0, SYSTEM_SIZE, 4)}
        yield number, SYSTEM_NAMES.get(number), {place: function for place, function in functions.items() if function and function not in EMPTY}


def print_system_symbols(memory):
    uses = collections.defaultdict(list)
    for number, name, functions in systems(memory):
        for place, function in functions.items():
            uses[function].append("%s_%s" % (name, SYSTEM_FUNCTIONS[place]) if name else None)
    print("address,name,note")
    for function, users in sorted(uses.items()):
        if len(users) == 1 and users[0]:
            print("%08X,%s,from the list of the game's systems" % (function, users[0]))


def messages(memory):
    """Gives (number, name, least size, most size, {place: function}) for each kind of message"""
    table = memory.word(MESSAGES)
    for number in range(MESSAGE_COUNT):
        at = table + number * MESSAGE_SIZE
        if memory.word(at) >> 24 == 1:
            functions = {place: memory.word(at + place) for place in MESSAGE_FUNCTIONS}
            # Number 1 has no name of more than three letters
            name = memory.text(memory.word(at + 4)) or "pong"
            yield number, name, memory.word(at + 12), memory.word(at + 16), {k: f for k, f in functions.items() if f and f not in EMPTY}


def print_message_symbols(memory):
    uses = collections.defaultdict(list)
    for number, name, least, most, functions in messages(memory):
        for place, function in functions.items():
            if place != 28:  # what exactly those do isn't clear
                uses[function].append("network_message_%s_%s" % (name.replace("-", "_"), MESSAGE_FUNCTIONS[place]))
    print("address,name,note")
    for function, users in sorted(uses.items()):
        if len(users) == 1:
            print("%08X,%s,from the list of messages between consoles" % (function, users[0]))


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    memory = Memory(sys.argv[1])
    if sys.argv[2:] == ["--behaviors"]:
        for number, name, kind, functions in behaviors(memory):
            parts = ("%s=%08X" % (PARTS.get(at, "+%d" % at), function) for at, function in functions.items())
            print(number, name, "(%s)" % KINDS[kind], *parts)
    elif sys.argv[2:] == ["--symbols"]:
        print_symbols(memory)
    elif sys.argv[2:] == ["--motor"]:
        for what, number, name, functions in motor(memory):
            parts = ("%s=%08X" % (MOTOR_PARTS[what].get(at, "+%d" % at), function) for at, function in functions.items())
            print(what, number, name, *parts)
    elif sys.argv[2:] == ["--motor-symbols"]:
        print_motor_symbols(memory)
    elif sys.argv[2:] == ["--objects"]:
        for name, functions in object_parts(memory):
            print(name, *("%s=%08X" % (PART_FUNCTIONS.get(at, "+%d" % at), function) for at, function in functions.items()))
    elif sys.argv[2:] == ["--object-symbols"]:
        print_object_symbols(memory)
    elif sys.argv[2:] == ["--systems"]:
        for number, name, functions in systems(memory):
            print(number, name or "?", *("%s=%08X" % (SYSTEM_FUNCTIONS.get(at, "+%d" % at), function) for at, function in functions.items()))
    elif sys.argv[2:] == ["--system-symbols"]:
        print_system_symbols(memory)
    elif sys.argv[2:] == ["--messages"]:
        for number, name, least, most, functions in messages(memory):
            size = "%d bytes" % most if least == most else "%d to %d bytes" % (least, most)
            print(number, name, size, *("%s=%08X" % (MESSAGE_FUNCTIONS[at], function) for at, function in functions.items()))
    elif sys.argv[2:] == ["--message-symbols"]:
        print_message_symbols(memory)
    else:
        print_tables(memory)


if __name__ == "__main__":
    main()
