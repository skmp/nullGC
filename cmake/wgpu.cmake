#wgpu-native (MIT/Apache-2.0) for the webgpu gx backend , fetched at configure time , never vendored :
#the pinned release zip (sha256 checked) , cached in $NGC_WGPU_CACHE , ~/.cache/nullgc or the build dir ,
#unpacked into the build dir . -DNGC_WGPU_DIR=dir : an unpacked release (include/webgpu/webgpu.h , lib/) , no download
#only the standard webgpu.h is used (not wgpu.h) , so the backend also builds against other implementations
#defines the imported target ngc_wgpu
set(NGC_WGPU_VER v29.0.1.1)
set(NGC_WGPU_SHA256 95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a)
set(NGC_WGPU_ZIP wgpu-linux-x86_64-release.zip)
set(NGC_WGPU_URL https://github.com/gfx-rs/wgpu-native/releases/download/${NGC_WGPU_VER}/${NGC_WGPU_ZIP})

set(NGC_WGPU_DIR "" CACHE PATH "unpacked wgpu-native release (offline builds) , empty : download ${NGC_WGPU_VER}")

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$"
	OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
	message(FATAL_ERROR "NGC_GX_WEBGPU: only linux x86-64 (64 bit pointers) is wired up (${CMAKE_SYSTEM_NAME} ${CMAKE_SYSTEM_PROCESSOR} , ${CMAKE_SIZEOF_VOID_P} byte pointers)")
endif()

set(w_dir "${NGC_WGPU_DIR}")
if(NOT w_dir)
	if(DEFINED ENV{NGC_WGPU_CACHE})
		set(w_cache "$ENV{NGC_WGPU_CACHE}")
	elseif(DEFINED ENV{HOME} AND IS_DIRECTORY "$ENV{HOME}")
		set(w_cache "$ENV{HOME}/.cache/nullgc")
	else()
		set(w_cache "${CMAKE_BINARY_DIR}/dl")
	endif()
	set(w_zip "${w_cache}/wgpu-native-${NGC_WGPU_VER}-${NGC_WGPU_ZIP}")
	set(w_ok OFF)
	if(EXISTS "${w_zip}")
		file(SHA256 "${w_zip}" h)
		if(h STREQUAL NGC_WGPU_SHA256)
			set(w_ok ON)
		endif()
	endif()
	if(NOT w_ok)
		message(STATUS "wgpu-native ${NGC_WGPU_VER} : downloading ${NGC_WGPU_URL}")
		file(MAKE_DIRECTORY "${w_cache}")
		file(DOWNLOAD "${NGC_WGPU_URL}" "${w_zip}.part" EXPECTED_HASH SHA256=${NGC_WGPU_SHA256} STATUS st TLS_VERIFY ON)
		list(GET st 0 rc)
		if(NOT rc EQUAL 0)
			file(REMOVE "${w_zip}.part")
			message(FATAL_ERROR "wgpu-native download failed (${st}) , get ${NGC_WGPU_URL} (sha256 ${NGC_WGPU_SHA256}) "
				"and unpack it , then -DNGC_WGPU_DIR=that dir")
		endif()
		file(RENAME "${w_zip}.part" "${w_zip}")
	endif()
	set(w_dir "${CMAKE_BINARY_DIR}/wgpu-native-${NGC_WGPU_VER}")
	if(NOT EXISTS "${w_dir}/.sha256" OR NOT EXISTS "${w_dir}/include/webgpu/webgpu.h")
		file(REMOVE_RECURSE "${w_dir}")
		file(MAKE_DIRECTORY "${w_dir}")
		execute_process(COMMAND ${CMAKE_COMMAND} -E tar xf "${w_zip}" WORKING_DIRECTORY "${w_dir}" RESULT_VARIABLE rc)
		if(NOT rc EQUAL 0)
			message(FATAL_ERROR "wgpu-native : can't unpack ${w_zip}")
		endif()
		file(WRITE "${w_dir}/.sha256" "${NGC_WGPU_SHA256}\n")
	endif()
endif()

if(NOT EXISTS "${w_dir}/include/webgpu/webgpu.h" OR NOT EXISTS "${w_dir}/lib/libwgpu_native.a")
	message(FATAL_ERROR "NGC_WGPU_DIR=${w_dir} : no include/webgpu/webgpu.h + lib/libwgpu_native.a")
endif()
message(STATUS "wgpu-native : ${w_dir}")

add_library(ngc_wgpu STATIC IMPORTED)
set_target_properties(ngc_wgpu PROPERTIES
	IMPORTED_LOCATION "${w_dir}/lib/libwgpu_native.a"
	INTERFACE_INCLUDE_DIRECTORIES "${w_dir}/include"
	INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${w_dir}/include"
	INTERFACE_LINK_LIBRARIES "m;dl;Threads::Threads")
