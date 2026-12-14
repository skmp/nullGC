#32-bit x86 , pointer size cleanliness proxy for the 32-bit targets (needs gcc multilib)
#cmake -B build-i686 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/i686-linux.cmake
set(CMAKE_C_FLAGS_INIT "-m32")
set(CMAKE_CXX_FLAGS_INIT "-m32")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-m32")
set(CMAKE_LIBRARY_ARCHITECTURE i386-linux-gnu)
#no 32-bit sdl2 dev package usually
set(NGC_FRONTEND_SDL OFF CACHE BOOL "")
