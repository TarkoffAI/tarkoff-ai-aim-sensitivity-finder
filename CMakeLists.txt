cmake_minimum_required(VERSION 3.16)
project(TarkovAimLab VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(TAL_BUILD_APP "Build the desktop application" ON)
option(TAL_BUILD_TESTS "Build the automated tests" ON)

set(TP ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
if(WIN32)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
endif()

# ---------------------------------------------------------------- core (no graphics)
add_library(talcore STATIC
  src/core/optimizer.cpp src/core/metrics.cpp src/core/scoring.cpp src/core/scenario.cpp
  src/core/profile.cpp src/core/calibration.cpp src/core/training.cpp src/core/dpi.cpp src/core/coach.cpp src/core/soundcue.cpp)
target_include_directories(talcore PUBLIC src ${TP}/json/single_include)
if(MSVC)
  target_compile_options(talcore PRIVATE /W4 /permissive- /utf-8)
else()
  target_compile_options(talcore PRIVATE -Wall -Wextra)
endif()

# ---------------------------------------------------------------- tests
if(TAL_BUILD_TESTS)
  add_executable(tal_tests tests/test_main.cpp tests/test_core.cpp tests/test_optimizer.cpp src/app/mousedetect.cpp)
  target_link_libraries(tal_tests PRIVATE talcore)
  enable_testing()
  add_test(NAME tal_tests COMMAND tal_tests)
endif()

# ---------------------------------------------------------------- app
if(TAL_BUILD_APP)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
  add_subdirectory(${TP}/glfw ${CMAKE_BINARY_DIR}/glfw EXCLUDE_FROM_ALL)

  add_library(imgui STATIC
    ${TP}/imgui/imgui.cpp ${TP}/imgui/imgui_draw.cpp ${TP}/imgui/imgui_tables.cpp
    ${TP}/imgui/imgui_widgets.cpp ${TP}/imgui/imgui_demo.cpp
    ${TP}/imgui/backends/imgui_impl_glfw.cpp ${TP}/imgui/backends/imgui_impl_opengl3.cpp
    ${TP}/implot/implot.cpp ${TP}/implot/implot_items.cpp)
  target_include_directories(imgui PUBLIC ${TP}/imgui ${TP}/imgui/backends ${TP}/implot)
  target_link_libraries(imgui PUBLIC glfw)

  set(APP_SRC src/app/main.cpp src/app/app.cpp src/app/play_view.cpp src/app/pages.cpp
              src/app/results.cpp src/app/render.cpp src/app/gl.cpp src/app/ui.cpp src/app/audio.cpp src/app/mousedetect.cpp src/app/thumbs.cpp)
  if(WIN32)
    list(APPEND APP_SRC packaging/app.rc)
    add_executable(TarkovAimLab WIN32 ${APP_SRC})
    set_target_properties(TarkovAimLab PROPERTIES OUTPUT_NAME "TarkoffAimSensFinder")
    target_link_libraries(TarkovAimLab PRIVATE talcore imgui glfw opengl32 winmm shell32)
    if(MINGW)
      target_link_options(TarkovAimLab PRIVATE -static -static-libgcc -static-libstdc++ -mwindows)
    endif()
  else()
    add_executable(TarkovAimLab ${APP_SRC})
    find_package(OpenGL REQUIRED)
    target_link_libraries(TarkovAimLab PRIVATE talcore imgui glfw OpenGL::GL)
  endif()
  target_compile_definitions(TarkovAimLab PRIVATE GLFW_INCLUDE_NONE)
  if(NOT MSVC)
    target_compile_options(TarkovAimLab PRIVATE -Wall)
  endif()
endif()
