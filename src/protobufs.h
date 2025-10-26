#pragma once

#ifdef PLATFORM_UNIX
// The Source SDK has a file called "byteswap.h" which overrides the OS one on linux
// Also something else is overriding time.h which causes ctime to break, I don't know, I don't question it. That's why this file must be included first.
#ifndef bswap_16
#define bswap_16(x) __bswap_16(x)
#endif
#ifndef bswap_32
#define bswap_32(x) __bswap_32(x)
#endif
#ifndef bswap_64
#define bswap_64(x) __bswap_64(x)
#endif
#endif

#include <base_gcmessages.pb.h>
#include <econ_gcmessages.pb.h>
#include <gcsdk_gcmessages.pb.h>
#include <gcsystemmsgs.pb.h>
#include <google/protobuf/message.h>
#include <steammessages.pb.h>
#include <tf_gcmessages.pb.h>
