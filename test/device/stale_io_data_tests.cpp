#include "PAC_dev_tests.h"

#include <array>
#include <cstring>

using namespace ::testing;

namespace
    {
    /// The coupler buffer keeps the last data when the exchange fails, so the
    /// value must stay the same in the next cycles.
    class stale_io_data : public ::testing::Test
        {
        protected:
            void SetUp() override
                {
                G_PAC_INFO()->emulation_off();
                }

            void TearDown() override
                {
                G_PAC_INFO()->emulation_on();
                }

            void check_value( device& dev, io_device& io, float expected )
                {
                io.AI_channels.int_read_values[ 0 ] = data.data();
                const auto source = data;
                for ( int i = 0; i < 3; i++ )
                    {
                    dev.evaluate_io();
                    EXPECT_FLOAT_EQ( expected, dev.get_value() ) << i;
                    }
                EXPECT_EQ( source, data );
                }

            std::array<int_2, 8> data{};
        };
    }

TEST_F( stale_io_data, temperature_e_iolink )
    {
    temperature_e_iolink t1( "TE1" );
    t1.init( 0, 0, 0, 1 );
    data[ 0 ] = static_cast<int_2>( 0xEB00 );
    check_value( t1, t1, 23.5f );
    }

TEST_F( stale_io_data, wages_pxc_axl )
    {
    wages_pxc_axl w1( "WT1" );
    w1.init( 0, 0, 1, 1 );
    w1.set_cmd( "P_K", 0, 1 );
    data[ 1 ] = 12'345;
    check_value( w1, w1, 12.345f );
    }

TEST_F( stale_io_data, wages_RS232 )
    {
    wages_RS232 w1( "WT1" );
    w1.init( 0, 0, 1, 1 );
    std::memcpy( data.data(), "  + 00213.k4", 12 );
    check_value( w1, w1, 12.34f );
    }
