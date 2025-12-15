include(FetchContent)

set(ABSL_PROPAGATE_CXX_STD ON)
set(protobuf_INSTALL OFF)
set(protobuf_BUILD_TESTS OFF)
set(protobuf_BUILD_CONFORMANCE OFF)
set(protobuf_BUILD_EXAMPLES OFF)
set(protobuf_BUILD_PROTOBUF_BINARIES ON)
set(protobuf_BUILD_PROTOC_BINARIES ON)
set(protobuf_BUILD_LIBPROTOC ON)
set(protobuf_BUILD_SHARED_LIBS OFF)
set(protobuf_WITH_ZLIB OFF)
set(protobuf_INSTALL_EXAMPLES OFF)
set(protobuf_BUILD_LIBUPB OFF)

message(STATUS "Downloading protobuf...")
FetchContent_Declare(
	protobuf
	GIT_REPOSITORY https://github.com/protocolbuffers/protobuf.git
	GIT_TAG        v27.2
	GIT_SHALLOW    1
)
FetchContent_MakeAvailable(protobuf)

message(STATUS "Downloading valveprotobuf...")
FetchContent_Declare(
	valveprotobuf
	GIT_REPOSITORY https://github.com/SteamDatabase/Protobufs.git
	GIT_TAG        master
	GIT_SHALLOW    1
)
FetchContent_MakeAvailable(valveprotobuf)

if(NOT TARGET compiled_protobufs)
	add_library(compiled_protobufs OBJECT
		"${valveprotobuf_SOURCE_DIR}/tf2/steammessages.proto"
		"${valveprotobuf_SOURCE_DIR}/tf2/gcsystemmsgs.proto"
		"${valveprotobuf_SOURCE_DIR}/tf2/gcsdk_gcmessages.proto"
		"${valveprotobuf_SOURCE_DIR}/tf2/base_gcmessages.proto"
		"${valveprotobuf_SOURCE_DIR}/tf2/econ_gcmessages.proto"
		"${valveprotobuf_SOURCE_DIR}/tf2/tf_gcmessages.proto"
	)

	if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		target_compile_options(compiled_protobufs PUBLIC -Wno-invalid-offsetof)
	endif()

	target_link_libraries(compiled_protobufs PUBLIC protobuf::libprotobuf)

	set(PROTO_BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
	file(MAKE_DIRECTORY ${PROTO_BINARY_DIR})

	target_include_directories(compiled_protobufs PUBLIC "$<BUILD_INTERFACE:${PROTO_BINARY_DIR}>")

	include(${protobuf_SOURCE_DIR}/cmake/protobuf-generate.cmake)
	protobuf_generate(
		TARGET compiled_protobufs
		IMPORT_DIRS "${valveprotobuf_SOURCE_DIR}/tf2" "${valveprotobuf_SOURCE_DIR}"
		PROTOC_OUT_DIR "${PROTO_BINARY_DIR}"
	)
endif()
