#pragma once

#include <assert.h>
#define ENGINE_ASSERT(expr, ...) assert(expr)

//#define ASSERT(expr, ...) \
//if (expr == false) Log::Print(#__VA_ARGS__); \
//assert(expr);

class NoCopy
{
protected:
	NoCopy() = default;
	~NoCopy() = default;

private:
	NoCopy(const NoCopy&) = delete;
	NoCopy& operator=(const NoCopy&) = delete;
};