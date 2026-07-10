/*
** Configuration file for Lua - Zephyr/Embedded version
** This replaces the default luaconf.h completely
*/

#ifndef luaconf_h
#define luaconf_h

#include <limits.h>
#include <stddef.h>

/* ==================================================================
** Basic Configuration 
** ================================================================== */

/* Use 32-bit mode for embedded systems */
#define LUA_32BITS		1

/* ==================================================================
** Configuration for Number types - use float instead of double
** ================================================================== */

#define LUA_FLOAT_TYPE		LUA_FLOAT_FLOAT
#define LUA_FLOAT_FLOAT		1
#define LUA_FLOAT_DOUBLE	2
#define LUA_FLOAT_LONGDOUBLE	3

#if LUA_FLOAT_TYPE == LUA_FLOAT_FLOAT
#define LUA_NUMBER	float
#define l_floatatt(n)		(FLT_##n)
#define LUAI_UACNUMBER	float
#define LUA_NUMBER_FRMLEN	""
#define LUA_NUMBER_FMT		"%.7g"
#define l_mathop(op)		op##f
#define lua_str2number(s,p)	strtof((s), (p))
#else
#define LUA_NUMBER	double
#define l_floatatt(n)		(DBL_##n)
#define LUAI_UACNUMBER	double
#define LUA_NUMBER_FRMLEN	""
#define LUA_NUMBER_FMT		"%.14g"
#define l_mathop(op)		op
#define lua_str2number(s,p)	strtod((s), (p))
#endif

#define l_floor(x)		(l_mathop(floor)(x))
#define lua_number2str(s,sz,n)  \
	l_sprintf((s), sz, LUA_NUMBER_FMT, (LUAI_UACNUMBER)(n))

/* ==================================================================
** Configuration for Integer types 
** ================================================================== */

#if LUA_32BITS
#define LUA_INTEGER		int
#define LUA_UNSIGNED		unsigned int
#define LUAI_UACINT		int
#define LUA_INTEGER_FRMLEN	""
#define LUA_MAXINTEGER		INT_MAX
#define LUA_MININTEGER		INT_MIN
#define LUA_MAXUNSIGNED		UINT_MAX
#else
#define LUA_INTEGER		long long
#define LUA_UNSIGNED		unsigned long long
#define LUAI_UACINT		long long
#define LUA_INTEGER_FRMLEN	"ll"
#define LUA_MAXINTEGER		LLONG_MAX
#define LUA_MININTEGER		LLONG_MIN
#define LUA_MAXUNSIGNED		ULLONG_MAX
#endif

#define LUA_INTEGER_FMT		"%" LUA_INTEGER_FRMLEN "d"
#define LUA_UNSIGNED_FMT	"%" LUA_INTEGER_FRMLEN "u"
#define lua_integer2str(s,sz,n)  \
	l_sprintf((s), sz, LUA_INTEGER_FMT, (LUAI_UACINT)(n))

#define lua_unsigned2str(s,sz,n)  \
	l_sprintf((s), sz, LUA_UNSIGNED_FMT, (LUAI_UACINT)(n))

/* ==================================================================
** Dependencies and Definitions
** ================================================================== */

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Assume no locale support in embedded */
#include <ctype.h>
#define lua_getlocaledecpoint()		'.'

/* ==================================================================
** Error handling - Safe error handling without crashing
** ================================================================== */

/* CRITICAL: Do NOT use abort() for error handling - causes crashes!
** Instead use standard setjmp/longjmp which Lua can handle properly */

#define LUA_USE_LONGJMP		1

/* Use standard C library jmp_buf for error handling */
#include <setjmp.h>
#define luai_jmpbuf		jmp_buf

/* These are already defined by Lua core, just ensure we use them */
/* Lua will use setjmp/longjmp internally for error recovery */

/* ==================================================================
** Basic types
** ================================================================== */

#define LUA_INT_TYPE		LUA_INT_INT
#define LUA_INT_INT		1
#define LUA_INT_LONG		2
#define LUA_INT_LONGLONG	3

/* ==================================================================
** Memory Sizes - Optimized for embedded systems
** ================================================================== */

/* Reduce max stack to avoid parsing overhead - Lua uses this for parsing,
** not just execution. Large values consume memory during script compilation. */
#define LUAI_MAXSTACK		256

/* Smaller C stack limit to prevent issues */
#define LUAI_MAXCSTACK		500

/* ==================================================================
** Lua API Configuration
** ================================================================== */

#define LUA_EXTRASPACE		(sizeof(void *))
#define LUA_KCONTEXT		ptrdiff_t
#define LUA_PATH_SEP		";"
#define LUA_PATH_MARK		"?"
#define LUA_EXEC_DIR		"!"
#define LUA_VDIR		LUA_VERSION_MAJOR "." LUA_VERSION_MINOR

/* Disable paths for embedded */
#define LUA_PATH_DEFAULT	""
#define LUA_CPATH_DEFAULT	""

/* ==================================================================
** Compatibility and Features
** ================================================================== */

#define LUA_COMPAT_5_3
#define LUA_USE_C89

/* ==================================================================
** Macros and inline functions
** ================================================================== */

#define lua_assert(c)		((void)0)
#define lua_longassert(c)	((void)0)

#define l_likely(x)		(x)
#define l_unlikely(x)		(x)

#if defined(__GNUC__)
#define l_noret		void __attribute__((noreturn))
#define l_inline	inline
#else
#define l_noret		void
#define l_inline	
#endif

#define l_sinline	static l_inline

/* ==================================================================
** State manipulation 
** ================================================================== */

#define lua_lock(L)		((void) 0)
#define lua_unlock(L)		((void) 0)

#define luai_threadyield(L)	{lua_unlock(L); lua_lock(L);}

/* ==================================================================
** Memory allocation - use standard C functions
** ================================================================== */

#define luai_userstateopen(L)		((void)L)
#define luai_userstateclose(L)		((void)L)
#define luai_userstatethread(L,L1)	((void)L)
#define luai_userstatefree(L,L1)	((void)L)
#define luai_userstateresume(L,n)	((void)L)
#define luai_userstateyield(L,n)	((void)L)

/* ==================================================================
** Basic library names
** ================================================================== */

#define LUA_VERSION_MAJOR	"5"
#define LUA_VERSION_MINOR	"4"
#define LUA_VERSION_RELEASE	"7"

#define LUA_VERSION		"Lua " LUA_VERSION_MAJOR "." LUA_VERSION_MINOR
#define LUA_RELEASE		LUA_VERSION "." LUA_VERSION_RELEASE
#define LUA_COPYRIGHT		LUA_RELEASE "  Copyright (C) 1994-2024 Lua.org, PUC-Rio"
#define LUA_AUTHORS		"R. Ierusalimschy, L. H. de Figueiredo, W. Celes"

#define LUA_SIGNATURE		"\x1bLua"

#define LUA_VERSION_NUM			504
#define LUA_VERSION_RELEASE_NUM		50407

/* Library names */
#define LUA_COLIBNAME		"coroutine"
#define LUA_TABLIBNAME		"table"
#define LUA_IOLIBNAME		"io"
#define LUA_OSLIBNAME		"os"
#define LUA_STRLIBNAME		"string"
#define LUA_UTF8LIBNAME		"utf8"
#define LUA_MATHLIBNAME		"math"
#define LUA_DBLIBNAME		"debug"
#define LUA_LOADLIBNAME		"package"
#define LUA_GNAME		"_G"

/* ==================================================================
** Other definitions
** ================================================================== */

#define LUA_MAXINPUT		512
#define LUAI_HASHLIMIT		5

#define lua_stdin_is_tty()	0

/* FIXED: Original had (n) < -(LUA_MININTEGER) which overflows in 32-bit
** Changed to (n) <= (LUA_MAXINTEGER) to properly check upper bound */
#define lua_numbertointeger(n,p) \
	((n) >= (LUA_NUMBER)(LUA_MININTEGER) && \
	 (n) <= (LUA_NUMBER)(LUA_MAXINTEGER) && \
	 (*(p) = (LUA_INTEGER)(n), 1))

#define l_sprintf(s,sz,f,i)	snprintf(s,sz,f,i)
#define lua_strx2number(s,p)	lua_str2number(s,p)
#define lua_pointer2str(buff,sz,p)	l_sprintf(buff,sz,"%p",p)
#define lua_number2strx(L,b,sz,f,n)	l_sprintf(b,sz,f,n)

#define MAX_SIZET	((size_t)(~(size_t)0))
#define MAX_SIZE	(sizeof(size_t) < sizeof(lua_Integer) ? MAX_SIZET \
                         : (size_t)(LUA_MAXINTEGER))

#define MAX_INT		INT_MAX
#define MAX_LUMEM	((lu_mem)(~(lu_mem)0))
#define MAX_LMEM	((l_mem)(MAX_LUMEM >> 1))

#define point2uint(p)	((unsigned int)((size_t)(p) & UINT_MAX))

/* type for instructions */
typedef unsigned int Instruction;

/* type casts */
#define cast(t, exp)		((t)(exp))
#define cast_void(exp)		((void)(exp))
#define cast_voidp(exp)		((void *)(exp))
#define cast_num(exp)		((lua_Number)(exp))
#define cast_int(exp)		((int)(exp))
#define cast_uint(exp)		((unsigned int)(exp))
#define cast_byte(exp)		((lu_byte)(exp))
#define cast_uchar(exp)		((unsigned char)(exp))
#define cast_char(exp)		((char)(exp))
#define cast_charp(exp)		((char *)(exp))
#define cast_sizet(exp)		((size_t)(exp))

#if !defined(l_castS2U)
#define l_castS2U(i)		((lua_Unsigned)(i))
#endif

#if !defined(l_castU2S)
#define l_castU2S(i)		((lua_Integer)(i))
#endif

#endif /* luaconf_h */
