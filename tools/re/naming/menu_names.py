#!/usr/bin/env python3
"""Puts the game's own names of menus, their parts and texts into the native files, in place of numbers.

  menu_names.py <file.map> [--out <folder>] <file.cpp> ..
  menu_names.py <file.map> --header          only writes the lists of names again

The game's menus are found by numbers ("string ids", see ../string_ids.py): a page, a part of it, a text. Every map file contains the original
names. This script turns, for example,
  Call(ctx, base, widget_find_child, screen, 7u, 0x1010Au)      into      Call(ctx, base, widget_find_child, screen, 7u, menu::kSidebar)
and writes the names that are used into H3Native/types/menu_names.h. The numbers of the menus come in sets (upper half of the number):
  names::      0  names of all kinds; the menus use some of them for columns of lists ("name", "description", "value")
  menu::       1  pages, parts and texts of the menus
  alerts::     2  messages that are shown for a while
  questions::  3  questions with an answer
  matches::    4  texts for multiplayer matches
  saves::      7  texts about stored files
The compiled code stays the same. A number is only changed where it surely is such a name; sizes and offsets of the same value stay. Run it
again whenever new code was written.
"""
import glob
import os
import re
import sys

ROOT = os.path.realpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../.."))
sys.path.insert(0, os.path.join(ROOT, "tools/re"))
import string_ids  # noqa: E402

HEADER = os.path.join(ROOT, "H3Native/types/menu_names.h")
SETS = {1: ("menu", 1207, 2685), 2: ("alerts", 2685, 2831), 3: ("questions", 2831, 2915), 4: ("matches", 2991, 3007), 7: ("saves", 3056, 3150)}
ABOUT = {
    "menu": "the game's own names of menus, their parts and texts",
    "alerts": "the game's own names of messages that are shown for a while",
    "questions": "the game's own names of questions with an answer",
    "matches": "the game's own names of texts for multiplayer matches",
    "saves": "the game's own names of texts about stored files",
    "names": "the game's own names for parts, animations and values",
}
# Functions whose arguments are such names (a pattern for the function, then which argument, counted from 0 behind the function's name)
NAMED = [(re.compile(p), n) for p, n in (
    (r"widget_find_child$", (2,)), (r"widget_give_to_child$", (1, 2)), (r"player_message_show$", (1,)), (r"online_task_construct$", (1, 4)),
    (r"slot_list_find_last$", (2,)), (r"question_request_construct$", (4, 5)), (r"ui_find_child_by_key$", (1,)),
    (r"text_list_(read|find)$", (1,)), (r"string_id_get_text$", (0,)), (r"string_list_get_text$", (1,)), (r"multiplayer_text_get$", (0,)),
    (r"progress_request_construct$", (1, 4, 5)), (r"online_request_\w+_construct$", (3, 4)), (r"film_group_list_add$", (1, 2)),
    (r"color_page_fill_name$", (3,)), (r"start_choice_list_add$", (1, 2)), (r"network_mode_list_add$", (1, 2)),
    (r"screen_set_text_of_part$", (1, 2)), (r"screen_change_shown_part$", (1, 2)), (r"screen_get_constant$", (1,)),
    (r"screen_show_text_from_list$", (1, 2)), (r"screen_write_choice_text$", (3,)), (r"list_widget_open_inner_list$", (1, 2)),
    (r"list_widget_choose_by_number$", (1,)), (r"content_list_remove$", (1,)), (r"armor_page_make_choice_list$", (1,)),
    (r"menu_get_text$", (2,)), (r"user_begin_sign_in_check$", (7,)), (r"player_page_message_new$", (1,)), (r"entry_find_by_number$", (0, 1)),
    (r"saved_film_find$", (2,)), (r"controller_update_files_of_player$", (7,)), (r"wide_text_print_1024$", (6,)),
)]
# Functions of objects in the menus: the text or value of a list's line, adding a line, the text for a name
VIRTUAL = re.compile(r"\+ (4|44|52|96|100|124|144)\)$")
LITERAL = re.compile(r"\b(0x[0-9A-F]{3,8}|\d{3,6})(u?)\b")
OFFSET = re.compile(r"\+ 0x(FFF[A-F][0-9A-F]{4})u?\b")
VARIABLE = r"(?:\w*[nN]ame\w*|column\w*|\w*[tT]ext(?:Name|Number)?|\w*[tT]itle\w*|setting\w*|question\w*|action|line\w*|choice\w*|which\w*|list\w*|button\w*|" \
           r"part\w*|placeIt|chosen\d*|messageNumber|messageName|textNumber)"
BEFORE = re.compile(r"(?:\b" + VARIABLE + r"\)? (?:==|!=|<=|>=|<|>|=)|\breturn|\?|:|\bcolumns,|\w+At,|\+ (?:4|28|64|72)\) (?:==|!=)|"
                    r"\bconst uint32_t " + VARIABLE + r" =)$")
MENU_CALL = re.compile(r"\b(?:widget_\w+|screen_\w+|menu_\w+|online_task_construct|player_message_show)\b")


def put(path, text):
    """Write a file under another name first: a compiler may have the old one open."""
    with open(path + ".new", "w") as f:
        f.write(text)
    os.replace(path + ".new", path)


def camel(name):
    name = re.sub(r"[^0-9A-Za-z]+", "_", name).strip("_")
    return "k" + "".join(p[:1].upper() + p[1:] for p in name.split("_"))


def load(path):
    names = string_ids.read_names(path)
    table = {}
    for number, (space, begin, end) in SETS.items():
        for i in range(begin, end):
            table[(number << 16) + i - begin] = (space, camel(names[i]))
    small = {i: ("names", camel(names[i])) for i in range(1, 1207)}
    return table, small


def around(text, at):
    """The call around a place: the list of its arguments up to there, and what stands in front of its bracket."""
    depth, i, args, end = 0, at - 1, [], at
    while i >= 0 and at - i < 1500:
        c = text[i]
        if c in ")]}":
            depth += 1
        elif c in "([{":
            if depth == 0:
                args.insert(0, text[i + 1:end].strip())
                m = re.search(r"([\w:]+)\s*$", text[max(0, i - 80):i])
                return (m[1] if m else c), args
            depth -= 1
        elif c == "," and depth == 0:
            args.insert(0, text[i + 1:end].strip())
            end = i
        elif c == ";" and depth == 0:
            break
        i -= 1
    return ";", []


def convert(text, table, small):
    code = re.sub(r'//[^\n]*|"(?:\\.|[^"\\\n])*"', lambda m: " " * len(m[0]), text)
    menus = len(MENU_CALL.findall(code)) >= 6
    changes, count = [], 0
    for m in LITERAL.finditer(code):
        value = int(m[1], 0)
        big = value > 0xFFFF
        known = table.get(value) if big else small.get(value)
        if not known or value & 0xFFFF == 0:
            continue
        before = re.sub(r"\s+", " ", code[max(0, m.start() - 160):m.start()]).strip()
        after = code[m.end():m.end() + 40].lstrip()
        if re.search(r"[-+*&|~%/]$|<<$|>>$", before) or re.match(r"[-+*&|%/]|<<|>>", after):
            continue
        name, args = around(code, m.start())
        sure = False
        if name == "Call" and len(args) > 3:
            function = args[2]
            sure = any(p.match(function) and len(args) - 4 in n for p, n in NAMED)
            if function == "widget_find_child" and args[-1] == "":
                sure = len(args) == 6
            if VIRTUAL.search(function):
                sure = False
        elif name == "CallIndirect" and len(args) > 3:
            sure = menus and len(args) > 4 and bool(VIRTUAL.search(args[2])) and (big or value in (266, 668, 669, 670))
        elif name == "CallMethod" and len(args) > 3:
            sure = menus and len(args) > 4 and bool(re.fullmatch(r"4|44|52|96|100|124|144|224", args[3].strip())) and (big or value in (266, 668, 669, 670))
        elif name != "GuestFrame" and not re.search(r"constexpr [^;]*$", before):
            if name in ("Call", "GuestFrame", "Address"):
                sure = False
            elif BEFORE.search(before):
                sure = menus and (big or value in (266, 668, 669, 670) or bool(re.search(r"\b(?:column|listName|partName)\)? (?:==|!=|<=|>)$|columns,$", before)))
        if sure:
            # A comparison with sign has to stay one
            signed = re.search(r"\bint32_t\([^()]*(?:\([^()]*(?:\([^()]*\)[^()]*)*\)[^()]*)*\) (?:<|>|<=|>=)$", before)
            changes.append((m.start(), m.end(), known, "int32_t(" if signed else "", ")" if signed else ""))
    for m in OFFSET.finditer(code):  # "setting + 0xFFFEFEE3" is "setting - 0x1011D"
        value = (1 << 32) - int(m[1], 16)
        before = re.sub(r"\s+", " ", code[max(0, m.start() - 60):m.start()]).strip()
        if menus and value in table and value & 0xFFFF and re.search(r"= " + VARIABLE + r"$", before):
            changes.append((m.start(), m.end(), table[value], "- ", ""))
    for c in sorted(changes, reverse=True):
        text = text[:c[0]] + c[3] + c[2][0] + "::" + c[2][1] + c[4] + text[c[1]:]
        count += 1
    if not count:
        return text, 0
    lines = text.split("\n")
    spaces = [s for s in ("alerts", "matches", "menu", "names", "questions", "saves") if re.search(r"\b" + s + r"::k", text)]
    alias = [f"namespace {s} = h3::native::{s};  // {ABOUT[s]}" for s in spaces if f"namespace {s} = h3::native::{s};" not in text]
    wanted = [h for h, s in (("types/menu_names.h", set(spaces) - {"names"}), ("types/string_names.h", {"names"} & set(spaces)))
              if s and f'#include "{h}"' not in text]
    last = max(i for i, l in enumerate(lines) if l.startswith("#include"))
    own = [i for i, l in enumerate(lines) if re.match(r'#include "types/', l)]
    for h in wanted:
        lines.insert((own[-1] if own else last) + 1, f'#include "{h}"')
        last += 1
    if alias:
        lines[last + 1:last + 1] = [""] + alias
    return "\n".join(lines), count


def write_headers(texts, table, small):
    """Lists the names that are used, in menu_names.h; adds missing ones to string_names.h."""
    used = {(m[1], m[2]) for t in texts for m in re.finditer(r"\b(names|menu|alerts|questions|matches|saves)::(k\w+)", t)}
    out = ['// The game\'s own names of menus, their parts and texts. Made by tools/re/naming/menu_names.py; only names that the native code uses.',
           "//", "// The game compares numbers in place of texts (\"string ids\"). Here the upper half of a number says which list the name is in.", "",
           "#pragma once", "", "#include <cstdint>", ""]
    for number, (space, _, _) in SETS.items():
        rows = sorted({v: n for v, (s, n) in table.items() if s == space and (s, n) in used}.items())
        if not rows:
            continue
        out += [f"// Set {number}: {ABOUT[space]}", f"namespace h3::native::{space}", "{"]
        seen = {}
        for v, n in rows:
            if n not in seen:
                out.append(f"    inline constexpr uint32_t {n} = 0x{v:X};")
            seen[n] = v
        out += ["}", ""]
    return "\n".join(out), {n for s, n in used if s == "names"}


def main():
    args = sys.argv[1:]
    out = None
    if "--out" in args:
        i = args.index("--out")
        out = args[i + 1]
        del args[i:i + 2]
    if len(args) < 2:
        sys.exit(__doc__)
    if "--header" in args:
        args.remove("--header")
    table, small = load(args[0])
    # Two numbers with the same name: only the first can have it
    for t in (table, small):
        seen = set()
        for v in sorted(t):
            if t[v] in seen or t[v][1] == "k":
                del t[v]
            else:
                seen.add(t[v])
    changed = {}
    for path in args[1:]:
        text = open(path).read()
        new, count = convert(text, table, small)
        if count:
            changed[os.path.abspath(path)] = new
            print(path, count)
        if out:
            open(os.path.join(out, os.path.basename(path)), "w").write(new)
        elif count:
            put(path, new)
    files = glob.glob(ROOT + "/H3Native/**/*.cpp", recursive=True) + glob.glob(ROOT + "/H3Native/**/*.h", recursive=True)
    texts = [changed.get(f) or open(f).read() for f in files if f != HEADER]
    header, plain = write_headers(texts, table, small)
    path = os.path.join(ROOT, "H3Native/types/string_names.h")
    text = open(path).read()
    have = dict(re.findall(r"constexpr uint32_t (k\w+) = (\w+);", text))
    byname = {n: v for v, (_, n) in small.items()}
    for n in sorted(plain - set(have), key=lambda n: byname.get(n, 0)):
        if n not in byname:
            print("no such name:", n)
            continue
        rows = [(int(m[1]), m.end()) for m in re.finditer(r"constexpr uint32_t k\w+ = (\d+);\n", text)]
        at = next((e for v, e in reversed(rows) if v < byname[n]), None)
        line = f"    inline constexpr uint32_t {n} = {byname[n]};\n"
        text = text[:at] + line + text[at:] if at else text.replace("{\n", "{\n" + line, 1)
    where = out or os.path.dirname(HEADER)
    put(os.path.join(where, "menu_names.h"), header)
    put(os.path.join(where, "string_names.h"), text)


if __name__ == "__main__":
    main()
