#golden vectors (--gx-golden , docs/fpga/GOLDEN.md) : the reader library the c model / verilator bench link , and
#gold_replay , which runs the vectors through the reference functions the way the fpga runs them and checks every
#expected output (the vectors are complete and exact)
add_library(gold_read STATIC gold_read.cpp gold_read.h)
target_include_directories(gold_read PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/src)
add_executable(gold_replay gold_replay.cpp)
target_link_libraries(gold_replay gold_read ngc_core)

#vectors are made at test time (never committed) : record 2 frames of a homebrew program (the frame crcs must not
#change) , then replay them . name : dol , fields , golden frames (skip:count , in xfb copies) , crc pass regex
set(NGC_HB ${CMAKE_SOURCE_DIR}/hw-tests/homebrew/bins)
#the cross emulator is a list (qemu ; -L ; sysroot) , one word string for sh , word split there
string(REPLACE ";" " " gv_emu "${CMAKE_CROSSCOMPILING_EMULATOR}")
set(gv_progs
	"cube_tex|opengx/cube_tex/cube_tex.dol|31|20:2|vi: field 29 crc 0xD08AD573\n(.*\n)*vi: field 30 crc 0x12CCB04D\n"
	"fbo|opengx/fbo/fbo.dol|31|20:2|vi: field 29 crc 0x3886AE59\n(.*\n)*vi: field 30 crc 0x17B6A813\n"
	"3D_Light1|grrlib/3D_Light1/3D_Light1.dol|31|20:2|vi: field 29 crc 0x3DF4B910\n(.*\n)*vi: field 30 crc 0xCC12E561\n"
	"240p_menu|240p/240pSuite-1.10b.dol|141|60:2|vi: field 139 crc 0xBEDA1B93\n(.*\n)*vi: field 140 crc 0xBEDA1B93\n"
)
foreach(e ${gv_progs})
	string(REPLACE "|" ";" e "${e}")
	list(GET e 0 t)
	list(GET e 1 dol)
	list(GET e 2 nf)
	list(GET e 3 fr)
	list(GET e 4 crc)
	if(EXISTS ${NGC_HB}/${dol})
		set(out ${CMAKE_CURRENT_BINARY_DIR}/gold_${t}.ngv)
		add_test(NAME gold_${t} COMMAND sh -c "$2 \"$1\" --gx-inline --rtc 0 --halt-on-invalid --frame-crc --frames $3 --gx-golden \"$4\" --gx-golden-frames $5 \"$6\" && $2 \"$7\" \"$4\" -q" sh
			$<TARGET_FILE:nullGC_headless> "${gv_emu}" ${nf} ${out} ${fr} ${NGC_HB}/${dol} $<TARGET_FILE:gold_replay>)
		set_tests_properties(gold_${t} PROPERTIES LABELS "full;fpga" TIMEOUT 600
			PASS_REGULAR_EXPRESSION "${crc}(.*\n)*gold_replay: .* : 0 mismatches"
			FAIL_REGULAR_EXPRESSION "not implemented;gold_replay: [^\n]* : [1-9][0-9]* mismatches")
	endif()
endforeach()

#the unit test's vectors (tests/gx_golden_test.cpp : tmem loads , conflicts , ci / preloaded maps , blending , copy
#feedback , ZDEAD , peek/poke , reset) replayed
add_test(NAME gold_unit COMMAND sh -c "NGC_GOLD_OUT=\"$3\" $2 \"$1\" gx_golden && $2 \"$4\" \"$3\"" sh
	$<TARGET_FILE:ngc_unit> "${gv_emu}" ${CMAKE_CURRENT_BINARY_DIR}/gold_unit.ngv $<TARGET_FILE:gold_replay>)
set_tests_properties(gold_unit PROPERTIES LABELS "unit;fpga" TIMEOUT 300
	PASS_REGULAR_EXPRESSION "== gx_golden : ok(.*\n)*gold_replay: .* : 0 mismatches"
	FAIL_REGULAR_EXPRESSION "FAIL;gold_replay: [^\n]* : [1-9][0-9]* mismatches")
