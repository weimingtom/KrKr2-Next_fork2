include(FindPackageHandleStandardArgs)

find_path(FFMPEG_INCLUDE_DIR
    NAMES libavutil/avutil.h
)

set(_FFMPEG_COMPONENTS ${FFMPEG_FIND_COMPONENTS})
if(NOT _FFMPEG_COMPONENTS)
    set(_FFMPEG_COMPONENTS avutil avcodec avformat avfilter swscale swresample)
endif()

set(FFMPEG_LIBRARIES)
set(_FFMPEG_MISSING)
foreach(_component IN LISTS _FFMPEG_COMPONENTS)
    string(TOUPPER "${_component}" _component_upper)
    find_library(FFMPEG_${_component_upper}_LIBRARY
        NAMES "${_component}"
    )
    if(FFMPEG_${_component_upper}_LIBRARY)
        list(APPEND FFMPEG_LIBRARIES
            "${FFMPEG_${_component_upper}_LIBRARY}")
    else()
        list(APPEND _FFMPEG_MISSING "${_component}")
    endif()
endforeach()

set(FFMPEG_INCLUDE_DIRS "${FFMPEG_INCLUDE_DIR}")
if(FFMPEG_LIBRARIES)
    list(GET FFMPEG_LIBRARIES 0 _ffmpeg_first_library)
    get_filename_component(FFMPEG_LIBRARY_DIRS
        "${_ffmpeg_first_library}" DIRECTORY)
endif()

find_package_handle_standard_args(FFMPEG
    REQUIRED_VARS FFMPEG_INCLUDE_DIR FFMPEG_LIBRARIES
    FAIL_MESSAGE "Could not find FFmpeg components: ${_FFMPEG_MISSING}"
)

mark_as_advanced(FFMPEG_INCLUDE_DIR)
