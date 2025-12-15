include(FetchContent)

message(STATUS "Downloading MetaMod...")
FetchContent_Declare(
	metamod
	GIT_REPOSITORY https://github.com/alliedmodders/metamod-source.git
	GIT_TAG        master
	GIT_SHALLOW    1
)
message(STATUS "Downloading SourceMod...")
FetchContent_Declare(
	sourcemod
	GIT_REPOSITORY https://github.com/alliedmodders/sourcemod.git
	GIT_TAG        master
	GIT_SHALLOW    1
)
message(STATUS "Downloading TF2 SDK...")
FetchContent_Declare(
	hl2sdk
	GIT_REPOSITORY https://github.com/alliedmodders/hl2sdk.git
	GIT_TAG        tf2
	GIT_SHALLOW    1
)
FetchContent_MakeAvailable(metamod sourcemod hl2sdk)

if(WIN32)
	if(CMAKE_SIZEOF_VOID_P EQUAL 4)
		set(SDK_LIBRARY_DIR "${hl2sdk_SOURCE_DIR}/lib/public/x86")
		if(SMEXTENSION_WITH_PROTOBUF)
			message(FATAL_ERROR "Valve did not provide 32bit protobuf binaries")
		endif()
	elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
		set(SDK_LIBRARY_DIR "${hl2sdk_SOURCE_DIR}/lib/public/x64")
		if(SMEXTENSION_WITH_PROTOBUF)
			set(PROTOBUF_LIBRARY_DIR "${hl2sdk_SOURCE_DIR}/thirdparty/protobuf-2.6.1/bin/win64/2015/staticcrt/release")
		endif()
	endif()
elseif(UNIX)
	if(CMAKE_SIZEOF_VOID_P EQUAL 4)
		set(SDK_LIBRARY_DIR "${hl2sdk_SOURCE_DIR}/lib/public/linux")
		if(SMEXTENSION_WITH_PROTOBUF)
			set(PROTOBUF_LIBRARY_DIR "${hl2sdk_SOURCE_DIR}/thirdparty/protobuf-2.6.1/bin/linux32")
		endif()
	elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
		set(SDK_LIBRARY_DIR "${hl2sdk_SOURCE_DIR}/lib/public/linux64")
		if(SMEXTENSION_WITH_PROTOBUF)
			set(PROTOBUF_LIBRARY_DIR "${hl2sdk_SOURCE_DIR}/thirdparty/protobuf-2.6.1/bin/linux64")
		endif()
	endif()
endif()

option(SMEXTENSION_WITH_DETOURS "If ON we will add CDetour support" OFF)

set(smextension_FOUND ON)

# A lot of these flags are just blindly copy pasted from whatever I saw the compiler do
# They are most likely completely wrong but it *works* so I don't care
if (NOT TARGET smextension)
	add_library(smextension INTERFACE)

	if (NOT WIN32)
		set_target_properties(smextension PROPERTIES CMAKE_C_FLAGS "
			${CMAKE_C_FLAGS}
			-pipe
			-fno-strict-aliasing
			-Wall
			-Werror
			-Wno-unused
			-Wno-switch
			-Wno-array-bounds
			-msse
			-m32
			-fvisibility=hidden"
		)
		set_target_properties(smextension PROPERTIES CMAKE_CXX_FLAGS "
			${CMAKE_CXX_FLAGS}
			-std=c++14
			-fno-exceptions
			-fno-threadsafe-statics
			-Wno-non-virtual-dtor
			-Wno-overloaded-virtual
			-fvisibility-inlines-hidden"
		)
		set_target_properties(smextension PROPERTIES CMAKE_SHARED_LINKER_FLAGS "
			${CMAKE_SHARED_LINKER_FLAGS}
			-Wl,--exclude-libs,ALL
			-lm
			-lstdc++"
		)
	endif()

	target_sources(smextension INTERFACE
		${sourcemod_SOURCE_DIR}/public/smsdk_ext.cpp
	)

	target_include_directories(smextension INTERFACE
		${sourcemod_SOURCE_DIR}/public
		${sourcemod_SOURCE_DIR}/public/amtl
		${sourcemod_SOURCE_DIR}/public/amtl/amtl
		${sourcemod_SOURCE_DIR}/public/extensions
		${sourcemod_SOURCE_DIR}/sourcepawn/include
		${metamod_SOURCE_DIR}/core
		${metamod_SOURCE_DIR}/core/sourcehook
		${hl2sdk_SOURCE_DIR}/common
		${hl2sdk_SOURCE_DIR}/public
		${hl2sdk_SOURCE_DIR}/public/tier0
		${hl2sdk_SOURCE_DIR}/public/tier1
	)

	if(SMEXTENSION_WITH_PROTOBUF)
		target_include_directories(smextension INTERFACE
			${hl2sdk_SOURCE_DIR}/thirdparty/protobuf-2.6.1/src
		)
	endif()

	if(SMEXTENSION_WITH_DETOURS)
		target_sources(smextension INTERFACE
			${sourcemod_SOURCE_DIR}/public/CDetour/detours.cpp
			${sourcemod_SOURCE_DIR}/public/safetyhook/src/allocator.cpp
			${sourcemod_SOURCE_DIR}/public/safetyhook/src/easy.cpp
			${sourcemod_SOURCE_DIR}/public/safetyhook/src/inline_hook.cpp
			${sourcemod_SOURCE_DIR}/public/safetyhook/src/mid_hook.cpp
			${sourcemod_SOURCE_DIR}/public/safetyhook/src/os.linux.cpp
			${sourcemod_SOURCE_DIR}/public/safetyhook/src/os.windows.cpp
			${sourcemod_SOURCE_DIR}/public/safetyhook/src/utility.cpp
			${sourcemod_SOURCE_DIR}/public/safetyhook/src/vmt_hook.cpp
			${sourcemod_SOURCE_DIR}/public/safetyhook/zydis/Zydis.c
		)

		target_include_directories(smextension INTERFACE
			${sourcemod_SOURCE_DIR}/public/safetyhook/include
			${sourcemod_SOURCE_DIR}/public/safetyhook/zydis
		)
	endif()

	# Just a bunch of things I found in the SourceSDK
	target_compile_definitions(smextension INTERFACE
		DEV_BUILD
		FRAME_POINTER_OMISSION_DISABLED
		REPLAY_ENABLED
		GAME_DLL
		VECTOR
		VERSION_SAFE_STEAM_API_INTERFACES
		PROTECTED_THINGS_ENABLE
		INCLUDED_STEAM2_USERID_STRUCTS
		USES_ECON_ITEMS
		USE_NAV_MESH
		TF_DLL
		ENABLE_GC_MATCHMAKING
		GLOWS_ENABLE
		USE_DYNAMIC_ASSET_LOADING
		NEXT_BOT
	)

	if(WIN32)
		target_compile_definitions(smextension INTERFACE
			PLATFORM_WINDOWS
			COMPILER_MSVC
			WIN32
			_WINDOWS
			_CRT_SECURE_NO_DEPRECATE
			_CRT_SECURE_NO_WARNINGS
			_CRT_NONSTDC_NO_DEPRECATE
			_ITERATOR_DEBUG_LEVEL=0
		)
		target_link_libraries(smextension INTERFACE
			${SDK_LIBRARY_DIR}/mathlib.lib
			${SDK_LIBRARY_DIR}/tier0.lib
			${SDK_LIBRARY_DIR}/tier1.lib
			${SDK_LIBRARY_DIR}/tier2.lib
			${SDK_LIBRARY_DIR}/vstdlib.lib
			Ws2_32
			legacy_stdio_definitions
		)

		if (SMEXTENSION_WITH_PROTOBUF)
			target_link_libraries(smextension INTERFACE
				${PROTOBUF_LIBRARY_DIR}/libprotobuf.lib
			)
		endif()

		if(CMAKE_SIZEOF_VOID_P EQUAL 4)
			target_compile_definitions(smextension INTERFACE
				COMPILER_MSVC32
			)

			if(SMEXTENSION_LINK_STEAMAPI)
				message(FATAL_ERROR "Valve did not provide 32bit SteamAPI binaries")
			endif()
		elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
			target_compile_definitions(smextension INTERFACE
				COMPILER_MSVC64
			)

			if(SMEXTENSION_LINK_STEAMAPI)
				target_link_libraries(smextension INTERFACE
					${SDK_LIBRARY_DIR}/steam_api64.lib
				)
			endif()
		endif()
	elseif(UNIX)
		target_compile_definitions(smextension INTERFACE
			PLATFORM_LINUX
			LINUX
			_LINUX
			POSIX
			stricmp=strcasecmp
			_stricmp=strcasecmp
			_snprintf=snprintf
			_vsnprintf=vsnprintf
			HAVE_STDINT_H
			GNUC
			COMPILER_GCC
		)

		if(CMAKE_SIZEOF_VOID_P EQUAL 4)
			target_link_libraries(smextension INTERFACE
				${SDK_LIBRARY_DIR}/libtier0_srv.so
				${SDK_LIBRARY_DIR}/libvstdlib_srv.so
				${SDK_LIBRARY_DIR}/mathlib_i486.a
				${SDK_LIBRARY_DIR}/tier1_i486.a
			)
		elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
			target_link_libraries(smextension INTERFACE
				${SDK_LIBRARY_DIR}/libtier0_srv.so
				${SDK_LIBRARY_DIR}/libvstdlib_srv.so
				${SDK_LIBRARY_DIR}/mathlib.a
				${SDK_LIBRARY_DIR}/tier1.a
				${SDK_LIBRARY_DIR}/tier2.a
			)
		endif()

		if(SMEXTENSION_LINK_STEAMAPI)
			if(CMAKE_SIZEOF_VOID_P EQUAL 4)
				message(FATAL_ERROR "Valve did not provide 32bit SteamAPI binaries")
			elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
				target_link_libraries(smextension INTERFACE
					${SDK_LIBRARY_DIR}/libsteam_api.so
				)
			endif()
		endif()

		if (SMEXTENSION_WITH_PROTOBUF)
			target_link_libraries(smextension INTERFACE
				${PROTOBUF_LIBRARY_DIR}/libprotobuf.a
				${PROTOBUF_LIBRARY_DIR}/libz.a
			)
		endif()
	endif()

	if(CMAKE_SIZEOF_VOID_P EQUAL 8)
		target_compile_definitions(smextension INTERFACE
			PLATFORM_64BITS
		)
	endif()

	target_compile_definitions(smextension INTERFACE
		$<$<CONFIG:Debug>:DEBUG>
		$<$<CONFIG:Debug>:_DEBUG>
		$<$<CONFIG:Release>:NDEBUG>
	)
endif()
