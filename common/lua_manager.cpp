#include <filesystem>
#include <iterator>
#include <limits>
#include <set>
#include <string>

#include "fmt/format.h"

#if defined( WIN_OS ) && defined( TRACY_ENABLE ) && defined( TRACY_LUA_HOOK )
// The Windows min/max macros clash with std::min inside TracyLua.hpp;
// NOMINMAX must precede the <Windows.h> include below.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif // WIN_OS && TRACY_ENABLE && TRACY_LUA_HOOK

#ifdef WIN_OS
#include <Windows.h>

#endif // OS_WIN

#include "lua_manager.h"

#if defined( TRACY_ENABLE ) && defined( TRACY_LUA_HOOK )
// TracyLua.hpp expects the Lua headers to be included first.
#include "tracy/TracyLua.hpp"
#endif

#include "prj_mngr.h"
#include "device/device.h"
#include "tech_def.h"
#include "modbus_serv.h"

#include "log.h"
//-----------------------------------------------------------------------------
auto_smart_ptr< lua_manager > lua_manager::instance;
bool lua_manager::is_print_stack_traceback = true;
int lua_manager::lua_error_count{ 0 };
std::string lua_manager::last_lua_error{};
//-----------------------------------------------------------------------------
namespace
    {
    // Тексты ошибок, которые уже записаны в журнал. set хранит уникальные
    // сообщения, поэтому отдельные sort и binary_search не нужны.
    std::set< std::string > recorded_lua_errors;

    // Текст ошибки, объект которой в Lua не является строкой.
    const char non_string_lua_error[] = "non-string Lua error";

    /// @brief Текст ошибки из стека Lua.
    ///
    /// Для строки возвращается сама строка, иначе — литерал по типу объекта:
    /// временную std::string из помощника возвращать нельзя.
    const char* lua_error_text( lua_State* L, int index )
        {
        if ( lua_type( L, index ) == LUA_TSTRING )
            {
            return lua_tostring( L, index );
            }

        switch ( lua_type( L, index ) )
            {
            case LUA_TNIL:
                return "non-string Lua error (nil)";
            case LUA_TBOOLEAN:
                return "non-string Lua error (boolean)";
            case LUA_TNUMBER:
                return "non-string Lua error (number)";
            case LUA_TTABLE:
                return "non-string Lua error (table)";
            case LUA_TFUNCTION:
                return "non-string Lua error (function)";
            case LUA_TLIGHTUSERDATA:
            case LUA_TUSERDATA:
                return "non-string Lua error (userdata)";
            case LUA_TTHREAD:
                return "non-string Lua error (thread)";

            default:
                return "non-string Lua error";
            }
        }
    }
//-----------------------------------------------------------------------------
#ifdef PTUSA_TEST
void lua_manager::set_Lua( lua_State* l )
    {
    L = l;
    }

void lua_manager::free_Lua()
    {
    if ( L )
        {
        lua_close( L );
        L = nullptr;
        }
    }
#endif
//-----------------------------------------------------------------------------
lua_manager* lua_manager::get_instance()
    {
    if ( static int is_init = 0; 0 == is_init )
        {
        instance = new lua_manager();
        is_init = 1;
        }

    return instance;
    }
//-----------------------------------------------------------------------------
int check_file( const char* file_name, char* err_str )
    {
    strcpy( err_str, "" );

    FILE* f = fopen( file_name, "r" );
    if ( !f )
        {
        G_LOG->error( err_str, "File \"%s\" not found!", file_name );
        return -1;
        }
    int version = 0;

    if ( char str[ 100 ] = ""; fgets( str, sizeof( str ), f ) )
        {
        int err = sscanf( str, "--version = %d", &version );
        }

    fclose( f );
    f = nullptr;

    if ( G_DEBUG )
        {
        G_LOG->notice( "File \"%s\" version %d.", file_name, version );
        }

    return version;
    }
//-----------------------------------------------------------------------------
const char* FILES[ FILE_CNT ] = {
    "sys.io.lua",
    "sys.devices.lua",
    "sys.objects.lua",

    "main.io.lua",
    "main.objects.lua",
    "main.modbus_srv.lua",
    "main.restrictions.lua", // Keep last for RESTRICTIONS_SCRIPT_N.
};
//-----------------------------------------------------------------------------
//I
//Загружаем последовательно Lua-скрипты. Их структура такова, что все необходимые
//действия реализованы в виде функций, которые потом в определенном порядке
//будут выполнятся.
//Скрипты разделены на системные (общие
//для всех проектов) и проекта (описание отдельного проекта). Системные скрипты
//имеют префикс sys и хранятся в папке "system scripts" на PC. Список скриптов:
// 1. sys.io.lua - функции получения описания I/O и устройств с привязкой к
// каналам ввода\вывода. Они вызываются исполняющей программой (С++).
// 2. sys.devices.lua - функции получения описания технологических устройств
// (клапана, насосы и т.д.). Они вызываются исполняющей программой
// (С++).
// 3. sys.objects.lua - функции получения описания технологических
// объектов (режимы, параметры и т.д.). Они вызываются исполняющей программой
// (С++).
//Пользовательские скрипты имеют префикс main и хранятся в папке конкретного
//проекта. Список скриптов:
// 1. main.io.lua - описание I/O и устройств проекта с привязкой к каналам
// ввода\вывода.
// 2. main.objects.lua - описание технологических объектов (режимы,
// параметры и т.д.) проекта.
// 3. main.plua - пользовательская логика работы проекта.
//Для каждого файла проверяется его наличие и версия (первая строка файла должна
//быть такой: "--version = 1"). Если файла нет или он имеет не поддерживаемую
//версию, то выдается соответствующее сообщение и работа приложения завершается.
//II
//Экспортируем в Lua классы и функции из C++.

//------------------------------------------------------------------------------
namespace
    {
    // u8string() returns a char8_t-based string in C++20, while the
    // printf-style log API expects const char*. Keep the UTF-8 bytes.
    std::string log_path( const std::filesystem::path& path )
        {
        const auto utf8 = path.u8string();
        return std::string( utf8.begin(), utf8.end() );
        }

    std::string log_path( const char* path )
        {
        return log_path( std::filesystem::path( path ).make_preferred() );
        }
    }

int lua_manager::init( lua_State* lua_state, const char* script_name,
    const char* dir, const char* sys_dir, const char* extra_dirs )
    {
    if ( G_DEBUG )
        {
        G_LOG->debug( "Init Lua..." );
        }

    G_LOG->notice( "script_name = \"%s\"", log_path( script_name ).c_str() );

    std::string dir_str( dir );
    std::string sys_dir_str( sys_dir );
    std::string extra_dirs_str( extra_dirs );


    G_LOG->notice( "current working directory: \"%s\"",
        log_path( std::filesystem::current_path() ).c_str() );
    if ( !dir_str.empty() || !sys_dir_str.empty() || !extra_dirs_str.empty() )
        {
        G_LOG->notice( "path = \"%s\", sys_path = \"%s\", extra_paths = \"%s\"",
            log_path( dir ).c_str(), log_path( sys_dir ).c_str(),
            log_path( extra_dirs ).c_str() );
        }

    if ( 0 == lua_state )
        {
        //Инициализация Lua.
        L = lua_open();   // Create Lua context.

        if ( NULL == L )
            {
            G_LOG->critical( "Error creating Lua context." );
            return 1;
            }
        is_free_lua = 1;

        lua_gc( L, LUA_GCSTOP, 0 );
        luaL_openlibs( L );    // Open standard libraries.
#if defined( TRACY_ENABLE ) && defined( TRACY_LUA_HOOK )
        // Line level Lua sampling for profiling builds; it costs CPU, so
        // it is opt-in with -DPTUSA_TRACY_LUA_HOOK=ON on top of
        // -DPTUSA_TRACY=ON.
        lua_sethook(
            L, tracy::LuaHook, LUA_MASKCALL | LUA_MASKLINE | LUA_MASKRET, 0 );
#endif
        }
    else
        {
        L = lua_state;
        is_free_lua = 0;
        }

    const std::string cmd = "package.path = package.path..';";
    std::string package_path = "";
    if ( !dir_str.empty() )
        {
        //Добавление каталога для поиска.
        package_path = dir_str + "?.lua";
        }
    if ( !sys_dir_str.empty() )
        {
        //Добавление каталога с системными скриптами.
        package_path += ";" + sys_dir_str + "?.lua";
        }
    if ( !extra_dirs_str.empty() )
        {
        //Добавление каталога с пользовательскими скриптами.
        package_path += ";" + extra_dirs_str + "?.lua";
        }
    if ( !package_path.empty() )
        {
        package_path += "'";
        if ( luaL_dostring( L, ( cmd + package_path ).c_str() ) != 0 )
            {
            const char* error_message{ lua_error_text( L, -1 ) };

            count_lua_error( error_message );

            G_LOG->critical(
                "Error during C++ call - \"lua_manager::init\" - %s",
                error_message );

            lua_pop( L, 1 );
            return 1;
            }
        }

    //I
    //Проверка наличия и версии скриптов.
    if ( G_DEBUG )
        {
        printf( "Проверка наличия и версии скриптов.\n" );
        }
    char err_str[ 100 ] = "";

    int res = 0;
    for ( int i = 0; i < FILE_CNT; i++ )
        {
        char path[ 100 ];
        std::string& path_str = i < SYS_FILE_CNT ? sys_dir_str : dir_str;
        auto r = fmt::format_to_n(
            path, sizeof( path ), "{}{}", path_str, FILES[ i ] );
        *r.out = 0;
        res = check_file( path, err_str );

        if ( -1 == res )
            {
            sprintf( G_LOG->msg, "File \"%s\" not found.", path );
            G_LOG->write_log( i_log::P_CRIT );
            return 1;
            }

        if ( FILES_VERSION[ i ] != res )
            {
            if ( FILES_VERSION[ i ] < res )
                {
                G_LOG->critical(
                    "File \"%s\" has version %d, must be %d "
                    "(consider updating \"ptusa_main\").",
                    FILES[ i ], res, FILES_VERSION[ i ] );
                }
            else
                {
                G_LOG->critical(
                    "File \"%s\" has version %d, must be %d "
                    "(use previous version \"ptusa_main\").",
                    FILES[ i ], res, FILES_VERSION[ i ] );
                }
            return 1;
            }
        }

    //-Выполнение системных скриптов sys.lua.
    if ( G_DEBUG )
        {
        printf( "Выполнение системных скриптов sys.lua.\n" );
        }

    for ( int i = 0; i < FILE_CNT; i++ )
        {
        char path[ 100 ] = "";
        std::string& path_str = i < SYS_FILE_CNT ? sys_dir_str : dir_str;
        auto r = fmt::format_to_n(
            path, sizeof( path ), "{}{}", path_str, FILES[ i ] );
        *r.out = 0;

        if ( luaL_dofile( L, path ) != 0 )
            {
            const char* error_message{ lua_error_text( L, -1 ) };

            count_lua_error( error_message );
            G_LOG->critical( "%s", error_message );
            lua_pop( L, 1 );

            return 1;
            }
        }

    //II
    //Экспорт в Lua необходимых объектов.
    if ( G_DEBUG )
        {
        printf( "Экспорт в Lua необходимых объектов.\n" );
        }
    tolua_PAC_dev_open( L );

    //-Загрузка параметров.
    if ( G_DEBUG )
        {
        printf( "Загрузка параметров.\n" );
        }
    const int PAC_ID =
        lua_manager::get_instance()->int_no_param_exec_lua_method(
            "system", "get_PAC_id", "main" );
    params_manager::get_instance()->init( PAC_ID );

    //III
    //Выполнение процедуры инициализации.
    if ( G_DEBUG )
        {
        printf( "Выполнение процедуры инициализации.\n" );
        }
    res = G_PROJECT_MANAGER->lua_load_configuration();
    if ( res )
        {
        return res;
        }

    //Инициализация параметров для корректной работы устройств.
    G_DEVICE_MANAGER()->init_rt_params();

    //IV Выполнение основного скрипта ('main.plua').
    if ( G_DEBUG )
        {
        printf( "Выполнение основного скрипта (\"%s\").\n", script_name );
        }

    if ( luaL_loadfile( L, script_name ) != 0 )
        {
        const char* error_message{ lua_error_text( L, -1 ) };

        count_lua_error( error_message );
        G_LOG->critical( "%s", error_message );
        lua_pop( L, 1 );
        return 1;
        }

    if ( int i_line = lua_pcall( L, 0, LUA_MULTRET, 0 ); i_line != 0 )
        {
        const char* error_message{ lua_error_text( L, -1 ) };

        count_lua_error( error_message );
        G_LOG->critical( "%s", error_message );
        lua_pop( L, 1 );
        return 1;
        }
    //-Инициализация Lua.--!>

    //Выполнение пользовательской функции инициализации.
    if ( G_DEBUG )
        {
        printf( "Выполнение пользовательской функции инициализации.\n" );
        }
    res = G_TECH_OBJECT_MNGR()->init_objects();
    if ( res )
        {
        return res;
        }

    const char* PAC_name_rus = G_LUA_MANAGER->char_no_param_exec_lua_method(
        "system", "get_PAC_name_rus", "lua_manager::init" );
    if ( 0 == PAC_name_rus )
        {
        G_LOG->critical( "Lua init error - error reading PAC name (rus)." );
        return 1;
        }
    const char* PAC_name_eng = G_LUA_MANAGER->char_no_param_exec_lua_method(
        "system", "get_PAC_name_eng", "lua_manager::init" );
    if ( 0 == PAC_name_eng )
        {
        G_LOG->critical( "Lua init error - error reading PAC name (eng)." );
        return 1;
        }

#ifndef _USRDLL
    tcp_communicator::init_instance( PAC_name_rus, PAC_name_eng );

    G_CMMCTR->reg_service( device_communicator::C_SERVICE_N,
        device_communicator::write_devices_states_service );
    G_CMMCTR->reg_service( 15, ModbusServ::ModbusService );
#endif

    lua_gc( L, LUA_GCRESTART, 0 );
    lua_gc( L, LUA_GCCOLLECT, 0 );

    //Инициализация параметров при необходимости.
    if ( G_DEBUG )
        {
        printf( "Инициализация параметров при необходимости.\n" );
        }
    params_manager::get_instance()->final_init();

    if ( G_DEBUG )
        {
        printf( "Init Lua Ok.\n" );
        }
    return 0;
    }
//-----------------------------------------------------------------------------
lua_manager::~lua_manager()
    {
    if ( 1 == is_free_lua )
        {
        if ( L )
            {
            lua_close( L );
            L = nullptr;
            }
        }
    }
//-----------------------------------------------------------------------------
bool lua_manager::is_exist_lua_function(
    const char* object_name, const char* function_name ) const
    {
    auto res = false;
    lua_getfield( L, LUA_GLOBALSINDEX, object_name );
    if ( !lua_isnil( L, -1 ) )
        {
        lua_getfield( L, -1, function_name );
        res = lua_isfunction( L, -1 );
        lua_pop( L, 1 );
        }
    lua_pop( L, 1 );
    return res;
    }
//-----------------------------------------------------------------------------
int lua_manager::void_exec_lua_method( const char* object_name,
    const char* function_name, const char* c_function_name ) const
    {
    return exec_lua_method( object_name, function_name, 0, 0, 0 );
    }
//-----------------------------------------------------------------------------
int lua_manager::int_exec_lua_method( const char* object_name,
    const char* function_name, int param, const char* c_function_name ) const
    {
    int res = 0;
    if ( 0 == exec_lua_method( object_name, function_name, param ) )
        {
        res = (int)tolua_tonumber( L, -1, 0 );
        lua_remove( L, -1 );
        }
    else
        {
        res = -1;
        }

    return res;
    }
//-----------------------------------------------------------------------------
int lua_manager::int_2_exec_lua_method( const char* object_name,
    const char* function_name, int param1, int param2,
    const char* c_function_name ) const
    {
    int res = 0;
    if ( 0 == exec_lua_method_var(
                  object_name, function_name, 1, 2, param1, param2 ) )
        {
        res = (int)tolua_tonumber( L, -1, 0 );
        lua_remove( L, -1 );
        }
    else
        {
        res = -1;
        }

    return res;
    }
//-----------------------------------------------------------------------------
void* lua_manager::user_object_exec_lua_method( const char* object_name,
    const char* function_name, int param, const char* c_function_name ) const
    {
    void* res = NULL;
    if ( 0 == exec_lua_method( object_name, function_name, param ) )
        {
        res = tolua_tousertype( L, -1, NULL );
        lua_remove( L, -1 );
        }

    return res;
    }
//-----------------------------------------------------------------------------
int lua_manager::exec_lua_method( const char* object_name,
    const char* function_name, int param, int is_use_param,
    int is_use_lua_return_value ) const
    {
    return exec_lua_method_var( object_name, function_name,
        is_use_lua_return_value, is_use_param ? 1 : 0, param );
    }
//-----------------------------------------------------------------------------
int lua_manager::exec_lua_method_var( const char* object_name,
    const char* function_name, int is_use_lua_return_value, int cnt, ... ) const
    {
    //-Вычисление времени выполнения функций Lua.
    //LARGE_INTEGER start_time;
    //QueryPerformanceCounter( &start_time );

    //    u_long start_time;
    //    start_time = get_millisec();

    const int initial_stack_top{ lua_gettop( L ) };
    lua_pushcclosure( L, error_trace, 0 );
    const int error_function_index{ lua_gettop( L ) };

    int param_count = 0;

    if ( object_name && strcmp( object_name, "" ) != 0 )
        {
        lua_getfield( L, LUA_GLOBALSINDEX, object_name );
        const int object_type{ lua_type( L, -1 ) };
        if ( object_type != LUA_TTABLE && object_type != LUA_TUSERDATA )
            {
            //lua_getfield по остальным типам выходит через lua_error мимо
            //восстановления стека, поэтому такие объекты не вызываем.
            //Тип userdata допустим: методы C++-объектов tolua лежат в
            //метатаблице и доступны через ее __index.
            lua_settop( L, initial_stack_top );
            return 1;
            }

        lua_getfield( L, -1, function_name );
        if ( lua_type( L, -1 ) == LUA_TNIL )
            {
            lua_settop( L, initial_stack_top );
            return 1;
            }

        lua_remove( L, -2 );
        lua_getfield( L, LUA_GLOBALSINDEX, object_name );

        param_count++;
        }
    else
        {
        lua_getfield( L, LUA_GLOBALSINDEX, function_name );
        }

    va_list param;
    va_start( param, cnt );
    while ( cnt > 0 )
        {
        int par = va_arg( param, int );
        lua_pushnumber( L, par );
        param_count++;
        cnt--;
        }
    va_end( param );

    int results_count = is_use_lua_return_value == 1 ? 1 : 0;
    int res{ lua_pcall( L, param_count, results_count, error_function_index ) };

    if ( res )
        {
        // Учитывается любой неудачный вызов, а не только вызов
        // обработчика ошибок: Lua 5.1 не вызывает его при нехватке памяти.
        if ( res == LUA_ERRMEM )
            {
            //Обработчик не вызывался: текст ошибки лежит на стеке, читаем
            //его до восстановления стека.
            count_lua_error( lua_error_text( L, -1 ) );
            }
        else
            {
            //Для обычного runtime-сбоя текст уже запомнил error_trace.
            count_lua_error();
            }

        lua_settop( L, initial_stack_top );
        }
    else
        {
        lua_remove( L, error_function_index ); //Удаляем функцию error_trace.
        }

    //LARGE_INTEGER finish_time;
    //QueryPerformanceCounter( &finish_time );
    //LARGE_INTEGER tick_per_sec;
    //QueryPerformanceFrequency( &tick_per_sec );
    //LONGLONG call_time = finish_time.QuadPart - start_time.QuadPart;
    //int tiks_per_mcsec = tick_per_sec.QuadPart / ( 1000 * 1000 );
    //double dt = call_time / tiks_per_mcsec;
    //dt += 1;

    //    u_long finish_time;
    //    finish_time = get_millisec();
    //    u_long call_time = finish_time - start_time;
    //    printf( "Lua call time - %lums\n", call_time );

    return res;
    }
//-----------------------------------------------------------------------------
void lua_manager::count_lua_error( const char* message )
    {
    //Запоминаем текст: по нему тесты и диагностика определяют, какая именно
    //ошибка была погашена внутри lua_pcall.
    if ( message != nullptr )
        {
        last_lua_error = message;
        }

    if ( lua_error_count < ( std::numeric_limits< int >::max )() )
        {
        lua_error_count++;
        }
    }
//-----------------------------------------------------------------------------
void lua_manager::note_lua_error( lua_State* L, const char* message )
    {
    const char* error_message{ message != nullptr ? message
                                                  : non_string_lua_error };

    const std::string error_str{ error_message };

    //Запоминаем текст последней ошибки и для повторяющихся сообщений.
    last_lua_error = error_str;

    if ( !recorded_lua_errors.insert( error_str ).second )
        {
        //Такая ошибка уже записана в журнал, повторно ее не пишем.
        return;
        }

    auto res = snprintf(
        G_LOG->msg, i_log::C_BUFF_SIZE, "Lua error: %s", error_str.c_str() );
    if ( res < 0 )
        {
        res = 0;
        }
    else if ( res >= i_log::C_BUFF_SIZE )
        {
        // snprintf усёк сообщение: в буфере осталось
        // ровно C_BUFF_SIZE - 1 символов и нуль-терминатор.
        res = i_log::C_BUFF_SIZE - 1;
        }
    if ( res > 0 && G_LOG->msg[ res - 1 ] != '\n' &&
         res + 1 < i_log::C_BUFF_SIZE )
        {
        // Добавляем последний CR.
        G_LOG->msg[ res++ ] = '\n';
        G_LOG->msg[ res ] = '\0';
        }

    if ( is_print_stack_traceback )
        {
        res += snprintf( G_LOG->msg + res, i_log::C_BUFF_SIZE - res,
            "Lua stack traceback:" );

        lua_Debug ar{};
        int level{ 1 };

        while ( lua_getstack( L, level, &ar ) && i_log::C_BUFF_SIZE - res > 0 )
            {
            lua_getinfo( L, "Sln", &ar );

            // Lua 5.1 не всегда может определить имя функции: для
            // главного чанка и безымянных функций ar.name равен
            // nullptr, а печать nullptr через %s - неопределенное
            // поведение. Поэтому печатаем то, что знает ar.what.
            // Для C-функций номер строки неизвестен (-1), и
            // собственный debug.traceback из Lua его не печатает.
            if ( ar.currentline > 0 )
                {
                res += snprintf( G_LOG->msg + res, i_log::C_BUFF_SIZE - res,
                    "\n\t%s:%d:", ar.short_src, ar.currentline );
                }
            else
                {
                res += snprintf( G_LOG->msg + res, i_log::C_BUFF_SIZE - res,
                    "\n\t%s:", ar.short_src );
                }

            if ( ar.name != nullptr )
                {
                res += snprintf( G_LOG->msg + res, i_log::C_BUFF_SIZE - res,
                    " in function '%s' ('%s')", ar.name, ar.namewhat );
                }
            else if ( strcmp( ar.what, "main" ) == 0 )
                {
                res += snprintf( G_LOG->msg + res, i_log::C_BUFF_SIZE - res,
                    " in main chunk" );
                }
            else if ( strcmp( ar.what, "C" ) == 0 )
                {
                res += snprintf(
                    G_LOG->msg + res, i_log::C_BUFF_SIZE - res, " in ?" );
                }
            else
                {
                res += snprintf( G_LOG->msg + res, i_log::C_BUFF_SIZE - res,
                    " in function <%s:%d>", ar.short_src, ar.linedefined );
                }
            level++;
            }
        }

    G_LOG->write_log( i_log::P_ERR );

    if ( recorded_lua_errors.size() > MAX_ERRORS )
        {
        //Удаляется алфавитное начало набора, как и раньше после сортировки.
        recorded_lua_errors.erase( recorded_lua_errors.begin(),
            std::next( recorded_lua_errors.begin(), MAX_ERRORS / 2 ) );
        }
    }
//-----------------------------------------------------------------------------
#ifdef PTUSA_TEST
void lua_manager::reset_lua_error_count()
    {
    lua_error_count = 0;
    last_lua_error.clear();
    recorded_lua_errors.clear();
    }
#endif
//-----------------------------------------------------------------------------
int lua_manager::error_trace( lua_State* L )
    {
    //Тип нужно определить до lua_pop: после него объект ошибки недоступен.
    const char* error_message{ lua_error_text( L, -1 ) };
    lua_pop( L, 1 );

    note_lua_error( L, error_message );

    return 0;
    }
//-----------------------------------------------------------------------------
int lua_manager::int_no_param_exec_lua_method( const char* object_name,
    const char* function_name, const char* c_function_name ) const
    {
    int res = 0;
    if ( 0 == exec_lua_method( object_name, function_name, 0, 0, 1 ) )
        {
        res = (int)tolua_tonumber( L, -1, 0 );
        lua_remove( L, -1 );
        }
    else
        {
        res = 1;
        }

    return res;
    }
//-----------------------------------------------------------------------------
const char* lua_manager::char_exec_lua_method( const char* object_name,
    const char* function_name, int param, const char* c_function_name ) const
    {
    const char* res = 0;
    if ( 0 == exec_lua_method( object_name, function_name, param, 1, 1 ) )
        {
        res = tolua_tostring( L, -1, 0 );
        lua_remove( L, -1 );
        }

    return res;
    }
//-----------------------------------------------------------------------------
const char* lua_manager::char_no_param_exec_lua_method( const char* object_name,
    const char* function_name, const char* c_function_name ) const
    {
    const char* res = 0;
    if ( 0 == exec_lua_method( object_name, function_name, 0, 0, 1 ) )
        {
        res = tolua_tostring( L, -1, 0 );
        lua_remove( L, -1 );
        }

    return res;
    }
//-----------------------------------------------------------------------------
int lua_manager::exec_Lua_str( const char* Lua_str, const char* error_str,
    bool is_print_error_msg /*= true */ ) const
    {
    if ( int res = luaL_dostring( L, Lua_str ); res != 0 )
        {
        const char* error_message{ lua_error_text( L, -1 ) };

        count_lua_error( error_message );

        if ( is_print_error_msg )
            {
            sprintf( G_LOG->msg, "Error during C++ call - \"%s\" - %s\n",
                error_str, error_message );
            G_LOG->write_log( i_log::P_ERR );
            }

        lua_pop( L, 1 );
        return 1;
        }

    return 0;
    }
//-----------------------------------------------------------------------------
lua_State* lua_manager::get_Lua() const
    {
    return L;
    }
//-----------------------------------------------------------------------------
int lua_manager::reload_script( int script_n, const char* script_function_name,
    char* res_str, int max_res_str_length )
    {
    res_str[ 0 ] = 0;

    G_LOG->notice( "Start reload Lua script №%d.", script_n );

    if ( 0 == L )
        {
        return 1;
        }

    if ( script_n < 0 || script_n >= FILE_CNT )
        {
        G_LOG->error(
            "Reload Lua script error - script_n out of range "
            "(%d, FILE_CNT=%d).",
            script_n, FILE_CNT );
        return 1;
        }

    //Проверка наличия и версии скрипта.
    char err_str[ 100 ] = "";

    int res = 0;

    char path[ 100 ];
    if ( script_n < SYS_FILE_CNT )
        {
        sprintf( path, "%s%s", G_PROJECT_MANAGER->sys_path.c_str(),
            FILES[ script_n ] );
        }
    else
        {
        sprintf(
            path, "%s%s", G_PROJECT_MANAGER->path.c_str(), FILES[ script_n ] );
        }

    res = check_file( path, err_str );

    if ( -1 == res )                             // ../system scripts
        {
        res = check_file( FILES[ script_n ], err_str ); // .
        if ( -1 == res )
            {
            G_LOG->error( "%s", err_str );
            strcpy( res_str, err_str );
            return 1;
            }
        }

    if ( FILES_VERSION[ script_n ] != res )
        {
        sprintf( err_str,
            "File \"%s\" has version %d, must be %d "
            "(consider updating program \"ptusa_main\").",
            FILES[ script_n ], res, FILES_VERSION[ script_n ] );
        G_LOG->error( "%s", err_str );
        strcpy( res_str, err_str );
        return 1;
        }

    ////Сохранение предыдущей функции скрипта. Оставлен шаблон, все работает
    // и так при ошибке в новой функции.
    //char f_name[ 100 ];
    //sprintf( f_name, "%s_old = %s\n",
    //    script_function_name, script_function_name );
    //if ( luaL_dostring( L, f_name ) != 0 )
    //    {
    //    sprintf( G_LOG->msg, "\nReload Lua script - %s", lua_tostring( L, -1 ) );
    //    G_LOG->write_log( i_log::P_ERR );
    //    lua_pop( L, 1 );
    //    return 1;
    //    }

    //-Выполнение скрипта.
    if ( luaL_dofile( L, path ) != 0 )
        {
        //Первый путь мог не сработать: ошибку учитываем только если не
        //сработает и запасной, иначе reload считается успешным.
        lua_pop( L, 1 );
        if ( luaL_dofile( L, FILES[ script_n ] ) != 0 )
            {
            const char* error_message{ lua_error_text( L, -1 ) };

            count_lua_error( error_message );
            snprintf( G_LOG->msg, i_log::C_BUFF_SIZE, "Reload Lua script - %s",
                error_message );
            G_LOG->write_log( i_log::P_ERR );

            strncpy( res_str, G_LOG->msg + 1 /*не копируем первый \n*/,
                max_res_str_length );
            lua_pop( L, 1 );

            ////Выполнение предыдущей функции скрипта. Оставлен шаблон, все работает
            // и так при ошибке в новой функции.
            //sprintf( f_name, "%s = %s_old\n",
            //    script_function_name, script_function_name );
            //if ( luaL_dostring( L, f_name ) != 0 )
            //    {
            //    sprintf( G_LOG->msg, "\nReload Lua script - %s", lua_tostring( L, -1 ) );
            //    G_LOG->write_log( i_log::P_ERR );
            //    lua_pop( L, 1 );
            //    }

            return 1;
            }
        }

    G_LOG->notice( "Reload Lua script \"%s\" - Ok.", path );
    return 0;
    }
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
