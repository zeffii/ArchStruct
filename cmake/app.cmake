# The window: SDL3 and Dear ImGui (docking branch) with FreeType text, all fetched at configure time and built static.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
foreach(off TESTS INSTALL AUDIO CAMERA JOYSTICK HAPTIC HIDAPI SENSOR POWER)
  set(SDL_${off} OFF CACHE BOOL "" FORCE)
endforeach()
if(UNIX AND NOT APPLE)
  # Without the X11 development packages (a CI machine) SDL is built with its dummy video driver, which is enough to compile.
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(X11_PARTS QUIET xcursor xext xi xrandr xfixes xscrnsaver xkbcommon)
  endif()
  if(NOT X11_PARTS_FOUND)
    message(STATUS "X11 development files not found: the app is built without a real window")
    foreach(off X11 WAYLAND KMSDRM)
      set(SDL_${off} OFF CACHE BOOL "" FORCE)
    endforeach()
    set(SDL_UNIX_CONSOLE_BUILD ON CACHE BOOL "" FORCE)
  endif()
endif()
FetchContent_Declare(sdl3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git GIT_TAG release-3.4.22 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(sdl3)

find_package(Freetype QUIET)
if(FREETYPE_FOUND)
  set(FREETYPE_LIB Freetype::Freetype)
else()   # none installed (a plain Windows setup): build it here, with none of its optional libraries
  foreach(off ZLIB BZIP2 PNG HARFBUZZ BROTLI)
    set(FT_DISABLE_${off} ON CACHE BOOL "" FORCE)
  endforeach()
  FetchContent_Declare(freetype GIT_REPOSITORY https://github.com/freetype/freetype.git GIT_TAG VER-2-13-3 GIT_SHALLOW TRUE)
  set(CMAKE_WARN_DEPRECATED OFF CACHE BOOL "" FORCE)   # its own cmake_minimum_required is old: not ours to fix
  FetchContent_MakeAvailable(freetype)
  set(CMAKE_WARN_DEPRECATED ON CACHE BOOL "" FORCE)
  target_compile_options(freetype PRIVATE ${NO_WARNINGS})
  set(FREETYPE_LIB freetype)
endif()

FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.93.1-docking GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(imgui)
add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/misc/freetype/imgui_freetype.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlgpu3.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_compile_definitions(imgui PUBLIC IMGUI_ENABLE_FREETYPE IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
target_link_libraries(imgui PUBLIC SDL3::SDL3 ${FREETYPE_LIB})
target_compile_options(imgui PRIVATE ${NO_WARNINGS})

add_custom_target(build_info
  COMMAND ${CMAKE_COMMAND} -DSOURCE=${CMAKE_SOURCE_DIR} -DOUT=${CMAKE_BINARY_DIR}/generated/build_info.h -P ${CMAKE_SOURCE_DIR}/cmake/build_info.cmake
  BYPRODUCTS ${CMAKE_BINARY_DIR}/generated/build_info.h
  COMMENT "Build date and commit")

add_executable(archstruct
  src/app/main.cpp src/app/app.cpp src/app/buildup_editor.cpp src/app/canvas.cpp src/app/depth_strip.cpp src/app/files.cpp src/app/menu_and_toolbar.cpp
  src/app/plan_panel.cpp src/app/project_tree.cpp src/app/properties.cpp src/app/section_panel.cpp src/app/theme.cpp src/app/view3d.cpp
  src/app/wall_tool.cpp)
add_dependencies(archstruct build_info)
target_include_directories(archstruct PRIVATE ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(archstruct PRIVATE core imgui)
target_compile_options(archstruct PRIVATE ${OUR_WARNINGS})
if(WIN32)
  set_target_properties(archstruct PROPERTIES WIN32_EXECUTABLE ON)   # no console window; SDL supplies WinMain
endif()
