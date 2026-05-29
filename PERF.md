# Profiling Lua with Linux perf

This build can expose Lua functions to Linux `perf` through a perf map file.
When enabled, Lua writes generated-code symbols to `/tmp/perf-$PID.map`, so
`perf report` and `perf script` can show Lua functions in sampled call stacks.

**Warning:** Tail-calls consume the C stack in the current implementation, so can lead to stackoverflow.

## Requirements

- Linux on x86_64
- Lua built with `-DLUA_USE_PERF`
- Linux `perf`, with permission to sample the target process

Build Lua with perf support, debug information, and frame pointers:

```sh
make clean
make MYCFLAGS='-std=c99 -DLUA_USE_LINUX -DLUA_USE_READLINE -DLUA_USE_PERF -g -O2 -fno-omit-frame-pointer'
```

If you already use custom flags, add `-DLUA_USE_PERF` and preferably
`-g -O2 -fno-omit-frame-pointer`. On non-Linux or non-x86_64 targets,
`LUA_USE_PERF` compiles to a no-op.

## Recording

Set `LUA_PERF_MAP=1` when recording:

```sh
LUA_PERF_MAP=1 perf record -F 99 --call-graph fp -- ./lua script.lua
perf report
```

For embedded Lua, build the Lua library with `-DLUA_USE_PERF` and run the host
application the same way. `LUA_PERF_MAP` is disabled when unset, empty, or `0`.

Keep the matching `/tmp/perf-$PID.map` file with `perf.data` if you
report later or on another machine.

## Speedscope

Speedscope can import `perf script` text output:

```sh
perf script -i perf.data > perf-script.txt
```

Load `perf-script.txt` on [https://www.speedscope.app/](https://www.speedscope.app/).

For a less noisy view of Lua stacks, filter adjacent interpreter dispatch
frames before loading the file:

```sh
perf/perf-script-for-speedscope perf-script.txt > perf-speedscope.txt
```

The filter removes only `luaV_execute` frames immediately next to `lua::`
perf-map frames. Keep the raw `perf.data`, matching `/tmp/perf-$PID.map`, and
unfiltered `perf-script.txt` as the canonical profile artifacts.
