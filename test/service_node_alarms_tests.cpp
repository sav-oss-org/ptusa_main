#include "PAC_err_tests.h"

using namespace ::testing;

// The alarms of the devices are sent only without critical errors.
TEST( PAC_critical_errors_manager, disabled_node_does_not_block_alarms )
    {
    using manager_type = PAC_critical_errors_manager;
    tcp_communicator::init_instance( "Тест", "Test" );
    auto manager = manager_type::get_instance();
    manager->reset_all_error();

    manager->set_global_error(
        manager_type::AC_SERVICE, manager_type::AS_IO_COUPLER, 1 );
    EXPECT_TRUE( manager->is_any_error() );
    EXPECT_FALSE( manager->is_any_critical_error() );

    manager->set_global_error(
        manager_type::AC_NO_CONNECTION, manager_type::AS_IO_COUPLER, 2 );
    EXPECT_TRUE( manager->is_any_critical_error() );

    manager->reset_all_error();
    tcp_communicator::clear_instance();
    }
