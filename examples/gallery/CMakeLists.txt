add_executable(circle-gallery gallery.cpp pages.cpp workbench.cpp)
target_link_libraries(circle-gallery PRIVATE circle::core)
if (EMSCRIPTEN)
    # Resolves the function that gallery.cpp exports to the page.
    target_link_options(circle-gallery PRIVATE
        -sEXPORTED_RUNTIME_METHODS=UTF8ToString,stringToNewUTF8)
endif()
