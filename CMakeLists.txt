cmake_minimum_required(VERSION 3.21)
project(archstruct VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Our own code is built with all warnings; other people's with none.
if(MSVC)
  set(OUR_WARNINGS /W4 /permissive-)
  add_compile_options(/utf-8)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
  set(NO_WARNINGS /W0)
else()
  set(OUR_WARNINGS -Wall -Wextra -Wpedantic -Wshadow)
  set(NO_WARNINGS -w)
endif()

include(FetchContent)

# Clipper2: union, difference and intersection of plan regions.
FetchContent_Declare(clipper2 GIT_REPOSITORY https://github.com/AngusJohnson/Clipper2.git GIT_TAG Clipper2_2.0.1 GIT_SHALLOW TRUE SOURCE_SUBDIR none)
FetchContent_MakeAvailable(clipper2)
set(CLIPPER ${clipper2_SOURCE_DIR}/CPP/Clipper2Lib)
add_library(clipper STATIC ${CLIPPER}/src/clipper.engine.cpp ${CLIPPER}/src/clipper.offset.cpp ${CLIPPER}/src/clipper.rectclip.cpp ${CLIPPER}/src/clipper.triangulation.cpp)
target_include_directories(clipper SYSTEM PUBLIC ${CLIPPER}/include)
target_compile_options(clipper PRIVATE ${NO_WARNINGS})

# The building itself: no window, no drawing library. Tests and (later) Python use it directly.
add_library(core STATIC
  src/core/drawing.cpp src/core/geometry.cpp src/core/history.cpp src/core/ifc_read.cpp src/core/ifc_write.cpp src/core/model.cpp src/core/solids.cpp
  src/core/starter_model.cpp src/core/step_file.cpp src/core/view_range.cpp src/core/wall_joins.cpp)
target_include_directories(core PUBLIC src)
target_link_libraries(core PUBLIC clipper)
target_compile_options(core PRIVATE ${OUR_WARNINGS})

enable_testing()
add_executable(archstruct-tests tests/main.cpp)
target_link_libraries(archstruct-tests PRIVATE core)
target_compile_options(archstruct-tests PRIVATE ${OUR_WARNINGS})
add_test(NAME core COMMAND archstruct-tests)

option(APP "Build the window" ON)
if(APP)
  include(cmake/app.cmake)
endif()
