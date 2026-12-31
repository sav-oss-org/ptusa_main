#include "includes.h"

#include "g_errors.h"
#include "operation_mngr.h"

#include <memory>
#include <string>
#include <vector>

using namespace ::testing;

namespace
    {
    /// Devices in the error state, spread over several subgroups.
    class check_devices_overflow : public ::testing::Test
        {
        protected:
            void add_failed_devices( u_int group, u_int subgroup, int count )
                {
                for ( int i = 0; i < count; i++ )
                    {
                    const auto name =
                        "LINE1V" + std::to_string( 100 + devices.size() );
                    devices.push_back(
                        std::make_unique<virtual_valve>( name.c_str() ) );
                    errors.push_back( std::make_unique<simple_error>(
                        devices.back().get() ) );
                    devices.back()->set_cmd( "ST", 0, -1 );
                    test_action.add_dev(
                        devices.back().get(), group, subgroup );
                    }
                }

            static constexpr int SIZE = 28;
            static constexpr char FILLER = '#';

            action test_action{ "test_action", 1 };
            std::vector< std::unique_ptr<virtual_valve>> devices;
            std::vector< std::unique_ptr<simple_error>> errors;
            std::string buff = std::string( 256, FILLER );
        };
    }

TEST_F( check_devices_overflow, several_subgroups )
    {
    add_failed_devices( 0, 0, 3 );
    add_failed_devices( 0, 1, 3 );
    add_failed_devices( 0, 2, 3 );

    EXPECT_EQ( SIZE, test_action.check_devices( buff.data(), SIZE ) );

    EXPECT_STREQ( "'LINE1V100', 'LINE1V101'...", buff.c_str() );
    EXPECT_EQ( std::string( buff.size() - SIZE, FILLER ), buff.substr( SIZE ) );
    }

TEST_F( check_devices_overflow, several_groups )
    {
    add_failed_devices( 0, 0, 3 );
    add_failed_devices( 1, 0, 3 );

    EXPECT_EQ( SIZE, test_action.check_devices( buff.data(), SIZE ) );

    EXPECT_STREQ( "'LINE1V100', 'LINE1V101'...", buff.c_str() );
    EXPECT_EQ( std::string( buff.size() - SIZE, FILLER ), buff.substr( SIZE ) );
    }
