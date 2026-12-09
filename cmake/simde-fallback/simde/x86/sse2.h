#pragma once

/* Minimal x86/x86_64 fallback when system SIMDe headers are not installed.
 * OBS Studio's sse-intrin.h uses native <emmintrin.h> directly on MSVC/MinGW;
 * on x86/x86_64 GCC/Clang, <emmintrin.h> provides identical SSE2 intrinsics. */
#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
#include <emmintrin.h>
#else
#error "System SIMDe headers are required on non-x86 architectures."
#endif
