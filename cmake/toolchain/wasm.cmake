# Uses the active emsdk ($EMSDK) or, by default, the one scripts/build_skia.sh
# installs for Skia; Circle and Skia must be built with the same Emscripten.
if (DEFINED ENV{EMSDK})
    set(circle_emsdk_dir "$ENV{EMSDK}")
else()
    set(circle_emsdk_dir
        "${CMAKE_CURRENT_LIST_DIR}/../../third_party/skia/source/third_party/externals/emsdk")
endif()

include("${circle_emsdk_dir}/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake")
