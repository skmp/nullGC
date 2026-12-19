#texture / frame buffer traffic study (docs/fpga/TEXTURE_STUDY.md) : gx_study replays --gx-trace files through a
#model of the tile engine's texture queue , cache and memories
add_executable(gx_study gxs_main.cpp gxs_frame.cpp gxs_mem.cpp gxs_sim.cpp gxs_test.cpp gxs.h gxs_mem.h gxs_sim.h)
target_link_libraries(gx_study gxt_read)

add_test(NAME gx_study_selftest COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:gx_study> --selftest)
set_tests_properties(gx_study_selftest PROPERTIES LABELS fpga PASS_REGULAR_EXPRESSION "selftest: 0 failures")

#the study's configs on a short cube_tex trace , the model's invariants (--check)
set(t_dol ${CMAKE_SOURCE_DIR}/hw-tests/homebrew/bins/opengx/cube_tex/cube_tex.dol)
if(EXISTS ${t_dol})
	#the cross emulator is a list (qemu ; -L ; sysroot) , one word string for sh , word split there
	string(REPLACE ";" " " gxs_emu "${CMAKE_CROSSCOMPILING_EMULATOR}")
	set(t_out ${CMAKE_CURRENT_BINARY_DIR}/gx_study_cube_tex.gxt)
	add_test(NAME gx_study COMMAND sh -c "$2 \"$1\" --gx-inline --rtc 0 --halt-on-invalid --frames 31 --gx-trace \"$3\" --gx-trace-frames 20:2 \"$4\" > /dev/null && $2 \"$5\" --preset all --cache --check \"$3\"" sh
		$<TARGET_FILE:nullGC_headless> "${gxs_emu}" ${t_out} ${t_dol} $<TARGET_FILE:gx_study>)
	set_tests_properties(gx_study PROPERTIES LABELS "full;fpga" TIMEOUT 1200
		PASS_REGULAR_EXPRESSION "gx_study: check : 0 problems" FAIL_REGULAR_EXPRESSION "not implemented")
endif()
