find_package(doctest REQUIRED)
add_executable(test-core main.cpp test-altitude.cpp test-engine.cpp test-journal.cpp test-fit.cpp)
target_link_libraries(test-core ridecore doctest::doctest)
include(doctest)
doctest_discover_tests(test-core)

add_executable(ride-tool ride-tool.cpp)
target_link_libraries(ride-tool ridecore)

if (WITH_DAEMON)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME daemon COMMAND ${Python3_EXECUTABLE} -W ignore ${CMAKE_CURRENT_SOURCE_DIR}/test_daemon.py ${CMAKE_BINARY_DIR})
    set_tests_properties(daemon PROPERTIES TIMEOUT 600)
endif()
