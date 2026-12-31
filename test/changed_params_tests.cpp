#include "g_errors_tests.h"
#include "scoped_fake_clock.h"

using namespace ::testing;

namespace
    {
    /// Parameters reach the disk only after params_manager::save(), so every
    /// test checks the counter of the reported changes.
    class changed_params : public ::testing::Test
        {
        protected:
            static int get_changes()
                {
                return params_manager::get_instance()
                    ->get_params_change_counter();
                }
        };
    }

TEST_F( changed_params, alarm_suppression )
    {
    virtual_valve v1( "V1" );
    simple_error error( &v1 );

    auto changes = get_changes();
    error.set_cmd( base_error::C_CMD_SUPPRESS, 0 );
    EXPECT_GT( get_changes(), changes );

    changes = get_changes();
    error.set_cmd( base_error::C_CMD_UNSET_SUPPRESS, 0 );
    EXPECT_GT( get_changes(), changes );
    }

TEST_F( changed_params, tare )
    {
    wages w1( "WT1" );
    w1.direct_set_value( 10 );
    auto changes = get_changes();
    w1.tare();
    EXPECT_GT( get_changes(), changes );
    EXPECT_FLOAT_EQ( 0, w1.get_value() );

    wages_pxc_axl w2( "WT2" );
    w2.direct_set_value( 10 );
    changes = get_changes();
    w2.tare();
    EXPECT_GT( get_changes(), changes );
    EXPECT_FLOAT_EQ( 0, w2.get_value() );

    changes = get_changes();
    w2.reset_tare();
    EXPECT_GT( get_changes(), changes );
    EXPECT_FLOAT_EQ( 10, w2.get_value() );
    }

TEST_F( changed_params, restrictions_mode_is_turned_back_on )
    {
    scoped_fake_clock clock;
    auto info = G_PAC_INFO();
    info->par[ PAC_info::P_RESTRICTIONS_MANUAL_TIME ] = 120'000;

    info->set_cmd( "P_RESTRICTIONS_MODE", 0, 2 );
    const auto changes = get_changes();
    clock.advance( 120'001 );
    info->eval();
    EXPECT_EQ( 0u, info->par[ PAC_info::P_RESTRICTIONS_MODE ] );
    EXPECT_GT( get_changes(), changes );
    }

TEST_F( changed_params, restrictions_mode_loaded_after_restart )
    {
    scoped_fake_clock clock;
    auto info = G_PAC_INFO();
    info->par[ PAC_info::P_RESTRICTIONS_MANUAL_TIME ] = 120'000;

    // The value was read from the file, the command was not received.
    info->par[ PAC_info::P_RESTRICTIONS_MODE ] = 2;
    info->eval();
    EXPECT_EQ( 2u, info->par[ PAC_info::P_RESTRICTIONS_MODE ] );

    clock.advance( 120'001 );
    info->eval();
    EXPECT_EQ( 0u, info->par[ PAC_info::P_RESTRICTIONS_MODE ] );
    }
