/*
** $Id: lperf.c $
** Linux perf map support
** See Copyright Notice in lua.h
*/

#define lperf_c
#define LUA_CORE

#if defined(LUA_USE_PERF) && defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "lprefix.h"


#if defined(LUA_USE_PERF) && defined(__linux__) && defined(__x86_64__)

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "lua.h"

#include "llimits.h"
#include "lobject.h"
#include "lperf.h"


#define LUA_PERF_MAP_ENV	"LUA_PERF_MAP"
#define PERF_ARENA_SIZE		(64 * 1024)
#define PERF_CODE_ALIGN		16


#if defined(__CET__) && (__CET__ & 1)
static const unsigned char trampcode[] = {
  0xf3, 0x0f, 0x1e, 0xfa,  /* endbr64 */
  0x55,                    /* push %rbp */
  0x48, 0x89, 0xe5,        /* mov %rsp, %rbp */
  0xff, 0xd2,              /* call *%rdx */
  0x5d,                    /* pop %rbp */
  0xc3                     /* ret */
};
#else
static const unsigned char trampcode[] = {
  0x55,                    /* push %rbp */
  0x48, 0x89, 0xe5,        /* mov %rsp, %rbp */
  0xff, 0xd2,              /* call *%rdx */
  0x5d,                    /* pop %rbp */
  0xc3                     /* ret */
};
#endif


typedef void (*PerfTrampoline) (lua_State *L, CallInfo *ci, luaP_ExecFunc f);


typedef struct PerfArena {
  char *start;
  char *next;
  size_t left;
  struct PerfArena *previous;
} PerfArena;


static FILE *perfmap = NULL;
static int perfmapstatus = 0;  /* 0: unknown; 1: active; -1: disabled */
static PerfArena *arenas = NULL;


static size_t rounduppow2 (size_t size, size_t align) {
  return (size + align - 1) & ~(align - 1);
}


static int perfmapenabled (void) {
  char filename[64];
  const char *e;
  if (perfmapstatus != 0)
    return perfmapstatus > 0;
  perfmapstatus = -1;  /* disabled unless all checks below succeed */
  e = getenv(LUA_PERF_MAP_ENV);
  if (e == NULL || *e == '\0' || strcmp(e, "0") == 0)
    return 0;
  l_sprintf(filename, sizeof(filename), "/tmp/perf-%ld.map", (long)getpid());
  perfmap = fopen(filename, "w");
  if (perfmap == NULL)
    return 0;
  perfmapstatus = 1;
  return 1;
}


int luaP_perfenabled (void) {
  return perfmapenabled();
}


static void writename (const char *name) {
  for (; *name != '\0'; name++) {
    int c = cast_uchar(*name);
    if (c == '\n' || c == '\r')
      c = ' ';
    fputc(c, perfmap);
  }
}


static void writeentry (void *addr, size_t size, const char *name) {
  fprintf(perfmap, "%llx %llx ",
          (unsigned long long)(uintptr_t)addr,
          (unsigned long long)size);
  writename(name);
  fputc('\n', perfmap);
  fflush(perfmap);
}


static void protosymbol (char *buff, size_t buffsize, const Proto *p) {
  char chunk[LUA_IDSIZE];
  const char *source = "?";
  size_t srclen = 1;
  if (p->source != NULL) {
    source = getstr(p->source);
    srclen = tsslen(p->source);
  }
  luaO_chunkid(chunk, source, srclen);
  sprintf(buff, "lua::%s:%d", chunk, p->linedefined);
  UNUSED(buffsize);
  lua_assert(strlen(buff) < buffsize);
}


static int newarena (void) {
  size_t codesize = sizeof(trampcode);
  size_t chunksize = rounduppow2(codesize, PERF_CODE_ALIGN);
  size_t nchunks = PERF_ARENA_SIZE / chunksize;
  size_t arenasize = nchunks * chunksize;
  char *memory;
  PerfArena *arena;
  size_t i;
  lua_assert(nchunks > 0);
  memory = (char *)mmap(NULL, arenasize, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (memory == MAP_FAILED)
    return 0;
  for (i = 0; i < nchunks; i++)
    memcpy(memory + i * chunksize, trampcode, codesize);
  if (mprotect(memory, arenasize, PROT_READ | PROT_EXEC) != 0) {
    munmap(memory, arenasize);
    return 0;
  }
  arena = (PerfArena *)malloc(sizeof(*arena));
  if (arena == NULL) {
    munmap(memory, arenasize);
    return 0;
  }
  arena->start = memory;
  arena->next = memory;
  arena->left = nchunks;
  arena->previous = arenas;
  arenas = arena;
  return 1;
}


static void *newtrampoline (void) {
  size_t chunksize = rounduppow2(sizeof(trampcode), PERF_CODE_ALIGN);
  void *tramp;
  if ((arenas == NULL || arenas->left == 0) && !newarena())
    return NULL;
  tramp = arenas->next;
  arenas->next += chunksize;
  arenas->left--;
  return tramp;
}


static void *gettrampoline (Proto *p) {
  void *tramp;
  char name[LUA_IDSIZE + 32];
  if (p->perf_trampoline != NULL)
    return p->perf_trampoline;
  tramp = newtrampoline();
  if (tramp == NULL)
    return NULL;
  p->perf_trampoline = tramp;
  protosymbol(name, sizeof(name), p);
  writeentry(tramp, sizeof(trampcode), name);
  return tramp;
}


void luaP_calltrampoline (lua_State *L, CallInfo *ci, Proto *p,
                          luaP_ExecFunc f) {
  void *tramp;
  if (!perfmapenabled()) {
    f(L, ci);
    return;
  }
  tramp = gettrampoline(p);
  if (tramp == NULL) {
    f(L, ci);
    return;
  }
  ((PerfTrampoline)tramp)(L, ci, f);
}

#endif
