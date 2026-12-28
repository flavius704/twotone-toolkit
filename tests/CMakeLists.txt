function(twotone_test name)
    add_executable(${name} ${name}.c)
    target_compile_definitions(${name} PRIVATE _POSIX_C_SOURCE=200809L)
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_link_libraries(${name} PRIVATE twotone_static)
    add_test(NAME ${name} COMMAND ${name} ${ARGN})
endfunction()

twotone_test(test_start)
twotone_test(test_font)
twotone_test(test_picture)

# Compares with the stored pictures. What it drew is left in the build
# directory, so that a difference can be looked at: tools/show-pictures.py
twotone_test(test_look ${CMAKE_CURRENT_SOURCE_DIR}/pictures ${CMAKE_CURRENT_BINARY_DIR}/drawn)

add_test(NAME exported_names
    COMMAND sh ${PROJECT_SOURCE_DIR}/tools/check-exports.sh $<TARGET_FILE:twotone>)
