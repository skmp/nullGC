#nullGC
#cmake -B build && cmake --build build -j && ctest --test-dir build
cmake_minimum_required(VERSION 3.16)
project(nullGC C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

find_package(SDL2 QUIET)
find_program(NGC_PPC_GCC NAMES powerpc64-linux-gnu-gcc powerpc-linux-gnu-gcc powerpc-eabi-gcc
	HINTS $ENV{DEVKITPPC}/bin)
find_package(Python3 COMPONENTS Interpreter)

set(NGC_SDL_DEFAULT OFF)
if(SDL2_FOUND)
	set(NGC_SDL_DEFAULT ON)
endif()
set(NGC_HW_TESTS_DEFAULT OFF)
if(NGC_PPC_GCC AND Python3_Interpreter_FOUND)
	set(NGC_HW_TESTS_DEFAULT ON)
endif()

option(NGC_DYNAREC "build rec_v1 + il (x86-32 msvc only, does not build yet)" OFF)
option(NGC_FRONTEND_SDL "SDL2 frontend (nullGC)" ${NGC_SDL_DEFAULT})
option(NGC_HW_TESTS "build hw-tests/ DOLs, needs a ppc cross gcc" ${NGC_HW_TESTS_DEFAULT})
#AUTO: the hw-tests/bins DOLs when not building them , re-checked every configure
get_property(ngc_t CACHE NGC_HW_TESTS_PREBUILT PROPERTY TYPE)
if(ngc_t STREQUAL "BOOL")
	set(NGC_HW_TESTS_PREBUILT AUTO CACHE STRING "" FORCE)	#was an option
endif()
set(NGC_HW_TESTS_PREBUILT AUTO CACHE STRING "run the hw_ tests on the hw-tests/bins DOLs (AUTO/ON/OFF)")
set_property(CACHE NGC_HW_TESTS_PREBUILT PROPERTY STRINGS AUTO ON OFF)
set(NGC_HW_BINS ${CMAKE_SOURCE_DIR}/hw-tests/bins)
set(NGC_HW_PREBUILT OFF)
if(NGC_HW_TESTS_PREBUILT STREQUAL "AUTO")
	if(NOT NGC_HW_TESTS AND EXISTS ${NGC_HW_BINS}/smoke_alu.dol)
		set(NGC_HW_PREBUILT ON)
	endif()
elseif(NGC_HW_TESTS_PREBUILT)
	set(NGC_HW_PREBUILT ON)
endif()
set(NGC_FASTMEM_DEFAULT ON)
if(PSL1GHT OR EMSCRIPTEN)
	set(NGC_FASTMEM_DEFAULT OFF)
endif()
option(NGC_FASTMEM_WINDOW "reserve the 512MB guest physical window (needs mmap PROT_NONE)" ${NGC_FASTMEM_DEFAULT})
option(NGC_WERROR "warnings are errors (ci)" OFF)
#webgpu gx backend (src/gc/gx/webgpu , --gx-backend webgpu / sw+webgpu) , fetches wgpu-native (cmake/wgpu.cmake)
option(NGC_GX_WEBGPU "webgpu gx backend (wgpu-native , linux x86-64 only)" OFF)

#no fma contraction : gekko fp results must not depend on the host having fma (ppc64 , armv8)
add_compile_options(-Wall -fno-strict-aliasing -ffp-contract=off)
if(NGC_WERROR)
	add_compile_options(-Werror)
endif()

file(GLOB_RECURSE NGC_CORE_SRC CONFIGURE_DEPENDS
	src/gc/*.cpp src/gc/*.h src/platform/*.cpp src/platform/*.h)
list(FILTER NGC_CORE_SRC EXCLUDE REGEX "/gc/gekko/rec_v1/")
if(NOT NGC_GX_WEBGPU)
	list(FILTER NGC_CORE_SRC EXCLUDE REGEX "/gc/gx/webgpu/")
endif()
list(APPEND NGC_CORE_SRC src/stdclass.cpp src/stdclass.h src/types.h src/basic_types.h)

#ipl rom fonts (tools/iplfont) , the committed yay0 blobs as c arrays , under the fonts' licenses (NOTICE)
set(f_note_ansi "DejaVu Sans 2.37 , (c) 2003 Bitstream , Inc. , Bitstream Vera license (tools/iplfont/LICENSE.DejaVu)")
set(f_note_sjis "Noto Sans JP 2.004 , (c) 2014-2021 Adobe , SIL OFL 1.1 (tools/iplfont/LICENSE.NotoSansJP) , + 1 DejaVu Sans glyph (U+2252 , LICENSE.DejaVu)")
foreach(f ansi sjis)
	set(f_bin ${CMAKE_SOURCE_DIR}/src/gc/exi/iplfont_${f}.bin)
	set(f_cpp ${CMAKE_BINARY_DIR}/gen/iplfont_${f}.cpp)
	add_custom_command(OUTPUT ${f_cpp}
		COMMAND ${CMAKE_COMMAND} -DIN=${f_bin} -DOUT=${f_cpp} -DNAME=iplfont_${f} "-DNOTE=font data , not MIT (see NOTICE) : ${f_note_${f}}" -P ${CMAKE_SOURCE_DIR}/cmake/bin2c.cmake
		DEPENDS ${f_bin} ${CMAKE_SOURCE_DIR}/cmake/bin2c.cmake
		COMMENT "iplfont_${f}.cpp" VERBATIM)
	list(APPEND NGC_CORE_SRC ${f_cpp})
endforeach()

#webgpu backend shaders : one source , the module files in this order (wgsl/common.wgsl explains the split)
if(NGC_GX_WEBGPU)
	set(w_names common raster tex tev pe copy main)
	set(w_files)
	foreach(n ${w_names})
		list(APPEND w_files ${CMAKE_SOURCE_DIR}/src/gc/gx/webgpu/wgsl/${n}.wgsl)
	endforeach()
	string(REPLACE ";" "|" w_in "${w_files}")
	set(w_cpp ${CMAKE_BINARY_DIR}/gen/wg_wgsl.cpp)
	add_custom_command(OUTPUT ${w_cpp}
		COMMAND ${CMAKE_COMMAND} "-DIN=${w_in}" -DOUT=${w_cpp} -DNAME=wg_wgsl -P ${CMAKE_SOURCE_DIR}/cmake/wgsl2c.cmake
		DEPENDS ${w_files} ${CMAKE_SOURCE_DIR}/cmake/wgsl2c.cmake ${CMAKE_SOURCE_DIR}/cmake/bin2c.cmake
		COMMENT "wg_wgsl.cpp" VERBATIM)
	list(APPEND NGC_CORE_SRC ${w_cpp})
	include(cmake/wgpu.cmake)
endif()

if(NGC_DYNAREC)
	message(WARNING "NGC_DYNAREC: rec_v1/il are still x86-32 msvc code and will not build")
	file(GLOB NGC_REC_SRC src/gc/gekko/rec_v1/*.cpp src/il/*.cpp)
	list(APPEND NGC_CORE_SRC ${NGC_REC_SRC})
endif()

find_package(Threads REQUIRED)

add_library(ngc_core STATIC ${NGC_CORE_SRC})
target_include_directories(ngc_core PUBLIC src)
target_link_libraries(ngc_core PUBLIC Threads::Threads)
if(NGC_DYNAREC)
	target_compile_definitions(ngc_core PUBLIC NGC_DYNAREC=1)
endif()
if(NGC_FASTMEM_WINDOW)
	target_compile_definitions(ngc_core PUBLIC NGC_FASTMEM_WINDOW=1)
endif()
if(NGC_GX_WEBGPU)
	target_compile_definitions(ngc_core PUBLIC NGC_GX_WEBGPU=1)
	target_link_libraries(ngc_core PUBLIC ngc_wgpu)
endif()

add_executable(nullGC_headless src/nullGC.cpp)
target_link_libraries(nullGC_headless ngc_core)

if(NGC_FRONTEND_SDL)
	if(NOT SDL2_FOUND)
		message(FATAL_ERROR "NGC_FRONTEND_SDL needs SDL2")
	endif()
	add_executable(nullGC src/nullGC.cpp src/frontend/sdl/sdl_frontend.cpp src/frontend/sdl/sdl_frontend.h)
	target_compile_definitions(nullGC PRIVATE NGC_FRONTEND_SDL=1)
	if(TARGET SDL2::SDL2)
		target_link_libraries(nullGC ngc_core SDL2::SDL2)
	else()
		target_include_directories(nullGC PRIVATE ${SDL2_INCLUDE_DIRS})
		target_link_libraries(nullGC ngc_core ${SDL2_LIBRARIES})
	endif()
endif()

#tests
enable_testing()

if(Python3_Interpreter_FOUND)
	add_test(NAME ovh_check COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/ovh/ovh.py --check)
	set_tests_properties(ovh_check PROPERTIES LABELS "full;lint")
	#reference models behind hw-test expectations (frame crcs etc) , hw-tests/tools/*_ref.py --check
	file(GLOB NGC_REF_PY CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/hw-tests/tools/*_ref.py)
	foreach(r ${NGC_REF_PY})
		get_filename_component(n ${r} NAME_WE)
		add_test(NAME ${n} COMMAND ${Python3_EXECUTABLE} ${r} --check)
		set_tests_properties(${n} PROPERTIES LABELS "full;lint")
	endforeach()
	#ipl fonts : yay0 , the committed blobs (+ fresh renders w/ the pinned pillow and fonts , skipped otherwise)
	add_test(NAME iplfont_test COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/iplfont/test_iplfont.py)
	set_tests_properties(iplfont_test PROPERTIES LABELS "full;lint")
endif()

#clang-format check , only w/ the pinned 23.1.5
find_program(NGC_CLANG_FORMAT NAMES clang-format)
if(NGC_CLANG_FORMAT)
	execute_process(COMMAND ${NGC_CLANG_FORMAT} --version OUTPUT_VARIABLE ngc_cf_ver)
	if(ngc_cf_ver MATCHES " 23\\.1\\.5")
		add_test(NAME format_check COMMAND sh ${CMAKE_SOURCE_DIR}/scripts/format_check.sh ${NGC_CLANG_FORMAT})
		set_tests_properties(format_check PROPERTIES LABELS "full;lint")
	endif()
endif()

#unit tests , tests/*.cpp -> ngc_unit
if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
	add_subdirectory(tests)
endif()

#decoder fuzz vs linear scan, built w/ the target compiler
if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
	add_executable(ovh_test_decode ovh/test_decode.c)
	target_include_directories(ovh_test_decode PRIVATE src/gc/gekko)
	add_test(NAME ovh_decode COMMAND ovh_test_decode 1000000)
	set_tests_properties(ovh_decode PROPERTIES LABELS smoke)
endif()

#hw-tests DOLs , built from source or the prebuilt ones in the hw-tests/bins submodule
if(NGC_HW_TESTS)
	add_subdirectory(hw-tests)
endif()
if(NGC_HW_PREBUILT)
	file(GLOB NGC_HW_TEST_DOLS CONFIGURE_DEPENDS ${NGC_HW_BINS}/*.dol)
endif()
if(NOT NGC_HW_TEST_DOLS)
	message(STATUS "no hw_ tests: needs a ppc cross gcc or hw-tests/bins (git submodule update --init)")
endif()
if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
	#one hw_<t> per DOL , markers in hw-tests/tests/<t>.S (see hw-tests/CMakeLists.txt) , one per line:
	#  //ngc-known-fail: ids        known failing checks (or NGC_KNOWN_<t> here) , the run fails if the set changes
	#  //ngc-disabled               registered but not run
	#  //ngc-args: <args>           extra nullGC_headless args (several lines add up)
	#  //ngc-expect-stdout: <re>    the output must match the (cmake) regex , each line one more regex
	#  //ngc-frame-crc: <field> <crc>  w/ --frame-crc , field <field> must have crc <crc> (several lines ok)
	#  //ngc-gcm: [args]            boots <t>.gcm (built next to the DOL) w/ --disc instead of the DOL
	#  //ngc-gcm-with-dol           ngc-gcm , but boot the DOL w/ the disc inserted
	#the last four run through hw-tests/run_test.cmake , the exit code still has to be the --test pass (0)
	foreach(dol ${NGC_HW_TEST_DOLS})
		get_filename_component(t ${dol} NAME_WE)
		get_filename_component(t_dir ${dol} DIRECTORY)
		set(t_src ${CMAKE_SOURCE_DIR}/hw-tests/tests/${t}.S)
		set(t_known ${NGC_KNOWN_${t}})
		set(t_disabled)
		set(t_wrap)
		set(t_gcm)
		set(t_gcm_dol)
		if(EXISTS ${t_src})
			file(STRINGS ${t_src} t_kf REGEX "^[ \t]*//ngc-known-fail:")
			foreach(l ${t_kf})
				string(REGEX MATCH "//ngc-known-fail:[ \t]*([0-9,]*)" l "${l}")
				set(l "${CMAKE_MATCH_1}")
				if(t_known AND l)
					set(t_known "${t_known},${l}")
				elseif(l)
					set(t_known "${l}")
				endif()
			endforeach()
			file(STRINGS ${t_src} t_disabled REGEX "^[ \t]*//ngc-disabled")
			file(STRINGS ${t_src} t_wrap REGEX "^[ \t]*//ngc-(args|expect-stdout|frame-crc|gcm)")
			file(STRINGS ${t_src} t_gcm REGEX "^[ \t]*//ngc-gcm(:|$)")
			file(STRINGS ${t_src} t_gcm_dol REGEX "^[ \t]*//ngc-gcm-with-dol")
		endif()
		if(t_gcm_dol)
			set(t_gcm ON)
		endif()
		#disc image missing (no mkgcm.py / not in bins) : registered , disabled
		if(t_gcm AND NOT EXISTS ${t_dir}/${t}.gcm AND NOT NGC_HW_TESTS)
			set(t_disabled ON)
		elseif(t_gcm AND NGC_HW_TESTS AND NOT EXISTS ${CMAKE_SOURCE_DIR}/hw-tests/tools/mkgcm.py)
			set(t_disabled ON)
		endif()
		if(t_wrap)
			string(REPLACE ";" "|" t_emu "${CMAKE_CROSSCOMPILING_EMULATOR}")
			set(t_disc)
			if(t_gcm)
				set(t_disc ${t_dir}/${t}.gcm)
			endif()
			add_test(NAME hw_${t} COMMAND ${CMAKE_COMMAND} -DNGC_EXE=$<TARGET_FILE:nullGC_headless> "-DNGC_EMU=${t_emu}"
				-DNGC_SRC=${t_src} -DNGC_DOL=${dol} -DNGC_DISC=${t_disc} -DNGC_DISC_DOL=${t_gcm_dol} -DNGC_KNOWN=${t_known}
				-P ${CMAKE_SOURCE_DIR}/hw-tests/run_test.cmake)
		elseif(t_known)
			add_test(NAME hw_${t} COMMAND nullGC_headless --test --known-fail ${t_known} ${dol})
		else()
			add_test(NAME hw_${t} COMMAND nullGC_headless --test ${dol})
		endif()
		if(t_disabled)
			set_tests_properties(hw_${t} PROPERTIES DISABLED TRUE LABELS full)
		else()
			set_tests_properties(hw_${t} PROPERTIES LABELS smoke)
		endif()
		#webgpu builds : every gx test again on the webgpu backend (_webgpu) and the compare backend (_cmp , efbs
		#compared after every draw/op/sync) , same expectations , skipped w/o an adapter
		if(NGC_GX_WEBGPU AND t MATCHES "^gx_" AND NOT t_disabled)
			foreach(wb webgpu cmp)
				set(wa webgpu)
				if(wb STREQUAL cmp)
					set(wa sw+webgpu --gx-compare every)
				endif()
				if(t_wrap)
					string(REPLACE ";" "|" wx "${wa}")
					add_test(NAME hw_${t}_${wb} COMMAND ${CMAKE_COMMAND} -DNGC_EXE=$<TARGET_FILE:nullGC_headless> "-DNGC_EMU=${t_emu}"
						-DNGC_SRC=${t_src} -DNGC_DOL=${dol} -DNGC_DISC=${t_disc} -DNGC_DISC_DOL=${t_gcm_dol} -DNGC_KNOWN=${t_known}
						"-DNGC_XARGS=--gx-backend|${wx}" -P ${CMAKE_SOURCE_DIR}/hw-tests/run_test.cmake)
				elseif(t_known)
					add_test(NAME hw_${t}_${wb} COMMAND nullGC_headless --test --known-fail ${t_known} --gx-backend ${wa} ${dol})
				else()
					add_test(NAME hw_${t}_${wb} COMMAND nullGC_headless --test --gx-backend ${wa} ${dol})
				endif()
				set_tests_properties(hw_${t}_${wb} PROPERTIES LABELS webgpu SKIP_REGULAR_EXPRESSION "gx: webgpu: no adapter"
					FAIL_REGULAR_EXPRESSION "gx-compare: first mismatch;gx: webgpu: error;gx: webgpu: device lost")
			endforeach()
		endif()
	endforeach()

	#homebrew (hw-tests/homebrew/bins submodule) , runs N cycles w/ --trace-mmio , passes if the last hw register access
	#before the end is the expected one (a stable spin) and nothing invalid/unimplemented ran ; a crash or non zero exit fails
	#240p : libogc init (pi/exi/dsp/ar/si) , vi init , si poll setup (0x6430 , ~24M cycles) , then the main thread is silent
	#while the vi retrace handler runs every field (di1 ack) ; checked at 32M after a full retrace following the si setup.
	#later (~140M , field 17) gx init ends with a draw done (bp 0x45 = 2 via the gather pipe) , the gx consumer raises pe finish
	#and it goes on drawing frames (draw done + pe isr each frame) ; inline here , hb_240p_menu_threaded runs the gx thread
	#swiss : loader stub (gc check : the pi bus error on 0x10000000) , rfi to real mode , dsp reset ,
	#then the lzma unpack (~300M cycles , silent) , checked early in the unpack. past it (~400M+) swiss runs dsp/si/vi init ,
	#clears its xfb (black fields from ~field 52) and probes si channels every retrace
	set(NGC_HB ${CMAKE_SOURCE_DIR}/hw-tests/homebrew/bins)
	set(NGC_HB_240p 240p/240pSuite-1.10b.dol 32000000 "mmio: w32 0xCC006430 = 0xF60280\n.*\nmmio: w16 0xCC002034 = 0x1001\nmmio: r16 0xCC002038 = 0x0\nmmio: r16 0xCC00203C = 0x0\nmmio: r16 0xCC00203C = 0x0")
	set(NGC_HB_swiss swiss/swiss_r2174.dol 1000000 "mmio: r32 0x0C005008 = 0x[0-9A-F]+")
	foreach(t 240p swiss)
		list(GET NGC_HB_${t} 0 dol)
		list(GET NGC_HB_${t} 1 cycles)
		list(GET NGC_HB_${t} 2 stop)
		if(EXISTS ${NGC_HB}/${dol})
			#PASS_REGULAR_EXPRESSION ignores the exit code , the wrapper prints it
			add_test(NAME hb_${t} COMMAND sh -c "\"$@\"; r=$?; [ $r = 0 ] || echo \"hb: exit $r\"" sh
				${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:nullGC_headless> --gx-inline --trace-mmio --halt-on-invalid --max-cycles ${cycles} ${NGC_HB}/${dol})
			set_tests_properties(hb_${t} PROPERTIES LABELS full TIMEOUT 60
				PASS_REGULAR_EXPRESSION "\n${stop}\ncpu thread term" FAIL_REGULAR_EXPRESSION "hb: exit;not implemented")
		endif()
	endforeach()
	#240p rendered through gx (sw backend) : field 120 is the "presents" fade , the menu is up and still from field 139
	#(tens of seconds native , minutes under qemu or a sanitizer) . the threaded run must give the same fields at the same numbers
	#(the cpu syncs w/ the gx thread at every point it can observe it)
	if(EXISTS ${NGC_HB}/240p/240pSuite-1.10b.dol)
		#(the native timeout has room for loaded machines , the run is ~40 s on one)
		set(t_tmo 180)
		set(w_tmo 600)
		if(CMAKE_CROSSCOMPILING_EMULATOR OR CMAKE_CXX_FLAGS MATCHES "sanitize")
			set(t_tmo 600)
			set(w_tmo 3600)
		endif()
		foreach(m inline threaded)
			set(n hb_240p_menu)
			set(a --gx-inline)
			if(m STREQUAL threaded)
				set(n hb_240p_menu_threaded)
				set(a)
			endif()
			add_test(NAME ${n} COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:nullGC_headless> ${a}
				--halt-on-invalid --frame-crc --frames 141 ${NGC_HB}/240p/240pSuite-1.10b.dol)
			set_tests_properties(${n} PROPERTIES LABELS full TIMEOUT ${t_tmo}
				PASS_REGULAR_EXPRESSION "vi: field 120 crc 0xDBE4B19D\n(.*\n)*vi: field 139 crc 0x687136A3\n(.*\n)*vi: field 140 crc 0x687136A3\n"
				FAIL_REGULAR_EXPRESSION "not implemented")
			#the same frames from the webgpu backend (_webgpu) and the compare backend (_cmp , efbs compared after every
			#draw/op/sync)
			if(NGC_GX_WEBGPU)
				foreach(wb webgpu cmp)
					set(wa webgpu)
					if(wb STREQUAL cmp)
						set(wa sw+webgpu --gx-compare every)
					endif()
					add_test(NAME ${n}_${wb} COMMAND $<TARGET_FILE:nullGC_headless> ${a} --gx-backend ${wa}
						--halt-on-invalid --frame-crc --frames 141 ${NGC_HB}/240p/240pSuite-1.10b.dol)
					set_tests_properties(${n}_${wb} PROPERTIES LABELS webgpu TIMEOUT ${w_tmo}
						PASS_REGULAR_EXPRESSION "vi: field 120 crc 0xDBE4B19D\n(.*\n)*vi: field 139 crc 0x687136A3\n(.*\n)*vi: field 140 crc 0x687136A3\n"
						FAIL_REGULAR_EXPRESSION "not implemented;gx-compare: first mismatch;gx: webgpu: error;gx: webgpu: device lost" SKIP_REGULAR_EXPRESSION "gx: webgpu: no adapter")
				endforeach()
			endif()
		endforeach()
	endif()
endif()
