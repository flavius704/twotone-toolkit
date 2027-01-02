function(twotone_test name)
    add_executable(${name} ${name}.c)
    target_compile_definitions(${name} PRIVATE _POSIX_C_SOURCE=200809L)
    target_compile_options(${name} PRIVATE ${warnings})
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_link_libraries(${name} PRIVATE twotone_static)
    add_test(NAME ${name} COMMAND ${name} ${ARGN})
    # Without a limit, one that turns in circles would stop all others for ever.
    set_tests_properties(${name} PROPERTIES TIMEOUT 300)
endfunction()

function(twotone_program name)
    add_executable(${name} ${name}.c)
    target_compile_definitions(${name} PRIVATE _POSIX_C_SOURCE=200809L)
    target_compile_options(${name} PRIVATE ${warnings})
    target_link_libraries(${name} PRIVATE twotone_static)
endfunction()

twotone_test(test_start)
twotone_test(test_font)
twotone_test(test_editor)
twotone_test(test_rows)
twotone_test(test_colours)
twotone_test(test_picture)
twotone_test(test_png)
twotone_test(test_trash)
# It has its own rename(). NetBSD's has another name inside without this, and the library has it.
target_compile_definitions(test_trash PRIVATE _NETBSD_SOURCE)
# The same with a real other disk, which is only there for this test.
find_program(BWRAP bwrap)
if(BWRAP)
    add_test(NAME trash_other_disk COMMAND sh -c
             "\"$1\" --dev-bind / / --tmpfs /dev/shm true || exit 77
              exec \"$1\" --dev-bind / / --tmpfs /dev/shm \"$2\" /dev/shm"
             sh ${BWRAP} $<TARGET_FILE:test_trash>)
    set_tests_properties(trash_other_disk PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)
endif()

# Compares with the stored pictures. What it drew is left in the build
# directory, so that a difference can be looked at: tools/show-pictures.py
twotone_test(test_look ${CMAKE_CURRENT_SOURCE_DIR}/pictures ${CMAKE_CURRENT_BINARY_DIR}/drawn)
twotone_test(test_parts ${CMAKE_CURRENT_SOURCE_DIR}/pictures ${CMAKE_CURRENT_BINARY_DIR}/drawn)

foreach(name draw_display draw_fonts)
    twotone_program(${name})
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src)
endforeach()
if(TWOTONE_TRUETYPE)
    twotone_test(test_system_font)
    set_tests_properties(test_system_font PROPERTIES SKIP_RETURN_CODE 77)
endif()

if(TWOTONE_CUPS)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/drawn)
    twotone_test(test_pdf ${CMAKE_CURRENT_SOURCE_DIR}/pictures/page.pdf
        ${CMAKE_CURRENT_BINARY_DIR}/drawn/page.pdf)
    if(TWOTONE_TRUETYPE)
        target_compile_definitions(test_pdf PRIVATE TWOTONE_TRUETYPE)
        target_include_directories(test_pdf PRIVATE ${TRUETYPE_INCLUDE_DIRS})
    endif()
    twotone_test(test_print_sheets)
    twotone_test(test_print_paint)
    twotone_test(test_print_wishes)
    twotone_test(test_print_memory)
    twotone_program(test_printers)
    target_include_directories(test_printers PRIVATE ${PROJECT_SOURCE_DIR}/src)
    add_test(NAME test_printers COMMAND test_printers bad ${CMAKE_CURRENT_SOURCE_DIR}/bad_helper.sh)
    # Never with the CUPS of this computer.
    add_test(NAME helper COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/with-cups.sh
        sh ${CMAKE_CURRENT_SOURCE_DIR}/check_helper.sh $<TARGET_FILE:test_printers>)
    set_tests_properties(test_printers helper PROPERTIES TIMEOUT 300)
    set_tests_properties(helper PROPERTIES SKIP_RETURN_CODE 77
        ENVIRONMENT "TT_PRINT_HELPER=$<TARGET_FILE:twotone-print>")
endif()

add_test(NAME exported_names
    COMMAND sh ${PROJECT_SOURCE_DIR}/tools/check-exports.sh $<TARGET_FILE:twotone>)

# Tests that need a display server. with-server.sh starts one for each test.
# A test whose server is not installed is skipped.
set(with_server sh ${CMAKE_CURRENT_SOURCE_DIR}/with-server.sh)
# Not find_program(): on some systems it is only called python3.12.
find_package(Python3 COMPONENTS Interpreter)
set(PYTHON3 ${Python3_EXECUTABLE})

# Both versions of the Calculator, or the one there is, have to pass the same.
set(calculators "")
if(TWOTONE_DEMO)
    set(calculators calculator)
    if(TARGET calculator-fasm)
        list(APPEND calculators calculator-fasm)
    endif()
endif()

if(PYTHON3)
    foreach(calculator ${calculators})
        add_test(NAME ${calculator} COMMAND ${PYTHON3}
            ${CMAKE_CURRENT_SOURCE_DIR}/check_calculator.py $<TARGET_FILE:${calculator}>
            ${PROJECT_SOURCE_DIR}/demo/keys.txt)
    endforeach()
    if(TARGET calculator-fasm)
        add_test(NAME compare_calculators COMMAND ${PYTHON3}
            ${CMAKE_CURRENT_SOURCE_DIR}/compare_calculators.py $<TARGET_FILE:calculator>
            $<TARGET_FILE:calculator-fasm> 10000)
    endif()
endif()

if(TWOTONE_DEMO)
    add_test(NAME install COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/check-install.sh
        ${CMAKE_COMMAND} ${PROJECT_BINARY_DIR})
    set_tests_properties(install PROPERTIES RESOURCE_LOCK install)
endif()
if(PYTHON3 AND TWOTONE_CUPS)
    add_test(NAME check_pdf COMMAND ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/check_pdf.py
        $<TARGET_FILE:test_pdf>)
    set_tests_properties(check_pdf PROPERTIES SKIP_RETURN_CODE 77)
endif()
if(PYTHON3)
    add_test(NAME manual COMMAND ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/check_manual.py
        ${CMAKE_C_COMPILER} ${PROJECT_SOURCE_DIR}/include/twotone.h
        ${PROJECT_SOURCE_DIR}/docs/manual.md)
endif()

# server_test(NAME SERVER COMMAND...)
function(server_test name server)
    add_test(NAME ${name}_${server} COMMAND ${with_server} ${server} ${ARGN})
    set_tests_properties(${name}_${server} PROPERTIES LABELS server SKIP_RETURN_CODE 77 TIMEOUT 120
        ENVIRONMENT "TEST_INJECT=$<$<TARGET_EXISTS:inject>:$<TARGET_FILE:inject>>")
endfunction()

twotone_program(test_wait)
twotone_program(test_loop)
twotone_program(test_lost)
twotone_program(test_again)
twotone_program(test_closed)
twotone_program(test_cut)
twotone_program(test_items)
twotone_program(test_structure)
twotone_program(test_choices)
twotone_program(test_text)
twotone_program(test_area)
twotone_program(test_text_calls)
twotone_program(test_tabs)
twotone_program(test_one_copy)
twotone_program(test_together)
twotone_program(test_data)
twotone_program(test_asking)
twotone_program(test_widths)
twotone_program(test_questions)
twotone_program(test_fonts)
twotone_program(test_mounts)
twotone_program(random_program)
twotone_program(large_program) # for tools/measure-large.sh
foreach(name test_cut test_items test_structure test_choices test_text test_area test_tabs
             test_text_calls test_one_copy test_together test_data test_asking test_widths test_questions
             test_fonts test_mounts test_wait random_program large_program)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src)
endforeach()
if(TWOTONE_CUPS)
    twotone_program(test_print)
    target_include_directories(test_print PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_compile_definitions(test_together PRIVATE TWOTONE_CUPS)
endif()
if(TWOTONE_HAS_STRCOLL_L)
    target_compile_definitions(test_data PRIVATE TWOTONE_HAS_STRCOLL_L)
endif()
if(TWOTONE_TRUETYPE)
    target_compile_definitions(test_items PRIVATE TWOTONE_TRUETYPE)
endif()
twotone_program(window_program)
twotone_program(text_program)
twotone_program(document_program)
twotone_program(held_program)
twotone_program(colour_program)
twotone_program(fullscreen_program)
twotone_program(pointer_program)
twotone_program(offer_program)

if(TWOTONE_WAYLAND)
    set(servers wayland)
    # Plays the user in Sway.
    wayland_protocol(virtual-pointer
        ${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-virtual-pointer-unstable-v1.xml)
    wayland_protocol(virtual-keyboard
        ${CMAKE_CURRENT_SOURCE_DIR}/protocols/virtual-keyboard-unstable-v1.xml)
    twotone_program(inject)
    target_sources(inject PRIVATE ${virtual-pointer_files} ${virtual-keyboard_files})
    target_include_directories(inject PRIVATE ${CMAKE_BINARY_DIR}/protocols)
endif()
if(TWOTONE_X)
    list(APPEND servers x)
    twotone_program(test_x)
    target_compile_definitions(test_x PRIVATE _GNU_SOURCE) # for RTLD_NOLOAD
    target_include_directories(test_x PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_link_libraries(test_x PRIVATE PkgConfig::X11 ${CMAKE_DL_LIBS})
    server_test(test_x x $<TARGET_FILE:test_x> ${PROJECT_SOURCE_DIR}/docs/snail.pbm)
    twotone_program(test_method)
    target_compile_definitions(test_method PRIVATE _GNU_SOURCE) # for RTLD_NEXT
    target_link_libraries(test_method PRIVATE PkgConfig::X11 Threads::Threads ${CMAKE_DL_LIBS})
    server_test(test_method x $<TARGET_FILE:test_method>)
    # With sanitizers: complete lists of calls, so that leaks.txt finds what it names.
    set_property(TEST test_method_x APPEND PROPERTY ENVIRONMENT
        "ASAN_OPTIONS=fast_unwind_on_malloc=0")
    twotone_program(test_x_colours)
    target_include_directories(test_x_colours PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_link_libraries(test_x_colours PRIVATE PkgConfig::X11)
    foreach(bits 24 16 8)
        server_test(test_x_colours_${bits} x $<TARGET_FILE:test_x_colours> ${bits})
        set_tests_properties(test_x_colours_${bits}_x PROPERTIES
            ENVIRONMENT TEST_SCREEN=1280x800x${bits})
    endforeach()
    twotone_program(measure) # for tools/measure.sh
    target_compile_definitions(measure PRIVATE _DEFAULT_SOURCE)
    target_link_libraries(measure PRIVATE PkgConfig::X11)
endif()
# Building a package often happens where even the question whether we may mount is an offence.
option(TWOTONE_TEST_MOUNTS "Test with mounts of our own, where the system allows them" ON)
set(can_mount 1)
if(TWOTONE_TEST_MOUNTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    execute_process(COMMAND unshare -rm mount --bind ${CMAKE_CURRENT_BINARY_DIR} /mnt
        RESULT_VARIABLE can_mount OUTPUT_QUIET ERROR_QUIET)
endif()
foreach(server ${servers})
    foreach(name test_wait test_loop test_lost test_again test_closed test_cut test_items
                 test_structure test_choices test_tabs
                 test_text_calls test_one_copy test_together test_data test_asking
                 test_widths test_questions test_fonts)
        server_test(${name} ${server} $<TARGET_FILE:${name}>)
    endforeach()
    # These calculate for long: in four parts, side by side.
    foreach(part 1 2 3 4)
        server_test(test_text_${part} ${server} $<TARGET_FILE:test_text> ${part})
        server_test(test_area_${part} ${server} $<TARGET_FILE:test_area> ${part})
    endforeach()
    if(TWOTONE_CUPS)
        server_test(test_print ${server} $<TARGET_FILE:test_print>)
        foreach(part 1 2 3)
            server_test(test_print_printers_${part} ${server} $<TARGET_FILE:test_print>
                ${CMAKE_CURRENT_SOURCE_DIR}/bad_helper.sh ${part})
        endforeach()
        # Up to a printer, with a CUPS of its own.
        set(look_at_it)
        if(PYTHON3)
            set(look_at_it ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/check_printed.py
                ${CMAKE_CURRENT_SOURCE_DIR}/own-size.ppd)
        endif()
        add_test(NAME test_print_cups_${server} COMMAND
            sh ${CMAKE_CURRENT_SOURCE_DIR}/with-cups.sh ${look_at_it} ${with_server} ${server}
            $<TARGET_FILE:test_print> cups)
        set_tests_properties(test_print_cups_${server} PROPERTIES
            LABELS server SKIP_RETURN_CODE 77 TIMEOUT 120)
        set_property(TEST test_print_cups_${server} PROPERTY
            ENVIRONMENT "TT_PRINT_HELPER=$<TARGET_FILE:twotone-print>;CUPS_BY_PORT=1")
    endif()
    set_property(TEST test_cut_${server} APPEND PROPERTY ENVIRONMENT
        "ASAN_OPTIONS=fast_unwind_on_malloc=0")
    if(CMAKE_SYSTEM_NAME STREQUAL "GNU")
        # A fault of poll() on the Hurd, which a newer glibc does not have. When this is
        # reported, it is repaired there, and these lines can go.
        set_tests_properties(test_closed_${server} PROPERTIES PASS_REGULAR_EXPRESSION
            "poll\\(\\) does not report a closed descriptor")
    endif()
    # Where users may not have mounts of their own, this cannot be tested.
    if(can_mount EQUAL 0)
        set(own_mounts ${CMAKE_CURRENT_BINARY_DIR}/mounts-${server})
        file(MAKE_DIRECTORY ${own_mounts})
        server_test(test_mounts ${server} unshare -rm $<TARGET_FILE:test_mounts> ${own_mounts})
    else()
        message(STATUS "test_mounts_${server} is left out: no mounts of our own here")
    endif()
    # A short taste. For a milestone it runs for an hour: tools/check-random.sh
    server_test(random ${server} $<TARGET_FILE:random_program> 1 5)
    set_property(TEST random_${server} APPEND PROPERTY ENVIRONMENT
        "TT_PRINT_HELPER=${CMAKE_CURRENT_SOURCE_DIR}/bad_helper.sh")
endforeach()

# A user with a pointer and a keyboard, in a desktop: Sway, Sway's part for X (xwayland), or an X
# server with a window manager. Each of these tests is one function, for the lists below.
function(drive_window server)
    server_test(drive_window ${server} ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/drive_window.py
        $<TARGET_FILE:window_program>)
endfunction()
function(drive_fullscreen server)
    server_test(drive_fullscreen ${server} ${PYTHON3}
        ${CMAKE_CURRENT_SOURCE_DIR}/drive_fullscreen.py
        $<TARGET_FILE:fullscreen_program>)
endfunction()
function(drive_pointer server)
    server_test(drive_pointer ${server} ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/drive_pointer.py
        $<TARGET_FILE:pointer_program>)
endfunction()
function(drive_text server)
    server_test(drive_text ${server} ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/drive_text.py
        $<TARGET_FILE:text_program>)
endfunction()
function(drive_offer server)
    server_test(drive_offer ${server} ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/drive_offer.py
        $<TARGET_FILE:offer_program>)
endfunction()
function(drive_menus server)
    if(TWOTONE_DEMO)
        # A short taste, like the random test: the seed, and how many rounds.
        server_test(drive_menus ${server} ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/drive_menus.py
            $<TARGET_FILE:calculator> 1 20)
    endif()
endfunction()
function(drive_documents server)
    server_test(drive_documents ${server} ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/drive_documents.py
        $<TARGET_FILE:document_program> $<TARGET_FILE:window_program>)
endfunction()
function(drive_calculator server calculator)
    if(TARGET ${calculator})
        server_test(drive_${calculator} ${server} ${PYTHON3}
            ${CMAKE_CURRENT_SOURCE_DIR}/drive_calculator.py $<TARGET_FILE:${calculator}>
            $<TARGET_FILE:draw_display>)
    endif()
endfunction()
function(drive_everything server)
    drive_window(${server})
    drive_fullscreen(${server})
    drive_pointer(${server})
    drive_text(${server})
    drive_offer(${server})
    drive_documents(${server})
    drive_menus(${server})
    server_test(drive_colours ${server} ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/drive_colours.py
        $<TARGET_FILE:colour_program>)
    foreach(calculator ${calculators})
        server_test(lose_server_menu_${calculator} ${server} ${PYTHON3}
            ${CMAKE_CURRENT_SOURCE_DIR}/lose_server.py menu $<TARGET_FILE:${calculator}>)
        drive_calculator(${server} ${calculator})
    endforeach()
    if(TARGET parts)
        foreach(name drive_parts drive_scheme)
            server_test(${name} ${server} ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/${name}.py
                $<TARGET_FILE:parts>)
        endforeach()
    endif()
    if(TARGET calculator-fasm)
        server_test(same_look ${server} ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/same_look.py
            $<TARGET_FILE:calculator> $<TARGET_FILE:calculator-fasm>)
    endif()
endfunction()

if(TWOTONE_WAYLAND AND PYTHON3)
    # As the user of a package gets them. Programs of other languages cannot start with a
    # library that needs a sanitizer.
    if(NOT CMAKE_C_FLAGS MATCHES "-fsanitize")
        server_test(examples wayland sh ${CMAKE_CURRENT_SOURCE_DIR}/check-examples.sh
            ${CMAKE_COMMAND} ${PROJECT_BINARY_DIR} ${PYTHON3} ${CMAKE_C_COMPILER})
        set_tests_properties(examples_wayland PROPERTIES RESOURCE_LOCK install)
        # It is the model for all who have an event loop of their own.
        server_test(lose_server_idle_countdown wayland ${CMAKE_COMMAND} -E env
            TWOTONE_LIBRARY=$<TARGET_FILE:twotone> PYTHONDONTWRITEBYTECODE=1 ${PYTHON3}
            ${CMAKE_CURRENT_SOURCE_DIR}/lose_server.py idle ${PYTHON3}
            ${PROJECT_SOURCE_DIR}/examples/countdown.py)
    endif()
    drive_everything(wayland)
    foreach(calculator ${calculators})
        server_test(lose_server_idle_${calculator} wayland ${PYTHON3}
            ${CMAKE_CURRENT_SOURCE_DIR}/lose_server.py idle $<TARGET_FILE:${calculator}>)
    endforeach()
    if(TWOTONE_DEMO)
        foreach(name drive_slow drive_between)
            server_test(${name} wayland ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/${name}.py
                $<TARGET_FILE:calculator>)
        endforeach()
    endif()
    server_test(drive_held wayland ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/drive_held.py
        $<TARGET_FILE:held_program>)
    if(TWOTONE_X)
        # Few, because Sway loses windows of X now and then: docs/known-limits.md
        drive_window(xwayland)
        drive_fullscreen(xwayland)
        drive_pointer(xwayland)
        drive_text(xwayland)
        drive_offer(xwayland)
        drive_documents(xwayland)
        drive_menus(xwayland)
        drive_calculator(xwayland calculator)
        server_test(drive_choice xwayland ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/drive_choice.py
            $<TARGET_FILE:window_program>)
    endif()
endif()
if(TWOTONE_X AND PYTHON3)
    drive_everything(icewm)
    # A desktop that ignores all modern hints, and where the keyboard follows the pointer.
    drive_window(twm)
    drive_fullscreen(twm)
    drive_pointer(twm)
    server_test(drive_cursor x ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/drive_cursor.py
        $<TARGET_FILE:document_program>)
    drive_calculator(twm calculator)
    foreach(calculator ${calculators})
        server_test(lose_server_idle_${calculator} x ${PYTHON3}
            ${CMAKE_CURRENT_SOURCE_DIR}/lose_server.py idle $<TARGET_FILE:${calculator}>)
    endforeach()
endif()

# Nobody should take a short list of tests for a complete one.
if(NOT PYTHON3)
    message(STATUS "TwoTone: no Python 3, so the tests of the Calculator, the manual and the "
        "examples are left out")
endif()
if(CMAKE_C_FLAGS MATCHES "-fsanitize")
    message(STATUS "TwoTone: with a sanitizer, the examples are not tested")
endif()
if(NOT TWOTONE_WAYLAND)
    message(STATUS "TwoTone: without Wayland, all tests in Sway are left out")
endif()
