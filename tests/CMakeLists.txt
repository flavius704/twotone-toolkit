function(twotone_test name)
    add_executable(${name} ${name}.c)
    target_compile_definitions(${name} PRIVATE _POSIX_C_SOURCE=200809L)
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_link_libraries(${name} PRIVATE twotone_static)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

twotone_test(test_start)

add_test(NAME exported_names
    COMMAND sh ${PROJECT_SOURCE_DIR}/tools/check-exports.sh $<TARGET_FILE:twotone>)
