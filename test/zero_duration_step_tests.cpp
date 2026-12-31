#include "tech_def_tests.h"
#include "lua_manager.h"
#include "scoped_fake_clock.h"

using namespace ::testing;

namespace
    {
    /// Operation with three steps; the second one is disabled by the
    /// operator with zero duration.
    class zero_duration_step : public ::testing::Test
        {
        protected:
            enum PARAMS
                {
                P_STEP_1 = 1,
                P_STEP_2,
                P_STEP_3,
                P_COOPERATIVE_TIME,

                P_COUNT = P_COOPERATIVE_TIME,
                };

            void SetUp() override
                {
                G_LUA_MANAGER->set_Lua( lua_open() );

                oper = tank.get_modes_manager()->add_operation( "Test" );
                oper->add_step( "Step 1", 2, P_STEP_1 );
                oper->add_step( "Step 2", 3, P_STEP_2 );
                oper->add_step( "Step 3", -1, P_STEP_3 );
                tank.par_uint[ P_STEP_1 ] = 1;
                tank.par_uint[ P_STEP_2 ] = 0;
                tank.par_uint[ P_STEP_3 ] = 1000;

                get_action( 2, step::A_ON )->add_dev( &skipped_DO );
                }

            void TearDown() override
                {
                G_LUA_MANAGER->free_Lua();
                }

            action* get_action( int step_n, int action_n )
                {
                auto run_state = ( *oper )[ operation::RUN ];
                return ( *( *run_state )[ step_n ] )[ action_n ];
                }

            scoped_fake_clock clock;
            tech_object tank{ "TANK", 1, 1, "TANK1", 1, 1, 1, 1, P_COUNT, 1 };
            operation* oper{};
            virtual_device skipped_DO{ "DO1", device::DT_DO,
                device::DST_DO_VIRT };
        };
    }

TEST_F( zero_duration_step, is_not_run_during_cooperative_time )
    {
    tank.par_uint[ P_COOPERATIVE_TIME ] = 5000;
    oper->set_step_cooperate_time_par_n( P_COOPERATIVE_TIME );
    oper->start();
    ASSERT_EQ( 1u, oper->active_step() );

    auto was_on = false;
    for ( int i = 0; i < 20; i++ )
        {
        clock.advance( 100 );
        oper->evaluate();
        was_on = was_on || skipped_DO.is_active();
        }

    EXPECT_EQ( 3u, oper->active_step() );
    EXPECT_TRUE( oper->is_active_run_extra_step( 1 ) );
    EXPECT_FALSE( oper->is_active_run_extra_step( 2 ) );
    EXPECT_FALSE( was_on );
    }

TEST_F( zero_duration_step, is_not_run_after_jump )
    {
    tank.par_uint[ P_STEP_1 ] = 1000;
    virtual_device jump_DI( "DI1", device::DT_DI, device::DST_DI_VIRT );
    auto jump = get_action( 1, step::A_JUMP_IF );
    jump->add_dev( &jump_DI );
    jump->set_int_property( "next_step_n", 0, 2 );
    oper->start();

    jump_DI.on();
    oper->evaluate();
    EXPECT_FALSE( skipped_DO.is_active() );

    oper->evaluate();
    EXPECT_EQ( 3u, oper->active_step() );
    EXPECT_FALSE( skipped_DO.is_active() );
    }
