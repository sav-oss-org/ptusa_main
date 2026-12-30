#include "PAC_dev_tests.h"
#include "../scoped_fake_clock.h"

#include <array>

using namespace ::testing;

namespace
    {
    /// The coupler answers, but the valve does not move.
    template < class valve_type >
    class stuck_gea_valve : public ::testing::Test
        {
        protected:
            void SetUp() override
                {
                G_PAC_INFO()->emulation_off();
                v1.init( 0, 0, 1, 1 );
                v1.AO_channels.int_write_values[ 0 ] = outputs.data();
                v1.AI_channels.int_read_values[ 0 ] = inputs.data();
                v1.set_cmd( "P_ON_TIME", 0, ON_TIME );
                v1.evaluate_io();
                }

            void TearDown() override
                {
                G_PAC_INFO()->emulation_on();
                }

            /// The operation sends the command to the valve every cycle.
            void repeat_command( int state, uint32_t time )
                {
                for ( uint32_t t = 0; t < time; t += CYCLE )
                    {
                    v1.evaluate_io();
                    v1.set_state( state );
                    clock.advance( CYCLE );
                    }
                }

            static constexpr uint32_t ON_TIME = 3000;
            static constexpr uint32_t CYCLE = 100;

            scoped_fake_clock clock;
            std::array<int_2, 2> outputs{};
            std::array<int_2, 2> inputs{};
            valve_type v1{ "V1" };
        };

    using stuck_gea_valve_ss = stuck_gea_valve<valve_iolink_gea_tvis_a15_ss>;
    using stuck_gea_valve_ds = stuck_gea_valve<valve_iolink_gea_tvis_a15_ds>;
    }

TEST_F( stuck_gea_valve_ss, feedback_error_during_on )
    {
    // The command is re-sent every cycle, which must not restart
    // the feedback timer. Before P_ON_TIME expires the valve is
    // still inside the feedback window, so get_fb_state() stays
    // true.
    repeat_command( valve::V_ON, ON_TIME - CYCLE );
    EXPECT_TRUE( v1.get_fb_state() );
    // Once P_ON_TIME passes without any movement, the feedback
    // error is raised and get_fb_state() becomes false.
    repeat_command( valve::V_ON, 2 * CYCLE );
    EXPECT_FALSE( v1.get_fb_state() );
    }

TEST_F( stuck_gea_valve_ds, feedback_error_during_seat_washing )
    {
    // Seat-washing commands (upper and lower seat) share the V_ON
    // feedback path: the timer counts from the last output change,
    // and the error appears after P_ON_TIME without movement.
    for ( auto state : { valve::V_UPPER_SEAT, valve::V_LOWER_SEAT } )
        {
        repeat_command( state, ON_TIME - CYCLE );
        EXPECT_TRUE( v1.get_fb_state() ) << state;
        repeat_command( state, 2 * CYCLE );
        EXPECT_FALSE( v1.get_fb_state() ) << state;
        }
    }
