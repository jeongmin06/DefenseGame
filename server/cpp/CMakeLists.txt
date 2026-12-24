cmake_minimum_required(VERSION 3.20)
project(DefenseGameCppServer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CPP_ACTOR_CORE_SOURCE_DIR)
  add_subdirectory("${CPP_ACTOR_CORE_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/cpp_actor_core")
else()
  include(FetchContent)
  FetchContent_Declare(cpp_actor_core
    GIT_REPOSITORY https://github.com/jeongmin06/CppActorCore.git
    GIT_TAG d97719415d60738241953b32d0f282885ebdc803)
  FetchContent_MakeAvailable(cpp_actor_core)
endif()

add_library(defense_game_cpp_server src/player_actor_registry.cpp)
target_include_directories(defense_game_cpp_server PUBLIC include)
target_link_libraries(defense_game_cpp_server PUBLIC cpp_actor_core::cpp_actor_core)
target_compile_options(defense_game_cpp_server PRIVATE -Wall -Wextra -Wpedantic)

enable_testing()
add_executable(player_actor_registry_tests tests/player_actor_registry_tests.cpp)
target_link_libraries(player_actor_registry_tests PRIVATE defense_game_cpp_server)
target_compile_options(player_actor_registry_tests PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME player_actor_registry_tests COMMAND player_actor_registry_tests)
