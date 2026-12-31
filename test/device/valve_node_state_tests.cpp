#include "PAC_dev_tests.h"
#include "uni_bus_coupler_io.h"

// Regression test for #1727: when the network node that serves the valve
// feedback inputs loses communication, its discrete inputs are not updated
// anymore. The frozen values must not be reported as a feedback error: the
// node communication error is reported by the critical errors manager, and
// the duplicate feedback alarm only misleads the operator.
TEST( valve_node_state, feedback_error_suppressed_when_node_disconnected )
    {
    valve_DO1_DI2 V1( "A1" );

    uni_io_manager mngr;
    auto prev_mngr = io_manager::replace_instance( &mngr );

    mngr.init( 1 );
    mngr.add_node( 0, io_manager::io_node::TYPES::PHOENIX_BK_ETH, 1,
        "127.0.0.1", "A100", 1, 2, 0, 0, 0, 0 );

    G_PAC_INFO()->emulation_off();
    V1.init( 1, 2, 0, 0 );
    V1.init_channel( io_device::IO_channels::CT_DO, 0, 0, 0 );
    V1.init_channel( io_device::IO_channels::CT_DI, 0, 0, 0 );
    V1.init_channel( io_device::IO_channels::CT_DI, 1, 0, 1 );

    auto node = mngr.get_node( 0 );
    node->is_active = true;
    node->state = io_manager::io_node::ST_OK;
    node->status_register = 0;

    V1.set_cmd( "P_FB", 0, 1 );  // Обратная связь включена.

    // Команда «включено», обратной связи на открытое состояние нет: ошибка.
    // Состояние управления читается из буфера записи (io_device::get_DO).
    *V1.DO_channels.char_write_values[ 0 ] = 1;
    EXPECT_EQ( valve::VALVE_STATE_EX::VX_ON_FB_ERR, V1.get_state() );

    // Узел без связи: значения дискретных входов не обновляются, ошибку
    // обратной связи сообщать нельзя (#1727).
    node->state = io_manager::io_node::ST_NO_CONNECT;
    EXPECT_EQ( valve::VALVE_STATE_EX::VX_ON_FB_OFF, V1.get_state() );

    // Связь с узлом восстановлена: сообщение об ошибке возобновляется.
    node->state = io_manager::io_node::ST_OK;
    EXPECT_EQ( valve::VALVE_STATE_EX::VX_ON_FB_ERR, V1.get_state() );

    // Команда «включено», обратная связь есть: состояние без ошибки.
    *V1.DI_channels.char_read_values[ 0 ] = 1;
    EXPECT_EQ( valve::VALVE_STATE_EX::VX_ON_FB_OK, V1.get_state() );

    // Команда «отключено», обратной связи на закрытое состояние нет:
    // ошибка, снова подавляемая при отсутствии связи узла.
    *V1.DO_channels.char_write_values[ 0 ] = 0;
    *V1.DI_channels.char_read_values[ 0 ] = 0;
    EXPECT_EQ( valve::VALVE_STATE_EX::VX_OFF_FB_ERR, V1.get_state() );

    node->state = io_manager::io_node::ST_NO_CONNECT;
    EXPECT_EQ( valve::VALVE_STATE_EX::VX_OFF_FB_OFF, V1.get_state() );

    G_PAC_INFO()->emulation_on();
    io_manager::replace_instance( prev_mngr );
    }
