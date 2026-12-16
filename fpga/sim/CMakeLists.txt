#verilator bench (docs/fpga/SIM.md) : crl_sim drives the first dut (rtl/ : command fifo , tile buffer clear / fill /
#store , pe) w/ golden vectors through the c model , and w/ random ops vs the model's pe . built only when verilator is
#found (native builds) , ctest labels fpga ; sim
#verilator's config caches VERILATOR_ROOT , which reconfigures warn about w/o this
if(POLICY CMP0144)
	cmake_policy(SET CMP0144 NEW)
endif()
find_package(verilator HINTS $ENV{VERILATOR_ROOT} QUIET)
if(NOT verilator_FOUND)
	message(STATUS "fpga/sim : verilator not found , the bench is not built")
	return()
endif()
message(STATUS "fpga/sim : verilator ${verilator_VERSION}")

set(crl_rtl rtl/crl_fifo.sv rtl/crl_pe.sv rtl/crl_tpe.sv)
add_executable(crl_sim sim.h sim_main.cpp sim_dut.cpp sim_fuzz.cpp)
target_link_libraries(crl_sim PRIVATE fpga_model)
target_include_directories(crl_sim PRIVATE ${CMAKE_SOURCE_DIR}/fpga/model)
verilate(crl_sim SOURCES ${crl_rtl} TOP_MODULE crl_tpe PREFIX Vcrl_tpe
	VERILATOR_ARGS -Wall -Wno-UNUSEDSIGNAL -Wno-UNUSEDPARAM --x-assign fast --x-initial fast)
#verilator's runtime and the verilated c++ are not ours : no warnings for them (ours keep -Wall / -Werror)
get_target_property(crl_srcs crl_sim SOURCES)
foreach(f ${crl_srcs})
	if(NOT f MATCHES "^sim")
		set_source_files_properties(${f} TARGET_DIRECTORY crl_sim PROPERTIES COMPILE_OPTIONS -w)
	endif()
endforeach()
#rtl lint (verilator -Wall) , fails on any warning
add_test(NAME sim_lint COMMAND ${VERILATOR_BIN} --lint-only -Wall -Wno-UNUSEDSIGNAL -Wno-UNUSEDPARAM --top-module crl_tpe ${crl_rtl}
	WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(sim_lint PROPERTIES LABELS "unit;fpga;sim" TIMEOUT 120)

#random ops vs the model's pe
add_test(NAME sim_fuzz COMMAND crl_sim --fuzz 3000)
set_tests_properties(sim_fuzz PROPERTIES LABELS "unit;fpga;sim" TIMEOUT 300 PASS_REGULAR_EXPRESSION "crl_sim fuzz: .* : 0 failures")

#the golden unit test's vectors (tests/gx_golden_test.cpp) through the model + dut
add_test(NAME sim_unit COMMAND sh -c "NGC_GOLD_OUT=\"$2\" \"$1\" gx_golden > /dev/null && \"$3\" \"$2\"" sh
	$<TARGET_FILE:ngc_unit> ${CMAKE_CURRENT_BINARY_DIR}/sim_unit.ngv $<TARGET_FILE:crl_sim>)
set_tests_properties(sim_unit PROPERTIES LABELS "unit;fpga;sim" TIMEOUT 300
	PASS_REGULAR_EXPRESSION "crl_sim: .* : 0 mismatches" FAIL_REGULAR_EXPRESSION "crl_sim: [^\n]* : [1-9][0-9]* mismatches")

#vectors made at test time (never committed) : record 2 frames of a program , run them through the model + dut .
#name : dol , fields , golden frames (skip:count , in xfb copies)
set(NGC_HB ${CMAKE_SOURCE_DIR}/hw-tests/homebrew/bins)
set(sim_progs
	"cube_tex|opengx/cube_tex/cube_tex.dol|31|20:2"
	"fbo|opengx/fbo/fbo.dol|31|20:2"
	"3D_Light1|grrlib/3D_Light1/3D_Light1.dol|31|20:2"
	"240p_menu|240p/240pSuite-1.10b.dol|141|60:2"
)
foreach(e ${sim_progs})
	string(REPLACE "|" ";" e "${e}")
	list(GET e 0 t)
	list(GET e 1 dol)
	list(GET e 2 nf)
	list(GET e 3 fr)
	if(EXISTS ${NGC_HB}/${dol})
		add_test(NAME sim_${t} COMMAND sh -c "\"$1\" --gx-inline --rtc 0 --halt-on-invalid --frames $2 --gx-golden \"$3\" --gx-golden-frames $4 \"$5\" > /dev/null && \"$6\" \"$3\"" sh
			$<TARGET_FILE:nullGC_headless> ${nf} ${CMAKE_CURRENT_BINARY_DIR}/sim_${t}.ngv ${fr} ${NGC_HB}/${dol} $<TARGET_FILE:crl_sim>)
		set_tests_properties(sim_${t} PROPERTIES LABELS "full;fpga;sim" TIMEOUT 600
			PASS_REGULAR_EXPRESSION "crl_sim: .* : 0 mismatches" FAIL_REGULAR_EXPRESSION "crl_sim: [^\n]* : [1-9][0-9]* mismatches")
	endif()
endforeach()
