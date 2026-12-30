#include "PAC_dev_tests.h"

#include <limits>
#include <string>

using namespace ::testing;

namespace
    {
    std::string get_state( const device& dev )
        {
        std::string buff( 1000, '\0' );
        dev.save_device( buff.data() );
        return buff.c_str();
        }
    }

// The server runs the answer as Lua code: "V=-nan" is an error there.
TEST( device, save_device_with_not_finite_value )
    {
    using limits = std::numeric_limits<float>;
    for ( auto value : { limits::quiet_NaN(), -limits::quiet_NaN(),
              limits::infinity(), -limits::infinity() } )
        {
        virtual_device ai( "AI1", device::DT_AI, device::DST_AI_VIRT );
        ai.set_value( value );
        EXPECT_EQ( "AI1={M=0, ST=0, V=0},\n", get_state( ai ) );
        }
    }

TEST( level_e_iolink, get_value_without_range )
    {
    G_PAC_INFO()->emulation_off();
    level_e_iolink lt( "LT1" );
    lt.init( 0, 0, 0, 1 );

    EXPECT_FLOAT_EQ( 0, lt.get_value() );
    EXPECT_THAT( get_state( lt ), Not( HasSubstr( "nan" ) ) );
    G_PAC_INFO()->emulation_on();
    }
