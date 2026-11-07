#!/usr/bin/env bash
# Release guards for a video-required AppImage, sourced by build-appimage.sh
# (and tested by tests/packaging/linux_video_package_policy_tests.sh).
#
# ketupaview_check_video_package_policy <pinned 0|1> <skip-self-check 0|1> <notices-dir or "">
#
# A pinned video package always runs the packaged self-checks and ships the
# input's notices (a non-empty directory). Unpinned local test packages may
# skip the self-check and omit the notices, which is recorded as a blocker.
# Notices being present do not by themselves establish license compliance.
ketupaview_check_video_package_policy() {
    local pinned=$1 skip_self_check=$2 notices=$3
    if [[ -n "$notices" && ! -d "$notices" ]]; then
        echo "--video-notices is not a directory: $notices" >&2
        return 1
    fi
    (( pinned == 1 )) || return 0
    if (( skip_self_check == 1 )); then
        echo '--skip-video-self-check is only for unpinned local test packages; a pinned video package must pass the packaged self-checks.' >&2
        return 1
    fi
    if [[ -z "$notices" ]]; then
        echo 'A pinned video package needs --video-notices with the license notices of the libmpv/FFmpeg input.' >&2
        return 1
    fi
    if [[ -z "$(find "$notices" -type f -print -quit)" ]]; then
        echo "--video-notices contains no files: $notices" >&2
        return 1
    fi
}
