add_executable(calculator calculator.c engine.c)
target_compile_options(calculator PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_link_libraries(calculator PRIVATE twotone)
