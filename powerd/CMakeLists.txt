find_package(PkgConfig REQUIRED)
pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)

add_executable(ride-powerd ride-powerd.c)
target_link_libraries(ride-powerd PkgConfig::SYSTEMD)
install(TARGETS ride-powerd DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/asteroid-ride)

set(SYSTEM_UNIT_DIR lib/systemd/system CACHE STRING "system units")
set(LIBEXEC ${CMAKE_INSTALL_FULL_LIBEXECDIR}/asteroid-ride)
configure_file(ride-powerd.service.in ride-powerd.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ride-powerd.service DESTINATION ${SYSTEM_UNIT_DIR})
install(FILES org.asteroidos.RidePower.service DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system-services)
install(FILES org.asteroidos.RidePower.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/system.d)
