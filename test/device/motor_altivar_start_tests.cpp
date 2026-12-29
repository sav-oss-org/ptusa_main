#include "PAC_dev_tests.h"
#include "iot_altivar.h"
#include "../scoped_fake_clock.h"

using namespace ::testing;

namespace
    {
    class motor_altivar_start : public ::testing::Test
        {
        protected:
            void SetUp() override
                {
                G_PAC_INFO()->emulation_off();
                m1.set_string_property( "IP", "127.0.0.1:1348" );
                ASSERT_NE( nullptr, m1.get_atv() );
                m1.get_atv()->state = 0;
                }

            void TearDown() override
                {
                m1.off();
                G_PAC_INFO()->emulation_on();
                }

            static constexpr uint32_t ON_TIME = 5000;

            scoped_fake_clock clock;
            motor_altivar m1{ "M1", device::M_ATV };
        };
    }

TEST_F( motor_altivar_start, error_when_drive_does_not_start )
    {
    m1.set_cmd( "P_ON_TIME", 0, ON_TIME );
    for ( auto state : { 1, 2 } )
        {
        m1.off();
        clock.advance( 2 * ON_TIME );
        EXPECT_EQ( 0, m1.get_state() ) << state;

        m1.set_state( state );
        clock.advance( ON_TIME );
        EXPECT_EQ( 0, m1.get_state() ) << state;
        clock.advance( 1 );
        EXPECT_EQ( -1, m1.get_state() ) << state;
        }

    m1.off();
    EXPECT_EQ( 0, m1.get_state() );
    }

TEST_F( motor_altivar_start, no_error_when_drive_starts_in_time )
    {
    m1.set_cmd( "P_ON_TIME", 0, ON_TIME );
    EXPECT_EQ( 0, m1.get_state() );
    m1.on();
    clock.advance( ON_TIME - 1 );
    m1.get_atv()->state = 1;
    EXPECT_EQ( 1, m1.get_state() );
    clock.advance( 10 * ON_TIME );
    EXPECT_EQ( 1, m1.get_state() );
    }

TEST_F( motor_altivar_start, check_is_off_without_parameter )
    {
    m1.set_cmd( "P_ON_TIME", 0, 0 );
    EXPECT_EQ( 0, m1.get_state() );
    m1.on();
    clock.advance( 10 * ON_TIME );
    EXPECT_EQ( 0, m1.get_state() );
    }
