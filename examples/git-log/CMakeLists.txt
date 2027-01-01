add_executable(circle-git-log git_log.cpp git_history.cpp)
target_link_libraries(circle-git-log PRIVATE circle::core)
