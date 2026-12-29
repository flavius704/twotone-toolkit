add_executable(calculator calculator.c engine.c)
target_compile_options(calculator PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_link_libraries(calculator PRIVATE twotone)

# Shows every part in every state.
add_executable(parts parts.c snail.c)
target_compile_options(parts PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_link_libraries(parts PRIVATE twotone)

# A program has the name of its application ID, by which a desktop finds name and icon.
# The Calculator of TwoTone Suite will be another program.
foreach(program calculator parts)
    set(id twotone-${program}-sampler)
    set_target_properties(${program} PROPERTIES OUTPUT_NAME ${id}
        INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
    install(TARGETS ${program} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES ${id}.desktop DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)
    foreach(size 16 22 24 32 48 64 128 256)
        install(FILES icons/${id}/${size}.png RENAME ${id}.png
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/${size}x${size}/apps)
    endforeach()
endforeach()

# Two screens that only look. They show that the parts are enough for real programs.
foreach(name game mill)
    add_executable(mockup-${name} mockup_${name}.c)
    target_compile_options(mockup-${name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    target_link_libraries(mockup-${name} PRIVATE twotone)
endforeach()

# The Calculator again, in fasm. It is only for x86-64, and not installed, because it
# would take the place of the other one.
find_program(FASM NAMES fasm.x64 fasm)
if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$" AND FASM)
    set(object ${CMAKE_CURRENT_BINARY_DIR}/calculator-fasm.o)
    add_custom_command(OUTPUT ${object}
        COMMAND ${FASM} ${CMAKE_CURRENT_SOURCE_DIR}/calculator.asm ${object}
        DEPENDS calculator.asm VERBATIM)
    add_executable(calculator-fasm ${object})
    set_target_properties(calculator-fasm PROPERTIES LINKER_LANGUAGE C)
    target_link_libraries(calculator-fasm PRIVATE twotone)
    target_link_options(calculator-fasm PRIVATE LINKER:--fatal-warnings)
else()
    message(STATUS "The Calculator in fasm is left out: it needs fasm and x86-64")
endif()
