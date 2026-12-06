cmake_minimum_required(VERSION 3.20)
project(FractalFlight2026 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm GIT_TAG 1.0.1 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(glm)

# Platform-independent core: geometry, flight, collisions. No OpenGL inside.
add_library(ff_core STATIC
  src/core/flight_path.cpp
  src/core/meshes.cpp
  src/core/game.cpp)
target_include_directories(ff_core PUBLIC src)
target_link_libraries(ff_core PUBLIC glm::glm)
if(MSVC)
  target_compile_options(ff_core PRIVATE /W4)
else()
  target_compile_options(ff_core PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_executable(ff_core_test tests/core_test.cpp)
target_link_libraries(ff_core_test PRIVATE ff_core)
add_test(NAME core COMMAND ff_core_test)

# The playable build is the WebGL2 page: run ./build_web.sh
