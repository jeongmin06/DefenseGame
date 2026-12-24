cmake_minimum_required(VERSION 3.20)
project(DefenseGameActorCpp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(defense_actor src/actor_runtime.cpp)
target_include_directories(defense_actor PUBLIC include)
target_compile_options(defense_actor PRIVATE -Wall -Wextra -Wpedantic)

enable_testing()
add_executable(actor_runtime_tests tests/actor_runtime_tests.cpp)
target_link_libraries(actor_runtime_tests PRIVATE defense_actor)
target_compile_options(actor_runtime_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME actor_runtime_tests COMMAND actor_runtime_tests)
