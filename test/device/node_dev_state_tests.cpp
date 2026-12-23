#include "PAC_dev_tests.h"
#include "uni_bus_coupler_io.h"

// Регрессионные тесты для node_dev: отсутствие связи с узлом уже
// сообщается аварией узла ввода-вывода, поэтому устройство не должно
// генерировать собственную ошибку (состояние меньше нуля). Узел
// контроллера `A1` локален, связь с ним не может быть потеряна.
TEST( node_dev_state, no_error_when_node_comm_lost )
    {
    node_dev dev( "A200" );

    uni_io_manager mngr;
    auto prev_mngr = io_manager::replace_instance( &mngr );

    mngr.init( 1 );
    mngr.add_node( 0, io_manager::io_node::TYPES::PHOENIX_BK_ETH, 1,
        "127.0.0.1", "A200", 1, 1, 0, 0, 0, 0 );

    auto node = mngr.get_node( 0 );
    node->is_active = true;
    node->state = io_manager::io_node::ST_NO_CONNECT;
    node->status_register = 0;

    dev.set_io_node( node );

    G_PAC_INFO()->emulation_off();

    // Нет связи с узлом: состояние не должно быть отрицательным,
    // чтобы устройство не генерировало избыточную ошибку.
    dev.evaluate_io();
    EXPECT_EQ( 0, dev.get_state() );
    EXPECT_EQ( 0, dev.get_error_id() );

    // Есть предупреждение по регистру состояния Phoenix.
    node->state = io_manager::io_node::ST_OK;
    node->status_register = 0x0001;
    dev.evaluate_io();
    EXPECT_EQ(
        static_cast<int>( io_manager::io_node::DISPLAY_STATES::DST_WARNING ),
        dev.get_state() );

    // Связь с узлом восстановлена без предупреждений.
    node->status_register = 0;
    dev.evaluate_io();
    EXPECT_EQ( static_cast<int>( io_manager::io_node::DISPLAY_STATES::DST_OK ),
        dev.get_state() );

    G_PAC_INFO()->emulation_on();
    io_manager::replace_instance( prev_mngr );
    }
//-----------------------------------------------------------------------------
TEST( node_dev_state, controller_node_is_always_connected )
    {
    node_dev dev( "A1" );

    uni_io_manager mngr;
    auto prev_mngr = io_manager::replace_instance( &mngr );

    mngr.init( 1 );
    mngr.add_node( 0, io_manager::io_node::TYPES::PHOENIX_BK_ETH, 1,
        "127.0.0.1", "A1", 0, 0, 0, 0, 0, 0 );

    auto node = mngr.get_node( 0 );
    node->is_active = true;
    node->state = io_manager::io_node::ST_NO_CONNECT;
    node->status_register = 0;

    dev.set_io_node( node );

    G_PAC_INFO()->emulation_off();

    // Связь с узлом контроллера локальна: даже без соединения по TCP
    // состояние должно сообщаться как нормальное.
    dev.evaluate_io();
    EXPECT_EQ( static_cast<int>( io_manager::io_node::DISPLAY_STATES::DST_OK ),
        dev.get_state() );
    EXPECT_EQ( 0, dev.get_error_id() );

    G_PAC_INFO()->emulation_on();
    io_manager::replace_instance( prev_mngr );
    }
