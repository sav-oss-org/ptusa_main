#include "params_ex_tests.h"
#include "temp_cwd.h"

using namespace ::testing;

TEST( params_manager, save_changes )
    {
    TempCwd cwd{ "params_manager.save_changes" };
    auto manager = params_manager::get_instance();
    manager->save_params();

    // Nothing changed since the last save: no write must happen.
    auto saves = manager->get_params_save_counter();
    EXPECT_EQ( 0, manager->save_changes() );
    EXPECT_EQ( saves, manager->get_params_save_counter() );

    // save() only marks the parameters as changed; save_changes() is the
    // one that writes them (main.cpp calls it on shutdown).
    manager->save();
    EXPECT_EQ( 0, manager->save_changes() );
    EXPECT_EQ( saves + 1, manager->get_params_save_counter() );

    // The write clears the changed flag, so a second call is a no-op.
    EXPECT_EQ( 0, manager->save_changes() );
    EXPECT_EQ( saves + 1, manager->get_params_save_counter() );
    }
