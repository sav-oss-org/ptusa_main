cmake_minimum_required(VERSION 3.31)

set(CMAKE_VERBOSE_MAKEFILE ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_POLICY_DEFAULT_CMP0048 NEW)

project(ptusa_main VERSION 2026.12.22.1)

message(STATUS "CMake version: ${CMAKE_VERSION}")
message(STATUS "CMake executable: ${CMAKE_COMMAND}")
message(STATUS "CMake configured from: ${CMAKE_BINARY_DIR}")

if(UNIX AND NOT APPLE)
    set(LINUX TRUE)
endif()

if(LINUX)
    SET(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fPIC")
    SET(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fPIC")
endif()

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
################# create targets ##############################################

if(LINUX)
    add_compile_definitions(LINUX_OS)
elseif(WIN32)
    add_compile_definitions(WIN_OS)
    add_compile_definitions(SIMPLE_LOG)
endif()

add_compile_definitions(TEST_SPEED MODBUS)

# Project data directory on the controller (#1684). On the
# `AXC F 2000 EA` the directory `/opt/main` requires root
# privileges, so the device presets override the value with
# `/home/admin/main` (or `/main` inside an application container).
set(PTUSA_PAC_DATA_DIR "/opt/main" CACHE STRING
    "Project data directory on the controller")
add_compile_definitions(PTUSA_PAC_DATA_DIR="${PTUSA_PAC_DATA_DIR}")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/$<CONFIG>")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/$<CONFIG>")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/$<CONFIG>")

if(MSVC)
    add_compile_options("/utf-8")

    # Исключить конфликтующую библиотеку
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /NODEFAULTLIB:LIBCMTD")
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} /NODEFAULTLIB:LIBCMTD")
endif(MSVC)

configure_file( version_info.in version_info.h @ONLY)

# Build identification data: generated header and BUILDINFO.txt
# (#1647). Must run after project().
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/BuildInfo.cmake")

set(BUILD_SHARED_LIBS OFF)
add_subdirectory(deps/fmt EXCLUDE_FROM_ALL)
set(BUILD_SHARED_LIBS ON)

add_subdirectory(deps/lua EXCLUDE_FROM_ALL)

# Use the standard Windows Lua 5.1 DLL name (lua51.dll) so that ptusa_main.dll
# is compatible with external Lua 5.1 runtimes (e.g., EPLANner) that use
# lua51.dll instead of lua.dll.
if(WIN32)
    set_target_properties(liblua PROPERTIES OUTPUT_NAME lua51)
endif()

set(LUA_LIBRARIES liblua)
set(LUA_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/deps/lua/lua/src;${CMAKE_BINARY_DIR}/deps/lua/lua)

add_subdirectory(deps/toluapp EXCLUDE_FROM_ALL)

add_subdirectory(deps/zlib EXCLUDE_FROM_ALL)

# Google Test configuration.
set(INSTALL_GTEST OFF)
set(INSTALL_GMOCK OFF)
# Build as static libraries to avoid DLL export issues.
set(BUILD_SHARED_LIBS OFF)
# Use dynamic CRT (/MD) to match the main project.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
# Скрыть внутренние символы для уменьшения размера бинарника.
set(gtest_hide_internal_symbols ON CACHE BOOL "" FORCE)
add_subdirectory(deps/googletest EXCLUDE_FROM_ALL)
set(BUILD_SHARED_LIBS ON)

# subhook поддерживает только x86, поэтому нужен лишь тестам;
# EXCLUDE_FROM_ALL не даёт собирать его в ACF-сборках.
add_subdirectory(deps/subhook EXCLUDE_FROM_ALL)

# Google Benchmark configuration.
if(NOT MINGW)
    # Не собирать внутренние тесты benchmark.
    set(BENCHMARK_ENABLE_TESTING OFF)
    # Не использовать libc++ (MSVC использует свою STL).
    set(BENCHMARK_USE_LIBCXX OFF)
    # Собирать как статическую библиотеку.
    set(BUILD_SHARED_LIBS OFF)
    # Не создавать install targets.
    set(BENCHMARK_ENABLE_INSTALL OFF)
    if(WIN32)
        # Отключить GTest-тесты benchmark (требуют pthreads).
        set(BENCHMARK_ENABLE_GTEST_TESTS OFF)
        # Использовать Win32 threads вместо pthreads.
        set(CMAKE_USE_WIN32_THREADS_INIT ON)
    endif()
    add_subdirectory(deps/benchmark EXCLUDE_FROM_ALL)
    set(BUILD_SHARED_LIBS ON)
endif()

add_subdirectory(deps/open62541 EXCLUDE_FROM_ALL)

add_subdirectory(deps/cxxopts EXCLUDE_FROM_ALL)

add_subdirectory(deps/lunarmodules/luafilesystem EXCLUDE_FROM_ALL)
add_subdirectory(deps/lunarmodules/luasystem EXCLUDE_FROM_ALL)
add_subdirectory(deps/lunarmodules/term EXCLUDE_FROM_ALL)
add_subdirectory(deps/lunarmodules/luassert EXCLUDE_FROM_ALL)

add_subdirectory(deps/lunarmodules/luasql EXCLUDE_FROM_ALL)

add_subdirectory(deps/tracy EXCLUDE_FROM_ALL)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/ToluaCopyIfDifferent.cmake")

file(GLOB common_src CONFIGURE_DEPENDS
        common/PAC-driver/*.cpp
        common/util/*.c
        common/util/*.cpp
        common/*.cpp

        PAC/common/*.cpp
        PAC/common/sys/*.cpp
        PAC/common/device/*.cpp
        PAC/IoT/*.cpp)

file(GLOB test_src CONFIGURE_DEPENDS
            test/*.cpp
            test/device/*.cpp
			test/sys/*.cpp
            test/dll/*.cpp)

if(LINUX)
    file(GLOB linux_src CONFIGURE_DEPENDS
            PAC/linux/*.cpp
            PAC/linux/PAC_PC/*.cpp)
endif()

if(WIN32)
    file(GLOB win_src CONFIGURE_DEPENDS
            common/win_util/*.cpp

            PAC/win/*.cpp
            PAC/win/PAC_PC/*.cpp)
endif()

if(LINUX)
    add_executable(${PROJECT_NAME} ${common_src} ${linux_src}
            PAC_control_projects/main_control_prg/main_cycle.cpp
            PAC_control_projects/main_control_prg/main.cpp )

    add_library(libptusa_main SHARED ${common_src} ${linux_src}
            PAC_control_projects/main_control_prg/main_control_dll_vc/main_control_dll_vc.cpp)

    add_executable(main_test ${common_src} ${linux_src} ${test_src}
           PAC_control_projects/main_control_prg/main_cycle.cpp
           PAC_control_projects/main_control_prg/main_control_dll_vc/main_control_dll_vc.cpp
           test/main_test.cpp)

    add_executable(main_performance_test ${common_src} ${linux_src}
           test/performance/main_performance_test.cpp
           PAC_control_projects/main_control_prg/version.rc)

    if(ARP_DEVICE)
        # plcncli resolves SDK types only for a project settings file with a valid target,
        # so keep the CLI project settings in the build tree: the source folder holds only
        # hand written component and program code. Include detection is skipped, otherwise
        # plcncli generates its own CMakeLists.txt inside the PLCnext Engineer sources.
        set(PLCNEXT_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/PAC/linux/PAC_PLCnext/PtusaPLCnextEngineer")
        set(PLCNEXT_PROJECT_DIR "${CMAKE_BINARY_DIR}/PtusaPLCnextEngineer")

        # Rewrite the settings file on every configure so that re-adding the target
        # stays idempotent: plcncli rejects a duplicate target and appends a second
        # <Target> when the full SDK version changes. The previously registered target
        # is restored from the cached device version on standalone reconfigure.
        file(WRITE "${PLCNEXT_PROJECT_DIR}/plcnext.proj"
            "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
            "<ProjectSettings xmlns=\"http://www.phoenixcontact.com/schema/cliproject\">\n"
            "  <Type>project</Type>\n"
            "  <Version>4.0</Version>\n"
            "  <Name>PtusaPLCnextEngineer</Name>\n"
            "  <GenerateDTArrayNameByType>true</GenerateDTArrayNameByType>\n"
            "  <GenerateNamespaces>true</GenerateNamespaces>\n"
            "</ProjectSettings>\n")

        # The short SDK version comes from the preset environment, but a standalone
        # re-configure has no preset environment, so fall back to the cached device version.
        set(PLCNEXT_TARGET_VERSION "$ENV{ARP_DEVICE_SHORT_VERSION}")
        if(NOT PLCNEXT_TARGET_VERSION AND ARP_DEVICE_VERSION MATCHES "^([0-9]+\.[0-9]+)")
            set(PLCNEXT_TARGET_VERSION "${CMAKE_MATCH_1}")
        endif()

        if(PLCNEXT_TARGET_VERSION)
            execute_process(COMMAND plcncli set target --add
                -p "${PLCNEXT_PROJECT_DIR}"
                -n "${ARP_DEVICE}"
                -v "${PLCNEXT_TARGET_VERSION}"
                --quiet
                COMMAND_ECHO STDOUT )
        else()
            message(WARNING
                "No short SDK version: plcncli will generate without a valid target.")
        endif()

        execute_process(COMMAND plcncli
            generate code -p "${PLCNEXT_PROJECT_DIR}" -s "${PLCNEXT_SOURCE_DIR}" -n -o "${PLCNEXT_PROJECT_DIR}/intermediate/code" --verbose
            WORKING_DIRECTORY ${PLCNEXT_SOURCE_DIR}
            COMMAND_ECHO STDOUT
            RESULT_VARIABLE PLCNCLI_CODE_RESULT )
        if(NOT PLCNCLI_CODE_RESULT EQUAL 0)
            message(FATAL_ERROR
                "plcncli generate code failed with exit code ${PLCNCLI_CODE_RESULT}.")
        endif()

        execute_process(COMMAND plcncli
            generate config -p "${PLCNEXT_PROJECT_DIR}" -s "${PLCNEXT_SOURCE_DIR}" -n -o "${PLCNEXT_PROJECT_DIR}/intermediate/config" --verbose
            WORKING_DIRECTORY ${PLCNEXT_SOURCE_DIR}
            COMMAND_ECHO STDOUT
            RESULT_VARIABLE PLCNCLI_CONFIG_RESULT )
        if(NOT PLCNCLI_CONFIG_RESULT EQUAL 0)
            message(FATAL_ERROR
                "plcncli generate config failed with exit code ${PLCNCLI_CONFIG_RESULT}.")
        endif()

        file(GLOB PLCnext_engineer_src CONFIGURE_DEPENDS
            PAC/linux/PAC_PLCnext/PtusaPLCnextEngineer/*.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/PAC/linux/PAC_PLCnext/*.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/PAC/linux/PAC_PLCnext/PtusaPLCnextEngineer/*.cpp
            ${CMAKE_BINARY_DIR}/PtusaPLCnextEngineer/intermediate/code/*.cpp )

        add_library(PtusaPLCnextEngineer SHARED
            ${common_src} ${linux_src} ${PLCnext_engineer_src}
            PAC_control_projects/main_control_prg/main_cycle.cpp )
    endif()

elseif(WIN32)
    add_executable(${PROJECT_NAME} ${common_src} ${win_src}
            PAC_control_projects/main_control_prg/main_cycle.cpp
            PAC_control_projects/main_control_prg/main.cpp
            PAC_control_projects/main_control_prg/version.rc)

    add_library(libptusa_main SHARED ${common_src} ${win_src}
            PAC_control_projects/main_control_prg/main_control_dll_vc/main_control_dll_vc.cpp
            PAC_control_projects/main_control_prg/main_control_dll_vc/dllmain.cpp
            PAC_control_projects/main_control_prg/version.rc)

    add_executable(main_test ${common_src} ${win_src} ${test_src}
           test/main_test.cpp
           PAC_control_projects/main_control_prg/main_cycle.cpp
           PAC_control_projects/main_control_prg/main_control_dll_vc/main_control_dll_vc.cpp
           PAC_control_projects/main_control_prg/version.rc)

    if(NOT MINGW)
        add_executable(main_performance_test ${common_src} ${win_src}
               test/performance/main_performance_test.cpp
               PAC_control_projects/main_control_prg/version.rc)
    endif()

    regenerate_tolua_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/PAC/common/PAC_dev_lua.cpp"
        PAC_dev
        "${CMAKE_CURRENT_SOURCE_DIR}/PAC/common/toloa++/pkg/PAC_dev.hh")
endif()

if(NOT ARP_DEVICE)
    add_dependencies(libptusa_main lua)
endif()

# В кросс-сборке драйвер ODBC не собирается (нет sql.h), цель может отсутствовать.
if(TARGET luasql_odbc)
    add_dependencies(lua lfs luasystem term_core luassert_copy luasql_odbc)
else()
    add_dependencies(lua lfs luasystem term_core luassert_copy)
endif()

if(MSVC)
    set_property(TARGET libptusa_main PROPERTY VS_DEBUGGER_COMMAND "lua.exe")
endif()

target_compile_definitions(main_test PUBLIC DEBUG_NO_IO_MODULES)
target_compile_definitions(libptusa_main PUBLIC DEBUG_NO_IO_MODULES)
if(NOT MINGW)
    target_compile_definitions(main_performance_test PUBLIC DEBUG_NO_IO_MODULES)
endif()

if(ARP_DEVICE)
    target_compile_definitions(PtusaPLCnextEngineer PUBLIC PAC_PLCNEXT)
    target_compile_definitions(ptusa_main PUBLIC PAC_PC)
    target_compile_definitions(libptusa_main PUBLIC PAC_PC)
    target_compile_definitions(main_performance_test PUBLIC PAC_PC)
else()
    add_compile_definitions(PAC_PC)
endif()

if(ARP_DEVICE OR MINGW)
    list(INSERT CMAKE_MODULE_PATH 0 "${ARP_TOOLCHAIN_CMAKE_MODULE_PATH}")

    set_target_properties(main_test PROPERTIES EXCLUDE_FROM_ALL TRUE)
endif()

option(CODE_COVERAGE "Enable coverage reporting" OFF)
if(CODE_COVERAGE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  # Add required flags (GCC & LLVM/Clang)
  target_compile_options(main_test PUBLIC
    -O0        # no optimization
    -g         # generate debug info
    --coverage # sets all required flags
    )

  target_link_libraries(main_test gcov)
  target_link_options(main_test PUBLIC --coverage)
endif()

set_target_properties (libptusa_main PROPERTIES OUTPUT_NAME ptusa_main PREFIX "")
target_compile_definitions(libptusa_main PUBLIC _USRDLL)

target_compile_definitions(main_test PUBLIC PTUSA_TEST)

###############################################################################

################# project include-paths #######################################

set(GENERAL_INCLUDES
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/common>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/common/util>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/common/PAC-driver>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/PAC/common>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/PAC/common/sys>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/PAC_control_projects/main_control_prg>

        $<BUILD_INTERFACE:${PROJECT_BINARY_DIR}>

if (WIN32)
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/common/win_util>

        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/PAC/win>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/PAC/win/PAC_PC>
elseif (LINUX)
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/PAC/linux>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/PAC/linux/PAC_PC>

if(ARP_DEVICE)
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/PAC/linux/PAC_PLCnext/PtusaPLCnextEngineer>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/PtusaPLCnextEngineer/intermediate/code>
endif()

endif ()
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/deps/open62541/open62541/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/deps/open62541/open62541/plugins/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/deps/open62541/open62541/arch>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/deps/open62541/open62541/deps>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/deps/open62541/open62541/src_generated>

        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/PAC/IoT>

        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/deps/toluapp/toluapp/include>

        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/deps/lua/lua/src>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/deps/lua/lua>

        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/deps/zlib/zlib>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/deps/zlib/zlib>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/deps/fmt/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/deps/cxxopts/cxxopts/include>)

target_include_directories(${PROJECT_NAME} PUBLIC ${GENERAL_INCLUDES})
target_include_directories(libptusa_main PUBLIC ${GENERAL_INCLUDES})
if(ARP_DEVICE)
    target_include_directories(PtusaPLCnextEngineer PUBLIC ${GENERAL_INCLUDES})
endif()

set(TEST_INCLUDES
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/deps/googletest/googletest/include>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/deps/googletest/googletest>

        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/deps/googletest/googlemock/include>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/deps/googlemock/googlemock>)

target_include_directories(main_test PUBLIC ${GENERAL_INCLUDES} ${TEST_INCLUDES})
if(NOT MINGW)
    target_include_directories(main_performance_test PUBLIC ${GENERAL_INCLUDES})
endif()

###############################################################################

################# set link options ############################################
# WARNING:                                                                    #
# Without --no-undefined the linker will not check, whether all necessary     #
# libraries are linked. When a library which is necessary is not linked,      #
# the firmware will crash and there will be NO indication why it crashed.     #
###############################################################################
if(LINUX)
    target_link_options(${PROJECT_NAME} PRIVATE LINKER:--no-undefined)
	target_link_options(${PROJECT_NAME} PRIVATE LINKER:--as-needed)
endif()
###############################################################################

if(ARP_DEVICE)
    set_target_properties(${PROJECT_NAME} PROPERTIES INSTALL_RPATH $ORIGIN)
endif()

################# add link targets ############################################
if(ARP_DEVICE)
    find_package(ArpDevice REQUIRED)

    message(STATUS "ARP_DEVICE_VERSION=${ARP_DEVICE_VERSION}")
	message(STATUS "ARP_DEVICE_SHORT_VERSION=${ARP_DEVICE_SHORT_VERSION}")
	message(STATUS "ARP_DEVICE_SHORT_VERSION_BUILD=${ARP_DEVICE_SHORT_VERSION_BUILD}")

	if(${ARP_VERSION_MAJOR} GREATER_EQUAL "25")
		find_package(Arp REQUIRED)
		target_link_libraries(PtusaPLCnextEngineer PRIVATE Arp::ALL)
	else()
		find_package(ArpProgramming REQUIRED)
		target_link_libraries(PtusaPLCnextEngineer PRIVATE ArpDevice ArpProgramming)
	endif()

    target_link_libraries(PtusaPLCnextEngineer PRIVATE
		liblua_static toluapp_lib_static zlibstatic
		fmt::fmt open62541::open62541)
endif()

################# add link targets ############################################

target_link_libraries(${PROJECT_NAME} PRIVATE liblua_static toluapp_lib_static zlibstatic fmt::fmt)
target_link_libraries(libptusa_main toluapp_lib_static zlibstatic fmt::fmt)

if(PTUSA_TRACY)
    # Instrument the production executable and, on AXC controllers, the
    # PLCnext application library. Keeping TracyClient out of the test
    # binaries preserves ctest timing and exit codes; the guarded
    # instrumentation compiles to nothing there because TRACY_ENABLE is a
    # PUBLIC definition of the TracyClient target.
    target_link_libraries(${PROJECT_NAME} PRIVATE TracyClient)
    if(TARGET PtusaPLCnextEngineer)
        target_link_libraries(PtusaPLCnextEngineer PRIVATE TracyClient)
    endif()
    if(PTUSA_TRACY_LUA_HOOK)
        # The line level Lua hook slows the control cycle; it stays
        # opt-in even inside a profiling build.
        target_compile_definitions(${PROJECT_NAME} PRIVATE TRACY_LUA_HOOK)
        if(TARGET PtusaPLCnextEngineer)
            target_compile_definitions(PtusaPLCnextEngineer
                PRIVATE TRACY_LUA_HOOK)
        endif()
    endif()
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE open62541::open62541)
target_link_libraries(libptusa_main open62541::open62541)
target_link_libraries(main_test open62541::open62541)
if(NOT MINGW)
    target_link_libraries(main_performance_test open62541::open62541)
endif()

target_link_libraries(main_test liblua_static toluapp_lib_static zlibstatic GTest::gtest GTest::gmock subhook fmt::fmt)

if(NOT MINGW)
    target_link_libraries(main_performance_test liblua_static toluapp_lib_static zlibstatic fmt::fmt benchmark::benchmark)
endif()

if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE wsock32 ws2_32)
    target_link_libraries(libptusa_main liblua wsock32 ws2_32)
    target_link_libraries(main_test wsock32 ws2_32)
    if(NOT MINGW)
        target_link_libraries(main_performance_test wsock32 ws2_32)
    endif()

elseif (LINUX)
    target_link_libraries(libptusa_main liblua_static)
endif()

###############################################################################
#Установка библиотеки PLCnext Engineer под устройство.
if(ARP_DEVICE)
    string(REGEX REPLACE "^.*\\(([0-9]+\.[0-9]+\.[0-9]+\.[0-9]+).*$" "\\1" _ARP_SHORT_DEVICE_VERSION ${ARP_DEVICE_VERSION})
    install(TARGETS ${PROJECT_NAME} libptusa_main PtusaPLCnextEngineer
        LIBRARY DESTINATION ${ARP_DEVICE}_${_ARP_SHORT_DEVICE_VERSION}/$<CONFIG>/lib
        ARCHIVE DESTINATION ${ARP_DEVICE}_${_ARP_SHORT_DEVICE_VERSION}/$<CONFIG>/lib
        RUNTIME DESTINATION ${ARP_DEVICE}_${_ARP_SHORT_DEVICE_VERSION}/$<CONFIG>/bin)

    install(CODE "execute_process(COMMAND plcncli
                deploy -s \"${CMAKE_CURRENT_SOURCE_DIR}/PAC/linux/PAC_PLCnext/PtusaPLCnextEngineer\"
                -t \"${ARP_DEVICE},${ARP_DEVICE_VERSION}\"
                -f \"${CMAKE_BINARY_DIR}/\${CMAKE_INSTALL_CONFIG_NAME}/libPtusaPLCnextEngineer.so|.\"
                --verbose
            WORKING_DIRECTORY \"${CMAKE_BINARY_DIR}/PtusaPLCnextEngineer\"
            COMMAND_ECHO STDOUT )")
     install(FILES ${CMAKE_BINARY_DIR}/PtusaPLCnextEngineer/bin/PtusaPLCnextEngineer.pcwlx
        DESTINATION ${ARP_DEVICE}_${_ARP_SHORT_DEVICE_VERSION}/$<CONFIG>)

    unset(_ARP_SHORT_DEVICE_VERSION)
else()
    install(TARGETS ${PROJECT_NAME} libptusa_main
        LIBRARY DESTINATION $<CONFIG>
        RUNTIME DESTINATION $<CONFIG>)
endif()

###############################################################################
#Приложение ACF: цели упаковки *.app. Сборка приложения не требует
#генерации проекта PLCnext Engineer, поэтому блок не зависит от ARP_DEVICE.
set(PTUSA_ACF_DEVICE "AXCF2000EA" CACHE STRING
    "Устройство для каталога установки приложения ACF")
set(PTUSA_ACF_DEVICE_VERSION "26.0.4.13" CACHE STRING
    "Версия SDK для каталога установки приложения ACF")
set(_PTUSA_ACF_DIR "${PTUSA_ACF_DEVICE}_${PTUSA_ACF_DEVICE_VERSION}")

#Готовые пакеты приложений ACF (*.app) кладутся в bin/apps и попадают
#в установочный каталог рядом с бинарниками (app/).
if(EXISTS "${CMAKE_SOURCE_DIR}/bin/apps")
    install(DIRECTORY "${CMAKE_SOURCE_DIR}/bin/apps/"
        DESTINATION ${_PTUSA_ACF_DIR}/$<CONFIG>/app
        FILES_MATCHING PATTERN "*.app")
endif()

#Копирование только готовых *.app в установочный каталог — без сборки
#остальных целей (полезно, когда пакет собран отдельно, на контроллере):
#    cmake --build bin/build/AXCF2000-Acf --target install_app
add_custom_target(install_app
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "${CMAKE_SOURCE_DIR}/bin/install/${_PTUSA_ACF_DIR}/${CMAKE_BUILD_TYPE}/app"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/bin/apps"
        "${CMAKE_SOURCE_DIR}/bin/install/${_PTUSA_ACF_DIR}/${CMAKE_BUILD_TYPE}/app"
    COMMENT "Копирование готовых *.app в bin/install/"
    VERBATIM)

#Упаковка приложения ACF: образ и *.app собираются на контроллере
#(tools/mkapp-pac.sh), затем пакет раскладывается в
#bin/apps и bin/install/<устройство>/<конфигурация>/app.
#Запуск: cmake --build <каталог сборки> --target acf_package
#В Visual Studio — цель "acf_package" в CMake Targets View.
#Версия пакета ACF: по умолчанию из версии программы.
#Например, версия программы 2026.11.11.1 даёт пакет 26.11.11.
#Переопределение: -DPTUSA_APP_VERSION=...
if(PROJECT_VERSION_MAJOR GREATER_EQUAL 2000)
    math(EXPR _PTUSA_APP_YEAR "${PROJECT_VERSION_MAJOR} - 2000")
else()
    set(_PTUSA_APP_YEAR "${PROJECT_VERSION_MAJOR}")
endif()
set(_PTUSA_APP_VERSION_DEFAULT
    "${_PTUSA_APP_YEAR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}")
#При смене версии программы вычисленное значение обновляется в кэше
#само; значение, заданное вручную, сохраняется.
if(DEFINED PTUSA_APP_VERSION AND NOT PTUSA_APP_VERSION STREQUAL ""
        AND DEFINED _PTUSA_APP_VERSION_PREV
        AND PTUSA_APP_VERSION STREQUAL _PTUSA_APP_VERSION_PREV)
    set(PTUSA_APP_VERSION "${_PTUSA_APP_VERSION_DEFAULT}" CACHE STRING
        "Версия приложения ACF (*.app)" FORCE)
else()
    set(PTUSA_APP_VERSION "${_PTUSA_APP_VERSION_DEFAULT}" CACHE STRING
        "Версия приложения ACF (*.app)")
endif()
set(_PTUSA_APP_VERSION_PREV "${_PTUSA_APP_VERSION_DEFAULT}" CACHE INTERNAL
    "Версия приложения ACF из версии программы")
#Имя приложения: у Debug-сборки суффикс _debug, чтобы различались
#файлы пакетов, образы и тома данных.
set(PTUSA_APP_NAME "ptusamain" CACHE STRING "Имя приложения ACF (*.app)")
set(PTUSA_APP_EXEC_ARGS "main.plua" CACHE STRING "Exec= в quadlet (например '-d main.plua')")
set(PTUSA_APP_HOST "" CACHE STRING "Адрес контроллера для упаковки (пусто = tools/local-settings.cmake или IOL_HOST)")
set(PTUSA_APP_SSH_KEY "" CACHE STRING "Ключ PuTTY для упаковки (пусто = tools/local-settings.cmake или IOL_SSH_KEY)")
#Режим упаковки: пусто — remote, local — сборка пакета на Linux.
set(PTUSA_ACF_MODE "" CACHE STRING "Режим упаковки ACF (пусто = remote, local — Linux)")
#Каталог PLCnext SDK для режимов local и remote; пусто — из окружения.
set(PTUSA_ACF_SDK "$ENV{PLCNEXT_SDK_ROOT}" CACHE STRING "Каталог PLCnext SDK (пусто = из окружения)")

add_custom_target(acf_package
    COMMAND ${CMAKE_COMMAND}
        "-DCFG=$<CONFIG>"
        "-DNAME=${PTUSA_APP_NAME}"
        "-DVERSION=${PTUSA_APP_VERSION}"
        "-DEXEC_ARGS=${PTUSA_APP_EXEC_ARGS}"
        "-DHOST=${PTUSA_APP_HOST}"
        "-DKEY=${PTUSA_APP_SSH_KEY}"
        "-DMODE=${PTUSA_ACF_MODE}"
        "-DSDK=${PTUSA_ACF_SDK}"
        "-DDEVICE_DIR=${_PTUSA_ACF_DIR}"
        "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
        -P "${CMAKE_SOURCE_DIR}/tools/package-acf-app.cmake"
    COMMENT "Сборка *.app на контроллере и раскладка в bin/install"
    VERBATIM)

option(PTUSA_ACF_PACKAGE_AFTER_BUILD
    "Упаковывать *.app после каждой сборки ptusa_main" OFF)
if(PTUSA_ACF_PACKAGE_AFTER_BUILD)
    add_custom_command(TARGET ptusa_main POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            "-DCFG=$<CONFIG>"
            "-DNAME=${PTUSA_APP_NAME}"
            "-DVERSION=${PTUSA_APP_VERSION}"
            "-DEXEC_ARGS=${PTUSA_APP_EXEC_ARGS}"
            "-DHOST=${PTUSA_APP_HOST}"
            "-DKEY=${PTUSA_APP_SSH_KEY}"
            "-DMODE=${PTUSA_ACF_MODE}"
            "-DSDK=${PTUSA_ACF_SDK}"
            "-DDEVICE_DIR=${_PTUSA_ACF_DIR}"
            "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
            -P "${CMAKE_SOURCE_DIR}/tools/package-acf-app.cmake"
        COMMENT "Упаковка *.app после сборки (PTUSA_ACF_PACKAGE_AFTER_BUILD=ON)"
        VERBATIM)
endif()

enable_testing()
add_test(run_no_command_line_arguments ${PROJECT_NAME})
if (WIN32)
    set_tests_properties( run_no_command_line_arguments
        PROPERTIES PASS_REGULAR_EXPRESSION
[[
(.*)
  -v, --version            Print version info
  -d, --debug              Enable debugging
      --no_io              No communicate with I\\O nodes \(default: true\)
      --read_only_io       Read only from I\\O nodes \(default: true\)
  -p, --port arg           Param port \(default: 10000\)
  -h, --help               Print help info
  -r, --rcrc               Reset params
      --opc arg            OPC UA server behavior \(off, r, rw\)
      --opc_user arg       OPC UA server user name, no endpoint encryption
      --opc_pass arg       OPC UA server password, no endpoint encryption
      --opc_pass_file arg  OPC UA password file, not shown in process list
      --sys_path arg       Sys path \(default: \./sys\)
      --path arg           Path \(default: \.\)
      --extra_paths arg    Extra paths \(default: \./dairy-sys\)
      --sleep_time arg     Sleep time, ms \(default: 2\)
]] )
else()
    set_tests_properties( run_no_command_line_arguments
        PROPERTIES PASS_REGULAR_EXPRESSION
[[
(.*)
  -v, --version            Print version info
  -d, --debug              Enable debugging
      --no_io              No communicate with I\\O nodes
      --read_only_io       Read only from I\\O nodes
  -p, --port arg           Param port \(default: 10000\)
  -h, --help               Print help info
  -r, --rcrc               Reset params
      --opc arg            OPC UA server behavior \(off, r, rw\)
      --opc_user arg       OPC UA server user name, no endpoint encryption
      --opc_pass arg       OPC UA server password, no endpoint encryption
      --opc_pass_file arg  OPC UA password file, not shown in process list
      --sys_path arg       Sys path \(default: \./sys\)
      --path arg           Path \(default: \.\)
      --extra_paths arg    Extra paths \(default: \./dairy-sys\)
      --sleep_time arg     Sleep time, ms \(default: 2\)
]] )
endif()

#Проверка формата пакета ACF без контроллера.
#Режим check пишет квадлет и манифест и сверяет поля.
#Отрицательные тесты ловят версию выше 255, идентификатор
#короче 14 цифр и секрет в строке Exec=.
#У каждого теста свой каталог IOL_WORK: упаковщик удаляет
#рабочий каталог, поэтому параллельный ctest -j не делит
#один путь между тестами.
if(UNIX)
    add_test(NAME acf_package_dry_run
        COMMAND ${CMAKE_COMMAND} -E env
            IOL_MODE=check
            IOL_DRYRUN=1
            "IOL_TARGET=AXC F 2000 EA"
            IOL_FIRMWARE=26.0.0
            IOL_PROJECT_DIR=/home/admin/main
            "IOL_WORK=${CMAKE_BINARY_DIR}/acf_test/dry_run"
            ${CMAKE_COMMAND}
            -DMODE=check
            "-DCFG=$<CONFIG>"
            -DVERSION=1.2.3
            "-DBINARY=$<TARGET_FILE:${PROJECT_NAME}>"
            -DIDENTIFIER=10000000000001
            -DEXEC_ARGS=main.plua
            "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
            -P "${CMAKE_SOURCE_DIR}/tools/package-acf-app.cmake")
    set_tests_properties(acf_package_dry_run PROPERTIES
        PASS_REGULAR_EXPRESSION "ACF_CHECK_OK")

    add_test(NAME acf_package_bad_version
        COMMAND ${CMAKE_COMMAND} -E env
            IOL_MODE=check
            IOL_DRYRUN=1
            "IOL_TARGET=AXC F 2000 EA"
            IOL_FIRMWARE=26.0.0
            IOL_PROJECT_DIR=/home/admin/main
            "IOL_WORK=${CMAKE_BINARY_DIR}/acf_test/bad_version"
            ${CMAKE_COMMAND}
            -DMODE=check
            "-DCFG=$<CONFIG>"
            -DVERSION=1.2.300
            "-DBINARY=$<TARGET_FILE:${PROJECT_NAME}>"
            -DIDENTIFIER=10000000000001
            -DEXEC_ARGS=main.plua
            "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
            -P "${CMAKE_SOURCE_DIR}/tools/package-acf-app.cmake")
    set_tests_properties(acf_package_bad_version PROPERTIES
        PASS_REGULAR_EXPRESSION "<= 255")

    add_test(NAME acf_package_bad_identifier
        COMMAND ${CMAKE_COMMAND} -E env
            IOL_MODE=check
            IOL_DRYRUN=1
            "IOL_TARGET=AXC F 2000 EA"
            IOL_FIRMWARE=26.0.0
            IOL_PROJECT_DIR=/home/admin/main
            "IOL_WORK=${CMAKE_BINARY_DIR}/acf_test/bad_identifier"
            ${CMAKE_COMMAND}
            -DMODE=check
            "-DCFG=$<CONFIG>"
            -DVERSION=1.2.3
            "-DBINARY=$<TARGET_FILE:${PROJECT_NAME}>"
            -DIDENTIFIER=12345
            -DEXEC_ARGS=main.plua
            "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
            -P "${CMAKE_SOURCE_DIR}/tools/package-acf-app.cmake")
    set_tests_properties(acf_package_bad_identifier PROPERTIES
        PASS_REGULAR_EXPRESSION "ACF_CHECK_FAIL_IDENTIFIER")

    add_test(NAME acf_package_secret_exec
        COMMAND ${CMAKE_COMMAND} -E env
            IOL_MODE=check
            IOL_DRYRUN=1
            "IOL_TARGET=AXC F 2000 EA"
            IOL_FIRMWARE=26.0.0
            IOL_PROJECT_DIR=/home/admin/main
            "IOL_WORK=${CMAKE_BINARY_DIR}/acf_test/secret_exec"
            ${CMAKE_COMMAND}
            -DMODE=check
            "-DCFG=$<CONFIG>"
            -DVERSION=1.2.3
            "-DBINARY=$<TARGET_FILE:${PROJECT_NAME}>"
            -DIDENTIFIER=10000000000001
            "-DEXEC_ARGS=-password x"
            "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
            -P "${CMAKE_SOURCE_DIR}/tools/package-acf-app.cmake")
    set_tests_properties(acf_package_secret_exec PROPERTIES
        PASS_REGULAR_EXPRESSION "ACF_CHECK_FAIL_SECRET")
endif()

# Общие пути в Lua package.path
set(LUA_MODULES_PATH "${CMAKE_CURRENT_SOURCE_DIR}/deps/lunarmodules")
set(LUA_BUSTED_PATH_INIT_CMD
    "package.path = package.path..';${LUA_MODULES_PATH}/busted/?/init.lua'")
set(LUA_BUSTED_PATH_FILES_CMD
    "package.path = package.path..';${LUA_MODULES_PATH}/busted/?.lua'")
set(LUA_LIBRARIES_PATH "${PROJECT_BINARY_DIR}/$<CONFIG>/?${CMAKE_SHARED_LIBRARY_SUFFIX}")
set(DEMO_PATH "${CMAKE_CURRENT_SOURCE_DIR}/demo_projects/T1-PLCnext-Demo")
set(LUA_T1_DEMO_EARGS_CMD
    "package.path = package.path..'"
    "./?.lua"
    "${LUA_MODULES_PATH}/penlight/lua/?.lua"
    "${LUA_MODULES_PATH}/luasystem/luasystem/?/init.lua"
    "${LUA_MODULES_PATH}/mediator/src/?.lua"
    "${LUA_MODULES_PATH}/term/term/?/init.lua"
    "${LUA_MODULES_PATH}/term/term/?.lua"
    "${PROJECT_BINARY_DIR}/$<CONFIG>/?.lua" #luassert
    "${PROJECT_BINARY_DIR}/$<CONFIG>/?/init.lua"
    "${LUA_MODULES_PATH}/say/say/src/?/init.lua"
    "${LUA_MODULES_PATH}/dkjson/?.lua"
    "${LUA_MODULES_PATH}/cliargs/src/?.lua'")

if(NOT ARP_DEVICE AND NOT MINGW AND NOT SKIP_DEMO)
    add_test(NAME T1-PLCnext-Demo_main COMMAND ${PROJECT_NAME} main.plua1
		    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/demo_projects/T1-PLCnext-Demo )
    set_tests_properties(T1-PLCnext-Demo_main PROPERTIES
        PASS_REGULAR_EXPRESSION "Error: Script file 'main\.plua1' does not exist.")

    add_test(NAME Busted-test COMMAND lua
                -e "${LUA_BUSTED_PATH_INIT_CMD}"
                -e "${LUA_BUSTED_PATH_FILES_CMD}"
                -e "package.path = package.path..';${LUA_MODULES_PATH}/penlight/lua/?.lua'"
                ${LUA_MODULES_PATH}/busted/busted.lua)

    add_test(NAME T1-PLCnext-Demo COMMAND lua
                -e "package.path = package.path..';./?.lua'"
                -e "${LUA_BUSTED_PATH_INIT_CMD}"
                -e "${LUA_BUSTED_PATH_FILES_CMD}"
                -e "${LUA_T1_DEMO_EARGS_CMD}"
                -e "package.cpath = package.cpath..';${LUA_LIBRARIES_PATH}'"
                ${DEMO_PATH}/spec/ptusa_main.lua
            WORKING_DIRECTORY ${DEMO_PATH})

    if(LINUX)
        add_test(NAME T1-PLCnext-Demo_valgrind COMMAND valgrind
                --error-exitcode=1
                --num-callers=100
                --leak-check=full
                --verbose
                --track-origins=yes
                --show-leak-kinds=all
                "$<TARGET_FILE:lua>"
                -e "${LUA_BUSTED_PATH_INIT_CMD}"
                -e "${LUA_BUSTED_PATH_FILES_CMD}"
                -e "${LUA_T1_DEMO_EARGS_CMD}"
                -e "package.cpath = package.cpath..';${LUA_LIBRARIES_PATH}'"
                ${DEMO_PATH}/spec/ptusa_main.lua
            WORKING_DIRECTORY ${DEMO_PATH})
    endif()


    add_test(NAME save-speed-benchmark COMMAND main_performance_test
            --benchmark_out=${CMAKE_BINARY_DIR}/benchmark_result.json --benchmark_out_format=json
            --benchmark_context=pwd=`${CMAKE_CURRENT_SOURCE_DIR}/demo_projects/T1-PLCnext-Demo`
            --benchmark_counters_tabular=true
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/demo_projects/T1-PLCnext-Demo)

    set_property(TEST save-speed-benchmark PROPERTY RUN_SERIAL 1)
endif()

include(GoogleTest)

# Groups of tests that must not run fully parallel under `ctest -j`.
# The names are plain CMake lists; `list(JOIN)` composes the GTest
# filter strings below, so no entry needs a trailing colon and a
# missing separator cannot silently break a filter.

# Тесты, которые захватывают stdout - выполняются последовательно.
set(STDOUT_CAPTURE_LOCKED_FILTER
    "io_device.get_AO"
    "io_device.get_AO_read_data"
    "dev_stub.print"
    "analog_io_device.set_cmd"
    "watchdog.set_property"
    "device_communicator.print"
    "action.print"
    "operation_state.print"
    "operation_state.to_step"
    "operation.on_extra_step_debug_output"
    "operation.evaluate_from_run_to_pause"
    "wash_action.print"
    "PAC_critical_errors_manager.set_global_error"
    "uni_io_manager.write_outputs"
    "SRAM.safe_save_create_error_logged_once"
    "SRAM.storage_directory_create_error_logged"
    "SRAM.storage_directory_write_error_logged"
    "tech_object.set_mode"
    "project_manager.proc_main_params"
    "project_manager.lua_load_configuration"
    "project_manager.apply_opc_mode"
    "OPCUA_server_test.credentials")

# Тесты, которые используют общий tcp_communicator socket
set(TCP_SOCKET_LOCKED_FILTER
    "tcp_communicator_linux_restart.*"
    "tcp_communicator.evaluate"
    "tcp_communicator.recvtimeout"
    "device_communicator.write_devices_states_service"
    "pp_mode_alarm.pp_mode_activation_deactivation"
    "pp_mode_alarm.cfg_bus_error_activation_deactivation"
    "pp_mode_alarm.e_communicate"
    "main_cycle.main_cycle"
    "PAC_info.set_cmd"
    "LuaManagerTest.init_success")

set(CIPLINE_SAVE_DEVICE_FILTER
    "cipline_tech_object.save_device")

list(JOIN TCP_SOCKET_LOCKED_FILTER ":" TCP_SOCKET_LOCKED_FILTER_STR)
list(JOIN STDOUT_CAPTURE_LOCKED_FILTER ":" STDOUT_CAPTURE_LOCKED_FILTER_STR)
list(JOIN CIPLINE_SAVE_DEVICE_FILTER ":" CIPLINE_SAVE_DEVICE_FILTER_STR)

# GTest splits a filter string at the first '-' into a positive and
# a negative section, so '-' must never appear inside a name.
foreach(locked_filter TCP_SOCKET_LOCKED_FILTER
        STDOUT_CAPTURE_LOCKED_FILTER
        CIPLINE_SAVE_DEVICE_FILTER)
    foreach(locked_name ${${locked_filter}})
        if(locked_name MATCHES "-")
            message(FATAL_ERROR
                "locked test name must not contain '-': ${locked_name}")
        endif()
    endforeach()
endforeach()

# Everything except the locked groups: the '*' positive section
# matches all tests, the tail after '-' excludes the locked ones.
set(UNLOCKED_FILTER_STR
    "*-${TCP_SOCKET_LOCKED_FILTER_STR}:${STDOUT_CAPTURE_LOCKED_FILTER_STR}:${CIPLINE_SAVE_DEVICE_FILTER_STR}")

# Discover tests that use shared tcp_communicator socket and serialize them.
gtest_discover_tests(main_test
    DISCOVERY_TIMEOUT 30
    TEST_FILTER ${TCP_SOCKET_LOCKED_FILTER_STR}
    PROPERTIES RESOURCE_LOCK tcp_socket)

gtest_discover_tests(main_test
    DISCOVERY_TIMEOUT 30
    TEST_FILTER ${CIPLINE_SAVE_DEVICE_FILTER_STR}
    PROPERTIES RUN_SERIAL 1)

# Тесты, которые захватывают stdout - выполняются последовательно
# (без параллелизма, чтобы избежать гонки на stdout)
gtest_discover_tests(main_test
    DISCOVERY_TIMEOUT 30
    TEST_FILTER ${STDOUT_CAPTURE_LOCKED_FILTER_STR}
    PROPERTIES RUN_SERIAL 1)

# Discover all remaining tests.
gtest_discover_tests(main_test
    DISCOVERY_TIMEOUT 30
    TEST_FILTER ${UNLOCKED_FILTER_STR})

# Прогон main_test в одном процессе со случайным порядком тестов
# (--gtest_shuffle) для отлова зависимостей от порядка выполнения
# (см. issue #1501 и #1502). gtest печатает в лог сид выбранный
# случайно, поэтому упавший порядок воспроизводится ключом
# --gtest_random_seed.
#
# Каждый тест штатно исполняется своим отдельным процессом (см.
# gtest_discover_tests выше), поэтому зависимости по общим файлам и
# TCP-портам между тестами в CI не проявляются. Данный прогон
# монопольный (RUN_SERIAL), чтобы не мешать штатным процессам.
set(MAIN_TEST_SHUFFLE_FILTER
    "analog_io_device.set_cmd:"
    "analog_valve_ey.set_string_property:"
    "cipline_tech_object.save_device:"
    "counter.set_cmd:"
    "delay_off_action.evaluate:"
    "device_communicator.write_devices_states_service:"
    "device_manager.clear_io_devices:"
    "device_manager.get_device:"
    "device_manager.save_device:"
    "errors_manager.evaluate:"
    "iolink_dev_test.converter_iolink_ao_get_state:"
    "iolink_dev_test.temperature_e_iolink_tm311_get_error_description:"
    "iolink_dev_test.temperature_e_iolink_tm311_get_state:"
    "i_simple_error.modbus_client:"
    "LuaManagerTest.*:"
    "main_cycle.main_cycle:"
    "OPCUA_server.evaluate:"
    # Строки добавлены по CI-перемешиванию на Linux
    # после обновления ветки: в однопроцессном
    # прогоне эти тесты падают или портят
    # соседей; их изоляция - отдельная работа.
    "PAC_info.force_save_params_failure_logged:"
    "PAC_info.is_emulator:"
    "PAC_info_io_test.combined_errors_both:"
    "ParamsRecipeAdapterTest.set_cmd:"
    "ParamsRecipeManagerTest.evaluate:"
    "ParamsRecipeManagerTest.save_device:"
    "PID.direct_set_value:"
    "PID.save_device:"
    "pressure_e.pressure_e:"
    "project_manager.lua_load_configuration:"
    "project_manager.proc_main_params:"
    "siren_lights_manager.siren_lights_manager:"
    "SRAM.safe_save_create_error_logged_once:"
    "SRAM.safe_save_write_error:"
    "SRAM.storage_directory_create_error_logged:"
    "SRAM.storage_directory_write_error_logged:"
    "simple_error.save_as_Lua_str:"
    "threshold_regulator.*:"
    "toLuapp.tolua_PAC_dev_get_delta_millisec00:"
    "uni_io_manager.read_inputs:"
    "uni_io_manager.write_outputs:"
    "valve_DO1_DI1_off.*:"
    "valve_iolink_mix_proof.valve_iolink_mix_proof:"
    "valve_iolink_shut_off_sorio.save_device:"
    "valve_iolink_shut_off_thinktop.valve_iolink_shut_off_thinktop:"
    "watchdog_bit.*:"
    "watchdog_counter.*:"
    "watchdog.set_property:"
    "wages_eth.direct_set_tcp_buff:"
    "wages_pxc_axl.direct_set_value:"
    "wages_RS232.get_value_from_wages:"
    "wash_action.finalize:")

# Список известных грязных тестов: сами они в перемешивании не
# участвуют и другим участвовать не дают. По мере исправления
# зависимостей от порядка список должен сокращаться, записи
# исправленного удаляются. Строки, помеченные issue, можно снять
# после слияния соответствующих исправлений.
string(REPLACE ";" "" MAIN_TEST_SHUFFLE_FILTER_STR
    "${MAIN_TEST_SHUFFLE_FILTER}")

# Отдельная пустая рабочая директория: штатные тесты оставляют в
# build/ свои файлы (SRAM, профи, eeprom), а их наличие меняет
# поведение тестов, поэтому прогон не должен зависеть от этого
# осадка. При повторной конфигурации CMake эту директорию не
# вычищает, поэтому перед каждым запуском ctest ее чистит
# служебный тест фикстуры.
add_test(NAME main_test.shuffle_order.setup
    COMMAND ${CMAKE_COMMAND}
        -Ddir=${CMAKE_BINARY_DIR}/shuffle_order_run
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/CleanTestRunDir.cmake)

set_tests_properties(main_test.shuffle_order.setup
    PROPERTIES FIXTURES_SETUP shuffle_run_dir)

add_test(NAME main_test.shuffle_order
    COMMAND $<TARGET_FILE:main_test>
        --gtest_shuffle
        --gtest_brief=1
        --gtest_filter=-${MAIN_TEST_SHUFFLE_FILTER_STR})

set_tests_properties(main_test.shuffle_order
    PROPERTIES
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/shuffle_order_run
        RUN_SERIAL TRUE
        FIXTURES_REQUIRED shuffle_run_dir)

###############################################################################

################# valgrind memcheck of the unit tests #########################

# Run the unit-test binary under Valgrind memcheck when MEMORY_CHECK=ON.
# The module registers no test on non-Linux platforms or without valgrind.
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/MemcheckTest.cmake")

if(NOT ARP_DEVICE)
    run_memcheck_test(main_test)
endif()

###############################################################################
