#include "tech_def_tests.h"
#include "cip_tech_def_tests.h"
#include "params_recipe_manager_tests.h"
#include "temp_cwd.h"
#include "g_device.h"
#include "g_errors.h"
#include "PAC_err.h"
#include "tcp_cmctr.h"
#include "lua_manager.h"
#include "lua_string.h"

#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace ::testing;

namespace
    {
    /// Runs the answer for the server as Lua code, as the server does.
    ///
    /// @return - the error message or an empty string.
    std::string run_lua( const std::string& code )
        {
        lua_State* L = lua_open();
        std::string error;
        if ( luaL_dostring( L, ( "t = {}\n" + code ).c_str() ) != 0 )
            {
            error = lua_tostring( L, -1 );
            }
        lua_close( L );
        return error;
        }

    /// The constructor of the base class is protected. An own manager keeps the
    /// global one, which other tests use, unchanged.
    class recipe_manager : public ParamsRecipeManager
        {
        };

    /// Device in the alarm state with quotes in the error description.
    class quoted_alarm_owner : public i_simple_error
        {
        public:
            void set_error_params( saved_params_u_int_4* ) override
                {
                }

            const char* get_name() const override
                {
                return "V1";
                }

            const char* get_error_description() override
                {
                return "no \"open\" signal";
                }

            int get_error_id() override
                {
                return -1;
                }

            int get_state() const override
                {
                return -1;
                }

            u_int_4 get_serial_n() const override
                {
                return 1;
                }

            int get_error_type() const override
                {
                return 0;
                }
        };
    }

TEST( lua_string, escape_lua_string )
    {
    EXPECT_EQ( "", escape_lua_string( "", '"' ) );
    // Only the quote that surrounds the literal is escaped.
    EXPECT_EQ( "it's", escape_lua_string( "it's", '"' ) );
    EXPECT_EQ( R"(it\'s)", escape_lua_string( "it's", '\'' ) );
    EXPECT_EQ( R"(\"a\")", escape_lua_string( "\"a\"", '"' ) );
    // A backslash and control characters would change or break the text.
    EXPECT_EQ( R"(a\\b)", escape_lua_string( "a\\b", '"' ) );
    EXPECT_EQ( R"(a\nb\rc)", escape_lua_string( "a\nb\rc", '"' ) );
    // Lua reads up to three digits after the backslash, so "\05" is another
    // character.
    const auto zero_and_digit = std::string( "a" ) + '\0' + "5";
    EXPECT_EQ( R"(a\0005)", escape_lua_string( zero_and_digit, '"' ) );
    }

TEST( lua_string, recipe_name_with_quote )
    {
    TempCwd cwd{ "lua_string.recipe_name_with_quote" };
    // The operator enters the name. One quote in it made the whole answer
    // invalid, and the server lost all the tags of the PAC.
    recipe_manager manager;
    auto adapter = manager.createAdapter( manager.createRecipes( 3, 2 ) );
    adapter->set_cmd( "NAME", 0, 0, "Milk 'Farm'" );
    adapter->refreshRecipeList();

    std::vector<char> buff( 10'000, '#' );
    manager.save_device( buff.data() );
    EXPECT_EQ( "", run_lua( buff.data() ) );
    }

TEST( lua_string, long_recipe_list )
    {
    TempCwd cwd{ "lua_string.long_recipe_list" };
    // The list is longer than MAX_COPY_SIZE. The cut text left old data in the
    // buffer, '#' in this test.
    recipe_manager manager;
    auto storage = manager.createRecipes( 60, 1 );
    auto adapter = manager.createAdapter( storage );
    for ( auto& recipe : storage->recipes )
        {
        recipe.name = std::string( 60, 'n' );
        }
    adapter->refreshRecipeList();
    ASSERT_GT( adapter->recipeList.size(), MAX_COPY_SIZE );

    std::vector<char> buff( 10'000, '#' );
    manager.save_device( buff.data() );
    const std::string answer = buff.data();
    EXPECT_THAT( answer, HasSubstr( "LIST='" + adapter->recipeList + "'," ) );
    EXPECT_EQ( "", run_lua( answer ) );
    }

TEST( lua_string, operation_name_with_quote )
    {
    // The name of the operation comes from the project, the name of the recipe
    // from the operator. The first one is a part of the alarm text too.
    G_LUA_MANAGER->set_Lua( lua_open() );
    tech_object tank( "TANK", 1, 1, "TANK1", 1, 1, 1, 1, 1, 1 );
    tank.get_modes_manager()->add_operation( "Filling \"A\"" );
    tank.lastLoadedRecipeName = "Milk 'Farm'";
    tank.set_err_msg( "test", 1 );

    // The buffer is filled to find a text without the terminating zero.
    std::vector<char> buff( 10'000, '#' );
    tank.save_device( buff.data() );
    EXPECT_EQ( "", run_lua( buff.data() ) );

    // The alarms are sent in a separate answer.
    tech_obj_error error( &tank );
    error.save_as_Lua_str( buff.data() );
    EXPECT_EQ( "", run_lua( std::string( "a = {" ) + buff.data() + "}" ) );
    G_LUA_MANAGER->free_Lua();
    }

// The version error contains the file name in quotes.
TEST( lua_string, command_answer_with_quote )
    {
    TempCwd cwd{ "lua_string.command_answer_with_quote" };
    G_LUA_MANAGER->set_Lua( lua_open() );
    std::ofstream( "main.restrictions.lua" ) << "--version = 77\n";
    G_PAC_INFO()->set_cmd( "CMD", 0, 100 );

    std::vector<char> buff( 10'000 );
    G_PAC_INFO()->save_device( buff.data() );
    EXPECT_THAT( buff.data(), HasSubstr( "has version 77" ) );
    EXPECT_EQ( "", run_lua( buff.data() ) );

    G_PAC_INFO()->set_cmd( "CMD", 0, 0 );
    G_LUA_MANAGER->free_Lua();
    }

TEST( lua_string, cip_names_with_quote )
    {
    TempCwd cwd{ "lua_string.cip_names_with_quote" };
    G_LUA_MANAGER->set_Lua( lua_open() );
    // The object frees common data of the station in its destructor.
    auto cip = std::make_unique<cipline_tech_object>(
        "CIP1", 1, 1, "CIP1", 1, 1, 200, 200, 200, 200 );
    cip->initline();
    for ( u_int i = 1; i <= 4; i++ )
        {
        // Number of the car, up to 4 of them.
        cip->set_cmd( "NCAR", i, "Farm's" );
        }
    cip->set_cmd( "CUR_REC", 0, "Tank 'A'" );
    cip->set_cmd( "CAUSTIC_PAR_NAME", 0, "NaOH '1'" );
    cip->set_cmd( "ACID_PAR_NAME", 0, "HNO3 '1'" );

    std::vector<char> buff( 100'000, '#' );
    cip->save_device( buff.data() );
    EXPECT_THAT( buff.data(), HasSubstr( R"(NCAR1='Farm\'s')" ) );
    EXPECT_EQ( "", run_lua( buff.data() ) );

    cip.reset();
    G_LUA_MANAGER->free_Lua();
    }

TEST( lua_string, alarm_description_with_quote )
    {
    quoted_alarm_owner owner;
    simple_error alarm( &owner );
    // The first evaluate() turns the alarm on.
    auto is_new_state = false;
    alarm.evaluate( is_new_state );

    std::vector<char> buff( 10'000 );
    alarm.save_as_Lua_str( buff.data() );
    EXPECT_THAT( buff.data(), HasSubstr( R"(V1 - no \"open\" signal)" ) );
    EXPECT_EQ( "", run_lua( std::string( "a = {" ) + buff.data() + "}" ) );
    }

// The name of the PAC is a part of the greeting and of the critical alarms.
TEST( lua_string, PAC_name_with_quote )
    {
    tcp_communicator::init_instance( "Plant \"A\"", "Test" );
    std::vector<char> buff( 10'000 );

    // The answer is checked as text, so it must not be compressed.
    device_communicator::switch_off_compression();
    u_char cmd = device_communicator::CMD_GET_INFO_ON_CONNECT;
    device_communicator::write_devices_states_service(
        1, &cmd, reinterpret_cast<u_char*>( buff.data() ) );
    device_communicator::switch_on_compression();
    EXPECT_THAT( buff.data(), HasSubstr( R"(PAC_name = "Plant \"A\"")" ) );
    EXPECT_EQ( "", run_lua( buff.data() ) );

    // The description of a lost node contains the name of the PAC.
    using manager_type = PAC_critical_errors_manager;
    auto manager = manager_type::get_instance();
    manager->reset_all_error();
    manager->set_global_error(
        manager_type::AC_NO_CONNECTION, manager_type::AS_IO_COUPLER, 1 );
    u_int_2 id = 0;
    std::fill( buff.begin(), buff.end(), '\0' );
    manager->save_as_Lua_str( buff.data(), id );
    EXPECT_THAT( buff.data(), HasSubstr( R"(Plant \"A\")" ) );
    EXPECT_EQ( "", run_lua( std::string( "a = {" ) + buff.data() + "}" ) );

    manager->reset_all_error();
    tcp_communicator::clear_instance();
    }

TEST( lua_string, needs_lua_escaping )
    {
    // Clean text needs no escaping, empty text never does.
    EXPECT_FALSE( needs_lua_escaping( "Recipe 123", '"' ) );
    EXPECT_FALSE( needs_lua_escaping( "", '"' ) );

    // The quote that wraps the literal must be escaped.
    EXPECT_TRUE( needs_lua_escaping( "Tank \"A\"", '"' ) );

    // A different quote character does not end the literal.
    EXPECT_FALSE( needs_lua_escaping( "Tank 'A'", '"' ) );

    EXPECT_TRUE( needs_lua_escaping( "back\\slash", '"' ) );
    EXPECT_TRUE( needs_lua_escaping( "line1\nline2", '"' ) );
    EXPECT_TRUE( needs_lua_escaping( "cr\r", '"' ) );

    // A NUL byte needs an explicit length in string_view.
    EXPECT_TRUE( needs_lua_escaping( std::string_view( "nul\0x", 5 ), '"' ) );

    // The quote parameter selects the wrapping quote character.
    EXPECT_TRUE( needs_lua_escaping( "It's here", '\'' ) );
    EXPECT_FALSE( needs_lua_escaping( "It's here", '"' ) );
    }
