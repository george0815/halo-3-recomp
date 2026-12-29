"""Reads the recompiled functions back as lists of PowerPC instructions.

tools/recompile.sh turns the game's machine code into C++ (H3RecompLib/ppc). Above the C++ of every instruction it leaves the
instruction itself as a comment:

    // lwz r3,16(r31)
    ctx.r3.u64 = PPC_LOAD_U32(ctx.r31.u32 + 16);

Those comments are all that facts.py needs to find out what a function does. Nothing here is specific to the test: read_functions()
gives a dictionary {address: Function}.

A few words about PowerPC, for reading these files:
  r3 to r10   the arguments of a function; r3 is also its answer
  f1 to f8    the arguments that are fractions; f1 is also the answer, if that is a fraction
  r0, r3-r12, f0-f13   a called function may leave anything in them; it gives all others back as they were
  r1          the stack; a function moves it down with "stwu r1,-112(r1)" to make room for itself
  r13         the thread's own memory
  bl / blr    call a function / return; "bctrl" calls the function whose address is in a register (called "ctr")
"""
import glob
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SOURCES = os.path.join(ROOT, 'H3RecompLib/ppc')

# Small functions of the compiler, which put the registers r14 to r31 and f14 to f31 on the stack at the beginning of a function and get
# them back at its end. They are called with "bl", but to the program they are a part of the function that calls them
SAVE_WHOLE_NUMBERS = 0x8258DFB0   # the one that begins with r14; the one for r15 is 4 bytes behind it, and so on
SAVE_FRACTIONS = 0x82593D10       # the same for f14
SAVE_HELPERS = (range(SAVE_WHOLE_NUMBERS, 0x8258E054), range(SAVE_FRACTIONS, 0x82593DA8))
MAKE_ROOM_HELPER = 0x825957A4   # makes room for more than a page on the stack

# The functions of the C library for copying memory (to, from, size) and for filling it (to, value, size)
COPY_MEMORY = 0x8258E090
FILL_MEMORY = 0x8258E5C0


def is_save_helper(address):
    return any(address in helpers for helpers in SAVE_HELPERS)


class Instruction:
    """One instruction: its address, its name ("lwz") and its operands (["r3", "16(r31)"])."""
    __slots__ = ('address', 'name', 'operands')

    def __init__(self, address, text):
        name, _, rest = text.partition(' ')
        self.address = address
        self.name = name
        self.operands = [part.strip() for part in rest.split(',')] if rest.strip() else []

    def target(self):
        """Where a branch or a call goes, or None if that isn't a fixed place."""
        if self.name[0] == 'b' and self.operands and self.operands[-1].startswith('0x'):
            return int(self.operands[-1], 16)
        return None

    def place(self):
        """(offset, register) of a place in memory such as 16(r31), or None."""
        found = PLACE.match(self.operands[-1]) if self.operands else None
        return (int(found[1]), found[2]) if found else None

    def is_call(self):
        """A call of a fixed function (bl), but not of one of the compiler's helpers."""
        return self.name == 'bl' and not is_save_helper(self.target())


PLACE = re.compile(r'(-?\d+)\((r\d+)\)$')


class Function:
    """One function: its address, its instructions, and where in it branches can arrive."""

    def __init__(self, address):
        self.address = address
        self.code = []          # the instructions
        self.labels = {}        # {address: index of the instruction} for each place that a branch goes to
        self.tables = {}        # {index of a "bctr": addresses that this switch goes to}

    def next_ones(self, index):
        """The indexes of the instructions that can come after this one inside of the function."""
        instruction = self.code[index]
        behind = [index + 1] if index + 1 < len(self.code) else []
        name = instruction.name
        if name == 'blr':
            return []
        if name == 'bctr':
            return [self.labels[a] for a in dict.fromkeys(self.tables.get(index, ())) if a in self.labels]
        if name[0] != 'b' or name in ('bl', 'bctrl', 'blrl'):
            return behind
        target = self.labels.get(instruction.target())
        if name == 'b':
            return [] if target is None else [target]
        return behind if target is None else behind + [target]

    def tail_call(self, instruction):
        """The function that a plain jump at the end goes to ("call it, and give back what it gives back"), or None."""
        if instruction.name != 'b':
            return None
        target = instruction.target()
        return None if target in self.labels or is_save_helper(target) else target


FUNCTION = re.compile(r'PPC_FUNC_IMPL\(__imp__sub_([0-9A-F]{8})\)')
LABEL = re.compile(r'loc_([0-9A-F]{8}):')
CASE = re.compile(r'\s*goto loc_([0-9A-F]{8});')


def source_files():
    """The recompiled sources. (Files that somebody has put beside them under other names don't count)"""
    files = [f for f in glob.glob(os.path.join(SOURCES, 'ppc_recomp.*.cpp')) if re.search(r'\.\d+\.cpp$', f)]
    return sorted(files)


def read_functions():
    """All functions of the game: {address: Function}."""
    functions = {}
    for path in source_files():
        function = None
        in_switch = False
        with open(path) as source:
            for line in source:
                start = FUNCTION.match(line)
                if start:
                    address = int(start[1], 16)
                    function = functions[address] = Function(address)
                    in_switch = False
                elif function is None:
                    continue
                elif line.startswith('\t// '):
                    text = line[4:].strip()
                    if text.startswith('ERROR'):
                        continue
                    # Each instruction has four bytes. (A label says where we are, if that doesn't fit)
                    function.code.append(Instruction(address, text))
                    address += 4
                    in_switch = False
                elif line.startswith('loc_'):
                    address = int(LABEL.match(line)[1], 16)
                    function.labels[address] = len(function.code)
                elif line.startswith('\tswitch '):
                    in_switch = True
                    function.tables[len(function.code) - 1] = []
                elif in_switch:
                    case = CASE.match(line)
                    if case:
                        function.tables[len(function.code) - 1].append(int(case[1], 16))
    return functions


def read_imports():
    """The functions of the console's own system that the game calls: {address: name}."""
    with open(os.path.join(SOURCES, 'ppc_func_mapping.cpp')) as mapping:
        pairs = re.findall(r'\{ 0x(\w{8}), __imp__(\w+) \}', mapping.read())
    return {int(address, 16): name for address, name in pairs if not name.startswith('sub_')}


def count_import_arguments(imports):
    """How many arguments each function of the system has: {address: number}.

    The game's code doesn't say it. But our own versions of these functions (H3Recomp) do: the last register that one of them looks at."""
    numbers = {}
    by_name = {name: address for address, name in imports.items()}
    for path in glob.glob(os.path.join(ROOT, 'H3Recomp/**/*.cpp'), recursive=True):
        with open(path) as source:
            text = source.read()
        for start in re.finditer(r'^PPC_FUNC\(__imp__(\w+)\)\s*\{', text, re.M):
            if start[1] not in by_name:
                continue
            # The end of the body: where as many brackets are closed as were opened
            end, depth = start.end(), 1
            while depth:
                depth += {'{': 1, '}': -1}.get(text[end], 0)
                end += 1
            used = [int(r) for r in re.findall(r'ctx\.r(\d+)\b', text[start.end():end])]
            numbers[by_name[start[1]]] = max([r - 2 for r in used if 3 <= r <= 10], default=0)
    return numbers
