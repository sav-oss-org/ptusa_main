#include "PAC_dev_tests.h"
#include "../scoped_fake_clock.h"

using namespace ::testing;

namespace
    {
    class bottom_valve : public ::testing::Test
        {
        protected:
            void SetUp() override
                {
                G_PAC_INFO()->emulation_off();
                auto& par = G_PAC_INFO()->par;
                par[ PAC_info::P_V_OFF_DELAY_TIME ] = OFF_DELAY;
                par[ PAC_info::P_V_BOTTOM_OFF_DELAY_TIME ] = MINI_OFF_DELAY;
                valve::clear_switching_off_queue();
                v1.init( 3, 2, 0, 0 );
                for ( u_int i = 0; i < 3; i++ )
                    {
                    v1.DO_channels.char_write_values[ i ] = &outputs[ i ];
                    }
                for ( u_int i = 0; i < 2; i++ )
                    {
                    v1.DI_channels.char_read_values[ i ] = &inputs[ i ];
                    }
                }

            void TearDown() override
                {
                valve::clear_switching_off_queue();
                G_PAC_INFO()->emulation_on();
                }

            void wait( uint32_t time )
                {
                const uint32_t CYCLE = 100;
                for ( uint32_t t = 0; t < time; t += CYCLE )
                    {
                    clock.advance( CYCLE );
                    v1.evaluate_io();
                    valve::evaluate();
                    }
                }

            bool is_main_on() const
                {
                return outputs[ valve_bottom_mix_proof::DO_INDEX ] == 1;
                }

            bool is_mini_on() const
                {
                return outputs[ valve_bottom_mix_proof::DO_INDEX_MINI_V ] == 1;
                }

            static constexpr uint32_t OFF_DELAY = 1000;
            static constexpr uint32_t MINI_OFF_DELAY = 1200;

            scoped_fake_clock clock;
            u_char outputs[ 3 ]{};
            u_char inputs[ 2 ]{};
            valve_bottom_mix_proof v1{ "V1" };
        };
    }

TEST_F( bottom_valve, mini_valve_is_closed_after_manual_off )
    {
    v1.set_cmd( "ST", 0, 1 );
    EXPECT_TRUE( is_main_on() );
    EXPECT_TRUE( is_mini_on() );

    v1.set_cmd( "ST", 0, 0 );
    EXPECT_FALSE( is_main_on() );
    EXPECT_TRUE( is_mini_on() );

    wait( MINI_OFF_DELAY + 200 );
    EXPECT_FALSE( is_mini_on() );
    }

TEST_F( bottom_valve, mini_valve_is_closed_after_off )
    {
    v1.on();
    v1.off();
    wait( OFF_DELAY + 200 );
    EXPECT_FALSE( is_main_on() );
    EXPECT_TRUE( is_mini_on() );

    wait( MINI_OFF_DELAY + 200 );
    EXPECT_FALSE( is_mini_on() );
    }

TEST_F( bottom_valve, stays_on_when_switched_on_during_closing )
    {
    v1.on();
    v1.off();
    wait( OFF_DELAY + 200 );
    ASSERT_FALSE( is_main_on() );

    v1.on();
    wait( 2 * MINI_OFF_DELAY );
    EXPECT_TRUE( is_main_on() );
    EXPECT_TRUE( is_mini_on() );
    }
