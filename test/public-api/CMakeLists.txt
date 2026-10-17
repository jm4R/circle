add_executable(circle-public-api-test public_api_test.cpp)
target_link_libraries(circle-public-api-test PRIVATE circle::core)
add_test(NAME circle-public-api COMMAND circle-public-api-test)
set_tests_properties(circle-public-api PROPERTIES
    ENVIRONMENT "CIRCLE_RENDERER=raster;SDL_VIDEO_DRIVER=dummy;SDL_VIDEODRIVER=dummy"
    LABELS abi
)
