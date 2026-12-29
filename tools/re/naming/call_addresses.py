#!/usr/bin/env python3
# The opposite of call_names.py, for scripts that compare our functions with the original code: gives the text of a native file in which the
# calls name the game's functions by address again ("Call(ctx, base, sub_8209B308, direction)"). The file itself isn't changed.
#   from call_addresses import with_addresses;  text = with_addresses(open(path).read())
# Lines stay where they are, so line numbers are still right.
import re
def with_addresses(text):
    names = {m[2]: m[1] for m in re.finditer(r'^\s*H3_GAME_FUNCTION\((\w{8}),\s*(\w+)\);', text, re.M)}
    if not names: return text
    return re.sub(r'(\bCall\(\s*(?:ctx\s*,\s*base\s*,\s*)?)(\w+)', lambda m: m[1] + ('sub_' + names[m[2]] if m[2] in names else m[2]), text)
if __name__ == '__main__':
    import sys
    for p in sys.argv[1:]: print(with_addresses(open(p).read()), end='')
