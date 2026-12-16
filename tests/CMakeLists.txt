#unit tests , every tests/*.cpp goes into one ngc_unit executable
#unit_main.cpp does gc_init/gc_reset once and runs the registered tests (ngc_unit [name..])
file(GLOB NGC_UNIT_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_executable(ngc_unit ${NGC_UNIT_SRC})
target_link_libraries(ngc_unit ngc_core gold_read)
add_test(NAME ngc_unit COMMAND ngc_unit)
set_tests_properties(ngc_unit PROPERTIES LABELS unit)
#the dynarec (src/gc/jit) : nir core , the op / sequence / program differential fuzz (interpreter vs lift + irint) of the
#int/br/ls lifters , then the cpu core tests and the whole runner again on --cpu irint
add_test(NAME jit_fuzz COMMAND ngc_unit nir jit_fuzz jit_int jit_brls jit_ssa)
set_tests_properties(jit_fuzz PROPERTIES LABELS "unit;jit")
add_test(NAME ngc_unit_irint COMMAND ngc_unit --cpu irint)
set_tests_properties(ngc_unit_irint PROPERTIES LABELS "unit;jit;irint")
if(NGC_GX_WEBGPU)
	#the webgpu backend's unit tests alone (skip w/o an adapter) , for the webgpu label
	add_test(NAME ngc_unit_webgpu COMMAND ngc_unit gx_webgpu gx_wgpu_raster gx_wgpu_tev gx_wgpu_tex gx_wgpu_copy)
	set_tests_properties(ngc_unit_webgpu PROPERTIES LABELS webgpu SKIP_REGULAR_EXPRESSION "no adapter , skipped")
endif()
