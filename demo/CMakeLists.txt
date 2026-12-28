add_executable(calculator calculator.c engine.c)
target_compile_options(calculator PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_link_libraries(calculator PRIVATE twotone)

# The program has the name of its application ID, by which a desktop finds name and
# icon. The Calculator of TwoTone Suite will be another program.
set(id twotone-calculator-sampler)
set_target_properties(calculator PROPERTIES OUTPUT_NAME ${id}
    INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
install(TARGETS calculator RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${id}.desktop DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)
foreach(size 16 22 24 32 48 64 128 256)
    install(FILES icons/${size}.png RENAME ${id}.png
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/${size}x${size}/apps)
endforeach()
