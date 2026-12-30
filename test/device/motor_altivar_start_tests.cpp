#include "PAC_dev_tests.h"
#include "iot_altivar.h"
#include "../scoped_fake_clock.h"

using namespace ::testing;

namespace
    {
    /// Drive that is controlled by the test: nothing answers at this address,
    /// so its state changes only when the test writes it.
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
    // A start command the drive never confirms must be reported as a
    // failure (-1) once P_ON_TIME has elapsed. Both start directions
    // (1 = forward, 2 = reverse) behave the same.
    m1.set_cmd( "P_ON_TIME", 0, ON_TIME );
    for ( auto state : { 1, 2 } )
        {
        m1.off();
        clock.advance( 2 * ON_TIME );
        EXPECT_EQ( 0, m1.get_state() ) << state;

        // Drive still at state 0: within P_ON_TIME there is no error,
        // one millisecond after the timeout it becomes -1.
        m1.set_state( state );
        clock.advance( ON_TIME );
        EXPECT_EQ( 0, m1.get_state() ) << state;
        clock.advance( 1 );
        EXPECT_EQ( -1, m1.get_state() ) << state;
        }

    // Stopping clears the command, so no failure is reported anymore.
    m1.off();
    EXPECT_EQ( 0, m1.get_state() );
    }

TEST_F( motor_altivar_start, no_error_when_drive_starts_in_time )
    {
    m1.set_cmd( "P_ON_TIME", 0, ON_TIME );
    EXPECT_EQ( 0, m1.get_state() );
    // The drive confirms (state = 1) just before P_ON_TIME expires.
    m1.on();
    clock.advance( ON_TIME - 1 );
    m1.get_atv()->state = 1;
    // A confirmed drive (state != 0) is never reported as a start
    // failure, however much time passes.
    EXPECT_EQ( 1, m1.get_state() );
    clock.advance( 10 * ON_TIME );
    EXPECT_EQ( 1, m1.get_state() );
    }

TEST_F( motor_altivar_start, check_is_off_without_parameter )
    {
    // P_ON_TIME = 0 disables the start failure check entirely.
    m1.set_cmd( "P_ON_TIME", 0, 0 );
    EXPECT_EQ( 0, m1.get_state() );
    m1.on();
    clock.advance( 10 * ON_TIME );
    EXPECT_EQ( 0, m1.get_state() );
    }
