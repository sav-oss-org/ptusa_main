#include "main_cycle_test.h"
#include "lua_manager.h"
#include "tcp_cmctr.h"
#include "PAC_info.h"
#include "prj_mngr.h"
#include "scoped_fake_clock.h"

#include "dtime.h"

#include <chrono>

using namespace ::testing;

extern bool G_NO_IO_NODES;
extern bool G_READ_ONLY_IO_NODES;

TEST( main_cycle, main_cycle )
    {
    auto L = lua_open();
    G_LUA_MANAGER->set_Lua( L );
    tcp_communicator::init_instance( "Тест", "Test" );

    G_NO_IO_NODES = false;
    G_READ_ONLY_IO_NODES = false;
    G_PAC_INFO()->par[ PAC_info::P_IS_OPC_UA_SERVER_ACTIVE ] = 1;

    main_cycle();
    auto get_time_hook = subhook_new( reinterpret_cast<void*>( &get_time ),
        reinterpret_cast<void*>( &get_time_next_hour ), SUBHOOK_64BIT_OFFSET );
    subhook_install( get_time_hook );
    main_cycle();

    subhook_remove( get_time_hook );
    G_LUA_MANAGER->free_Lua();
    tcp_communicator::clear_instance();
    }


TEST( main_cycle, min_cycle_time_guard )
    {
    auto L = lua_open();
    G_LUA_MANAGER->set_Lua( L );
    tcp_communicator::init_instance( "Тест", "Test" );

    G_NO_IO_NODES = false;
    G_READ_ONLY_IO_NODES = false;
    G_PAC_INFO()->par[ PAC_info::P_IS_OPC_UA_SERVER_ACTIVE ] = 1;

    // The frozen clock makes the cycle time zero, so the guard
    // always pads the cycle to the configured minimum.
    scoped_fake_clock vclock;
    auto prev_min_cycle_time = G_PROJECT_MANAGER->min_cycle_time;
    G_PROJECT_MANAGER->min_cycle_time = 200;

    auto start = std::chrono::steady_clock::now();
    main_cycle();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start )
                       .count();
    EXPECT_GE( elapsed, 200 );
    G_PROJECT_MANAGER->min_cycle_time = prev_min_cycle_time;

    G_LUA_MANAGER->free_Lua();
    tcp_communicator::clear_instance();
    }
