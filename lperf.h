/*
** $Id: lperf.h $
** Linux perf map support
** See Copyright Notice in lua.h
*/

#ifndef lperf_h
#define lperf_h


#include "lua.h"


typedef struct CallInfo CallInfo;
typedef struct Proto Proto;


typedef void (*luaP_ExecFunc) (lua_State *L, CallInfo *ci);


#if defined(LUA_USE_PERF) && defined(__linux__) && defined(__x86_64__)

LUAI_FUNC int luaP_perfenabled (void);
LUAI_FUNC void luaP_calltrampoline (lua_State *L, CallInfo *ci, Proto *p,
                                    luaP_ExecFunc f);

#else

#define luaP_perfenabled()		0
#define luaP_calltrampoline(L,ci,p,f)	((void)(p), (f)(L, ci))

#endif


#endif
