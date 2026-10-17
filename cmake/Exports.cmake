# ELF additionally needs a linker filter: compiler-generated STL and nested
# implementation RTTI may retain default visibility despite hidden compilation.
set(circle_symbol_allowlist "${PROJECT_SOURCE_DIR}/cmake/public-symbols.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${circle_symbol_allowlist}")
file(STRINGS "${circle_symbol_allowlist}" circle_abi_entries)
set(circle_symbol_map "${CMAKE_CURRENT_BINARY_DIR}/public-symbols.map")
file(WRITE "${circle_symbol_map}" "{\n  global:\n    extern \"C++\" {\n")
foreach(entry IN LISTS circle_abi_entries)
    if (entry MATCHES "^type (.+)$")
        set(owner "${CMAKE_MATCH_1}")
        string(REGEX REPLACE "[<>]" "?" owner_pattern "${owner}")
        file(APPEND "${circle_symbol_map}" "      ${owner_pattern}::*;\n")
        foreach(prefix IN ITEMS "non-virtual thunk to " "virtual thunk to ")
            string(REPLACE " " "?" prefix_pattern "${prefix}")
            file(APPEND "${circle_symbol_map}" "      ${prefix_pattern}${owner_pattern}::*;\n")
        endforeach()
        foreach(prefix IN ITEMS "typeinfo for " "typeinfo name for " "vtable for " "VTT for ")
            file(APPEND "${circle_symbol_map}" "      \"${prefix}${owner}\";\n")
        endforeach()
    elseif (entry MATCHES "^function (.+)$")
        string(REPLACE "=" "?" function_pattern "${CMAKE_MATCH_1}")
        file(APPEND "${circle_symbol_map}" "      ${function_pattern}*;\n")
    elseif (NOT entry MATCHES "^#" AND NOT entry STREQUAL "")
        message(FATAL_ERROR "Invalid ABI allowlist entry: ${entry}")
    endif()
endforeach()
file(APPEND "${circle_symbol_map}" "    };\n  local: *;\n};\n")
target_link_options(circle-core PRIVATE "LINKER:--version-script=${circle_symbol_map}")
set_property(TARGET circle-core APPEND PROPERTY LINK_DEPENDS
    "${circle_symbol_map}" "${circle_symbol_allowlist}"
    "${PROJECT_SOURCE_DIR}/scripts/audit_symbols.py"
)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_custom_command(TARGET circle-core POST_BUILD
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/audit_symbols.py"
        "$<TARGET_FILE:circle-core>" --nm "${CMAKE_NM}"
    VERBATIM
)
