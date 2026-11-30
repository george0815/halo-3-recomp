#!/usr/bin/env bash
# Updates the site's port progress page (docs/progress.md on main, GitHub
# Pages builds from main's docs/): regenerates docs/_data/progress.json
# here and commits only that file to main, through a temporary worktree, so
# the current branch and its uncommitted work stay as they are.
#
# Usage: tools/re/publish_progress.sh [--no-replay] [--no-push] [--page]
#   --no-replay  use the existing replay outputs instead of replaying again
#                (private/calls/replay_all.txt, private/calls_wide_done/replay.txt)
#   --no-push    commit on main but don't push
#   --page       also copy docs/progress.md (the page itself) to main
#
# Needs a build with the replacements (build/dev, as replay_calls.sh uses)
# unless --no-replay. Without the recordings (private/calls*), the verified
# counts are left out.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"
REPLAY=1 PUSH=1 PAGE=0
for arg in "$@"; do
    case "$arg" in
        --no-replay) REPLAY=0 ;;
        --no-push) PUSH=0 ;;
        --page) PAGE=1 ;;
        *) sed -n '2,17p' "$0" | sed 's/^# \{0,1\}//'; exit 1 ;;
    esac
done

outputs=()
for pair in "private/calls:private/calls/replay_all.txt" "private/calls_wide_done:private/calls_wide_done/replay.txt"; do
    dir=${pair%%:*} out=${pair#*:}
    [[ -d "$dir" ]] || continue
    if [[ $REPLAY == 1 ]]; then
        echo "replaying $dir"
        tools/films/replay_calls.sh "$dir" > "$out" 2>&1 || {
            echo "replay of $dir failed (see $out): not publishing"; exit 1; }
    fi
    [[ -f "$out" ]] && outputs+=("$out")
done

args=(--json docs/_data/progress.json)
[[ ${#outputs[@]} -gt 0 ]] && args+=(--verified "${outputs[@]}")
python3 -I tools/re/progress.py "${args[@]}"

WORKTREE="$(mktemp -d)/main"
cleanup() { git worktree remove --force "$WORKTREE" 2>/dev/null || true; }
trap cleanup EXIT
git fetch -q origin main
git worktree add -q "$WORKTREE" main
git -C "$WORKTREE" merge -q --ff-only origin/main
mkdir -p "$WORKTREE/docs/_data"
cp docs/_data/progress.json "$WORKTREE/docs/_data/progress.json"
files=(docs/_data/progress.json)
if [[ $PAGE == 1 ]]; then
    cp docs/progress.md "$WORKTREE/docs/progress.md"
    files+=(docs/progress.md)
fi
git -C "$WORKTREE" add "${files[@]}"
if git -C "$WORKTREE" diff --cached --quiet; then
    echo "main already has these numbers: nothing to publish"
    exit 0
fi
summary=$(python3 -I -c "import json; t=json.load(open('docs/_data/progress.json'))['total']; print(f\"{t['replaced']} rewritten, {t['verified'] if t['verified'] is not None else '-'} verified\")")
git -C "$WORKTREE" commit -q -m "Update port progress ($summary)"
git -C "$WORKTREE" log -1 --format='committed on main: %h %s'
if [[ $PUSH == 1 ]]; then
    git -C "$WORKTREE" push -q origin main
    echo "pushed: the site rebuilds in about a minute"
fi
