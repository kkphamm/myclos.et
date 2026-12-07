cmake_minimum_required(VERSION 3.24)
project(mycloset VERSION 0.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_library(cloth
  src/simulation/avatar.cpp
  src/simulation/uniqlo_import.cpp
  src/simulation/measurements.cpp
  src/simulation/pattern.cpp
  src/simulation/limb_patterns.cpp
  src/simulation/cloth.cpp
  src/simulation/contact.cpp
  src/simulation/outfit_contact.cpp
)
target_include_directories(cloth PUBLIC src src/simulation)
find_package(Threads REQUIRED)
target_link_libraries(cloth PUBLIC Threads::Threads)
set(MYCLOSET_MESH_DETAIL 2 CACHE STRING "Cloth mesh detail: 1 (about 1.5k vertices) or 2 (about 6k)")
target_compile_definitions(cloth PUBLIC MYCLOSET_MESH_DETAIL=${MYCLOSET_MESH_DETAIL})

add_executable(mycloset_bench tools/bench.cpp)
target_link_libraries(mycloset_bench PRIVATE cloth)
target_compile_definitions(mycloset_bench PRIVATE MYCLOSET_BUILD_TYPE="$<CONFIG>")
include(CTest)
if(BUILD_TESTING)
  add_test(NAME garment_size_charts COMMAND mycloset_bench --check-sizes)
  add_test(NAME cloth_and_cache COMMAND mycloset_bench --check)
  add_executable(mycloset_form_check tests/form_measurements.cpp)
  target_link_libraries(mycloset_form_check PRIVATE cloth)
  add_test(NAME visible_body_measurements COMMAND mycloset_form_check)
  add_executable(mycloset_fit_check tests/fit_check.cpp)
  target_link_libraries(mycloset_fit_check PRIVATE cloth)
  add_test(NAME garment_body_surface COMMAND mycloset_fit_check)
  add_test(NAME garment_body_edits COMMAND mycloset_fit_check --edits)
  add_test(NAME garment_walk COMMAND mycloset_fit_check --walk)
  add_test(NAME layered_outfits COMMAND mycloset_fit_check --outfits)
endif()

option(BUILD_VIEWER "Build the OpenGL fitting room" ON)
if(BUILD_VIEWER)
  if(NOT APPLE AND NOT WIN32)
    message(FATAL_ERROR "The desktop viewer currently targets macOS and Windows. Use -DBUILD_VIEWER=OFF for the portable CPU benchmark.")
  endif()
  if(WIN32)
    enable_language(C)
  endif()
  include(FetchContent)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(glfw URL https://codeload.github.com/glfw/glfw/tar.gz/refs/tags/3.4
    URL_HASH SHA256=c038d34200234d071fae9345bc455e4a8f2f544ab60150765d7704e08f3dac01)
  FetchContent_Declare(imgui URL https://codeload.github.com/ocornut/imgui/tar.gz/refs/tags/v1.91.9b
    URL_HASH SHA256=8e1bbc76c71d74fef2fb85db7e7ca8eba13d6a86623c54992b60162db554ffdb)
  FetchContent_Declare(stb
    URL https://codeload.github.com/nothings/stb/tar.gz/f75e8d1cad7d90d72ef7a4661f1b994ef78b4e31
    URL_HASH SHA512=4a733aefb816a366c999663e3d482144616721b26c321ee5dd0dce611a34050b6aef97d46bd2c4f8a9631d83b097491a7ce88607fd9493d880aaa94567a68cce)
  FetchContent_Declare(playwright_core
    URL https://registry.npmjs.org/playwright-core/-/playwright-core-1.66.0-alpha-2026-11-18.tgz
    URL_HASH SHA256=b2225299c14479f069a523adf141ea2bb890dc974c28fbce13d35134d61a86c0)
  FetchContent_MakeAvailable(glfw imgui stb playwright_core)
  add_library(dear_imgui STATIC ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
  target_include_directories(dear_imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
  find_package(OpenGL REQUIRED)
  target_link_libraries(dear_imgui PUBLIC glfw OpenGL::GL)
  add_executable(mycloset MACOSX_BUNDLE
    src/main.cpp
    src/viewer/fitting_room.cpp
    src/viewer/renderer.cpp
    src/viewer/capture.cpp
    src/viewer/uniqlo_listing.cpp
    src/viewer/walk.cpp
    src/ui/ui.cpp
    src/ui/fitting_view.cpp
    src/ui/closet_view.cpp
    src/ui/fit_controls.cpp
    src/ui/home_view.cpp
  )
  set_target_properties(mycloset PROPERTIES MACOSX_BUNDLE_BUNDLE_NAME "myclos.et"
    MACOSX_BUNDLE_GUI_IDENTIFIER "local.mycloset.fittingroom")
  set(uniqlo_helper "${CMAKE_CURRENT_SOURCE_DIR}/tools/uniqlo-browser.cjs")
  add_custom_target(uniqlo_browser_files
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:mycloset>/uniqlo-browser"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${uniqlo_helper}" "$<TARGET_FILE_DIR:mycloset>/uniqlo-browser/uniqlo-browser.cjs"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${playwright_core_SOURCE_DIR}" "$<TARGET_FILE_DIR:mycloset>/uniqlo-browser/playwright-core"
    VERBATIM)
  add_dependencies(mycloset uniqlo_browser_files)
  target_compile_definitions(mycloset PRIVATE GL_SILENCE_DEPRECATION GLFW_INCLUDE_NONE)
  # Embed the prints so both the macOS bundle and the Windows executable work offline.
  foreach(print IN ITEMS uniqlo-488247 berkeley-crew)
    set(print_path "${CMAKE_CURRENT_SOURCE_DIR}/assets/${print}-print.png")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${print_path}")
    file(READ "${print_path}" print_hex HEX)
    string(REGEX REPLACE "(..)" "0x\\1,\n" print_bytes "${print_hex}")
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${print}-print.inc" CONTENT "@print_bytes@\n" @ONLY)
  endforeach()
  # Instrument Sans (SIL Open Font License, assets/InstrumentSans-OFL.txt) is the body font.
  set(body_font "${CMAKE_CURRENT_SOURCE_DIR}/assets/InstrumentSans.ttf")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${body_font}")
  file(READ "${body_font}" body_font_hex HEX)
  string(REGEX REPLACE "(..)" "0x\\1," body_font_bytes "${body_font_hex}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/instrument-sans.inc" CONTENT "@body_font_bytes@\n" @ONLY)
  target_include_directories(mycloset PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  target_include_directories(mycloset SYSTEM PRIVATE ${stb_SOURCE_DIR})
  target_link_libraries(mycloset PRIVATE cloth dear_imgui)
  if(APPLE)
    target_link_libraries(mycloset PRIVATE "-framework CoreGraphics" "-framework ImageIO" "-framework CoreFoundation")
  elseif(WIN32)
    FetchContent_Declare(glew
      URL https://github.com/nigels-com/glew/releases/download/glew-2.3.1/glew-2.3.1.tgz
      URL_HASH SHA512=cb4caecf32ec0f180c2691dc7769ffc99571c64f259a2663a2b80e788f1c2fd5362c59e0caaeefed6fb78a4070366d244666a657358049b09071b59fae2377e0)
    FetchContent_MakeAvailable(glew)
    add_library(mycloset_glew STATIC ${glew_SOURCE_DIR}/src/glew.c)
    target_include_directories(mycloset_glew SYSTEM PUBLIC ${glew_SOURCE_DIR}/include)
    target_compile_definitions(mycloset_glew PUBLIC GLEW_STATIC GLEW_NO_GLU)
    target_link_libraries(mycloset_glew PUBLIC OpenGL::GL)
    target_compile_definitions(mycloset PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(mycloset PRIVATE mycloset_glew)
  endif()
endif()
