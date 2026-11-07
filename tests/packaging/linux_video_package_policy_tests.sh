#!/usr/bin/env bash
# Tests for packaging/linux/video-package-policy.sh: pinned video AppImages
# must run the packaged self-checks and must ship non-empty notices; unpinned
# local test packages may skip both.
# Usage: linux_video_package_policy_tests.sh <source-dir> <work-parent>
set -euo pipefail
(( $# == 2 )) || { echo 'wrong arguments' >&2; exit 2; }
source "$1/packaging/linux/video-package-policy.sh"
parent=$2
mkdir -p "$parent"
work=$(mktemp -d "$parent/video-policy.XXXXXX")
# Only ever the directory mktemp just created.
cleanup() { [[ -n "$work" && "$work" == "$parent/video-policy."* && -d "$work" ]] && rm -rf -- "$work"; }
trap cleanup EXIT
mkdir "$work/notices" "$work/empty" "$work/notices/FFmpeg"
printf 'LGPL notice\n' > "$work/notices/FFmpeg/COPYING.LGPLv2.1"

failures=0
expect() {
    local description=$1 expected=$2 status=0
    shift 2
    "$@" 2>"$work/error.log" || status=$?
    if (( (status == 0) == (expected == 0) )); then
        echo "PASS: $description"
    else
        echo "FAIL: $description (exit $status)"; sed 's/^/    /' "$work/error.log"
        failures=$((failures + 1))
    fi
}
policy() { ketupaview_check_video_package_policy "$@"; }
expect 'a pinned package with notices and the self-check passes' 0 policy 1 0 "$work/notices"
expect 'a pinned package cannot skip the self-check' 1 policy 1 1 "$work/notices"
expect 'a pinned package needs notices' 1 policy 1 0 ''
expect 'a pinned package rejects an empty notices directory' 1 policy 1 0 "$work/empty"
expect 'a missing notices directory is rejected' 1 policy 1 0 "$work/missing"
expect 'an unpinned test package may skip the self-check without notices' 0 policy 0 1 ''
expect 'an unpinned test package may use notices' 0 policy 0 0 "$work/notices"
expect 'an unpinned test package still rejects a missing notices directory' 1 policy 0 0 "$work/missing"
grep -q 'pinned video package must pass' <(policy 1 1 "$work/notices" 2>&1 || true) &&
    echo 'PASS: the skip refusal explains why' ||
    { echo 'FAIL: the skip refusal message is unclear'; failures=$((failures + 1)); }
(( failures == 0 )) || { echo "${failures} policy test(s) failed"; exit 1; }
echo 'All video package policy tests passed'
