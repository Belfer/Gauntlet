#pragma once

#include "gauntlet/engine/core/byte_types.hpp"
#include "gauntlet/engine/core/log.hpp"

#include <cstdlib>

#define GAUNTLET_STR(x) #x
#define GAUNTLET_XSTR(x) GAUNTLET_STR(x)

#define GAUNTLET_ARRAYSIZE(_ARR) ((u32)(sizeof(_ARR) / sizeof(*(_ARR))))

#define GAUNTLET_BIT(x) (1 << (x))

#ifdef GAUNTLET_DEBUG_BUILD
#define GAUNTLET_LOGD(...) Log::Print(__FILE__, __LINE__, __func__, LogLevel::LOG_DEBUG, Log::Format(__VA_ARGS__))
#define GAUNTLET_LOGI(...) Log::Print(__FILE__, __LINE__, __func__, LogLevel::LOG_INFO, Log::Format(__VA_ARGS__))
#define GAUNTLET_LOGW(...) Log::Print(__FILE__, __LINE__, __func__, LogLevel::LOG_WARNING, Log::Format(__VA_ARGS__))
#define GAUNTLET_LOGE(...) Log::Print(__FILE__, __LINE__, __func__, LogLevel::LOG_ERROR, Log::Format(__VA_ARGS__))

#define GAUNTLET_ASSERT(condition, message) \
    do { \
        if (!(condition)) \
        { \
			GAUNTLET_LOGE("Assertion failed: {}", message); \
            std::abort(); \
        } \
    } while (false)

#define GAUNTLET_ENSURE(condition) GAUNTLET_ASSERT(condition, #condition)
#define GAUNTLET_FAIL(message) GAUNTLET_ASSERT(false, message)

#else

#define GAUNTLET_LOGD(...)
#define GAUNTLET_LOGI(...) Log::Print(__FILE__, __LINE__, __func__, LogLevel::LOG_INFO, Log::Format(__VA_ARGS__))
#define GAUNTLET_LOGW(...) Log::Print(__FILE__, __LINE__, __func__, LogLevel::LOG_WARNING, Log::Format(__VA_ARGS__))
#define GAUNTLET_LOGE(...) Log::Print(__FILE__, __LINE__, __func__, LogLevel::LOG_ERROR, Log::Format(__VA_ARGS__))

#define GAUNTLET_ASSERT(condition, message)
#define GAUNTLET_ENSURE(condition)
#define GAUNTLET_FAIL(message)

#endif

#if defined(__GNUC__) || defined(__clang__)
#define GAUNTLET_FUNCTION __PRETTY_FUNCTION__
#elif defined(_MSC_VER)
#define GAUNTLET_FUNCTION __FUNCSIG__
#else
#define GAUNTLET_FUNCTION __func__
#endif