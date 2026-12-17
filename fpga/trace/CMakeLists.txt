#sw renderer trace (--gx-trace , docs/fpga/TRACE.md) : the reader library the fpga study / models link , gxt_stat
add_library(gxt_read STATIC gxt_read.cpp gxt_read.h)
target_include_directories(gxt_read PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/src)
add_executable(gxt_stat gxt_stat.cpp)
target_link_libraries(gxt_stat gxt_read)

#a traced run must give the same frame crcs (hb_cube_tex's) , the trace must read back consistent
set(t_dol ${CMAKE_SOURCE_DIR}/hw-tests/homebrew/bins/opengx/cube_tex/cube_tex.dol)
if(EXISTS ${t_dol})
	#the cross emulator is a list (qemu ; -L ; sysroot) , one word string for sh , word split there
	string(REPLACE ";" " " gxt_emu "${CMAKE_CROSSCOMPILING_EMULATOR}")
	set(t_out ${CMAKE_CURRENT_BINARY_DIR}/gx_trace_cube_tex.gxt)
	add_test(NAME gx_trace COMMAND sh -c "$2 \"$1\" --gx-inline --rtc 0 --halt-on-invalid --frame-crc --frames 31 --gx-trace \"$3\" --gx-trace-frames 20:2 \"$4\" && $2 \"$5\" \"$3\" --check" sh
		$<TARGET_FILE:nullGC_headless> "${gxt_emu}" ${t_out} ${t_dol} $<TARGET_FILE:gxt_stat>)
	set_tests_properties(gx_trace PROPERTIES LABELS "full;fpga" TIMEOUT 600
		PASS_REGULAR_EXPRESSION "vi: field 29 crc 0xD08AD573\n(.*\n)*vi: field 30 crc 0x12CCB04D\n(.*\n)*  syncs : draw done [0-9]+ , token [0-9]+ , token \\+ irq [0-9]+ ; observed by the cpu [1-9][0-9]* [^\n]*\nframes 2 , check : 0 problems"
		FAIL_REGULAR_EXPRESSION "not implemented")
endif()

#indirect stages sample the uncovered pixels too : the fetch masks (gx_ind)
set(t_dol ${CMAKE_SOURCE_DIR}/hw-tests/bins/gx_ind.dol)
if(EXISTS ${t_dol})
	string(REPLACE ";" " " gxt_emu "${CMAKE_CROSSCOMPILING_EMULATOR}")
	set(t_out ${CMAKE_CURRENT_BINARY_DIR}/gx_trace_ind.gxt)
	add_test(NAME gx_trace_ind COMMAND sh -c "$2 \"$1\" --test --gx-inline --gx-trace \"$3\" \"$4\" && $2 \"$5\" \"$3\" --check" sh
		$<TARGET_FILE:nullGC_headless> "${gxt_emu}" ${t_out} ${t_dol} $<TARGET_FILE:gxt_stat>)
	set_tests_properties(gx_trace_ind PROPERTIES LABELS fpga TIMEOUT 600
		PASS_REGULAR_EXPRESSION "check : 0 problems" FAIL_REGULAR_EXPRESSION "not implemented")
endif()
