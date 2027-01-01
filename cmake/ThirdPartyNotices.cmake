# Collects the licenses of everything compiled into circle-core in one file,
# which applications distributed with Circle have to include.

function(_circle_append_notice output title)
    string(REPEAT "=" 78 rule)
    file(APPEND "${output}" "\n${rule}\n${title}\n${rule}\n\n")
    foreach(license IN LISTS ARGN)
        file(READ "${license}" content)
        string(REPLACE "\r\n" "\n" content "${content}")
        file(APPEND "${output}" "${content}\n")
    endforeach()
endfunction()

function(circle_write_third_party_notices output)
    file(WRITE "${output}"
        "Circle contains the software listed below. Include this file with every\n"
        "application that you distribute with Circle.\n")

    _circle_append_notice("${output}" "reactive-cpp"
        "${reactive-cpp_SOURCE_DIR}/LICENSE.txt")
    if (NOT CIRCLE_BUNDLED_FONTS STREQUAL "none")
        _circle_append_notice("${output}" "Roboto fonts"
            "${circle_SOURCE_DIR}/src/private/standard_fonts/LICENSE.txt")
    endif()
    if (NOT EMSCRIPTEN)
        _circle_append_notice("${output}" "SDL"
            "${SDL3_SOURCE_DIR}/LICENSE.txt")
        _circle_append_notice("${output}" "HIDAPI (part of SDL)"
            "${SDL3_SOURCE_DIR}/src/hidapi/LICENSE-bsd.txt")
        _circle_append_notice("${output}" "yuv2rgb (part of SDL)"
            "${SDL3_SOURCE_DIR}/src/video/yuv2rgb/LICENSE")
    endif()

    get_filename_component(skia_licenses "${skia_DIR}/../../../share/licenses"
        ABSOLUTE)
    file(GLOB skia_components LIST_DIRECTORIES true "${skia_licenses}/*")
    if (NOT skia_components)
        message(WARNING
            "The Skia package in ${skia_DIR} has no licenses, so "
            "THIRD-PARTY-NOTICES.txt is incomplete. Do not distribute this "
            "build. Reinstall Skia without building it again:\n"
            "  SKIA_INSTALL_ONLY=1 ./scripts/build_skia.sh")
    endif()
    foreach(component IN LISTS skia_components)
        get_filename_component(name "${component}" NAME)
        # CREDIT, where the license asks for one, sorts before the license.
        file(GLOB licenses "${component}/*")
        if (name STREQUAL "skia")
            set(title "Skia")
        else()
            set(title "${name} (part of Skia)")
        endif()
        _circle_append_notice("${output}" "${title}" ${licenses})
    endforeach()
endfunction()
