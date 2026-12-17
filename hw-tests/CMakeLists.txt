#hw-tests: freestanding ppc test DOLs
#standalone: cmake -S hw-tests -B build-hw && cmake --build build-hw
#from the root: add_subdirectory(hw-tests), exports NGC_HW_TEST_DOLS
#every tests/*.S is a test DOL, markers in the source (one per line, anywhere):
#  //ngc-known-fail: 3,7   these check ids fail on nullGC for now (the run fails if the set changes)
#  //ngc-disabled          nullGC run is registered but disabled
#  //ngc-no-oracle         no qemu-ppc -cpu 750 oracle run (paired singles, gekko only ops)
#  //ngc-gcm: [args]       also build <t>.gcm , tools/mkgcm.py [--apploader apploader.elf] [args] <t>.dol <t>.gcm
#                          (apploader.elf from apploader.S + apploader.ld when they exist) , the run boots it
#nullGC run markers (args , expected stdout , frame crcs) : see the root CMakeLists.txt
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
#dols for the wii monitor (wii/wiimon.py run) , they return to it instead of ending on a branch to self
option(NGC_HW_WII "hw-tests: build for the wii monitor" OFF)
if(NGC_HW_WII)
	#ios writes a counter to 0x800031A0 all the time
	list(APPEND T_CFLAGS -DNGC_HW_WII -Wl,--defsym=T_BASE=0x80004000)
endif()
if(T_GCC_NAME MATCHES "powerpc64")
	list(APPEND T_CFLAGS -m32)
endif()

set(T_COMMON ${T_DIR}/test.h ${T_DIR}/t_lib.S)
set(T_DOLS)
set(NGC_HW_TEST_DOLS)

#optional disc image tool + test apploader (the di tests)
set(T_MKGCM ${T_DIR}/tools/mkgcm.py)
set(T_APPLOADER)
if(EXISTS ${T_DIR}/apploader.S)
	set(T_APPLOADER ${T_OUT}/apploader.elf)
	set(t_ld -Wl,-Ttext=0x81200000)
	set(t_ld_dep)
	if(EXISTS ${T_DIR}/apploader.ld)
		set(t_ld -T ${T_DIR}/apploader.ld)
		set(t_ld_dep ${T_DIR}/apploader.ld)
	endif()
	add_custom_command(OUTPUT ${T_APPLOADER}
		COMMAND ${NGC_PPC_GCC} ${T_CFLAGS} -static -no-pie ${t_ld} -Wl,--build-id=none
			-o ${T_APPLOADER} ${T_DIR}/apploader.S
		DEPENDS ${T_DIR}/apploader.S ${t_ld_dep} ${T_DIR}/test.h
		COMMENT "hw-tests: apploader.elf" VERBATIM)
endif()

#local #include "x" files of a test (and theirs) , so editing an .inc or an included .S rebuilds it
function(t_includes src out)
	set(todo ${src})
	set(seen)
	while(todo)
		list(POP_FRONT todo f)
		file(STRINGS ${f} incs REGEX "^[ \t]*#include[ \t]+\"")
		foreach(l ${incs})
			string(REGEX REPLACE "^[ \t]*#include[ \t]+\"([^\"]+)\".*" "\\1" i "${l}")
			set(i ${T_DIR}/${i})
			if(EXISTS ${i} AND NOT i IN_LIST seen)
				list(APPEND seen ${i})
				list(APPEND todo ${i})
			endif()
		endforeach()
	endwhile()
	set(${out} ${seen} PARENT_SCOPE)
endfunction()

foreach(t ${T_TESTS})
	t_includes(${T_DIR}/tests/${t}.S t_inc)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${T_DIR}/tests/${t}.S)
	add_custom_command(OUTPUT ${T_OUT}/${t}.elf
		COMMAND ${NGC_PPC_GCC} ${T_CFLAGS} -static -no-pie -T ${T_DIR}/gc.ld -Wl,--build-id=none
			-o ${T_OUT}/${t}.elf ${T_DIR}/crt0.S ${T_DIR}/t_lib.S ${T_DIR}/tests/${t}.S
		DEPENDS ${T_DIR}/crt0.S ${T_DIR}/gc.ld ${T_DIR}/tests/${t}.S ${T_COMMON} ${t_inc}
		COMMENT "hw-tests: ${t}.elf" VERBATIM)
	add_custom_command(OUTPUT ${T_OUT}/${t}.dol
		COMMAND ${Python3_EXECUTABLE} ${T_DIR}/tools/elf2dol.py ${T_OUT}/${t}.elf ${T_OUT}/${t}.dol
		DEPENDS ${T_OUT}/${t}.elf ${T_DIR}/tools/elf2dol.py
		COMMENT "hw-tests: ${t}.dol" VERBATIM)
	list(APPEND T_DOLS ${T_OUT}/${t}.dol)
	list(APPEND NGC_HW_TEST_DOLS ${T_OUT}/${t}.dol)
	file(STRINGS ${T_DIR}/tests/${t}.S t_no_oracle REGEX "^[ \t]*//ngc-no-oracle")

	#disc image next to the dol
	file(STRINGS ${T_DIR}/tests/${t}.S t_gcm REGEX "^[ \t]*//ngc-gcm(:|$)")
	if(t_gcm AND EXISTS ${T_MKGCM})
		list(GET t_gcm 0 t_gcm)
		string(REGEX REPLACE "^[ \t]*//ngc-gcm:?[ \t]*" "" t_gcm "${t_gcm}")
		separate_arguments(t_gcm UNIX_COMMAND "${t_gcm}")
		set(t_app)
		if(T_APPLOADER)
			set(t_app --apploader ${T_APPLOADER})
		endif()
		add_custom_command(OUTPUT ${T_OUT}/${t}.gcm
			COMMAND ${Python3_EXECUTABLE} ${T_MKGCM} ${t_app} ${t_gcm} ${T_OUT}/${t}.dol ${T_OUT}/${t}.gcm
			DEPENDS ${T_OUT}/${t}.dol ${T_MKGCM} ${T_APPLOADER}
			COMMENT "hw-tests: ${t}.gcm" VERBATIM)
		list(APPEND T_DOLS ${T_OUT}/${t}.gcm)
	endif()

	#same body as a linux ppc32 binary, qemu's 750 model is the oracle for the expected values
	if(NGC_PPC_QEMU AND T_GCC_NAME MATCHES "linux" AND NOT t_no_oracle)
		add_custom_command(OUTPUT ${T_OUT}/${t}_linux.elf
			COMMAND ${NGC_PPC_GCC} ${T_CFLAGS} -O1 -static -no-pie -Wl,--build-id=none
				-o ${T_OUT}/${t}_linux.elf ${T_DIR}/crt0_linux.S ${T_DIR}/t_lib.S ${T_DIR}/tests/${t}.S ${T_DIR}/report_linux.c
			DEPENDS ${T_DIR}/crt0_linux.S ${T_DIR}/report_linux.c ${T_DIR}/tests/${t}.S ${T_COMMON} ${t_inc}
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
