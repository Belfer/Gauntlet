#pragma once

#include "Engine/Core/Bits.hpp"

#define ARRAYSIZE(_ARR)          ((u32)(sizeof(_ARR) / sizeof(*(_ARR))))

#include <assert.h>
#define ENGINE_ASSERT(expr, ...) assert(expr)

//#define ASSERT(expr, ...) \
//if (expr == false) Log::Print(#__VA_ARGS__); \
//assert(expr);