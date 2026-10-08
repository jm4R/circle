add_executable(circle-wasm-smoke-test wasm_smoke_test.cpp)
target_link_libraries(circle-wasm-smoke-test PRIVATE
    circle::core
    circle-backend-headers
)
# --emrun reports stdout and the exit code back to emrun.
target_link_options(circle-wasm-smoke-test PRIVATE "--emrun")
set_target_properties(circle-wasm-smoke-test PROPERTIES SUFFIX ".html")

if (CIRCLE_WASM_TEST_BROWSER AND
    NOT EXISTS "${CIRCLE_WASM_TEST_BROWSER}")
    unset(CIRCLE_WASM_TEST_BROWSER CACHE)
endif()

find_program(CIRCLE_WASM_TEST_BROWSER
    NAMES chromium chromium-browser google-chrome-stable google-chrome
    DOC "Chromium-based browser that runs the wasm smoke test headless"
)
if (NOT CIRCLE_WASM_TEST_BROWSER)
    message(STATUS "No Chromium-based browser found; wasm smoke test not registered")
    return()
endif()

# A private profile keeps Chromium from handing the page over to an already
# running browser session, which emrun could then neither observe nor close.
# SwiftShader makes WebGL deterministic and lets the test check that software
# rendering is not reported as hardware accelerated.
foreach(renderer IN ITEMS opengl raster)
    set(profile "${CMAKE_CURRENT_BINARY_DIR}/browser-profile-${renderer}")
    add_test(NAME circle-wasm-smoke-${renderer}
        COMMAND "${EMSCRIPTEN_ROOT_PATH}/emrun"
            --browser "${CIRCLE_WASM_TEST_BROWSER}"
            "--browser-args=--headless=new --user-data-dir=${profile} --use-angle=swiftshader --enable-unsafe-swiftshader"
            --kill-exit
            --timeout 60
            --timeout-returncode 1
            "$<TARGET_FILE:circle-wasm-smoke-test>"
            ${renderer}
    )
    # emrun returns the page's exit code; aborts after exit() only show in
    # the output. Every run serves on emrun's default port.
    set_tests_properties(circle-wasm-smoke-${renderer} PROPERTIES
        TIMEOUT 90
        FAIL_REGULAR_EXPRESSION "FAIL:;Aborted\\("
        RESOURCE_LOCK emrun
    )
endforeach()
