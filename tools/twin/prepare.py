#!/usr/bin/env python3
"""Makes everything that the twin test needs in its build folder. compare.sh calls it before each test.

    prepare.py BUILD_FOLDER WORD ..

The words say what will be tested (see compare.sh). Only the source files with these natives are compiled.

Once, and again when the recompiled sources change (this takes about a minute):
  originals/*.cpp   the recompiled functions with notes (add_notes.py)
  originals.txt     what is known about each of them (facts.py, upper_halves.py)
  stand_ins.cpp     a stand-in for every function of the game, which calls the test instead
Each time:
  natives.txt       which functions each native calls
  Makefile          how to compile and link all of it
"""
import os
import re
import sys

import facts
import listing
from add_notes import NoteWriter
from listing import ROOT
from upper_halves import UpperHalves

HERE = os.path.dirname(os.path.abspath(__file__))
NATIVES = os.path.join(ROOT, 'H3Native')
# This one is always needed: src/rest_of_program.cpp puts its sine and cosine on the list of natives
ALWAYS = ['cseries/real_math_double.cpp']


def write_if_changed(path, text):
    """Leaves the file alone if it has this text already, so that nothing is built again because of it."""
    if os.path.exists(path):
        with open(path) as old:
            if old.read() == text:
                return
    with open(path, 'w') as new:
        new.write(text)


def read(path):
    with open(path) as source:
        return source.read()


# ---------------------------------------------------------------------------------------------------------------------
# The originals
# ---------------------------------------------------------------------------------------------------------------------
def originals_are_new(folder):
    """Were they made after the last change of the recompiled sources, and of the scripts that make them?"""
    result = os.path.join(folder, 'originals.txt')
    if not os.path.exists(result):
        return False
    scripts = [os.path.join(HERE, name) for name in ('add_notes.py', 'facts.py', 'listing.py', 'prepare.py', 'upper_halves.py')]
    return os.path.getmtime(result) > max(os.path.getmtime(path) for path in listing.source_files() + scripts)


def make_originals(folder):
    if not listing.source_files():
        sys.exit('H3RecompLib/ppc is empty: run tools/recompile.sh first (docs/building.md)')
    print('preparing the original functions (only the first time) ..', flush=True)
    os.makedirs(os.path.join(folder, 'originals'), exist_ok=True)
    writer = NoteWriter()
    for path in listing.source_files():
        write_if_changed(os.path.join(folder, 'originals', os.path.basename(path)), writer.add_notes(read(path)))

    functions = listing.read_functions()
    imports = listing.read_imports()
    write_if_changed(os.path.join(folder, 'stand_ins.cpp'), stand_ins(functions, imports))
    # This one comes last: it is the sign that everything has been made
    with open(os.path.join(folder, 'originals.txt'), 'w') as out:
        out.write('\n'.join(all_facts(functions, imports, writer)) + '\n')


def stand_ins(functions, imports):
    """The C++ text with a stand-in for each function. The originals and the natives call "sub_820B36B8"; the original itself has the name
    "__imp__sub_820B36B8"."""
    lines = ['// Made by tools/twin/prepare.py.',
             '#include <ppc_recomp_shared.h>',
             'void twinCall(PPCContext& __restrict ctx, uint8_t* base, uint32_t target, PPCFunc* real);']
    names = [f'{address:08X}' for address in sorted(functions)]
    for name in names:
        lines.append(f'PPC_FUNC_IMPL(__imp__sub_{name}); PPC_FUNC(sub_{name}) {{ twinCall(ctx, base, 0x{name}, __imp__sub_{name}); }}')
    # The functions of the console's system aren't in the game's program. (Some have two addresses, but only one name)
    by_name = {name: address for address, name in sorted(imports.items(), reverse=True)}
    for name, address in sorted(by_name.items(), key=lambda pair: pair[1]):
        lines.append(f'PPC_FUNC(__imp__{name}) {{ twinCall(ctx, base, 0x{address:08X}, nullptr); }}')
    lines += ['extern PPCFunc* const g_originals[] = {' + ', '.join('__imp__sub_' + name for name in names) + '};',
              'extern const uint32_t g_originalAddresses[] = {' + ', '.join('0x' + name for name in names) + '};',
              f'extern const size_t g_originalCount = {len(names)};', '']
    return '\n'.join(lines)


def all_facts(functions, imports, writer):
    """The lines of originals.txt. src/facts.cpp reads them and shows an example of each kind."""
    changed = facts.registers_changed(functions)
    read_by = facts.arguments_read(functions, changed, listing.count_import_arguments(imports))
    finder = facts.EffectFinder(functions, changed)
    effects = {address: finder.find(address) for address in sorted(functions)}
    quiet = facts.QuietFinder(functions, effects)
    halves = UpperHalves(functions, changed)
    unread, unclear = facts.unread_answers(functions, read_by, changed)
    harmless = facts.harmless_imports(imports)
    table_writers = facts.table_list_writers(functions)

    lines = [f'ways {writer.ways:X}']
    lines += [f'variable {address:X}' for address in sorted(facts.variables(functions))]
    for address in sorted(imports):
        letters = '31' + ('h' if address in harmless else '')
        lines.append(function_line(address, read_by.get(address, 0), set(), letters, 0))
    for address, function in sorted(functions.items()):
        may_change = changed[address]
        letters = ''.join(letter for letter, fits in (
            ('3', may_change & facts.bit('r3')), ('1', may_change & facts.bit('f1')), ('w', address in halves.answers),
            ('f', facts.answers_with_fraction(function)), ('q', quiet.is_quiet(address)), ('u', address in unread), ('?', address in unclear)) if fits)
        lines.append(function_line(address, read_by[address], halves.arguments[address], letters, facts.room_for_registers(function)))
        lines += more_about(address, function, effects[address], writer.branches.get(address, ()), table_writers.get(address, ()))
    return lines


def function_line(address, read_by, whole, letters, room):
    whole_arguments = sum(1 << register for register in whole)
    return f'function {address:X} {read_by & 0x7F8:X} {read_by >> 32 & 0x1FE:X} {whole_arguments:X} {letters or "-"} {room}'


def more_about(address, function, effects, branches, tables):
    """The other lines for one function: only those that have something in them."""
    places = []
    # (Copying and filling memory has rules of its own in src/calls.cpp)
    if address not in (listing.COPY_MEMORY, listing.FILL_MEMORY):
        places = [f'r{argument}:{offset}:{size}{"f" * is_fraction}' for (argument, offset), (size, is_fraction) in sorted(effects.reads.items())]
        places += [f'w{argument}:{offset}:{size}{"f" * is_fraction}{"!" * ((argument, offset) in effects.always)}'
                   for (argument, offset), (size, is_fraction) in sorted(effects.writes.items())]
    calls = {i.target() for i in function.code if i.is_call()} | {function.tail_call(i) for i in function.code} | far_branches(function)
    about = {
        'places': places,
        'tables': [f'{place:X}' for place in sorted(tables)],
        'branches': [f'{at:X}:{first}:{count}{"s" * is_switch}' for at, first, count, is_switch in branches],
        'numbers': [f'{number:X}' for number in facts.numbers_in(function)],
        'hidden': [f'{number:X}' for number in facts.hidden_numbers(function)],
        'calls': [f'{target:X}' for target in sorted(calls - {None})],
    }
    lines = [f'{what} {address:X} {" ".join(words)}' for what, words in about.items() if words]
    lines += [f'before {back:X} {registers:X}' for back, registers in facts.registers_before_pointer_calls(function).items() if registers]
    return lines


def far_branches(function):
    """Functions that are reached by a branch with a condition ("if it is 0, go on in that other function")."""
    targets = {i.target() for i in function.code if i.name[0] == 'b' and i.name not in ('b', 'bl')}
    return {target for target in targets if target and target not in function.labels}


# ---------------------------------------------------------------------------------------------------------------------
# The natives
# ---------------------------------------------------------------------------------------------------------------------
NATIVE = re.compile(r'^H3_REPLACE\w*\((\w{8}), (\w+),', re.M)
GAME_FUNCTION = re.compile(r'^[ \t]*H3_GAME_FUNCTION\((8[0-9A-F]{7}), (\w+)\);', re.M)
# A word of C++, or something in which words don't count: texts, numbers, letters, comments and the native's own name
WORD = re.compile(r'"(?:[^"\\\n]|\\.)*"|\b\d[\w\'.]*|\'(?:[^\'\\\n]|\\.)*\'|//[^\n]*|H3_REPLACE\w*\(8[0-9A-F]{7},\s*\w+|[A-Za-z_]\w*')


def end_of_block(text, start, brackets):
    """Where the bracket is closed that was opened just before start. Brackets in texts don't count."""
    at, depth = start, 1
    while depth and at < len(text):
        letter = text[at]
        # (The ' in 1'000 is no quotation mark)
        if letter == '"' or (letter == "'" and not text[at - 1].isalnum()):
            at += 1
            while text[at] != letter:
                at += 2 if text[at] == '\\' else 1
        depth += (letter == brackets[0]) - (letter == brackets[1])
        at += 1
    return at


def with_addresses(text):
    """Turns the names of the game's functions back into addresses: vector3d_normalize becomes sub_8209B308 again (H3Native/game_function.h)."""
    names = {name: address for address, name in GAME_FUNCTION.findall(text)}
    text = GAME_FUNCTION.sub('', text)
    return WORD.sub(lambda word: 'sub_' + names[word[0]] if word[0] in names else word[0], text)


def functions_named_in(text, imports_by_name):
    found = {int(address, 16) for address in re.findall(r'\bsub_(8[0-9A-F]{7})', text)}
    return found | {imports_by_name[name] for name in re.findall(r'\b__imp__(\w+)', text) if name in imports_by_name}


class Headers:
    """Knows which of the game's functions are called by the small helpers in our headers, such as match_news::Send in game/match_news.h."""

    INCLUDE = re.compile(r'^#include "([^"]+\.h)"', re.M)
    HELPER = re.compile(r'^[ \t]*(?:static |constexpr )*inline [^;{}()=]*?\b(\w+)\([^;{}]*\)[^;{}()]*\{', re.M)

    def __init__(self, imports_by_name):
        self.imports_by_name = imports_by_name
        self.helpers = {}   # {header: {name of a helper: its body}}
        self.inside = {}    # {header: headers that it includes}

    def helpers_for(self, path):
        """{name of a helper: functions of the game that it calls} for all headers that this source file includes."""
        bodies, todo, seen = {}, self._includes(path, read(path)), set()
        while todo:
            header = todo.pop()
            if header not in seen:
                seen.add(header)
                self._look(header)
                bodies.update(self.helpers[header])
                todo |= self.inside[header]
        return {name: called for name in bodies for called in [self._called_by(name, bodies, set())] if called}

    def _includes(self, path, text):
        found = set()
        for name in self.INCLUDE.findall(text):
            for folder in (os.path.dirname(path), NATIVES):
                header = os.path.normpath(os.path.join(folder, name))
                if os.path.exists(header) and '/generated/' not in header:
                    found.add(header)
                    break
        return found

    def _look(self, header):
        if header in self.helpers:
            return
        text = read(header)
        self.inside[header] = self._includes(header, text)
        self.helpers[header] = {}
        if 'sub_8' not in text and 'H3_GAME_FUNCTION' not in text:
            return
        text = re.sub(r'//.*', '', with_addresses(text))
        for start in self.HELPER.finditer(text):
            end = end_of_block(text, start.end(), '{}')
            self.helpers[header][start[1]] = self.helpers[header].get(start[1], '') + text[start.end():end]

    def _called_by(self, name, bodies, seen):
        seen.add(name)
        found = functions_named_in(bodies[name], self.imports_by_name)
        for word in set(re.findall(r'\w+', bodies[name])) & bodies.keys() - seen:
            found |= self._called_by(word, bodies, seen)
        return found


def natives_of(path, headers):
    """{address of a native: functions that it calls}, for one source file."""
    imports_by_name = headers.imports_by_name
    in_headers = headers.helpers_for(path)
    text = re.sub(r'//.*', '', with_addresses(read(path)))
    bodies, rest, behind = {}, '', 0
    for start in NATIVE.finditer(text):
        end = end_of_block(text, start.end(), '()')
        bodies[int(start[1], 16)] = text[start.end():end]
        rest += text[behind:start.start()]
        behind = end
    rest += text[behind:]
    # What stands outside of the natives are helpers: any of the natives may use them
    outside = functions_named_in(re.sub(r'PPC_EXTERN_FUNC\([^)]*\);', '', rest), imports_by_name)
    found = {}
    for address, body in bodies.items():
        words = set(re.findall(r'\w+', body)) & in_headers.keys()
        found[address] = outside.union(functions_named_in(body, imports_by_name), *(in_headers[word] for word in words))
    return found


def reached(address, wanted, calls):
    """Which of the wanted functions does the original call, too? Either itself, or in a function that the native doesn't know.

    A native may call a small function that the original has written out in its own code. Then there is no call to compare it with; it has
    to run for real, so that what it does is compared."""
    found, seen, todo = set(), {address}, [address]
    enough = 400   # functions: with more it takes too long, and then nothing is left out
    while todo and len(seen) < enough:
        for target in calls.get(todo.pop(), ()):
            if target in wanted:
                found.add(target)
            elif target not in seen:
                seen.add(target)
                todo.append(target)
    return found if len(seen) < enough else wanted


def choose_files(words):
    """The files of H3Native with the natives that these words mean."""
    addresses, names, ends = set(), set(), []
    for word in words:
        if word.endswith('.txt'):
            inner = [line.split()[0] for line in read(word).splitlines() if line.strip() and line[0] != '#']
        else:
            inner = [word]
        for one in inner:
            if one.endswith('.cpp'):
                ends.append(one)
            else:
                addresses.add(one.upper())
                names.add(one)
    chosen = set(ALWAYS)
    for folder, _, files in os.walk(NATIVES):
        for name in files:
            path = os.path.join(folder, name)
            short = os.path.relpath(path, NATIVES)
            if not name.endswith('.cpp') or short in chosen:
                continue
            natives = NATIVE.findall(read(path))
            fits = 'all' in names or any(path.endswith(end) or end.endswith(short) for end in ends)
            if natives and (fits or any(address in addresses or native in names for address, native in natives)):
                chosen.add(short)
    return sorted(chosen)


def natives_text(folder, files):
    """The lines of natives.txt: "native 820B36B8 82234688 .."."""
    calls = {}
    with open(os.path.join(folder, 'originals.txt')) as originals:
        for line in originals:
            if line.startswith('calls '):
                address, *targets = (int(word, 16) for word in line.split()[1:])
                calls[address] = targets
    headers = Headers({name: address for address, name in listing.read_imports().items()})
    lines = []
    for name in files:
        for address, wanted in natives_of(os.path.join(NATIVES, name), headers).items():
            targets = reached(address, wanted, calls)
            if targets:
                lines.append(f'native {address:X} ' + ' '.join(f'{target:X}' for target in sorted(targets)))
    return '\n'.join(sorted(lines)) + '\n'


# ---------------------------------------------------------------------------------------------------------------------
# The Makefile
# ---------------------------------------------------------------------------------------------------------------------
MAKEFILE = r'''# Made by tools/twin/prepare.py.
ROOT = {root}
HERE = $(ROOT)/tools/twin/src
# The same rules for numbers as in the program itself (H3RecompLib/CMakeLists.txt), and no messages: other builds show them already
FLAGS = -DNDEBUG -fno-strict-aliasing -ffp-contract=off -std=gnu++20 -w {layouts} -I$(HERE) -I$(ROOT)/H3Recomp -I$(ROOT)/H3Native \
    -I$(ROOT)/H3RecompLib/ppc -I$(ROOT)/thirdparty/XenonRecomp/XenonUtils -I$(ROOT)/thirdparty/XenonRecomp/thirdparty/simde \
    -I$(ROOT)/thirdparty/XenonRecomp/thirdparty/xxHash -MMD -MP
CXX = clang++

ORIGINALS = $(patsubst %.cpp,%.o,$(wildcard originals/*.cpp)) stand_ins.o
PROGRAM = $(patsubst $(HERE)/%.cpp,program/%.o,$(wildcard $(HERE)/*.cpp))
NATIVES = {natives}

# -no-pie: run.cpp must be able to see whether an address is one of the program itself. Some originals have a hook of our program in their middle,
# which isn't there: that is no mistake, they just can't be tested
twin: $(ORIGINALS) $(PROGRAM) $(NATIVES) natives.list
	@echo "linking .."
	@$(CXX) -no-pie -Wl,--unresolved-symbols=ignore-all -o $@.new $(ORIGINALS) $(PROGRAM) $$(ls $(NATIVES) 2>/dev/null) && mv $@.new $@

originals/%.o: originals/%.cpp
	@echo "compiling $<"
	@$(CXX) -O1 $(FLAGS) -include $(HERE)/original_notes.h -c $< -o $@
stand_ins.o: stand_ins.cpp
	@$(CXX) -O1 $(FLAGS) -c $< -o $@
program/%.o: $(HERE)/%.cpp
	@mkdir -p $(dir $@)
	@$(CXX) -O2 $(FLAGS) -c $< -o $@
# One that has a mistake is left out, and all others can still be tested
natives/%.o: $(ROOT)/H3Native/%.cpp
	@echo "compiling H3Native/$*.cpp"
	@mkdir -p $(dir $@); rm -f $@
	@$(CXX) -O1 $(FLAGS) -include $(HERE)/native_calls.h -c $< -o $@ || echo "LEFT OUT, because it doesn't compile: H3Native/$*.cpp"

-include $(wildcard originals/*.d program/*.d natives/*/*.d stand_ins.d)
'''


def makefile(files):
    # The names of tag fields come from the Halo 3 editing kit, which not everybody has
    has_layouts = os.path.isdir(os.path.join(NATIVES, 'tags/generated'))
    return MAKEFILE.format(root=ROOT, layouts='-DH3_HAVE_TAG_LAYOUTS=1' if has_layouts else '',
                           natives=' '.join('natives/' + name[:-4] + '.o' for name in files))


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    folder, words = sys.argv[1], sys.argv[2:]
    os.makedirs(folder, exist_ok=True)
    # The game's program as it is in the console's memory, with all its tables. It comes from the user's own copy of the game
    image = os.path.join(ROOT, 'private/image.bin')
    if not os.path.exists(image):
        sys.exit("private/image.bin isn't there: run tools/recompile.sh first (docs/building.md)")
    link = os.path.join(folder, 'image.bin')
    if not os.path.exists(link):
        os.symlink(image, link)

    if not originals_are_new(folder):
        make_originals(folder)
    files = choose_files(words)
    write_if_changed(os.path.join(folder, 'natives.txt'), natives_text(folder, files))
    write_if_changed(os.path.join(folder, 'natives.list'), '\n'.join(files) + '\n')
    write_if_changed(os.path.join(folder, 'Makefile'), makefile(files))


if __name__ == '__main__':
    main()
