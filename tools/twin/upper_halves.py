"""Finds out which arguments and answers of the game's functions really are 8 bytes long.

The console's registers have 8 bytes, but nearly all numbers of the game have 4. Then the upper half of the register holds anything: the
rest of an older number, or copies of the sign. Comparing it would give thousands of false differences. But a few functions do get 8 bytes, such as
a player's number on the network, and there a lost upper half is a bug. So this file follows every argument and every answer through the
instructions of all functions, and notes those whose upper half somebody uses.
"""
import re

from facts import bit
from listing import is_save_helper

# Instructions that look at all 8 bytes: comparisons, shifts to the right, divisions, and turning a number into a fraction
USES_ALL = ('cmpd', 'cmpld', 'cmpdi', 'cmpldi', 'srd', 'srad', 'sradi', 'divd', 'divdu', 'mulhdu', 'fcfid', 'cntlzd', 'rotldi', 'rldcl')
# Instructions whose result has an upper half that comes from those of their operands: if the result's upper half is used, theirs is as well
HANDS_ON = ('add', 'addi', 'addis', 'addic', 'addze', 'adde', 'subf', 'subfc', 'subfe', 'subfic', 'neg', 'not', 'or', 'ori', 'oris', 'orc',
            'xor', 'xori', 'xoris', 'and', 'andc', 'eqv', 'nor', 'nand', 'sld', 'mulld', 'mulli', 'rldicr', 'mr')
# Loads of 4 bytes or less, and other instructions after which the upper half is always 0
MAKES_SMALL = ('lwz', 'lwzx', 'lwzu', 'lbz', 'lbzx', 'lhz', 'lhzx', 'cntlzw', 'rlwinm')
NOTHING = frozenset()


class UpperHalves:
    """The result: arguments = {function: set of argument numbers with 8 bytes}, answers = functions whose answer has 8 bytes."""

    def __init__(self, functions, changed):
        self.functions, self.changed = functions, changed
        self.arguments = {address: set() for address in functions}
        used_answers, given_back = set(), {}

        # An argument that a function only hands on counts if the called function uses it. So a function is looked at again whenever
        # something new is known of one that it calls
        callers = {}
        for address, function in functions.items():
            for instruction in function.code:
                target = instruction.target()
                if target in functions and target not in function.labels:
                    callers.setdefault(target, set()).add(address)
        waiting = set(functions)
        while waiting:
            next_ones = set()
            for address in sorted(waiting):
                used, given_back[address] = self._look(functions[address])
                used_answers |= {number for kind, number in used if kind == 'answer'}
                for number in {number for kind, number in used if kind == 'argument'} - self.arguments[address]:
                    self.arguments[address].add(number)
                    next_ones |= callers.get(address, set())
            waiting = next_ones

        # Who gives back somebody else's answer: if its own is used, the other one's is as well
        waiting = list(used_answers)
        while waiting:
            for other in given_back.get(waiting.pop(), ()):
                if other not in used_answers:
                    used_answers.add(other)
                    waiting.append(other)
        self.answers = {a for a in used_answers if a in functions and not self._answer_is_small(functions[a])}

    def _look(self, function):
        """Follows all arguments and answers through one function.

        They are called ("argument", 3) for r3 and ("answer", address) for what a called function gave back. Gives two sets: those whose
        upper half is used here, and the functions whose answer this one gives back."""
        used, given_back = set(), set()
        # What each register and each place on the stack holds at each instruction, as far as we have come. A place that can be reached
        # in several ways holds the things from all of them; then the way behind it is gone again
        states = [None] * len(function.code)
        waiting = [(0, {f'r{n}': frozenset({('argument', n)}) for n in range(3, 11)})] if function.code else []
        while waiting:
            index, state = waiting.pop()
            while True:
                before = states[index]
                if before is not None:
                    merged = dict(before)
                    for holder, things in state.items():
                        merged[holder] = merged.get(holder, NOTHING) | things
                    if merged == before:
                        break
                    state = merged
                states[index] = dict(state)
                state = dict(state)
                self._step(function, function.code[index], state, used, given_back)
                following = function.next_ones(index)
                if not following:
                    break
                waiting += [(other, dict(state)) for other in following[1:]]
                index = following[0]
        return used, given_back

    def _step(self, function, instruction, state, used, given_back):
        """What one instruction does: changes the state, and adds to the two sets."""
        name = instruction.name.rstrip('.')
        operands, place, target = instruction.operands, instruction.place(), instruction.target()

        def uses(register):
            used.update(state.get(register, NOTHING))

        def put(register, things):
            state.pop(register, None)
            if things:
                state[register] = things

        if name[0] == 'b':
            if name == 'blr' or (name == 'b' and is_save_helper(target)):
                given_back.update(address for kind, address in state.get('r3', NOTHING) if kind == 'answer')
            elif name in ('bctrl', 'blrl'):
                for n in range(13):
                    state.pop(f'r{n}', None)
            elif target is not None and target not in function.labels and not is_save_helper(target):
                for n in self.arguments.get(target, ()):
                    uses(f'r{n}')
                if name == 'b':
                    given_back.add(target)
                elif name == 'bl':
                    lost = self.changed.get(target)
                    for n in range(13):
                        if lost is None or n < 3 or lost & bit(f'r{n}'):
                            state.pop(f'r{n}', None)
                    state['r3'] = frozenset({('answer', target)})
            return

        if not operands:
            return
        stack_place = place[0] if place and place[1] == 'r1' else None
        first = operands[0]
        if name.startswith('std'):
            # Stored on the own stack it can come back; anywhere else all 8 bytes count
            if stack_place is None:
                uses(first)
            else:
                put(stack_place, state.get(first))
        elif name == 'ld' and stack_place is not None:
            put(first, state.get(stack_place))
        elif name == 'lfd' and stack_place is not None:
            uses(stack_place)   # a whole number that is turned into a fraction goes over the stack
        elif name == 'stw' and stack_place is not None:
            state.pop(stack_place, None)
            state.pop(stack_place - 4, None)
        elif name in USES_ALL:
            for operand in operands if name.startswith('cmp') else operands[1:]:
                uses(operand)
            if not name.startswith('cmp'):
                put(first, None)
        elif name == 'rldicl':
            # Cutting out the lower bits. Only if that is the lower half as it stands does the upper one not count
            if operands[2] != '0' or int(operands[3]) < 32:
                uses(operands[1])
            put(first, None)
        elif name in HANDS_ON and not (name == 'rldicr' and int(operands[2]) >= 32):   # (that one moves the lower half up)
            put(first, NOTHING.union(*(state.get(operand, NOTHING) for operand in operands[1:])))
        elif name not in ('rlwimi',) and not name.startswith(('st', 'cmp', 'tw', 'mt', 'dcb')):
            put(first, None)

    def _answer_is_small(self, function):
        """Does the function always give back a number of 4 bytes? Then the upper half of its answer is 0 anyway."""
        is_small = has_end = False
        for instruction in function.code:
            name, operands = instruction.name.rstrip('.'), instruction.operands
            if name == 'bl':
                is_small = False
            elif name == 'blr':
                has_end = True
                if not is_small:
                    return False
            elif operands and operands[0] == 'r3' and not name.startswith(('st', 'cmp', 'tw', 'mt')):
                is_small = (name in MAKES_SMALL or (name == 'li' and operands[1][0] != '-')
                            or (name == 'clrldi' and int(operands[2]) >= 32))
        return has_end
