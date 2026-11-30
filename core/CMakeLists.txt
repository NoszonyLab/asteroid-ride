add_library(ridecore STATIC altitude.cpp engine.cpp fit.cpp fix.cpp journal.cpp store.cpp)
target_include_directories(ridecore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(ridecore PROPERTIES POSITION_INDEPENDENT_CODE ON)
