#include "tech_def_tests.h"
#include "lua_manager.h"

using namespace ::testing;

TEST( operation, unpausing_devices_are_off_in_run )
    {
    lua_State* L = lua_open();
    G_LUA_MANAGER->set_Lua( L );

    tech_object tank( "TANK", 1, 1, "TANK1", 1, 1, 1, 1, 1, 1 );
    auto oper = tank.get_modes_manager()->add_operation( "Test operation" );
    oper->add_step( "Test step", -1 );

    virtual_device test_DO( "DO1", device::DT_DO, device::DST_DO_VIRT );
    auto unpausing_step = ( *( *oper )[ operation::UNPAUSING ] )[ -1 ];
    ( *unpausing_step )[ step::A_ON ]->add_dev( &test_DO );

    // pause() + start() enters UNPAUSING. The devices added to the last
    // step of UNPAUSING are switched on while the operation unpauses.
    oper->start();
    oper->pause();
    oper->start();
    ASSERT_EQ( operation::UNPAUSING, oper->get_state() );
    EXPECT_TRUE( test_DO.is_active() );

    // Leaving UNPAUSING must finalize it first: test_DO is switched off
    // here. Guards the regression where start() moved to RUN without
    // finalize(), leaving the device active forever.
    oper->start();
    ASSERT_EQ( operation::RUN, oper->get_state() );
    EXPECT_FALSE( test_DO.is_active() );

    G_LUA_MANAGER->free_Lua();
    }
