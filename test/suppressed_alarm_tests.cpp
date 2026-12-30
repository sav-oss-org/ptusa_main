#include "g_errors_tests.h"

using namespace ::testing;

namespace
    {
    /// Gives access to the flags for the siren and the lights.
    struct alarm_flags : public simple_error
        {
            using simple_error::is_any_error;
            using simple_error::is_any_no_ack_error;
            using simple_error::is_new_error;
        };

    class suppressed_alarm : public ::testing::Test
        {
        protected:
            void SetUp() override
                {
                G_ERRORS_MANAGER->clear();
                G_ERRORS_MANAGER->add_error( error_1 );
                G_ERRORS_MANAGER->add_error( error_2 );
                v1.set_cmd( "ST", 0, -1 );
                }

            void TearDown() override
                {
                G_ERRORS_MANAGER->clear();
                }

            virtual_valve v1{ "V1" };
            virtual_valve v2{ "V2" };
            // The manager owns the errors.
            simple_error* error_1{ new simple_error( &v1 ) };
            simple_error* error_2{ new simple_error( &v2 ) };
        };
    }

TEST_F( suppressed_alarm, does_not_hide_alarm_of_other_device )
    {
    v2.set_cmd( "ST", 0, -1 );
    error_2->set_cmd( base_error::C_CMD_SUPPRESS, 0 );

    G_ERRORS_MANAGER->evaluate();
    EXPECT_TRUE( alarm_flags::is_any_error );
    EXPECT_TRUE( alarm_flags::is_new_error );
    EXPECT_TRUE( alarm_flags::is_any_no_ack_error );

    G_ERRORS_MANAGER->evaluate();
    EXPECT_TRUE( alarm_flags::is_any_error );
    EXPECT_TRUE( alarm_flags::is_any_no_ack_error );
    }

TEST_F( suppressed_alarm, alone_does_not_set_flags )
    {
    error_1->set_cmd( base_error::C_CMD_SUPPRESS, 0 );

    G_ERRORS_MANAGER->evaluate();
    EXPECT_FALSE( alarm_flags::is_any_error );
    EXPECT_FALSE( alarm_flags::is_new_error );
    EXPECT_FALSE( alarm_flags::is_any_no_ack_error );
    }
