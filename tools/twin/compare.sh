#!/usr/bin/env bash
# Compares natives (our versions of the game's functions, H3Native/) with their originals, without the game: both get the same made-up input,
# and have to do the same. README.md explains how it works, and how to read what it prints.
#
# Usage: tools/twin/compare.sh [options] WORD ..
#        tools/twin/compare.sh -v [--loads] ADDRESS SEED
#   WORD       what to test: a native's name or address, a source file (ai/ai_targets.cpp), a text file (.txt) with such words, or all
#   -n N       random inputs for each native (100)
#   -t N       seconds to search for inputs that reach the rest of a function (2)
#   --tame     only inputs as the game could have them: no wild addresses
#   --wide     functions that are called may write anywhere behind an address that they get, not only where they are known to
#   --fill     filling memory fills in a wrong number: shows natives that set something once more, or don't
#   --long     lets functions run 16 times as long
#   -v         shows both runs of one input: every call with its arguments, and the ways that the original goes
#   --loads    with -v, also every number that the original loads
#   -j N       so many compilers and tests at the same time (a quarter of the processors); a compiler can need 1 GB
#
# Before the first test it has to compile all of the game's functions, which takes about half an hour. After that only the source files with the
# natives that you want to test, and what has changed.
#
# Everything that it makes goes to build/twin (TWIN_BUILD: another folder).
# Exits with 1 if a native differs.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD="${TWIN_BUILD:-$ROOT/build/twin}"
JOBS=$(( $(nproc) / 4 > 0 ? $(nproc) / 4 : 1 ))

usage() {
    # The comment above, without the first line and the "#" of each line
    sed -n '2,/^set /p' "$0" | sed '$d; s/^# \{0,1\}//'
    exit 2
}

# Sort the words into options for the test program and what to test
options=()
words=()
input=""
while [[ $# -gt 0 ]]; do
    case "$1" in
        -n|-t) [[ $# -ge 2 ]] || usage; options+=("$1" "$2"); shift 2 ;;
        -j) [[ $# -ge 2 ]] || usage; JOBS="$2"; shift 2 ;;
        -v) [[ $# -ge 3 ]] || usage
            options+=("$1"); shift
            [[ "$1" == --loads ]] && { options+=("$1"); shift; }
            [[ $# -ge 2 ]] || usage
            words=("$1"); input="$2"; shift 2 ;;
        --tame|--wide|--fill|--long|--loads) options+=("$1"); shift ;;
        -*) usage ;;
        # The program runs in another folder, so it needs the whole path of a list
        *.txt) [[ -f "$1" ]] || { echo "$1 isn't there"; exit 2; }; words+=("$(realpath "$1")"); shift ;;
        *) words+=("$1"); shift ;;
    esac
done
[[ ${#words[@]} -gt 0 ]] || usage

mkdir -p "$BUILD"
# Two builds at the same time would disturb each other: the second one waits
exec 9> "$BUILD/lock"
flock 9
python3 "$ROOT/tools/twin/prepare.py" "$BUILD" "${words[@]}" || exit 2
make -C "$BUILD" --no-print-directory -s -j "$JOBS" twin || { echo "the test program couldn't be built"; exit 2; }
# This run keeps the program as it is now, even if another one builds a new one meanwhile (make writes a new file, and this one is open)
exec 8< "$BUILD/twin"
flock -u 9

cd "$BUILD" && exec "/proc/self/fd/8" "${options[@]}" -j "$JOBS" "${words[@]}" ${input:+"$input"}
