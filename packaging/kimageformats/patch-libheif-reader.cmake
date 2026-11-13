# KImageFormats 6.31 declares libheif >= 1.17 but assigns the four
# heif_reader callbacks that libheif added in 1.19 (reader API version 2), so
# its HEIF plugin does not compile with a distribution libheif such as Ubuntu
# 24.04's 1.17.6. The plugin sets reader_api_version = 1 and only clears those
# members; guard the assignments by libheif version. With libheif >= 1.19 the
# compiled plugin is unchanged.
if(NOT DEFINED KIF_SOURCE)
    message(FATAL_ERROR "KIF_SOURCE is required to apply the libheif reader fix")
endif()

set(source_file "${KIF_SOURCE}/src/imageformats/heif.cpp")
file(READ "${source_file}" contents)

set(marker "KetupaView: heif_reader version 2 members need libheif 1.19")
string(FIND "${contents}" "${marker}" marker_position)
if(NOT marker_position EQUAL -1)
    return()
endif()

set(first_member "    reader.request_range = nullptr;\n")
set(last_member "    reader.release_error_msg = nullptr;")
string(FIND "${contents}" "${first_member}" first_position)
string(FIND "${contents}" "${last_member}" last_position)
if(first_position EQUAL -1 AND last_position EQUAL -1)
    # A KImageFormats release without these assignments needs no fix.
    message(STATUS "KImageFormats heif.cpp has no heif_reader version 2 assignments; not patched")
    return()
endif()
if(first_position EQUAL -1 OR last_position EQUAL -1 OR NOT first_position LESS last_position)
    message(FATAL_ERROR "KImageFormats' heif_reader setup changed; review the pinned-source patch")
endif()

# Close the guard at the end of the last member's line (it carries a comment).
string(SUBSTRING "${contents}" ${last_position} -1 tail)
string(FIND "${tail}" "\n" line_end)
if(line_end EQUAL -1)
    message(FATAL_ERROR "KImageFormats' heif_reader setup changed; review the pinned-source patch")
endif()
math(EXPR guard_end "${last_position} + ${line_end} + 1")
string(SUBSTRING "${contents}" 0 ${first_position} before)
math(EXPR guarded_length "${guard_end} - ${first_position}")
string(SUBSTRING "${contents}" ${first_position} ${guarded_length} guarded)
string(SUBSTRING "${contents}" ${guard_end} -1 after)
file(WRITE "${source_file}"
    "${before}    // ${marker}.\n#if LIBHEIF_HAVE_VERSION(1, 19, 0)\n${guarded}#endif\n${after}")
message(STATUS "Guarded KImageFormats' heif_reader version 2 members for libheif < 1.19")
