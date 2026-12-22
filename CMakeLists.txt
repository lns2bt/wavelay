cmake_minimum_required(VERSION 3.21)
project(wavelay VERSION 0.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core DBus Gui Network Qml Quick QuickControls2 ShaderTools Test)
find_package(LayerShellQt REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PipeWire REQUIRED IMPORTED_TARGET libpipewire-0.3)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB wavelay_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM wavelay_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(wavelay_core STATIC ${wavelay_sources})
target_include_directories(wavelay_core PUBLIC src)
target_link_libraries(wavelay_core PUBLIC
  Qt6::Core Qt6::DBus Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2
  LayerShellQt::Interface PkgConfig::PipeWire)
target_compile_definitions(wavelay_core PUBLIC WAVELAY_VERSION="${PROJECT_VERSION}")
target_compile_options(wavelay_core PUBLIC -Wall -Wextra)

# Compiled ahead of time, for OpenGL and OpenGL ES as well as Vulkan.
file(GLOB wavelay_shaders CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR} shaders/*.frag)
qt_add_shaders(wavelay_core "wavelay_shaders"
  PREFIX "/"
  GLSL "300es,330"
  OPTIMIZED
  FILES ${wavelay_shaders})
# common.glsl is included, so a change to it has to rebuild them all.
set_property(SOURCE ${wavelay_shaders} APPEND PROPERTY OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/common.glsl)

add_executable(wavelay src/main.cpp src/resources.qrc)
target_link_libraries(wavelay PRIVATE wavelay_core)

# The tests load the real Main.qml, so they carry the resources too.
enable_testing()
add_executable(wavelay_tests tests/wavelay_tests.cpp src/resources.qrc)
target_link_libraries(wavelay_tests PRIVATE wavelay_core Qt6::Test)
add_test(NAME wavelay_tests COMMAND wavelay_tests)
set_tests_properties(wavelay_tests PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS wavelay RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/wavelay.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/wavelay.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/wavelay)
