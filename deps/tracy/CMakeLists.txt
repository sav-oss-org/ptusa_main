# Experimental Tracy profiler integration. Disabled by default; configure
# with -DPTUSA_TRACY=ON and connect the Tracy GUI to port 8086/tcp by
# default.
option(PTUSA_TRACY "Instrument executables with the Tracy profiler client" OFF)
option(PTUSA_TRACY_LUA_HOOK
    "Sample every Lua line in profiling builds (needs PTUSA_TRACY)" OFF)

if(NOT PTUSA_TRACY)
    if(PTUSA_TRACY_LUA_HOOK)
        message(WARNING
            "PTUSA_TRACY_LUA_HOOK has no effect without PTUSA_TRACY=ON")
    endif()
    return()
endif()

set(TRACY_ENABLE ON)
set(TRACY_ON_DEMAND ON)
set(TRACY_STATIC ON)

add_subdirectory(tracy EXCLUDE_FROM_ALL)
