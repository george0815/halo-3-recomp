"""Puts notes into the recompiled original functions, so that the test can watch them while they run.

A changed copy of each file of H3RecompLib/ppc goes to the build folder. In it
  every load        also notes which instruction it was, the address, and the number that it found;
  every comparison  also notes the two numbers;
  every branch      also notes which way it goes.
With this the test knows which ways through a function it has taken already, and which number has to be another one to get into the others
(src/search.cpp). src/original_notes.h has the C++ side of it.

A "way" is one direction of one branch. All ways of all functions are numbered: a branch has two (first the jump, then going on),
and a switch has one for each case.
"""
import re

IF = re.compile(r'(\s*)if \((!?)ctx\.cr(\d)\.(\w+)\) (goto \w+;|return;|\{)\s*$')
IF_COUNTER = re.compile(r'(\s*)if \((ctx\.ctr\.u32 (?:!=|==) 0)\) (goto \w+;|return;|\{)\s*$')
SWITCH = re.compile(r'(\s*)switch \(ctx\.r(\d+)\.u32\) \{')
COMPARE = re.compile(r'ctx\.cr(\d)\.compare<(\w+)>\((.*), ctx\.xer\);')
COMPARE_FRACTIONS = re.compile(r'ctx\.cr(\d)\.compare\((.*)\);')
WHOLE_VECTOR = re.compile(r'base \+ \((\([^()]*\)) & ~0xF\)')
FUNCTION = re.compile(r'PPC_FUNC_IMPL\(__imp__sub_([0-9A-F]{8})\)')
LABEL = re.compile(r'loc_([0-9A-F]{8}):')


class NoteWriter:
    """Goes through the files one after the other. branches: {function: [(address, number of the first way, how many, is it a switch)]}"""

    def __init__(self):
        self.branches = {}
        self.ways = 0

    def add_notes(self, text):
        """The text of one recompiled file, with notes."""
        lines = text.split('\n')
        address = own = None
        # Results of "store if nobody else has written meanwhile". The test has only one thread, so that always succeeds, and the
        # branch behind it can only go one way
        always_true = set()
        for i, line in enumerate(lines):
            start = FUNCTION.match(line)
            if start:
                # The address of the instruction that the lines are about; the first one comes 4 bytes later
                address = int(start[1], 16) - 4
                own = self.branches[int(start[1], 16)] = []
                always_true = set()
                continue
            if line.startswith('PPC_FUNC'):
                address = None
            if address is None:
                continue
            if line.startswith('\t// '):
                address += 4
                continue
            label = LABEL.match(line)
            if label:
                address = int(label[1], 16) - 4
                continue
            if 'PPC_LOAD_U' in line:
                line = re.sub(r'PPC_LOAD_U(\d+)\(', rf'TWIN_LOAD_U\1(0x{address:X}, ', line)
            # The processor leaves out the last four bits of a vector's address. The test wants to know when that changes anything
            line = WHOLE_VECTOR.sub(r'base + twinVector\1', line)
            if '__sync_bool_compare_and_swap' in line:
                always_true |= set(re.findall(r'ctx\.cr(\d)\.eq', line))
            elif 'compare' in line:
                line = COMPARE.sub(r'twinCmp<\2>(\1, ctx.cr\1, \3, ctx.xer);', line)
                line = COMPARE_FRACTIONS.sub(r'twinCmpF(\1, ctx.cr\1, \2);', line)
                always_true -= set(re.findall(r'twinCmpF?(?:<\w+>)?\((\d)', line))
            else:
                line = self._branch(line, lines, i, address, own, always_true)
            lines[i] = line
        return '\n'.join(lines)

    def _branch(self, line, lines, i, address, own, always_true):
        """If this line is a branch: gives its ways their numbers, and has it noted."""
        found = IF.match(line)
        if found:
            space, negated, field, condition, action = found.groups()
            if field in always_true:
                return line
            way = self._number(own, address, 2)
            return f'{space}if (twinWay({way}, {field}, {negated}ctx.cr{field}.{condition})) {action}'
        found = IF_COUNTER.match(line)
        if found:   # the end of a loop that counts down
            way = self._number(own, address, 2)
            return f'{found[1]}if (twinWayC({way}, ctx.ctr.u32, {found[2]})) {found[3]}'
        found = SWITCH.match(line)
        if found:
            cases = 0
            for other in lines[i + 1:]:
                if re.match(r'\s*case \d+:', other):
                    cases += 1
                elif not re.match(r'\s*goto \w+;', other):
                    break
            way = self._number(own, address, cases, True)
            return f'{found[1]}twinSwitch({way}, ctx.r{found[2]}.u32, {cases}); {line.strip()}'
        return line

    def _number(self, own, address, count, is_switch=False):
        first = self.ways
        own.append((address, first, count, is_switch))
        self.ways += count
        return first
