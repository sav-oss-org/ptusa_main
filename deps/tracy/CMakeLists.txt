# Experimental Tracy profiler integration. Disabled by default; configure
# with -DPTUSA_TRACY=ON and connect the Tracy GUI to port 8086/tcp by
# default.
option(PTUSA_TRACY "Instrument executables with the Tracy profiler client" OFF)
option(PTUSA_TRACY_LUA_HOOK
    "Sample every Lua line in profiling builds (needs PTUSA_TRACY)" OFF)
option(PTUSA_TRACY_SAMPLING
    "Keep the call stack sampling profiler enabled (needs PTUSA_TRACY)" ON)

if(NOT PTUSA_TRACY)
    if(PTUSA_TRACY_LUA_HOOK)
        message(WARNING
            "PTUSA_TRACY_LUA_HOOK has no effect without PTUSA_TRACY=ON")
    endif()
    if(NOT PTUSA_TRACY_SAMPLING)
        message(WARNING
            "PTUSA_TRACY_SAMPLING=OFF has no effect without PTUSA_TRACY=ON")
    endif()
    return()
endif()

set(TRACY_ENABLE ON)
set(TRACY_ON_DEMAND ON)
set(TRACY_STATIC ON)

if(NOT PTUSA_TRACY_SAMPLING)
    # Tracy enables call stack sampling by default; TRACY_NO_SAMPLING is
    # the upstream option that removes it from the client build.
    set(TRACY_NO_SAMPLING ON)
endif()

add_subdirectory(tracy EXCLUDE_FROM_ALL)
