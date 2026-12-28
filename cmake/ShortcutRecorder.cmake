# SPDX-License-Identifier: GPL-3.0-or-later
pkg_check_modules(XKB REQUIRED IMPORTED_TARGET xkbcommon)
add_library(shortcut_recorder STATIC apps/settings/src/ShortcutRecorder.cpp)
target_link_libraries(shortcut_recorder PUBLIC Qt6::Gui PkgConfig::XKB HoloNight::Config)
find_package(Qt6GuiPrivate QUIET)
pkg_check_modules(WAYLAND_CLIENT IMPORTED_TARGET wayland-client)
find_program(WAYLAND_SCANNER wayland-scanner)
pkg_get_variable(protocols_dir wayland-protocols pkgdatadir)
set(protocol "${protocols_dir}/unstable/keyboard-shortcuts-inhibit/keyboard-shortcuts-inhibit-unstable-v1.xml")
if(WAYLAND_CLIENT_FOUND AND WAYLAND_SCANNER AND EXISTS "${protocol}" AND TARGET Qt6::GuiPrivate)
  enable_language(C)
  add_custom_command(OUTPUT inhibit.h inhibit.c
    COMMAND "${WAYLAND_SCANNER}" client-header "${protocol}" inhibit.h
    COMMAND "${WAYLAND_SCANNER}" private-code "${protocol}" inhibit.c
    DEPENDS "${protocol}" VERBATIM)
  target_sources(shortcut_recorder PRIVATE inhibit.h inhibit.c)
  target_include_directories(shortcut_recorder PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  target_compile_definitions(shortcut_recorder PRIVATE HAVE_SHORTCUT_INHIBIT)
  target_link_libraries(shortcut_recorder PRIVATE Qt6::GuiPrivate PkgConfig::WAYLAND_CLIENT)
endif()
