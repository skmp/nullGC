#unit tests , every tests/*.cpp goes into one ngc_unit executable
#unit_main.cpp does gc_init/gc_reset once and runs the registered tests (ngc_unit [name..])
file(GLOB NGC_UNIT_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_executable(ngc_unit ${NGC_UNIT_SRC})
target_link_libraries(ngc_unit ngc_core)
add_test(NAME ngc_unit COMMAND ngc_unit)
set_tests_properties(ngc_unit PROPERTIES LABELS unit)
