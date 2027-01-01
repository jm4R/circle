# Checks that NOTICES names every COMPONENT compiled into circle-core.
file(READ "${NOTICES}" content)
string(REPLACE "," ";" components "${COMPONENTS}")
foreach(component IN LISTS components)
    string(FIND "${content}" "\n${component}\n====" position)
    if (position EQUAL -1)
        list(APPEND missing "${component}")
    endif()
endforeach()
if (missing)
    message(FATAL_ERROR
        "${NOTICES} has no license of: ${missing}\n"
        "If Skia was installed before its licenses were, run\n"
        "  SKIA_INSTALL_ONLY=1 ./scripts/build_skia.sh\n"
        "and configure Circle again.")
endif()
