#!/usr/bin/env bash
# Starts scripts/new-version-tag.py with a suitable Python 3 and passes all
# arguments through, for example:
#
#   bash scripts/new-version-tag.sh            # suggest the next patch version
#   bash scripts/new-version-tag.sh --minor
#   bash scripts/new-version-tag.sh --dry-run
#
# Works from any directory (including Git Bash on Windows). Set PYTHON to use a
# specific interpreter.
set -euo pipefail

script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
python_script="${script_dir}/new-version-tag.py"
[[ -f "$python_script" ]] || { echo "error: $python_script not found" >&2; exit 1; }

# The script needs Python 3.9 or newer.
python_ok() {
    "$1" -c 'import sys; sys.exit(0 if sys.version_info >= (3, 9) else 1)' >/dev/null 2>&1
}

candidates=()
[[ -n "${PYTHON:-}" ]] && candidates+=("$PYTHON")
candidates+=(python3 python py)
python=''
for candidate in "${candidates[@]}"; do
    if command -v "$candidate" >/dev/null 2>&1 && python_ok "$candidate"; then
        python=$candidate
        break
    fi
done
if [[ -z "$python" ]]; then
    echo 'error: Python 3.9 or newer was not found (tried: '"${candidates[*]}"'); set PYTHON' >&2
    exit 1
fi

# Run inside the repository so the script's git commands find it.
cd "$script_dir"
exec "$python" "$python_script" "$@"
