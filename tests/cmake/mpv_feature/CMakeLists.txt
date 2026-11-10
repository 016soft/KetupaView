# Minimal project around cmake/KetupaViewMpv.cmake, configured by
# tests/cmake/mpv_feature_tests.cmake with different option and input sets.
cmake_minimum_required(VERSION 3.30)
project(ketupaview_mpv_feature LANGUAGES NONE)

option(KETUPAVIEW_ENABLE_MPV "" ON)
option(KETUPAVIEW_REQUIRE_MPV "" OFF)
include("${CMAKE_CURRENT_SOURCE_DIR}/../../../cmake/KetupaViewMpv.cmake")
ketupaview_resolve_mpv_feature(KETUPAVIEW_ENABLE_MPV KETUPAVIEW_REQUIRE_MPV)
ketupaview_write_video_build_info("${CMAKE_CURRENT_BINARY_DIR}/ketupaview-video-build.txt"
    "${KETUPAVIEW_ENABLE_MPV}" "${KETUPAVIEW_REQUIRE_MPV}" "${KETUPAVIEW_MPV_FOUND}")
