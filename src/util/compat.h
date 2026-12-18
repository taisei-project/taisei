/*
 * This software is licensed under the terms of the MIT License.
 * See COPYING for further information.
 * ---
 * Copyright (c) 2011-2026, Lukas Weber <laochailan@web.de>.
 * Copyright (c) 2012-2026, Andrei Alexeyev <akari@taisei-project.org>.
 */

#pragma once
#include "taisei.h"

#ifdef TAISEI_BUILDCONF_USE_OPENLIBM
	#undef __BSD_VISIBLE
	#define __BSD_VISIBLE 1

	#include <openlibm_complex.h>
	#include <openlibm_math.h>

	typedef double double_t;
	typedef float float_t;

	// Defense against bad headers that pull in system math.h
	#ifndef	_MATH_H			/* glibc, musl */
	#define	_MATH_H		1
	#endif

	#ifndef	_MATH_H_		/* mingw, BSDs */
	#define	_MATH_H_	1
	#endif

	#ifndef	__MATH_H__		/* macOS */
	#define	__MATH_H__	1
	#endif

	#ifndef	__MATH_H		/* some obscure embedded crap  */
	#define	__MATH_H	1
	#endif

	#ifndef _INC_MATH		/* msvc/ucrt apparently, not that we support that crap */
	#define _INC_MATH	1
	#endif

	#ifndef	MATH_H			/* unknown/just in case */
	#define	MATH_H		1
	#endif
#else
	#include <complex.h>       // IWYU pragma: export
	#include <math.h>          // IWYU pragma: export
#endif

// Common standard library headers
#include <ctype.h>         // IWYU pragma: export
#include <float.h>         // IWYU pragma: export
#include <inttypes.h>      // IWYU pragma: export
#include <limits.h>        // IWYU pragma: export
#include <stdalign.h>      // IWYU pragma: export
#include <stdbool.h>       // IWYU pragma: export
#include <stddef.h>        // IWYU pragma: export
#include <stdint.h>        // IWYU pragma: export
#include <stdlib.h>        // IWYU pragma: export
#include <stdnoreturn.h>   // IWYU pragma: export
#include <string.h>        // IWYU pragma: export

// clang defines this too
#ifndef __GNUC__
	#warning Unsupported compiler. Only GCC and Clang are officially supported. Expect errors.
#endif

#ifdef TAISEI_BUILDCONF_REL_SRC_DIR
	#define _TAISEI_SRC_FILE ((const char *)__FILE__ + sizeof(TAISEI_BUILDCONF_REL_SRC_DIR) - 1)
#else
	#define _TAISEI_SRC_FILE __FILE__
#endif

#include "util/assert.h"   // IWYU pragma: export

#ifdef __FAST_MATH__
	#error -ffast-math is prohibited
#endif

#ifdef _WIN32
	// Include the god-awful windows.h header here so that we can fight the obnoxious namespace pollution it introduces.
	// We obviously don't need it in every source file, but it's easier to do it globally and early than to try to infer
	// just where down the maze of includes some of our dependencies happens to smuggle it in.
	//
	// *sigh*
	//
	// Goddamn it.

	// Make sure we get the "unicode" (actually UTF-16) versions of win32 APIs; it defaults to legacy crippled ones.
	#ifndef UNICODE
		#define UNICODE 1
	#endif
	#ifndef _UNICODE
		#define _UNICODE 1
	#endif

	// Ask windows.h to include a little bit less of the stupid crap we'll never use.
	// Some of it actually clashes with our names.
	#define WIN32_LEAN_AND_MEAN
	// #define NOGDI   /* Unfortunately we can no longer define this because of choice_dialog_win32.c */
	#define NOMINMAX

	#ifndef _WIN32_WINNT
	#define _WIN32_WINNT 0x0A00 /* Windows 10 */
	#endif
	#ifndef WINVER
	#define WINVER 0x0A00
	#endif

	// Try to deal with GDI namespace pollution
	#define Ellipse _FUCK_MICROSOFT_Ellipse
	#include <windows.h>
	#undef Ellipse
	#undef RGB

	// far/near pointers are obviously very relevant for modern CPUs and totally deserve their very own, unprefixed keywords!
	#undef near
	#undef far

	// fixup other random name clashes
	#define mouse_event _taisei_mouse_event
#endif

// This macro should be provided by stddef.h, but in practice it sometimes is not.
#ifndef offsetof
	#define offsetof(type, field) __builtin_offsetof(type, field)
#endif

#define PRAGMA(p) _Pragma(#p)
#define UNREACHABLE ({ \
	assert(0, "This code should never be reachable"); \
	__builtin_unreachable(); \
})
#define DIAGNOSTIC(x) PRAGMA(GCC diagnostic x)

#if defined(__clang__)
	#define DIAGNOSTIC_GCC(x)
	#define DIAGNOSTIC_CLANG(x) PRAGMA(clang diagnostic x)
#else
	#define DIAGNOSTIC_GCC(x) PRAGMA(GCC diagnostic x)
	#define DIAGNOSTIC_CLANG(x)
#endif

#define LIKELY(x) __builtin_expect((bool)(x), 1)
#define UNLIKELY(x) __builtin_expect((bool)(x), 0)

#ifndef __has_attribute
	// FIXME: maybe should be 0?
	#define __has_attribute(attr) 1
#endif

#ifndef __has_feature
	#define __has_feature(feature) 0
#endif

#undef ASSUME

#ifdef __has_builtin
	#if __has_builtin(__builtin_assume)
		#define ASSUME(x) __builtin_assume(x)
	#endif

	#if __has_builtin(__builtin_popcount)
		#undef TAISEI_BUILDCONF_HAVE_BUILTIN_POPCOUNT
		#define TAISEI_BUILDCONF_HAVE_BUILTIN_POPCOUNT 1
	#endif

	#if __has_builtin(__builtin_popcountll)
		#undef TAISEI_BUILDCONF_HAVE_BUILTIN_POPCOUNTLL
		#define TAISEI_BUILDCONF_HAVE_BUILTIN_POPCOUNTLL 1
	#endif
#endif

#if !defined(ASSUME)
	#define ASSUME(x) do { if(!(x)) { UNREACHABLE; } } while(0)
#endif

// On windows, use the MinGW implementations of printf and friends instead of the crippled mscrt ones.
#ifdef __USE_MINGW_ANSI_STDIO
	#define FORMAT_ATTR __MINGW_PRINTF_FORMAT
#else
	#define FORMAT_ATTR printf
#endif

#undef uint
typedef unsigned int uint;

#undef ushort
typedef unsigned short ushort;

#undef ulong
typedef unsigned long ulong;

#undef uchar
typedef unsigned char uchar;

#undef schar
typedef signed char schar;

#undef real
typedef double real;

#undef cmplxf
typedef _Complex float cmplxf;

#undef cmplx
typedef _Complex double cmplx;

// These definitions are common but non-standard, so we provide our own
#undef M_PI
#undef M_PI_2
#undef M_PI_4
#undef M_E
#define M_PI 3.14159265358979323846
#define M_PI_2 1.57079632679489661923
#define M_PI_4 0.78539816339744830962
#define M_E 2.7182818284590452354

#ifndef TAISEI_BUILDCONF_HAVE_MAX_ALIGN_T
	#if TAISEI_BUILDCONF_MALLOC_ALIGNMENT <= 0
		#warning malloc alignment is unknown, assuming 8
		#undef TAISEI_BUILDCONF_MALLOC_ALIGNMENT
		#define TAISEI_BUILDCONF_MALLOC_ALIGNMENT 8
	#endif

	#undef max_align_t
	#define max_align_t _fake_max_align_t
	typedef struct { alignas(TAISEI_BUILDCONF_MALLOC_ALIGNMENT) char a; } max_align_t;
#endif

// polyfill CMPLX macros
#include "compat_cmplx.h"   // IWYU pragma: export

/*
 * Abstract away the nasty GNU attribute syntax.
 */

// Function is a hot spot.
#define attr_hot \
	__attribute__ ((hot))

// Function has no side-effects.
#define attr_pure \
	__attribute__ ((pure))

// Function has no side-effects, return value depends on arguments only.
// Must not take pointer parameters, must not return void.
#define attr_const \
	__attribute__ ((const))

// Function never returns NULL.
#define attr_returns_nonnull \
	__attribute__ ((returns_nonnull))

// Function must be called with NULL as the last argument (for varargs functions).
#define attr_sentinel \
	__attribute__ ((sentinel))

// Symbol is meant to be possibly unused.
#define attr_unused \
	__attribute__ ((unused))

// Symbol should be emitted even if it appears to be unused.
#define attr_used \
	__attribute__ ((used))

// Function or type is deprecated and should not be used.
#define attr_deprecated(msg) \
	__attribute__ ((deprecated(msg)))

// Function parameters at specified positions must not be NULL.
#define attr_nonnull(...) \
	__attribute__ ((nonnull(__VA_ARGS__)))

// All pointer parameters must not be NULL.
#define attr_nonnull_all \
	__attribute__ ((nonnull))

// The return value of this function must not be ignored.
#define attr_nodiscard \
	__attribute__ ((warn_unused_result))

// The function takes a format string argument and returns a modified format string
#define attr_format_arg(n) \
	__attribute__ ((format_arg(n)))

// Function takes a printf-style format string and variadic arguments.
#define attr_printf(fmt_index, firstarg_index) \
	__attribute__ ((format(FORMAT_ATTR, fmt_index, firstarg_index)))

// Function must be inlined regardless of optimization settings.
#define attr_must_inline \
	__attribute__ ((always_inline))

// Function returns a pointer aligned to x bytes
#define attr_returns_aligned(x) \
	__attribute__ ((assume_aligned(x)))

// Function returns a pointer aligned the same as max_align_t
#define attr_returns_max_aligned \
	attr_returns_aligned(alignof(max_align_t))

// Shorthand: always returns non-null pointer aligned to max_align_t; no discard.
#define attr_returns_allocated \
	attr_returns_nonnull attr_returns_max_aligned attr_nodiscard

// Structure must not be initialized with an implicit (non-designated) initializer.
#if __has_attribute(designated_init) && defined(TAISEI_BUILDCONF_HAVE_ATTR_DESIGNATED_INIT)
	#define attr_designated_init \
		__attribute__ ((designated_init))
#else
	#define attr_designated_init
#endif

// Struct field must be explicitly initialized
#if __has_attribute(require_explicit_initialization)
	#define attr_explicit_init \
		__attribute__ ((require_explicit_initialization))
#else
	#define attr_explicit_init
#endif

// Function returns a pointer that can't alias any other pointer when the function returns.
// Storage pointed at doesn't contain pointers to any valid objects.
#define attr_malloc \
	__attribute__ ((malloc))

// Fields in this struct are tightly packed without any alignment/padding
#define attr_packed \
	__attribute__ ((packed))

#ifdef __clang__
	#undef TAISEI_BUILDCONF_HAVE_ATTR_MALLOC_WITH_ARGS
#endif

// Function returns a pointer that must be 'freed' with the specified deallocator function
#ifdef TAISEI_BUILDCONF_HAVE_ATTR_MALLOC_WITH_ARGS
	#define attr_dealloc(deallocator, arg_index) \
		__attribute__ ((malloc(deallocator, arg_index)))
#else
	#define attr_dealloc(deallocator, arg_index)
#endif

// With one argument n: function returns a pointer to object whose size is specified by the
// nth argument.
// With two arguments n, m: function returns a pointer to object whose size is specified by the
// product of nth and mth arguments.
#define attr_alloc_size(...) \
	__attribute__ ((alloc_size(__VA_ARGS__)))

// Function returns a pointer aligned to a byte boundary specified by nth argument
#define attr_alloc_align(arg_index) \
	__attribute__ ((alloc_align(arg_index)))

// func(&x) will be called on annotated variable x when it goes out of scope
#define attr_cleanup(func) \
	__attribute__ ((cleanup(func)))


#define INLINE static inline attr_must_inline __attribute__((gnu_inline))

#define ASSUME_ALIGNED(expr, alignment) ({ \
	static_assert(__builtin_constant_p(alignment), ""); \
	auto _assume_aligned_ptr = (expr); \
	assert(((uintptr_t)_assume_aligned_ptr & ((alignment) - 1)) == 0); \
	__builtin_assume_aligned(_assume_aligned_ptr, (alignment)); \
})

#define UNION_CAST(_from_type, _to_type, _expr) \
	((union { _from_type f; _to_type t; }) { .f = (_expr) }).t

#define CASTPTR_ASSUME_ALIGNED(expr, type) ((type*)ASSUME_ALIGNED((expr), alignof(type)))

#define NOT_NULL(expr) ({ \
	auto _assume_not_null_ptr = (expr); \
	assume(_assume_not_null_ptr != NULL); \
	_assume_not_null_ptr; \
})

#ifdef __SWITCH__
	#include "../platform/arch_switch.h"
	#define atexit nxAtExit
	#define exit nxExit
	#define abort nxAbort
#endif

#ifdef RNG_API_CHECK
	#define _Generic(ignore, ...) _Generic(0, __VA_ARGS__)
#endif

#if defined(__SANITIZE_ADDRESS__) || __has_feature(address_sanitizer)
	#define ADDRESS_SANITIZER
#endif

// `auto` for type inference is standardized in C23 based on GCC's __auto_type semantics.
// We want to have it now, and we don't care about the useless original purpose of C's `auto`.
// from __future__ import auto
#define auto __auto_type

#ifdef TAISEI_BUILDCONF_HAVE_COUNTOF
	#include <stdcountof.h>
#else
	#define countof _Countof

	#ifndef TAISEI_BUILDCONF_HAVE_COUNTOF_KEYWORD
		#define _Countof(x) (sizeof(x)/sizeof(*(x)))
	#endif
#endif
