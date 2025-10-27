cmake_minimum_required(VERSION 3.22)

project(tf2-casual)

list(PREPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_STANDARD 17)
if(WIN32)
	add_compile_definitions(_ITERATOR_DEBUG_LEVEL=0)
endif()

file(GLOB PROTO_CC_FILES ${CMAKE_SOURCE_DIR}/src/protobufs/*.pb.cc)

add_library(tf2-casual SHARED
	src/extension.cpp
	src/gc.cpp
	src/itemschema.cpp
	src/matchmaking_lobby.cpp
	src/matchmaking_party.cpp
	src/matchmaking.cpp
	src/natives.cpp
	${PROTO_CC_FILES}
)

message(STATUS "GITHUB_REF_TYPE = $ENV{GITHUB_REF_TYPE}")
message(STATUS "GITHUB_REF_NAME = $ENV{GITHUB_REF_NAME}")
if("$ENV{GITHUB_REF_TYPE}" STREQUAL "tag" AND NOT "$ENV{GITHUB_REF_NAME}" STREQUAL "")
	target_compile_definitions(tf2-casual PUBLIC SMEXT_CONF_VERSION="$ENV{GITHUB_REF_NAME}")
endif()

target_include_directories(tf2-casual PUBLIC
	src
)

target_compile_features(tf2-casual PUBLIC cxx_std_17)

if(WIN32)
	set_target_properties(tf2-casual PROPERTIES PREFIX "" SUFFIX ".ext.dll" OUTPUT_NAME "tf2-casual")
elseif(UNIX)
	set_target_properties(tf2-casual PROPERTIES PREFIX "" SUFFIX ".ext.so" OUTPUT_NAME "tf2-casual")
endif()

if(WIN32)
	target_compile_definitions(tf2-casual PUBLIC PLATFORM_WINDOWS)
elseif(UNIX)
	target_compile_definitions(tf2-casual PUBLIC PLATFORM_UNIX)
endif()

if(CMAKE_SIZEOF_VOID_P EQUAL 4)
	target_compile_definitions(tf2-casual PUBLIC BITNESS_32)
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
	target_compile_definitions(tf2-casual PUBLIC BITNESS_64)
endif()

if(CMAKE_CXX_BYTE_ORDER STREQUAL "BIG_ENDIAN")
	target_compile_definitions(tf2-casual PUBLIC ENDIAN_BIG)
elseif(CMAKE_CXX_BYTE_ORDER STREQUAL "LITTLE_ENDIAN")
	target_compile_definitions(tf2-casual PUBLIC ENDIAN_LITTLE)
endif()

target_compile_definitions(tf2-casual PUBLIC
	$<$<CONFIG:Debug>:CONFIG_DEBUG>
	$<$<CONFIG:Release>:CONFIG_RELEASE>
	$<$<CONFIG:RelWithDebInfo>:CONFIG_DEBUG>
	$<$<CONFIG:MinSizeRel>:CONFIG_RELEASE>
)

find_package(protobuf REQUIRED)
target_link_libraries(tf2-casual PUBLIC protobuf::libprotobuf compiled_protobufs)

set(SMEXTENSION_LINK_STEAMAPI ON)
set(SMEXTENSION_WITH_DETOURS ON)
find_package(smextension REQUIRED)
target_link_libraries(tf2-casual PUBLIC smextension)
