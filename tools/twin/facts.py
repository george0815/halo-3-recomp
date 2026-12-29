"""Finds out from the original instructions what each function of the game does with what it is given.

The test needs this for the functions that the tested one calls. They don't really run: a stand-in takes their place. A good stand-in has to
write where the real function writes, and to be compared only in what the real function looks at. Nothing of this is written down
anywhere, so it is worked out here from the instructions, for all 22,400 functions at once.

Each function below answers one question; its first line says which. "arguments" are always the registers r3 to r10 and f1 to f8.
"""
import re

from listing import COPY_MEMORY, FILL_MEMORY, MAKE_ROOM_HELPER, SAVE_FRACTIONS, SAVE_WHOLE_NUMBERS, is_save_helper

# ---------------------------------------------------------------------------------------------------------------------
# Sets of registers. A set is one number with a bit for each register: r0 to r31 are the bits 0 to 31, f0 to f31 the bits 32 to 63
REGISTER = re.compile(r'(?<![a-z0-9])([rf])(\d+)\b')


def bit(register):
    """The bit of one register: "r3" or "f1"."""
    return 1 << (int(register[1:]) + (32 if register[0] == 'f' else 0))


def bits(text):
    """The bits of all registers in a text."""
    result = 0
    for kind, number in REGISTER.findall(text):
        result |= 1 << (int(number) + (32 if kind == 'f' else 0))
    return result


def is_register(text):
    return re.match(r'[rf]\d+$', text) is not None


ARGUMENTS = sum(bit(f'r{n}') for n in range(3, 11)) | sum(bit(f'f{n}') for n in range(1, 9))
ANSWERS = bit('r3') | bit('f1')
# What a called function may change. (r0 as well, but nobody ever keeps anything in it)
CHANGEABLE = sum(bit(f'r{n}') for n in range(3, 13)) | sum(bit(f'f{n}') for n in range(14))

# Instructions that write to no register: stores, comparisons, branches, traps, and those that only order the memory
WRITES_NOTHING = ('st', 'cmp', 'fcmp', 'b', 'tw', 'td', 'dcb', 'sync', 'lwsync', 'isync', 'mt', 'nop', 'eieio')


def moves_pointer(instruction):
    """The register that a load or store with "u" in its name (lwzu, stwux) moves on, or None."""
    name = instruction.name
    if name[0] not in 'ls' or not name.endswith(('u', 'ux')) or name in ('lvu', 'stvu'):
        return None
    place = instruction.place()
    return place[1] if place else instruction.operands[1]


# ---------------------------------------------------------------------------------------------------------------------
def registers_changed(functions):
    """Which registers may a function change, together with all that it calls?

    The game's compiler knew it when it built the game: it keeps numbers in "free" registers over a call if the called function
    happens not to touch them. So the test must know it, too."""
    changed, callees = {}, {}
    for address, function in functions.items():
        own, called = 0, set()
        for index, instruction in enumerate(function.code):
            name = instruction.name
            target = instruction.target()
            if name in ('bctrl', 'blrl', 'sc') or (name == 'bctr' and index not in function.tables):
                own = CHANGEABLE   # through a pointer: nobody knows what is called
                break
            if name in ('bl', 'b') and target not in function.labels:
                if is_save_helper(target) or target == MAKE_ROOM_HELPER:
                    own |= bit('r11') | bit('r12')
                elif target in functions:
                    called.add(target)
                else:
                    own = CHANGEABLE   # a function of the console's system
                    break
                continue
            moved = moves_pointer(instruction)
            if moved:
                own |= bit(moved)
            if not name.startswith(WRITES_NOTHING) and instruction.operands and is_register(instruction.operands[0]):
                own |= bit(instruction.operands[0])
        changed[address], callees[address] = own & CHANGEABLE, called
    # Add what the called functions change, until nothing new comes
    grows = True
    while grows:
        grows = False
        for address, called in callees.items():
            total = changed[address]
            for callee in called:
                total |= changed[callee]
            if total != changed[address]:
                changed[address] = total
                grows = True
    return changed


def kept_arguments(function):
    """The instructions with which a function such as printf puts all of its arguments on the stack.

    A function with any number of arguments ("...") stores r4 or r5 to r10 at its beginning, and later goes through them there. It doesn't
    know itself how many it got, so these stores don't mean that it needs all of them."""
    stores = {}
    for index, instruction in enumerate(function.code[:20]):
        place = instruction.place()
        if instruction.name == 'stwu' and place[1] == 'r1':
            break
        if instruction.name == 'std' and place[1] == 'r1' and instruction.operands[0][1:].isdigit():
            number = int(instruction.operands[0][1:])
            if 4 <= number <= 10 and place[0] == 16 + 8 * (number - 3):
                stores[number] = index
    first = min(stores, default=10)
    is_complete = first < 10 and all(number in stores for number in range(first, 11))
    return set(stores.values()) if is_complete else set()


def uses_and_changes(instruction):
    """Two sets: which registers an instruction (that isn't a branch) looks at, and which it changes."""
    name = instruction.name
    if name == 'mr' and instruction.operands[0] == instruction.operands[1]:
        return 0, 0   # "mr r8,r8" does nothing: a short pause for the processor's other thread
    text = ','.join(instruction.operands)
    changes = 0
    uses = bits(text)
    if instruction.operands and is_register(instruction.operands[0]) and not re.match(r'st|cmp|fcmp|mt|dcb|tw|lv|v', name):
        changes = bit(instruction.operands[0])
        uses = bits(','.join(instruction.operands[1:]))
        if name.startswith(('rlwimi', 'rldimi')):   # those put a few bits into a register and leave the others
            uses |= changes
    moved = moves_pointer(instruction)
    if moved:
        changes |= bit(moved)
    return uses, changes


def arguments_read(functions, changed, import_arguments):
    """Which arguments does a function look at, itself or in what it calls?

    A register counts if some way through the function reaches an instruction that uses it before anything has changed it. A called function
    uses what it reads itself, so the answer for one function depends on others: go on until nothing changes. The result also has the
    functions of the console's system, as far as the number of their arguments is known."""
    read = {address: sum(bit(f'r{r}') for r in range(3, min(3 + number, 11))) for address, number in import_arguments.items()}
    read.update(dict.fromkeys(functions, 0))
    steps, callers = {}, {}
    for address, function in functions.items():
        skipped = kept_arguments(function)
        # For each instruction: what it uses, what it changes, which function it calls, and what can come next
        list_ = steps[address] = []
        for index, instruction in enumerate(function.code):
            uses = changes = 0
            callee = None
            following = function.next_ones(index)
            target = instruction.target()
            if instruction.is_call() or function.tail_call(instruction) is not None:
                if target in read:
                    callee = target
                    callers.setdefault(target, set()).add(address)
                if target != MAKE_ROOM_HELPER:
                    changes = changed.get(target, CHANGEABLE)
            elif instruction.name in ('bctrl', 'blrl'):
                changes = CHANGEABLE
            elif instruction.name[0] != 'b' and index not in skipped:
                uses, changes = uses_and_changes(instruction)
            list_.append((uses, changes, callee, following))

    def look(address):
        """What this function reads, if what its called functions read is as we know it so far."""
        list_ = steps[address]
        needed = [0] * (len(list_) + 1)   # what is looked at from this instruction on
        again = True
        while again:
            again = False
            for index in range(len(list_) - 1, -1, -1):
                uses, changes, callee, following = list_[index]
                if callee is not None:
                    uses = read[callee]
                later = 0
                for other in following:
                    later |= needed[other]
                now = uses | (later & ~changes)
                if now != needed[index]:
                    needed[index] = now
                    again = True
        return needed[0] & ARGUMENTS

    waiting = set(functions)
    while waiting:
        next_ones = set()
        for address in waiting:
            now = look(address)
            if now != read[address]:
                read[address] = now
                next_ones |= callers.get(address, set())
        waiting = next_ones
    return read


# ---------------------------------------------------------------------------------------------------------------------
SIZES = {'b': 1, 'h': 2, 'w': 4, 'd': 8}
WHOLE_NUMBER = re.compile(r'(st|l)(b|h|w|d)(z|a|brx)?(u?x?)$')   # stb, lhz, lwzx, stdu ..
FRACTION = re.compile(r'(st|l)f(s|d)(u?x?)$')                    # lfs, stfdx ..
MOST_PLACES = 400   # enough for any record; without a limit some functions would get thousands


def access_size(name):
    """(bytes, is it a fraction) of a load or store, or None for other instructions."""
    found = WHOLE_NUMBER.match(name)
    if found and name not in ('la', 'lda'):
        return SIZES[found[2]], False
    found = FRACTION.match(name)
    if found:
        return (4 if found[2] == 's' else 8), True
    return None


class Effects:
    """What a function reads and writes behind the addresses that it gets as arguments.

    Both are {(argument, offset): (size, is it a fraction)}. always: the places that are written whatever happens, because
    nothing is decided before."""

    def __init__(self):
        self.reads, self.writes, self.always = {}, {}, set()


class EffectFinder:
    """Goes through a function from top to bottom and follows the addresses that it got as arguments."""

    def __init__(self, functions, changed):
        self.functions, self.changed = functions, changed
        self.known = {}

    def find(self, address, depth=0):
        """The effects of one function, together with those of what it calls."""
        if address in self.known:
            return self.known[address]
        if depth > 12 or address not in self.functions:
            return Effects()
        self.known[address] = Effects()   # for a function that calls itself
        effects = _EffectsOfOne(self, self.functions[address], depth).run()
        self.known[address] = effects
        return effects


class _EffectsOfOne:
    def __init__(self, finder, function, depth):
        self.finder, self.function, self.depth = finder, function, depth
        self.effects = Effects()
        self.is_certain = True   # nothing has been decided yet: what is written now is written in any case
        # Which registers hold an argument, and how far behind it: {"r31": (3, 16)} means r31 = r3 + 16
        self.pointers = {f'r{n}': (n, 0) for n in range(3, 11)}
        # Which registers hold a fixed number
        self.numbers = {}

    def add(self, places, argument, offset, size, is_fraction=False):
        if -2048 < offset < 4096 and len(places) < MOST_PLACES:
            places.setdefault((argument, offset), (size, is_fraction))

    def writes(self, argument, offset, size, is_fraction, is_sure):
        self.add(self.effects.writes, argument, offset, size, is_fraction)
        if is_sure and self.is_certain:
            self.effects.always.add((argument, offset))

    def reads(self, argument, offset, size, is_fraction):
        # Only what it finds there: a place that it has written itself before isn't read from outside
        if (argument, offset) not in self.effects.writes:
            self.add(self.effects.reads, argument, offset, size, is_fraction)

    def run(self):
        for index, instruction in enumerate(self.function.code):
            if instruction.address in self.function.labels:
                self.is_certain = False
            name = instruction.name
            if name == 'bl' or self.function.tail_call(instruction) in self.finder.functions:
                if not is_save_helper(instruction.target()):
                    self.follow_call(instruction)
            elif name in ('bctrl', 'blrl'):
                self.forget(CHANGEABLE)
            elif name[0] == 'b':
                self.is_certain = False
            elif access_size(name):
                self.follow_access(instruction, *access_size(name))
            elif name.startswith(('stvx', 'stvlx', 'stvrx', 'stvewx', 'lvx', 'lvlx', 'lvrx')):
                self.follow_vector(instruction)
            elif not name.startswith(('cmp', 'fcmp', 'tw', 'td', 'mt', 'sync', 'lwsync', 'eieio', 'dcb', 'isync')):
                self.follow_other(instruction)
        return self.effects

    def forget(self, registers):
        """A call has changed these registers."""
        for register in [r for r in self.pointers if bit(r) & registers]:
            del self.pointers[register]
        for register in [r for r in self.numbers if int(r[1:]) <= 12]:
            del self.numbers[register]

    def follow_call(self, instruction):
        """The called function gets an address that belongs to an argument: what it does there, this function does."""
        target = instruction.target()
        handed = {n: self.pointers.get(f'r{n}') for n in range(3, 11)}
        if target in (COPY_MEMORY, FILL_MEMORY):
            self.copy_or_fill(target, handed)
        else:
            inner = self.finder.find(target, self.depth + 1)
            for (argument, offset), (size, is_fraction) in inner.reads.items():
                if handed[argument]:
                    outer, distance = handed[argument]
                    self.reads(outer, distance + offset, size, is_fraction)
            for (argument, offset), (size, is_fraction) in inner.writes.items():
                if handed[argument]:
                    outer, distance = handed[argument]
                    self.writes(outer, distance + offset, size, is_fraction, (argument, offset) in inner.always)
        if instruction.name == 'bl':
            self.forget(self.finder.changed.get(target, CHANGEABLE))

    def copy_or_fill(self, target, handed):
        """Copying and filling memory: as many bytes as r5 says. If that isn't a fixed number, only the first four are sure."""
        size = self.numbers.get('r5', 4)
        for at in range(0, max(size, 0), 4):
            part = min(4, size - at)
            part = part if part in (1, 2, 4) else 1
            if target == COPY_MEMORY and handed[4]:
                self.reads(handed[4][0], handed[4][1] + at, part, False)
            if handed[3]:
                self.writes(handed[3][0], handed[3][1] + at, part, False, 'r5' in self.numbers)

    def follow_access(self, instruction, size, is_fraction):
        """A load or a store."""
        is_store = instruction.name[0] == 's'
        place = instruction.place()
        pointer = self.pointers.get(place[1]) if place else None
        if not is_store:
            self.numbers.pop(instruction.operands[0], None)
        if pointer:
            argument, offset = pointer[0], pointer[1] + place[0]
            if is_store:
                self.writes(argument, offset, size, is_fraction, True)
            else:
                self.reads(argument, offset, size, is_fraction)
        if not is_store:
            self.pointers.pop(instruction.operands[0], None)
        moved = moves_pointer(instruction)
        if moved and place and pointer:
            self.pointers[moved] = (pointer[0], pointer[1] + place[0])
        elif moved and not place:
            self.pointers.pop(moved, None)

    def follow_vector(self, instruction):
        """A load or a store of 16 bytes at once. Its address is the sum of two registers; one of them can be a fixed distance."""
        first, second = instruction.operands[-2:]
        if first in ('r0', '0'):
            pointer = self.pointers.get(second)
        elif second in self.pointers and first in self.numbers:
            pointer = (self.pointers[second][0], self.pointers[second][1] + self.numbers[first])
        elif first in self.pointers and second in self.numbers:
            pointer = (self.pointers[first][0], self.pointers[first][1] + self.numbers[second])
        else:
            pointer = None
        # (The other vector instructions begin in the middle of 16 bytes: how many they touch depends on the address)
        if not pointer or not instruction.name.startswith(('stvx', 'lvx')):
            return
        argument, offset = pointer[0], pointer[1] & ~15
        for at in range(offset, offset + 16, 4):
            if instruction.name[0] == 's':
                self.writes(argument, at, 4, True, True)
            else:
                self.reads(argument, at, 4, True)

    def follow_other(self, instruction):
        """Everything else: it copies an address, counts on from one, or puts something into a register."""
        name, operands = instruction.name, instruction.operands
        if not operands or operands[0][0] != 'r' or not is_register(operands[0]):
            return
        self.numbers.pop(operands[0], None)
        if name == 'li':
            self.numbers[operands[0]] = int(operands[1])
        if name == 'mr' and operands[1] in self.pointers:
            self.pointers[operands[0]] = self.pointers[operands[1]]
        elif name == 'addi' and operands[1] in self.pointers:
            argument, offset = self.pointers[operands[1]]
            self.pointers[operands[0]] = (argument, offset + int(operands[2]))
        else:
            self.pointers.pop(operands[0], None)


# ---------------------------------------------------------------------------------------------------------------------
class QuietFinder:
    """Which functions change nothing but their own stack and what their arguments point to?

    The length of a vector is such a function. The stand-in of a quiet function doesn't change other numbers in memory: the real
    one can't do that either, and a difference that needs it would be a false alarm."""

    def __init__(self, functions, effects):
        self.functions, self.effects = functions, effects
        self.known = {}

    def is_quiet(self, address, depth=0):
        if address in self.known:
            return self.known[address]
        if depth > 12 or address not in self.functions:
            return False
        self.known[address] = True   # for a function that calls itself
        self.known[address] = result = self._look(self.functions[address], depth)
        return result

    def _look(self, function, depth):
        # Registers with an address that belongs to an argument or to the own stack
        allowed = {f'r{n}' for n in range(3, 11)} | {'r1'}
        for index, instruction in enumerate(function.code):
            name, operands = instruction.name, instruction.operands
            if name == 'bl' or function.tail_call(instruction) is not None:
                target = instruction.target()
                if is_save_helper(target):
                    continue
                if not self.is_quiet(target, depth + 1):
                    return False
                # Where the called function writes must be one of the allowed places as well
                if any(f'r{argument}' not in allowed for argument, _ in self.effects[target].writes):
                    return False
                if name == 'bl':
                    allowed = {r for r in allowed if r == 'r1' or int(r[1:]) > 12}
            elif name in ('bctrl', 'blrl'):
                return False
            elif name.startswith(('st', 'dcbz')):
                place = instruction.place()
                bases = [place[1]] if place else operands[-2:]
                if name.endswith('cx.') or not any(base in allowed for base in bases):
                    return False
            elif name.startswith(WRITES_NOTHING):
                continue
            elif name in ('mr', 'addi') and operands[1] in allowed:
                allowed.add(operands[0])
            elif name == 'add' and (operands[1] in allowed) != (operands[2] in allowed):
                allowed.add(operands[0])
            elif operands and operands[0] != 'r1':
                allowed.discard(operands[0])
        return True


# ---------------------------------------------------------------------------------------------------------------------
def room_for_registers(function):
    """How many bytes at the top of its part of the stack does a function use for its caller's registers?

    What a called function reads there doesn't belong to anything that it was given: the record next to it has ended before."""
    most = 0
    below = 0   # the fractions are stored below the whole numbers, from the address in r12 on
    for instruction in function.code:
        name, operands = instruction.name, instruction.operands
        if name in ('stwu', 'stwux') and operands[0] == 'r1':
            break
        place = instruction.place()
        if name in ('stfd', 'std', 'stw') and place and place[1] == 'r1' and place[0] < 0:
            if operands[0][0] == 'f' or int(operands[0][1:]) >= 12:
                most = max(most, -place[0])
        if name == 'addi' and operands[:2] == ['r12', 'r1']:
            below = -int(operands[2])
        if name == 'bl':
            target = instruction.target()
            if not is_save_helper(target):
                break
            if target >= SAVE_FRACTIONS:
                first = 14 + (target - SAVE_FRACTIONS) // 4
                most = max(most, below + (32 - first) * 8)
            else:
                first = 14 + (target - SAVE_WHOLE_NUMBERS) // 4
                most = max(most, (32 - first) * 8 + 8)
    return most


def answers_with_fraction(function):
    """Is the answer of this function the fraction in f1?

    A compiler never leaves something in f1 that nobody can read. So if the function puts a number there, doesn't use it itself, and
    comes to its end with it, that number is its answer. A native of the kind INT would lose it."""
    code = function.code
    answers, used = set(), set()     # indexes of instructions that write f1: the number is there at the end; it was read before
    seen, waiting = set(), [(0, None)]
    while waiting:
        index, writer = waiting.pop()
        while index < len(code) and (index, writer) not in seen:
            seen.add((index, writer))
            instruction = code[index]
            name, operands = instruction.name, instruction.operands
            if name == 'blr' or (name == 'b' and is_save_helper(instruction.target())):
                answers.add(writer)
                break
            if name[0] == 'b':
                if instruction.is_call() or name in ('bctrl', 'blrl'):
                    # Nothing is kept in f1 over a call. So what was in it was meant for the called function
                    used.add(writer)
                    writer = None
                elif 'lr' in name:   # a conditional return
                    answers.add(writer)
                following = function.next_ones(index)
                if not following:
                    break
                waiting += [(other, writer) for other in following[1:]]
                index = following[0]
                continue
            if 'f1' in operands:
                is_target = operands[0] == 'f1' and not name.startswith(('stf', 'fcmp'))
                if 'f1' in operands[1:] or not is_target:
                    used.add(writer)
                if is_target:
                    writer = index
            index += 1
    return bool(answers - used - {None})


def unread_answers(functions, read, changed):
    """Whose answer in r3 does nobody look at? Two sets: those where that is certain, and those where it can't be seen.

    Every function leaves something in r3. If it isn't an answer, a native may leave something else there. It can't be seen for functions
    that are only called through tables of pointers, and for those that hand on the answer of such a one."""
    is_read, called = set(), set()
    handed_on = {}   # {function: functions that give back its answer as their own}
    for address, function in functions.items():
        for index, instruction in enumerate(function.code):
            target = instruction.target()
            if not (instruction.is_call() or function.tail_call(instruction) is not None) or target not in functions:
                continue
            called.add(target)
            if instruction.name == 'b':
                handed_on.setdefault(target, set()).add(address)
                continue
            outcome = _follow_answer(functions, read, changed, function, index + 1)
            if 'read' in outcome:
                is_read.add(target)
            if 'end' in outcome:
                handed_on.setdefault(target, set()).add(address)
    # A function that hands on somebody's answer: is that one read?
    unclear = set(functions) - called
    for wanted in (is_read, unclear):
        grows = True
        while grows:
            grows = False
            for target, takers in handed_on.items():
                if target not in wanted and any(taker in wanted for taker in takers):
                    wanted.add(target)
                    grows = True
    return called - is_read - unclear, unclear - is_read


def _follow_answer(functions, read, changed, function, index):
    """What happens to r3 from this instruction on? "read": somebody looks at it, "end": the function ends with it."""
    outcome, seen, waiting = set(), set(), [index]
    r3 = bit('r3')
    while waiting:
        index = waiting.pop()
        if index in seen:
            continue
        seen.add(index)
        if index >= len(function.code):
            outcome.add('end')
            continue
        instruction = function.code[index]
        name, target = instruction.name, instruction.target()
        following = function.next_ones(index)
        if name[0] == 'b':
            if name == 'blr' or (name == 'b' and is_save_helper(target)):
                outcome.add('end')
            elif name in ('bctrl', 'blrl') or (name == 'bctr' and index not in function.tables):
                outcome.add('read')   # perhaps
            elif (name == 'bl' and not is_save_helper(target)) or function.tail_call(instruction) is not None:
                if read.get(target, r3) & r3:
                    outcome.add('read')
                elif not changed.get(target, r3) & r3:
                    waiting += following
            else:
                if 'lr' in name:
                    outcome.add('end')
                waiting += following
            continue
        uses, changes = uses_and_changes(instruction)
        if uses & r3:
            outcome.add('read')
        elif not changes & r3:
            waiting += following
    return outcome


# ---------------------------------------------------------------------------------------------------------------------
def follow_numbers(function):
    """Goes through a function and gives each instruction together with the registers whose content is a fixed number then.

    An address in the program is put together from two halves: "lis r11,-32116" and "addi r11,r11,1234"."""
    numbers = {}
    for instruction in function.code:
        name, operands = instruction.name, instruction.operands
        # Behind a label or a call only the registers count that calls leave alone
        if instruction.address in function.labels or name in ('bl', 'bctrl'):
            numbers = {r: v for r, v in numbers.items() if int(r[1:]) > 13}
        yield instruction, numbers
        if name[0] == 'b' or name.startswith(('st', 'cmp')) or not operands or not re.match(r'r\d+$', operands[0]):
            continue
        value = None
        if name == 'lis':
            value = int(operands[1]) << 16
        elif name == 'li':
            value = int(operands[1])
        elif name == 'addi' and operands[1] in numbers:
            value = numbers[operands[1]] + int(operands[2])
        elif name == 'ori' and operands[1] in numbers:
            value = numbers[operands[1]] | int(operands[2])
        elif name == 'add' and operands[1] in numbers and operands[2] in numbers:
            value = numbers[operands[1]] + numbers[operands[2]]
        elif name == 'mr' and operands[1] in numbers:
            value = numbers[operands[1]]
        if value is None:
            numbers.pop(operands[0], None)
        else:
            numbers[operands[0]] = value & 0xFFFFFFFF


DATA = range(0x82720000, 0x831E0000)   # the part of the program that holds its variables (behind the code and the fixed numbers)


def variables(functions):
    """Which words of the program's data are variables that begin with a number? Those that some function stores to.

    All other numbers in the data that aren't 0 are tables. They never change, and a native may have their content written in it."""
    words = set()
    for function in functions.values():
        for instruction, numbers in follow_numbers(function):
            if instruction.name[:2] != 'st' or not access_size(instruction.name):
                continue
            place, operands = instruction.place(), instruction.operands
            if place and place[1] in numbers:
                address = (numbers[place[1]] + place[0]) & 0xFFFFFFFF
            elif not place and operands[1] in numbers and operands[2] in numbers:
                address = (numbers[operands[1]] + numbers[operands[2]]) & 0xFFFFFFFF
            else:
                continue
            if address in DATA:
                size = access_size(instruction.name)[0]
                words |= {address & ~3, (address + size - 1) & ~3}
    return words


def numbers_in(function):
    """The numbers that a function works with: good guesses for what its arguments and its memory could hold."""
    numbers = set()
    halves = {}
    for instruction in function.code:
        name, operands = instruction.name, instruction.operands
        if name in ('cmpwi', 'cmplwi', 'li'):
            numbers.add(int(operands[-1]) & 0xFFFFFFFF)
        elif name == 'lis':
            halves[operands[0]] = int(operands[1]) << 16
            numbers.add(halves[operands[0]] & 0xFFFFFFFF)
        elif name in ('ori', 'addi') and operands[1] in halves:
            numbers.add((halves[operands[1]] + int(operands[2])) & 0xFFFFFFFF)
        elif name == 'rlwinm':
            # Cutting out up to three bits: the lowest of them, at its place in the number before
            shift, first, last = (int(o) for o in operands[2:])
            if first <= last < first + 3:
                value = 1 << (31 - last)
                numbers.add((value >> shift | value << (32 - shift)) & 0xFFFFFFFF)
    return sorted(numbers)


def hidden_numbers(function):
    """Numbers that a function compares with in a way that doesn't show them: "x - 5 is 0" instead of "x is 5"."""
    numbers = []
    begin = 0   # what the last instruction took away: "x - 40 isn't larger than 3" stands for 40, 41, 42 and 43
    for instruction in function.code:
        name, operands = instruction.name, instruction.operands
        if name not in ('addi', 'xori', 'subfic', 'addic', 'addic.', 'cmpwi', 'cmplwi') or not re.match(r'-?\d+$', operands[-1]):
            continue
        value = int(operands[-1])
        source = operands[1] if len(operands) > 2 or name[0] != 'c' else None
        if name == 'cmplwi' and begin and value <= 200:
            numbers += [begin + k for k in range(value + 1)]
        begin = -value if name == 'addi' and abs(value) <= 4096 else 0
        if source in ('r1', 'r13'):   # a place on the stack or in the thread's memory
            continue
        if name.startswith('addi'):
            if -200000 < value < 0:
                numbers.append(-value)
        elif name in ('xori', 'subfic') or value not in (0, 1):
            numbers.append(value)
    return [n & 0xFFFFFFFF for n in dict.fromkeys(numbers)]


def registers_before_pointer_calls(function):
    """Which arguments does each call through a pointer get? {address behind the call: set of registers}.

    Nobody can say what the called function looks at. But what was put into the argument registers just before is surely meant for it."""
    result = {}
    ready = 0
    for instruction in function.code:
        name, operands = instruction.name, instruction.operands
        if instruction.address in function.labels:
            ready = 0
        if name == 'bctrl':
            result[instruction.address + 4] = ready
        if name[0] == 'b':
            ready = 0
        elif operands and is_register(operands[0]) and not name.startswith(('st', 'cmp')):
            ready |= bit(operands[0]) & ARGUMENTS & 0xFFFFFFFF
    return result


def table_list_writers(functions):
    """Which functions may write to the thread's list of tables, and to which places of it? {function: set of offsets}.

    The game keeps the addresses of its large tables (objects, players, ..) in a list that belongs to the thread; "lwz rX,0(r13)" gives
    the list's address. It is only written while the game starts or loads a level."""
    writes, callees = {}, {}
    for address, function in functions.items():
        own, called = set(), set()
        lists, numbers = set(), {}   # registers with the address of the list; registers with a fixed number
        for instruction in function.code:
            name, operands, place = instruction.name, instruction.operands, instruction.place()
            target = instruction.target()
            if name in ('bl', 'b') and target in functions:
                called.add(target)
            if name == 'stw' and place and place[1] in lists:
                own.add(place[0])
            if name == 'stwx':
                for base, distance in (operands[1:], operands[:0:-1]):
                    if base in lists and distance in numbers:
                        own.add(numbers[distance])
            if name.startswith(('st', 'cmp', 'b')) or not operands:
                continue
            lists.discard(operands[0])
            numbers.pop(operands[0], None)
            if name == 'lwz' and place == (0, 'r13'):
                lists.add(operands[0])
            elif name == 'li':
                numbers[operands[0]] = int(operands[1])
        writes[address], callees[address] = own, called
    grows = True
    while grows:
        grows = False
        for address, called in callees.items():
            total = writes[address].union(*(writes[c] for c in called))
            if total != writes[address]:
                writes[address] = total
                grows = True
    return {address: places for address, places in writes.items() if places}


TAKES_A_LOCK = re.compile(r'Enter\w*Critical|Acquire|WaitFor|LockL2')


def harmless_imports(imports):
    """The system's functions that only do their own work. The others wait, or take a lock: when they come back, other parts of the
    game may have changed anything."""
    return {address for address, name in imports.items() if not TAKES_A_LOCK.search(name)}
