cmake_minimum_required(VERSION 3.16)
project(twotone VERSION 0.1.0 LANGUAGES C)

option(TWOTONE_X "Build the X carrier" ON)
option(TWOTONE_WAYLAND "Build the Wayland carrier" ON)
option(TWOTONE_TRUETYPE "Use system fonts through fontconfig and FreeType" ON)
option(TWOTONE_CUPS "Build the print window, and the helper that talks to CUPS" ON)
option(TWOTONE_TESTS "Build the tests" ON)
# Not for users: a newer compiler has new warnings, and then nothing could be built.
option(TWOTONE_WERROR "Warnings are errors, for work on the toolkit itself" OFF)
set(warnings -Wall -Wextra -Wpedantic)
if(TWOTONE_WERROR)
    list(APPEND warnings -Werror)
endif()
# Used by the test of the no-floating-point check: a source file to sneak in.
set(TWOTONE_EXTRA_SOURCE "" CACHE FILEPATH "For testing the checks only")

if(NOT TWOTONE_X AND NOT TWOTONE_WAYLAND)
    message(FATAL_ERROR
        "TwoTone needs a display server: switch on TWOTONE_X, TWOTONE_WAYLAND or both.")
endif()

# Whoever sets CFLAGS decides alone: the flags of a build type come after them and would win.
if(NOT CMAKE_BUILD_TYPE AND CMAKE_C_FLAGS STREQUAL "")
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_C_VISIBILITY_PRESET hidden)

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)

set(sources
    src/twotone.c
    src/carrier_choice.c
    src/event.c
    src/input.c
    src/item.c
    src/entries.c
    src/compare.c
    src/rows.c
    src/image.c
    src/colours.c
    src/icon.c
    src/pieces.c
    src/png.c
    src/editor.c
    src/breaks.c
    src/reading.c
    src/field.c
    src/area.c
    src/same_user.c
    src/tabs.c
    src/text.c
    src/clipboard.c
    src/ask.c
    src/chooser.c
    src/font_chooser.c
    src/folder.c
    src/places.c
    src/layout.c
    src/edit_menu.c
    src/menu.c
    src/toolkit.c
    src/toolkit_data.c
    src/trash.c
    src/window.c
    src/font.c
    src/font_table.c
    src/picture.c
    src/font_libraries.c
    src/system_font.c
    src/one_copy.c
    src/paint.c
    src/paint_choices.c
    src/paint_text.c)
# NetBSD shows nl_langinfo_l() and dirfd(), which are in POSIX, only with the second.
set(definitions _POSIX_C_SOURCE=200809L _NETBSD_SOURCE)
set(private_packages "")

# The file chooser reads folders in a thread of its own.
find_package(Threads REQUIRED)
list(APPEND libraries Threads::Threads)
list(APPEND private_libraries ${CMAKE_THREAD_LIBS_INIT})
# The BSDs say in this way what is mounted. NetBSD has the same function in another header.
include(CheckCSourceCompiles)
include(CheckSymbolExists)
check_symbol_exists(getmntinfo "sys/types.h;sys/statvfs.h" TWOTONE_HAS_STATVFS_MOUNTS)
check_symbol_exists(getmntinfo "sys/param.h;sys/types.h;sys/mount.h" TWOTONE_HAS_GETMNTINFO)
if(TWOTONE_HAS_STATVFS_MOUNTS)
    list(APPEND definitions TWOTONE_HAS_STATVFS_MOUNTS)
endif()
if(TWOTONE_HAS_STATVFS_MOUNTS OR TWOTONE_HAS_GETMNTINFO)
    list(APPEND sources src/places_bsd.c)
    list(APPEND definitions TWOTONE_HAS_GETMNTINFO)
endif()

# In POSIX, but not everywhere. Without it, texts are sorted in an order of our own.
set(CMAKE_REQUIRED_DEFINITIONS -D_POSIX_C_SOURCE=200809L)
check_symbol_exists(strcoll_l "string.h;locale.h" TWOTONE_HAS_STRCOLL_L)
unset(CMAKE_REQUIRED_DEFINITIONS)
# Which user is at the other end of a socket. The Hurd has neither.
check_symbol_exists(getpeereid "sys/types.h;unistd.h" TWOTONE_HAS_GETPEEREID)
check_c_source_compiles("#define _GNU_SOURCE
    #include <sys/socket.h>
    int main(void) { struct ucred other; return SO_PEERCRED + (int)sizeof other.uid; }"
    TWOTONE_HAS_PEERCRED)
if(TWOTONE_HAS_GETPEEREID)
    list(APPEND definitions TWOTONE_HAS_GETPEEREID)
elseif(TWOTONE_HAS_PEERCRED)
    list(APPEND definitions TWOTONE_HAS_PEERCRED)
endif()
if(TWOTONE_HAS_STRCOLL_L)
    list(APPEND definitions TWOTONE_HAS_STRCOLL_L)
endif()

if(TWOTONE_CUPS)
    list(APPEND sources src/print.c src/print_window.c src/print_sheets.c src/print_wishes.c
        src/print_tabs.c src/print_job.c src/print_memory.c
        src/print_paint.c src/print_preview.c src/printers.c src/helper.c src/saving.c src/face.c
        src/drawing.c src/pdf.c src/pdf_file.c src/pdf_font.c src/truetype.c)
    set(TT_HAS_PRINT 1)
    set_property(SOURCE src/helper.c PROPERTY COMPILE_DEFINITIONS
        TWOTONE_PRINT_HELPER="${CMAKE_INSTALL_FULL_LIBEXECDIR}/twotone-print")
else()
    list(APPEND sources src/print_off.c)
    set(TT_HAS_PRINT 0)
endif()
# Tells a program what this library was built with.
configure_file(tools/twotone_options.h.in include/twotone_options.h @ONLY)

if(TWOTONE_X)
    pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)
    list(APPEND sources src/carrier_x.c)
    list(APPEND definitions TWOTONE_X)
    # Since libX11 1.7. Without it, Xlib ends the program when the server does.
    set(CMAKE_REQUIRED_LIBRARIES PkgConfig::X11)
    check_symbol_exists(XSetIOErrorExitHandler X11/Xlib.h TWOTONE_X_EXIT_HANDLER)
    unset(CMAKE_REQUIRED_LIBRARIES)
    if(TWOTONE_X_EXIT_HANDLER)
        list(APPEND definitions TWOTONE_X_EXIT_HANDLER)
    endif()
    list(APPEND libraries PkgConfig::X11)
    list(APPEND private_packages x11)
endif()
if(TWOTONE_WAYLAND)
    pkg_check_modules(WAYLAND REQUIRED IMPORTED_TARGET wayland-client xkbcommon)
    list(APPEND sources src/carrier_wayland.c)
    # Turns a protocol description into C, in the build directory.
    pkg_get_variable(protocols wayland-protocols pkgdatadir)
    pkg_get_variable(wayland_scanner wayland-scanner wayland_scanner)
    if(NOT protocols OR NOT wayland_scanner)
        message(FATAL_ERROR "TWOTONE_WAYLAND needs wayland-protocols and wayland-scanner.")
    endif()
    function(wayland_protocol name description)
        set(base ${CMAKE_BINARY_DIR}/protocols/${name})
        add_custom_command(OUTPUT ${base}-client.h ${base}-code.c
            COMMAND ${wayland_scanner} client-header ${description} ${base}-client.h
            COMMAND ${wayland_scanner} private-code ${description} ${base}-code.c
            DEPENDS ${description})
        set(${name}_files ${base}-client.h ${base}-code.c PARENT_SCOPE)
    endfunction()
    file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/protocols)
    wayland_protocol(xdg-shell ${protocols}/stable/xdg-shell/xdg-shell.xml)
    wayland_protocol(xdg-decoration
        ${protocols}/unstable/xdg-decoration/xdg-decoration-unstable-v1.xml)
    wayland_protocol(primary-selection
        ${protocols}/unstable/primary-selection/primary-selection-unstable-v1.xml)
    list(APPEND sources ${xdg-shell_files} ${xdg-decoration_files} ${primary-selection_files})
    # Since wayland-protocols 1.21. Without it, no window can come to the front.
    set(activation ${protocols}/staging/xdg-activation/xdg-activation-v1.xml)
    if(EXISTS ${activation})
        wayland_protocol(xdg-activation ${activation})
        list(APPEND sources ${xdg-activation_files})
        list(APPEND definitions TWOTONE_ACTIVATION)
    endif()
    list(APPEND definitions TWOTONE_WAYLAND)
    list(APPEND libraries PkgConfig::WAYLAND)
    list(APPEND private_packages wayland-client xkbcommon)
    # glibc before 2.34 keeps shm_open() in a library of its own.
    include(CheckFunctionExists)
    check_function_exists(shm_open TWOTONE_HAS_SHM_OPEN)
    if(NOT TWOTONE_HAS_SHM_OPEN)
        list(APPEND libraries rt)
        list(APPEND private_libraries -lrt)
    endif()
endif()
if(TWOTONE_TRUETYPE)
    # Only the headers: the libraries are loaded when a program needs them.
    pkg_check_modules(TRUETYPE REQUIRED freetype2 fontconfig)
    list(APPEND definitions TWOTONE_TRUETYPE)
    list(APPEND libraries ${CMAKE_DL_LIBS})
    foreach(library ${CMAKE_DL_LIBS})
        list(APPEND private_libraries -l${library})
    endforeach()
endif()

# Compiled once, position-independent, for both libraries and the tests.
add_library(twotone_objects OBJECT ${sources} ${TWOTONE_EXTRA_SOURCE})
set_target_properties(twotone_objects PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(twotone_objects PUBLIC include PRIVATE src ${CMAKE_BINARY_DIR}/protocols
    ${TRUETYPE_INCLUDE_DIRS})
target_compile_definitions(twotone_objects PRIVATE ${definitions})
target_compile_options(twotone_objects PRIVATE ${warnings})
target_link_libraries(twotone_objects PUBLIC ${libraries})

add_library(twotone SHARED $<TARGET_OBJECTS:twotone_objects>)
set_target_properties(twotone PROPERTIES VERSION ${PROJECT_VERSION} SOVERSION 0)
if(CMAKE_SYSTEM_NAME STREQUAL "OpenBSD")
    # The linker there finds a shared library only by two numbers, and else takes the static one.
    set_target_properties(twotone PROPERTIES VERSION 0.1 SOVERSION 0.1)
endif()
add_library(twotone_static STATIC $<TARGET_OBJECTS:twotone_objects>)
set_target_properties(twotone_static PROPERTIES OUTPUT_NAME twotone)
foreach(library twotone twotone_static)
    target_include_directories(${library} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include> $<INSTALL_INTERFACE:include>)
endforeach()
target_link_libraries(twotone PRIVATE ${libraries})
# Only what we really use: wayland-client.pc asks for libm, and we do not.
target_link_options(twotone PRIVATE LINKER:--as-needed)
target_link_libraries(twotone_static PUBLIC ${libraries})

if(TWOTONE_CUPS)
    # The only thing here that is linked with CUPS: the library starts it when it is needed.
    pkg_check_modules(CUPS REQUIRED IMPORTED_TARGET cups)
    find_package(Threads REQUIRED)
    add_executable(twotone-print helper/twotone-print.c)
    # The headers of CUPS need names that are not in POSIX. The BSDs hide them from everybody who
    # asks for POSIX. The C library of Linux, and NetBSD, have to be asked for them.
    target_compile_definitions(twotone-print PRIVATE _DEFAULT_SOURCE _NETBSD_SOURCE)
    target_compile_options(twotone-print PRIVATE ${warnings})
    target_link_libraries(twotone-print PRIVATE PkgConfig::CUPS Threads::Threads)
    target_link_options(twotone-print PRIVATE LINKER:--as-needed)
    install(TARGETS twotone-print RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
endif()

list(JOIN private_packages " " private_packages)
list(JOIN private_libraries " " private_libraries)
# Relative to the file itself, so that "cmake --install --prefix" works.
file(RELATIVE_PATH prefix_from_pc "/${CMAKE_INSTALL_LIBDIR}/pkgconfig" "/")
configure_file(tools/twotone.pc.in twotone.pc @ONLY)

install(TARGETS twotone twotone_static
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES include/twotone.h ${CMAKE_CURRENT_BINARY_DIR}/include/twotone_options.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/twotone.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
install(FILES README.md LICENSE THIRD-PARTY-NOTICES.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
# In the same folders as in the repository, because they link to each other.
install(FILES docs/manual.md docs/event-loops.md docs/known-limits.md
    DESTINATION ${CMAKE_INSTALL_DOCDIR}/docs)
install(DIRECTORY docs/pictures DESTINATION ${CMAKE_INSTALL_DOCDIR}/docs)
install(DIRECTORY examples DESTINATION ${CMAKE_INSTALL_DOCDIR}
    FILES_MATCHING PATTERN "*.c" PATTERN "*.cpp" PATTERN "*.py" PATTERN "*.rs"
    PATTERN "__pycache__" EXCLUDE)
# The same path as in the repository, because the notices link to it.
install(FILES third_party/terminus-font/OFL.TXT
    DESTINATION ${CMAKE_INSTALL_DOCDIR}/third_party/terminus-font)

option(TWOTONE_DEMO "Build TwoTone Calculator" ON)
if(TWOTONE_DEMO)
    add_subdirectory(demo)
endif()

if(TWOTONE_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
