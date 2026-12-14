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

add_compile_options(-Wall -fno-strict-aliasing)
if(NGC_WERROR)
	add_compile_options(-Werror)
endif()

file(GLOB_RECURSE NGC_CORE_SRC CONFIGURE_DEPENDS
	src/gc/*.cpp src/gc/*.h src/platform/*.cpp src/platform/*.h)
list(FILTER NGC_CORE_SRC EXCLUDE REGEX "/gc/gekko/rec_v1/")
list(APPEND NGC_CORE_SRC src/stdclass.cpp src/stdclass.h src/types.h src/basic_types.h)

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
	file(GLOB NGC_HW_TEST_SMOKE_DOLS CONFIGURE_DEPENDS ${NGC_HW_BINS}/smoke_*.dol)
	file(GLOB NGC_HW_TEST_EXT_DOLS CONFIGURE_DEPENDS ${NGC_HW_BINS}/ext_*.dol)
endif()
if(NOT NGC_HW_TEST_SMOKE_DOLS)
	message(STATUS "no hw_ tests: needs a ppc cross gcc or hw-tests/bins (git submodule update --init)")
endif()
if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR)
	#known failures from phase 2 cpu bugs (marked bug: in the test sources), the run fails if the set changes
	set(NGC_KNOWN_smoke_alu 57,62,64,74)	#mulhw zero extends, addic writes ra, subfic simm -1 loses CA
	set(NGC_KNOWN_smoke_branch 10,17)		#bdz, bcl not taken doesn't set LR
	set(NGC_KNOWN_smoke_ldst 23)			#lbzx uses d instead of rb
	foreach(dol ${NGC_HW_TEST_SMOKE_DOLS})
		get_filename_component(t ${dol} NAME_WE)
		if(NGC_KNOWN_${t})
			add_test(NAME hw_${t} COMMAND nullGC_headless --test --known-fail ${NGC_KNOWN_${t}} ${dol})
		else()
			add_test(NAME hw_${t} COMMAND nullGC_headless --test ${dol})
		endif()
		set_tests_properties(hw_${t} PROPERTIES LABELS smoke)
	endforeach()
	#ext tests need phase 2 ops, they stop at the first missing one
	foreach(dol ${NGC_HW_TEST_EXT_DOLS})
		get_filename_component(t ${dol} NAME_WE)
		add_test(NAME hw_${t} COMMAND nullGC_headless --test ${dol})
		set_tests_properties(hw_${t} PROPERTIES DISABLED TRUE LABELS full)
	endforeach()

	#homebrew (hw-tests/homebrew/bins submodule) , runs until the known stop , a crash , a non zero exit or a new stop fails
	#only covers the loader + startup up to the first rfi for now (~30 ops into swiss)
	set(NGC_HB ${CMAKE_SOURCE_DIR}/hw-tests/homebrew/bins)
	set(NGC_HB_240p 240p/240pSuite-1.10b.dol "rfi : 0x4C000064 @ 0x80008324 not implemented")
	set(NGC_HB_swiss swiss/swiss_r2174.dol "rfi : 0x4C000064 @ 0x802C7F10 not implemented")
	foreach(t 240p swiss)
		list(GET NGC_HB_${t} 0 dol)
		list(GET NGC_HB_${t} 1 stop)
		if(EXISTS ${NGC_HB}/${dol})
			#PASS_REGULAR_EXPRESSION ignores the exit code , the wrapper prints it
			add_test(NAME hb_${t} COMMAND sh -c "\"$@\"; r=$?; [ $r = 0 ] || echo \"hb: exit $r\"" sh
				${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:nullGC_headless> --max-cycles 1000000 ${NGC_HB}/${dol})
			set_tests_properties(hb_${t} PROPERTIES LABELS full TIMEOUT 30
				PASS_REGULAR_EXPRESSION "\n${stop}\n.*\ncpu term" FAIL_REGULAR_EXPRESSION "hb: exit")
		endif()
	endforeach()
endif()
