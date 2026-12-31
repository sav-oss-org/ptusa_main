#include "PAC_info_tests.h"
#include "bus_coupler_io.h"
#include "OPCUAServer.h"
#include "lua_manager.h"
#include "tech_def.h"
#include "param_ex.h"
#include "build_info.h"
#include "temp_cwd.h"
#include <cstdio>
#include <cstring>
#include <cerrno>

// Мок для G_OPCUA_SERVER.
class MockOPCUAServer : public OPCUA_server
    {
    public:
        MOCK_METHOD( UA_StatusCode, init_all_and_start, (), ( override ) );
        MOCK_METHOD( void, shutdown, (), ( override ) );

        MockOPCUAServer()
            {
            instance = this;
            }

        ~MockOPCUAServer() final
            {
            if ( instance == this )
                {
                instance = nullptr;
                }
            }

        static OPCUA_server& get_mock_instance()
            {
            return *instance;
            }

    private:
        inline static thread_local MockOPCUAServer* instance{ nullptr };
    };

TEST( PAC_info, OPCUA_server_start_fail )
    {
    MockOPCUAServer mockServer;

    auto get_OPC_hook =
        subhook_new( reinterpret_cast<void*>( &OPCUA_server::get_instance ),
            reinterpret_cast<void*>( &MockOPCUAServer::get_mock_instance ),
            SUBHOOK_64BIT_OFFSET );
    subhook_install( get_OPC_hook );

    // Подготовка: сервер вернёт ошибку.
    EXPECT_CALL( mockServer, init_all_and_start() )
        .WillOnce( ::testing::Return( 0xBADF00D ) );
    EXPECT_CALL( mockServer, shutdown() );

    // Установим начальное значение параметра.
    G_PAC_INFO()->par[ PAC_info::P_IS_OPC_UA_SERVER_ACTIVE ] = 0;
    // Активируем сервер (будет ошибка).
    auto ret = G_PAC_INFO()->set_cmd( "P_IS_OPC_UA_SERVER_ACTIVE", 0, 1 );
    EXPECT_EQ( ret, 1 );

    // Тест не должен оставлять в общем объекте грязный результат команды
    // (текст ошибки запуска сервера), иначе он «протечёт» в соседние тесты.
    EXPECT_EQ(
        0, G_PAC_INFO()->set_cmd( "CMD", 0,
               static_cast<double>( PAC_info::COMMANDS::CLEAR_RESULT_CMD ) ) );

    subhook_remove( get_OPC_hook );
    subhook_free( get_OPC_hook );
    }

TEST( PAC_info, clear_result_cmd )
    {
    MockOPCUAServer mockServer;

    auto get_OPC_hook =
        subhook_new( reinterpret_cast<void*>( &OPCUA_server::get_instance ),
            reinterpret_cast<void*>( &MockOPCUAServer::get_mock_instance ),
            SUBHOOK_64BIT_OFFSET );
    subhook_install( get_OPC_hook );

    // Подготовка: сервер вернёт ошибку, и ответ команды станет грязным.
    EXPECT_CALL( mockServer, init_all_and_start() )
        .WillOnce( ::testing::Return( 0xBADF00D ) );
    EXPECT_CALL( mockServer, shutdown() );

    G_PAC_INFO()->par[ PAC_info::P_IS_OPC_UA_SERVER_ACTIVE ] = 0;
    EXPECT_EQ( 1, G_PAC_INFO()->set_cmd( "P_IS_OPC_UA_SERVER_ACTIVE", 0, 1 ) );

    subhook_remove( get_OPC_hook );
    subhook_free( get_OPC_hook );

    const auto MAX_SIZE = 1000;
    char buff[ MAX_SIZE ] = { 0 };
    G_PAC_INFO()->save_device( buff );
    EXPECT_NE( nullptr, std::strstr( buff, "\tCMD_ANSWER=\"OPC UA" ) );

    // Команда очистки результата должна убирать и текст ответа команды.
    EXPECT_EQ(
        0, G_PAC_INFO()->set_cmd( "CMD", 0,
               static_cast<double>( PAC_info::COMMANDS::CLEAR_RESULT_CMD ) ) );

    buff[ 0 ] = 0;
    G_PAC_INFO()->save_device( buff );
    EXPECT_NE( nullptr, std::strstr( buff, "\tCMD_ANSWER=\"\",\n" ) );
    }

TEST( PAC_info, reload_restrictions )
    {
    auto L = lua_open();
    G_LUA_MANAGER->set_Lua( L );

    const char* file_name = "main.restrictions.lua";
    FILE* f = std::fopen( file_name, "w+" );
    ASSERT_NE( f, nullptr );
    std::fprintf( f,
        "--version = 1\n"
        "restrictions = { reload_marker = 1415 }\n" );
    std::fclose( f );

    auto ret = G_PAC_INFO()->set_cmd( "CMD", 0,
        static_cast<double>( PAC_info::COMMANDS::RELOAD_RESTRICTIONS ) );
    EXPECT_EQ( 0, ret );

    lua_getfield( L, LUA_GLOBALSINDEX, "restrictions" );
    ASSERT_TRUE( lua_istable( L, -1 ) );
    lua_getfield( L, -1, "reload_marker" );
    EXPECT_EQ( 1415, lua_tointeger( L, -1 ) );
    lua_pop( L, 2 );

    std::remove( file_name );
    G_LUA_MANAGER->free_Lua();
    }

TEST( PAC_info, set_cmd )
    {
    // Команды сброса и сохранения параметров пишут eeprom.bin и
    // nvram.bin в текущий каталог, поэтому тест работает в
    // собственном временном каталоге (#1658).
    TempCwd cwd{ "PAC_info.set_cmd" };

    auto L = lua_open();
    G_LUA_MANAGER->set_Lua( L );

    PAC_critical_errors_manager::get_instance()->reset_all_error();

    G_PAC_INFO()->set_cmd( "CMD", 0,
        static_cast<double>( PAC_info::COMMANDS::RELOAD_RESTRICTIONS ) );


    // OPC UA сервер должен запуститься, так как по умолчанию он активен,
    // а данная команда как раз устанавливает параметры в значения по
    // умолчанию.
    G_PAC_INFO()->par[ PAC_info::P_IS_OPC_UA_SERVER_ACTIVE ] = 0;
    G_OPCUA_SERVER.shutdown();
    G_PAC_INFO()->set_cmd(
        "CMD", 0, static_cast<double>( PAC_info::COMMANDS::RESET_PARAMS ) );
    EXPECT_EQ( 1, G_PAC_INFO()->par[ PAC_info::P_IS_OPC_UA_SERVER_ACTIVE ] );
    EXPECT_TRUE( G_OPCUA_SERVER.get_server() );
    G_OPCUA_SERVER.shutdown();

    auto ret = G_PAC_INFO()->set_cmd( "CMD", 0,
        static_cast<double>( PAC_info::COMMANDS::FORCE_SAVE_PARAMS ) );
    EXPECT_EQ( 0, ret );

    G_PAC_INFO()->set_cmd( "P_IS_OPC_UA_SERVER_ACTIVE", 0, 1 );
    EXPECT_EQ( 1, G_PAC_INFO()->par[ PAC_info::P_IS_OPC_UA_SERVER_ACTIVE ] );
    G_PAC_INFO()->set_cmd( "P_IS_OPC_UA_SERVER_ACTIVE", 0, 0 );
    EXPECT_EQ( 0, G_PAC_INFO()->par[ PAC_info::P_IS_OPC_UA_SERVER_ACTIVE ] );

    // Нет 0-го узла, ничего не должно произойти.
    EXPECT_EQ( 0, G_PAC_INFO()->set_cmd( "NODEENABLED", 0, 1 ) );

    const int ZERO_SIZE = 0;
    const int ZERO_COUNT = 0;

    G_IO_MANAGER()->init( 1 );
    G_IO_MANAGER()->add_node( 0, io_manager::io_node::PHOENIX_BK_ETH, 1,
        "127.0.0.1", "Axxx", ZERO_COUNT, ZERO_COUNT, ZERO_COUNT, ZERO_SIZE,
        ZERO_COUNT, ZERO_SIZE );

    tcp_communicator::init_instance( "Тест", "Test" );
    // Есть 0-й узел.
    EXPECT_EQ( 0, G_PAC_INFO()->set_cmd( "NODEENABLED", 1, 0 ) );
    EXPECT_FALSE( G_IO_MANAGER()->get_node( 0 )->is_active );
    EXPECT_EQ( 0, G_PAC_INFO()->set_cmd( "NODEENABLED", 1, 1 ) );
    EXPECT_TRUE( G_IO_MANAGER()->get_node( 0 )->is_active );

    // Отключаем узел для обслуживания.
    EXPECT_EQ( 0, G_PAC_INFO()->set_cmd( "NODEENABLED", 1, 0 ) );
    EXPECT_TRUE( PAC_critical_errors_manager::get_instance()->is_any_error() );
    // Сбрасываем данную ошибку узла.
    EXPECT_EQ( 0, G_PAC_INFO()->set_cmd( "NODEENABLED", 1, 100 ) );
    EXPECT_FALSE( PAC_critical_errors_manager::get_instance()->is_any_error() );

    G_LUA_MANAGER->free_Lua();
    tcp_communicator::clear_instance();
    }

namespace
    {
    FILE* bad_fopen( [[maybe_unused]] const char* filename,
        [[maybe_unused]] const char* mode )
        {
        // Текст ошибки строится по errno, поэтому он задаётся явно.
        errno = EACCES;
        return nullptr;
        }
    }

TEST( PAC_info, force_save_params_failure_logged )
    {
    // Файлы параметров теста не должны попадать в общий каталог
    // ctest (#1658).
    TempCwd cwd{ "PAC_info.force_save_params_failure_logged" };

    // SRAM::safe_save() writes its create error only once, but the
    // manual save command must report every failure to the log
    // (see #1586), so two forced saves in a row produce two errors.
    auto fopen_hook = subhook_new( reinterpret_cast<void*>( &fopen ),
        reinterpret_cast<void*>( &bad_fopen ), SUBHOOK_64BIT_OFFSET );
    subhook_install( fopen_hook );

    testing::internal::CaptureStdout();

    auto ret = G_PAC_INFO()->set_cmd( "CMD", 0,
        static_cast<double>( PAC_info::COMMANDS::FORCE_SAVE_PARAMS ) );
    EXPECT_EQ( 1, ret );

    ret = G_PAC_INFO()->set_cmd( "CMD", 0,
        static_cast<double>( PAC_info::COMMANDS::FORCE_SAVE_PARAMS ) );
    EXPECT_EQ( 1, ret );

    // `GetCapturedStdout()` reads the capture file through
    // `fopen`, so the hook must be removed first.
    subhook_remove( fopen_hook );
    subhook_free( fopen_hook );

    auto output = testing::internal::GetCapturedStdout();

    const std::string marker = "failed: cannot create temporary file";
    size_t count = 0;
    for ( auto pos = output.find( marker ); pos != std::string::npos;
        pos = output.find( marker, pos + 1 ) )
        {
        count++;
        }

    EXPECT_EQ( 2u, count );

    // Код сбоя возвращается в CMD, а поясняющая строка попадает в
    // CMD_ANSWER, как у остальных команд монитора.
    const auto MAX_SIZE = 1000;
    char buff[ MAX_SIZE ] = { 0 };
    G_PAC_INFO()->save_device( buff );
    EXPECT_NE( nullptr, std::strstr( buff, "\tCMD=1,\n" ) );
    EXPECT_NE( nullptr, std::strstr( buff, "Force saving parameters" ) );

    // Успешное сохранение очищает код и текст ответа команды.
    EXPECT_EQ(
        0, G_PAC_INFO()->set_cmd( "CMD", 0,
               static_cast<double>( PAC_info::COMMANDS::FORCE_SAVE_PARAMS ) ) );

    buff[ 0 ] = 0;
    G_PAC_INFO()->save_device( buff );
    EXPECT_NE( nullptr, std::strstr( buff, "\tCMD=0,\n" ) );
    EXPECT_NE( nullptr, std::strstr( buff, "\tCMD_ANSWER=\"\",\n" ) );
    }

TEST( PAC_info, proc_OPC )
    {
    // Некорректные значения параметров для обработки команды работы сервера
    // OPC UA, поэтому должно вернуться значение 10.
    EXPECT_EQ( 10, G_PAC_INFO()->proc_OPC( 0, 10, false ) );
    }

TEST( PAC_info, reset_params )
    {
    G_PAC_INFO()->par[ PAC_info::P_MIX_FLIP_PERIOD ] = 100;
    EXPECT_EQ( 100, G_PAC_INFO()->par[ PAC_info::P_MIX_FLIP_PERIOD ] );
    G_PAC_INFO()->reset_params();
    EXPECT_EQ( 180, G_PAC_INFO()->par[ PAC_info::P_MIX_FLIP_PERIOD ] );
    }

TEST( PAC_info, save_device )
    {
    io_manager::get_instance()->init( 1 );
    io_manager::get_instance()->add_node( 0,
        io_manager::io_node::TYPES::PHOENIX_BK_ETH, 100, "127.0.0.1", "A100", 0,
        0, 0, 0, 0, 0 );

    params_manager::get_instance()->reset_params_counters();

    // Узел должен быть активен и в состоянии ST_OK, как в штатном
    // порядке прогонов: соседние тесты могут оставить иное состояние.
    auto node = io_manager::get_instance()->get_node( 0 );
    node->is_active = true;
    node->state = io_manager::io_node::ST_OK;
    node->status_register = 0;  // No PP mode.

    // Соседние тесты могли оставить watchdog-устройства в ошибке,
    // уберём их: в штатном порядке здесь их нет.
    device_manager::get_instance()->clear_io_devices();

    // Индикаторы связи пересчитываются в eval(), сбросим остаток
    // от соседних тестов и включим эмуляцию на время теста - в
    // штатном порядке она активна (см. PAC_info.is_emulator).
    const bool was_emulator = G_PAC_INFO()->is_emulator();
    G_PAC_INFO()->emulation_on();
    G_PAC_INFO()->reset_commun_errors();
    G_PAC_INFO()->reset_params();
    G_PAC_INFO()->set_cmd(
        "CMD", 0, static_cast<double>( PAC_info::COMMANDS::CLEAR_RESULT_CMD ) );
    G_PAC_INFO()->set_cycle_time( 100 );
    G_PAC_INFO()->reset_uptime();
    DeltaMilliSecSubHooker::set_millisec( 0 );
    G_PAC_INFO()->eval();  // Update error indicators.

    // Счётчики накапливаются тестами всего процесса и зависят от
    // порядка выполнения, поэтому эталонные значения этих полей
    // строятся от текущих значений.
    const std::string params_change_c = std::to_string(
        params_manager::get_instance()->get_params_change_counter() );
    const std::string params_save_c = std::to_string(
        params_manager::get_instance()->get_params_save_counter() );

    const auto MAX_SIZE = 1000;
    const std::string version_line{ std::string( "\tVERSION=\"" ) +
                                    build_info::GetBuildID() + "\",\n" };

    const auto REF_STR = std::string(
                             "t.SYSTEM = \n"
                             "\t{\n"
                             "\tRESET_BY=1,\n"
                             "\tUP_DAYS=0,\n"
                             "\tUP_HOURS=0,\n"
                             "\tUP_MINS=0,\n"
                             "\tUP_SECS=0,\n"
                             "\tUP_TIME=\"0 дн. 0:0:0\",\n"
                             "\tCYCLE_TIME=100,\n"
                             "\tWASH_VALVE_SEAT_PERIOD=180,\n"
                             "\tWASH_VALVE_UPPER_SEAT_TIME=2000,\n"
                             "\tWASH_VALVE_LOWER_SEAT_TIME=1000,\n"
                             "\tP_V_OFF_DELAY_TIME=1000,\n"
                             "\tP_V_BOTTOM_ON_DELAY_TIME=1200,\n"
                             "\tP_WAGO_TCP_NODE_WARN_ANSWER_AVG_TIME=50,\n"
                             "\tP_MAIN_CYCLE_WARN_ANSWER_AVG_TIME=300,\n"
                             "\tP_RESTRICTIONS_MODE=0,\n"
                             "\tP_RESTRICTIONS_MANUAL_TIME=120000,\n"
                             "\tP_AUTO_PAUSE_OPER_ON_DEV_ERR=0,\n"
                             "\tCMD=0,\n"
                             "\tCMD_ANSWER=\"\",\n" ) +
                         version_line +
                         "\tNODEENABLED = \n"
                         "\t{\n"
                         "\t1, \n"
                         "\t},\n"
                         "\tNODEST = \n"
                         "\t{\n"
                         "\t0, \n"
                         "\t},\n"
                         "\tP_IS_OPC_UA_SERVER_ACTIVE=1,\n"
                         "\tP_IS_OPC_UA_SERVER_CONTROL=0,\n"
                         "\tP_BK_ANSWER_MAX_WAIT_TIME=6000,\n"
                         "\tNODES_COMM_ERROR=0,\n"
                         "\tWATCHDOG_ERROR=0,\n"
                         "\tCOMMUN_ERROR=0,\n"
                         "\tPARAMS_CHANGE_COUNTER=" +
                         params_change_c +
                         ",\n"
                         "\tPARAMS_SAVE_COUNTER=" +
                         params_save_c +
                         ",\n"
                         "\t}\n";
    char buff[ MAX_SIZE ] = { 0 };

    G_PAC_INFO()->reset_uptime();
    G_PAC_INFO()->save_device( buff );
    EXPECT_EQ( REF_STR, buff );

    const auto REF_STR_1s = std::string(
                                "t.SYSTEM = \n"
                                "\t{\n"
                                "\tRESET_BY=1,\n"
                                "\tUP_DAYS=0,\n"
                                "\tUP_HOURS=0,\n"
                                "\tUP_MINS=0,\n"
                                "\tUP_SECS=1,\n"
                                "\tUP_TIME=\"0 дн. 00:00:01\",\n"
                                "\tCYCLE_TIME=100,\n"
                                "\tWASH_VALVE_SEAT_PERIOD=180,\n"
                                "\tWASH_VALVE_UPPER_SEAT_TIME=2000,\n"
                                "\tWASH_VALVE_LOWER_SEAT_TIME=1000,\n"
                                "\tP_V_OFF_DELAY_TIME=1000,\n"
                                "\tP_V_BOTTOM_ON_DELAY_TIME=1200,\n"
                                "\tP_WAGO_TCP_NODE_WARN_ANSWER_AVG_TIME=50,\n"
                                "\tP_MAIN_CYCLE_WARN_ANSWER_AVG_TIME=300,\n"
                                "\tP_RESTRICTIONS_MODE=0,\n"
                                "\tP_RESTRICTIONS_MANUAL_TIME=120000,\n"
                                "\tP_AUTO_PAUSE_OPER_ON_DEV_ERR=0,\n"
                                "\tCMD=0,\n"
                                "\tCMD_ANSWER=\"\",\n" ) +
                            version_line +
                            "\tNODEENABLED = \n"
                            "\t{\n"
                            "\t1, \n"
                            "\t},\n"
                            "\tNODEST = \n"
                            "\t{\n"
                            "\t0, \n"
                            "\t},\n"
                            "\tP_IS_OPC_UA_SERVER_ACTIVE=1,\n"
                            "\tP_IS_OPC_UA_SERVER_CONTROL=0,\n"
                            "\tP_BK_ANSWER_MAX_WAIT_TIME=6000,\n"
                            "\tNODES_COMM_ERROR=0,\n"
                            "\tWATCHDOG_ERROR=0,\n"
                            "\tCOMMUN_ERROR=0,\n"
                            "\tPARAMS_CHANGE_COUNTER=" +
                            params_change_c +
                            ",\n"
                            "\tPARAMS_SAVE_COUNTER=" +
                            params_save_c +
                            ",\n"
                            "\t}\n";
    DeltaMilliSecSubHooker::set_millisec( 1010 );
    G_PAC_INFO()->eval();
    G_PAC_INFO()->save_device( buff );
    DeltaMilliSecSubHooker::set_default_time();
    EXPECT_EQ( REF_STR_1s, buff );
    params_manager::get_instance()->reset_params_counters();

    if ( !was_emulator )
        {
        G_PAC_INFO()->emulation_off();
        }
    }

TEST( PAC_info, get_name_in_Lua )
    {
    EXPECT_STREQ( "SYSTEM", G_PAC_INFO()->get_name_in_Lua() );
    }

TEST( PAC_info, get_up_time_str )
    {
    G_PAC_INFO()->reset_uptime();
    EXPECT_STREQ( "0 дн. 0:0:0", G_PAC_INFO()->get_up_time_str() );
    }

TEST( PAC_info, is_emulator )
    {
    EXPECT_TRUE( G_PAC_INFO()->is_emulator() );
    }

TEST_F( PAC_info_io_test, nodes_comm_error )
    {
    G_PAC_INFO()->reset_commun_errors();

    // Setup: create nodes in OK state.
    mngr.init( 2 );
    mngr.add_node( 0, io_manager::io_node::PHOENIX_BK_ETH, 1, "127.0.0.1",
        "A100", 0, 0, 0, 0, 0, 0 );
    mngr.add_node( 1, io_manager::io_node::WAGO_750_XXX_ETHERNET, 2,
        "127.0.0.1", "A200", 0, 0, 0, 0, 0, 0 );

    auto node0 = mngr.get_node( 0 );
    node0->is_active = true;
    node0->state = io_manager::io_node::ST_OK;
    node0->status_register = 0;  // No PP mode.

    auto node1 = mngr.get_node( 1 );
    node1->is_active = true;
    node1->state = io_manager::io_node::ST_OK;
    G_PAC_INFO()->emulation_off();
    DeltaMilliSecSubHooker::set_millisec( 1010UL );

    G_PAC_INFO()->eval();
    EXPECT_EQ( 0, G_PAC_INFO()->get_nodes_commun_error() );
    EXPECT_EQ( 0, G_PAC_INFO()->get_any_commun_error() );

    node1->state = io_manager::io_node::ST_NO_CONNECT;  // Error!

    G_PAC_INFO()->eval();
    EXPECT_EQ( 1, G_PAC_INFO()->get_nodes_commun_error() );
    EXPECT_EQ( 1, G_PAC_INFO()->get_any_commun_error() );
    }

TEST_F( PAC_info_io_test, nodes_comm_error_pp_mode )
    {
    G_PAC_INFO()->reset_commun_errors();

    DeltaMilliSecSubHooker::set_millisec( 1010UL );

    // Setup: create Phoenix node in PP mode (warning state).
    mngr.init( 1 );
    mngr.add_node( 0, io_manager::io_node::PHOENIX_BK_ETH, 1, "127.0.0.1",
        "A100", 0, 0, 0, 0, 0, 0 );

    auto node = mngr.get_node( 0 );
    node->is_active = true;
    node->state = io_manager::io_node::ST_OK;
    node->status_register = 0x0010;  // PP mode active (bit 4).
    G_PAC_INFO()->emulation_off();

    G_PAC_INFO()->eval();
    EXPECT_EQ( 1, G_PAC_INFO()->get_nodes_commun_error() );
    EXPECT_EQ( 1, G_PAC_INFO()->get_any_commun_error() );
    }

TEST_F( PAC_info_io_test, watchdog_error_all_ok )
    {
    G_PAC_INFO()->reset_commun_errors();

    // Setup: create watchdog devices with state >= 0.
    auto wd1 = new watchdog( "WD1" );
    G_DEVICE_MANAGER()->add_device( wd1, device::DT_WATCHDOG );
    wd1->set_state( 1 );  // OK state.

    auto wd2 = new watchdog( "WD2" );
    G_DEVICE_MANAGER()->add_device( wd2, device::DT_WATCHDOG );
    wd2->set_state( 0 );  // OK state.

    G_PAC_INFO()->eval();
    EXPECT_EQ( 0, G_PAC_INFO()->get_watchdog_commun_error() );
    EXPECT_EQ( 0, G_PAC_INFO()->get_any_commun_error() );
    }

TEST_F( PAC_info_io_test, watchdog_error_one_has_error )
    {
    G_PAC_INFO()->reset_commun_errors();

    DeltaMilliSecSubHooker::set_millisec( 1010UL );

    // Setup: create watchdog devices, one with error.
    auto wd1 = new watchdog( "WD1" );
    G_DEVICE_MANAGER()->add_device( wd1, device::DT_WATCHDOG );
    wd1->set_state( 1 );  // OK state.

    auto wd2 = new watchdog( "WD2" );
    G_DEVICE_MANAGER()->add_device( wd2, device::DT_WATCHDOG );
    wd2->set_state( -1 );  // Error state!

    G_PAC_INFO()->eval();
    EXPECT_EQ( 1, G_PAC_INFO()->get_watchdog_commun_error() );
    EXPECT_EQ( 1, G_PAC_INFO()->get_any_commun_error() );
    }

TEST_F( PAC_info_io_test, watchdog_error_no_watchdogs )
    {
    G_PAC_INFO()->reset_commun_errors();

    // No watchdog devices.
    G_PAC_INFO()->eval();
    EXPECT_EQ( 0, G_PAC_INFO()->get_watchdog_commun_error() );
    EXPECT_EQ( 0, G_PAC_INFO()->get_any_commun_error() );
    }

TEST_F( PAC_info_io_test, combined_errors_both )
    {
    G_PAC_INFO()->reset_commun_errors();

    // Setup: create node error and watchdog error.
    mngr.init( 1 );
    mngr.add_node( 0, io_manager::io_node::PHOENIX_BK_ETH, 1, "127.0.0.1",
        "A100", 0, 0, 0, 0, 0, 0 );

    auto node = mngr.get_node( 0 );
    node->is_active = true;
    node->state = io_manager::io_node::ST_NO_CONNECT;

    G_DEVICE_MANAGER()->clear_io_devices();
    auto wd = new watchdog( "WD1" );
    G_DEVICE_MANAGER()->add_device( wd, device::DT_WATCHDOG );
    wd->set_state( -1 );
    G_PAC_INFO()->emulation_off();

    G_PAC_INFO()->eval();
    EXPECT_EQ( 0, G_PAC_INFO()->get_nodes_commun_error() );
    EXPECT_EQ( 0, G_PAC_INFO()->get_watchdog_commun_error() );
    EXPECT_EQ( 0, G_PAC_INFO()->get_any_commun_error() );

    DeltaMilliSecSubHooker::set_millisec( 1010UL );
    G_PAC_INFO()->eval();
    EXPECT_EQ( 1, G_PAC_INFO()->get_nodes_commun_error() );
    EXPECT_EQ( 1, G_PAC_INFO()->get_watchdog_commun_error() );
    EXPECT_EQ( 1, G_PAC_INFO()->get_any_commun_error() );
    }

TEST( PAC_info, set_cmd_reload_tech_object )
    {
    auto L = lua_open();
    ASSERT_EQ( 1, tolua_PAC_dev_open( L ) );
    G_LUA_MANAGER->set_Lua( L );

    const double base =
        static_cast< double >( PAC_info::COMMANDS::RELOAD_TECH_OBJECT_BASE );

    //Ответ команды CMD_ANSWER - точный токен из её описания.
    const auto answer_is = []( const char* token ) -> bool
    {
        char buff[ 1000 ]{};
        G_PAC_INFO()->save_device( buff );
        char probe[ 200 ]{};
        std::snprintf( probe, sizeof( probe ), "\tCMD_ANSWER=\"%s\",", token );
        return std::strstr( buff, probe ) != nullptr;
    };

    //Сбрасываем ответ, чтобы не зависеть от предыдущих тестов.
    EXPECT_EQ(
        0, G_PAC_INFO()->set_cmd( "CMD", 0,
               static_cast<double>( PAC_info::COMMANDS::CLEAR_RESULT_CMD ) ) );

    //Команда, равная базе, игнорируется: нумерация объектов с 1.
    EXPECT_EQ( 0, G_PAC_INFO()->set_cmd( "CMD", 0, base ) );
    EXPECT_TRUE( answer_is( "" ) );

    //Объект с таким номером отсутствует.
    EXPECT_EQ( -1, G_PAC_INFO()->set_cmd( "CMD", 0, base + 777 ) );
    EXPECT_TRUE( answer_is( "object not found" ) );

    //Создадим объект так же, как это делает Lua-скрипт проекта.
    ASSERT_EQ( 0,
        luaL_dostring( L,
            "OLD = tech_object( 'OLD', 1, 1, 'OLD1', 1, 1, 10, 10, 10, 10 )" ) );
    ASSERT_EQ(
        0, luaL_dostring( L,
               "OLD:get_modes_manager():add_operation( 'Test operation' )" ) );

    lua_getfield( L, LUA_GLOBALSINDEX, "OLD" );
    auto obj = (tech_object*)tolua_tousertype( L, -1, 0 );
    ASSERT_NE( nullptr, obj );
    lua_pop( L, 1 );

    G_TECH_OBJECT_MNGR()->add_tech_object( obj );
    const double cmd = base + obj->get_serial_idx();

    //Объект не в простое - перезагрузка невозможна.
    ASSERT_EQ( 0, obj->set_mode( 1, operation::RUN ) );
    EXPECT_EQ( -2, G_PAC_INFO()->set_cmd( "CMD", 0, cmd ) );
    EXPECT_TRUE( answer_is( "object is not idle" ) );
    //Выключение без Lua-реализации возвращает -1, но состояние очищается.
    obj->set_mode( 1, operation::IDLE );
    ASSERT_TRUE( obj->is_idle() );

    //Lua-функция перезагрузки недоступна.
    EXPECT_EQ( -3, G_PAC_INFO()->set_cmd( "CMD", 0, cmd ) );
    EXPECT_TRUE( answer_is( "Lua reload unavailable" ) );

    //Новое описание отклонено самой Lua-функцией: команда
    //возвращает -4, а в ответе токен "reload rejected".
    ASSERT_EQ( 0, luaL_dostring( L,
                      "function reload_tech_object( n )\n"
                      "    return nil\n"
                      "end" ) );
    EXPECT_EQ( -4, G_PAC_INFO()->set_cmd( "CMD", 0, cmd ) );
    EXPECT_TRUE( answer_is( "reload rejected" ) );

    //Номер за пределами прежнего диапазона в 1000 объектов
    //больше не игнорируется: поиск отвечает "object not found".
    EXPECT_EQ( -1, G_PAC_INFO()->set_cmd( "CMD", 0, base + 1001 ) );
    EXPECT_TRUE( answer_is( "object not found" ) );

    //Объект удалён из менеджера: после free_Lua его обёртки
    //уничтожатся, а в менеджере не должно повисать указателя.
    G_TECH_OBJECT_MNGR()->remove_tech_object( obj );
    G_LUA_MANAGER->free_Lua();
    }
