#hw-tests: freestanding ppc test DOLs
#standalone: cmake -S hw-tests -B build-hw && cmake --build build-hw
#from the root: add_subdirectory(hw-tests), exports NGC_HW_TEST_DOLS
#every tests/*.S is a test DOL, markers in the source (one per line, anywhere):
#  //ngc-known-fail: 3,7   these check ids fail on nullGC for now (the run fails if the set changes)
#  //ngc-disabled          nullGC run is registered but disabled
#  //ngc-no-oracle         no qemu-ppc -cpu 750 oracle run (paired singles, gekko only ops)
cmake_minimum_required(VERSION 3.16)
project(ngc_hw_tests NONE)

find_program(NGC_PPC_GCC NAMES powerpc64-linux-gnu-gcc powerpc-linux-gnu-gcc powerpc-eabi-gcc
	HINTS $ENV{DEVKITPPC}/bin)
find_program(NGC_PPC_QEMU NAMES qemu-ppc-static qemu-ppc)
find_package(Python3 COMPONENTS Interpreter)

if(NOT NGC_PPC_GCC OR NOT Python3_Interpreter_FOUND)
	message(WARNING "hw-tests: need a ppc cross gcc (NGC_PPC_GCC) and python3, skipping")
	return()
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
	enable_testing()
endif()

set(T_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(T_OUT ${CMAKE_CURRENT_BINARY_DIR})

file(GLOB T_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.S)
list(SORT T_SRCS)
set(T_TESTS)
foreach(src ${T_SRCS})
	get_filename_component(t ${src} NAME_WE)
	list(APPEND T_TESTS ${t})
endforeach()

set(T_CFLAGS -mcpu=750 -mbig-endian -ffreestanding -nostdlib -fno-pic -fno-builtin -fno-stack-protector
	-Wa,-mregnames -Wa,--noexecstack -I${T_DIR})
#hw-tests/bins must be byte identical across checkouts
list(APPEND T_CFLAGS -ffile-prefix-map=${T_DIR}=. -ffile-prefix-map=${T_OUT}=.)
get_filename_component(T_GCC_NAME ${NGC_PPC_GCC} NAME)
if(T_GCC_NAME MATCHES "powerpc64")
	list(APPEND T_CFLAGS -m32)
endif()

set(T_COMMON ${T_DIR}/test.h ${T_DIR}/t_lib.S)
set(T_DOLS)
set(NGC_HW_TEST_DOLS)

foreach(t ${T_TESTS})
	add_custom_command(OUTPUT ${T_OUT}/${t}.elf
		COMMAND ${NGC_PPC_GCC} ${T_CFLAGS} -static -no-pie -T ${T_DIR}/gc.ld -Wl,--build-id=none
			-o ${T_OUT}/${t}.elf ${T_DIR}/crt0.S ${T_DIR}/t_lib.S ${T_DIR}/tests/${t}.S
		DEPENDS ${T_DIR}/crt0.S ${T_DIR}/gc.ld ${T_DIR}/tests/${t}.S ${T_COMMON}
		COMMENT "hw-tests: ${t}.elf" VERBATIM)
	add_custom_command(OUTPUT ${T_OUT}/${t}.dol
		COMMAND ${Python3_EXECUTABLE} ${T_DIR}/tools/elf2dol.py ${T_OUT}/${t}.elf ${T_OUT}/${t}.dol
		DEPENDS ${T_OUT}/${t}.elf ${T_DIR}/tools/elf2dol.py
		COMMENT "hw-tests: ${t}.dol" VERBATIM)
	list(APPEND T_DOLS ${T_OUT}/${t}.dol)
	list(APPEND NGC_HW_TEST_DOLS ${T_OUT}/${t}.dol)
	file(STRINGS ${T_DIR}/tests/${t}.S t_no_oracle REGEX "^[ \t]*//ngc-no-oracle")

	#same body as a linux ppc32 binary, qemu's 750 model is the oracle for the expected values
	if(NGC_PPC_QEMU AND T_GCC_NAME MATCHES "linux" AND NOT t_no_oracle)
		add_custom_command(OUTPUT ${T_OUT}/${t}_linux.elf
			COMMAND ${NGC_PPC_GCC} ${T_CFLAGS} -O1 -static -no-pie -Wl,--build-id=none
				-o ${T_OUT}/${t}_linux.elf ${T_DIR}/crt0_linux.S ${T_DIR}/t_lib.S ${T_DIR}/tests/${t}.S ${T_DIR}/report_linux.c
			DEPENDS ${T_DIR}/crt0_linux.S ${T_DIR}/report_linux.c ${T_DIR}/tests/${t}.S ${T_COMMON}
			COMMENT "hw-tests: ${t}_linux.elf" VERBATIM)
		list(APPEND T_DOLS ${T_OUT}/${t}_linux.elf)
		add_test(NAME hw_oracle_${t} COMMAND ${NGC_PPC_QEMU} -cpu 750 ${T_OUT}/${t}_linux.elf)
		set_tests_properties(hw_oracle_${t} PROPERTIES LABELS full)
	endif()
endforeach()

add_custom_target(hw_tests ALL DEPENDS ${T_DOLS})

if(NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
	set(NGC_HW_TEST_DOLS ${NGC_HW_TEST_DOLS} PARENT_SCOPE)
endif()
