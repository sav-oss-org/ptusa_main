#include "mcaRec_tests.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace ::testing;

TEST( TMediumRecipeManager, LoadFromFile )
    {
    TMediumRecipeManager mngr( TMediumRecipeManager::MT_CAUSTIC );

    auto recipeNo = 0;
    mngr.ResetRecipeToDefaults( recipeNo );
    auto fileName = "tmp1.txt";
    EXPECT_EQ( 0, mngr.SaveToFile( fileName ) );
    EXPECT_EQ( 0, mngr.LoadFromFile( fileName ) );
    }

TEST( TMediumRecipeManager, CopyRecipe )
    {
    TMediumRecipeManager mngr( TMediumRecipeManager::MT_CAUSTIC );
    mngr.CopyRecipe();
    }

TEST( TMediumRecipeManager, PasteRecipe )
    {
    TMediumRecipeManager mngr( TMediumRecipeManager::MT_CAUSTIC );
    mngr.PasteRecipe();
    }

TEST( TMediumRecipeManager, NullifyRecipe )
    {
    TMediumRecipeManager mngr( TMediumRecipeManager::MT_CAUSTIC );
    mngr.NullifyRecipe();
    }


TEST( TRecipeManager, LoadFromFile )
    {
    auto lineNo = 1;
    TRecipeManager mngr( lineNo );

    auto recipeNo = 0;
    mngr.ResetRecipeToDefaults( recipeNo );

    auto fileName = "tmp2.txt";
    EXPECT_EQ( 0, mngr.SaveToFile( fileName ) );
    EXPECT_EQ( 0, mngr.LoadFromFile( fileName ) );
    }

TEST( TRecipeManager, CopyRecipe )
    {
    auto lineNo = 1;
    TRecipeManager mngr( lineNo );
    mngr.CopyRecipe();
    }

TEST( TRecipeManager, PasteRecipe )
    {
    auto lineNo = 1;
    TRecipeManager mngr( lineNo );
    mngr.PasteRecipe();
    }

TEST( TRecipeManager, NullifyRecipe )
    {
    auto lineNo = 1;
    TRecipeManager mngr( lineNo );
    mngr.NullifyRecipe();
    }

namespace
    {

    /// Checks that the helper rejects the name and clears output.
    void ExpectRejectedRecipeName( const char* name )
        {
        std::string path{ "sentinel" };
        EXPECT_FALSE( MakeSafeRecipePath( name, path ) ) << name;
        EXPECT_TRUE( path.empty() ) << name;
        }

    /// Reads the whole file as text for content comparisons.
    std::string ReadTextFile( const std::string& path )
        {
        std::ifstream file{ path, std::ios::binary };
        return std::string{ std::istreambuf_iterator< char >( file ),
            std::istreambuf_iterator< char >() };
        }

    /// Runs the test body in an isolated working directory below
    /// the ctest directory. The destructor restores the previous
    /// path and removes only the directory created by the helper.
    class RunDirGuard
        {
        public:
            explicit RunDirGuard( const std::string& name ) :
                m_previous{ std::filesystem::current_path() }
                {
                const auto salt{
                    std::chrono::steady_clock::now().time_since_epoch().count()
                };
                m_tag = "ptusa_" + name + "_" + std::to_string( salt );
                m_runDir = m_previous / m_tag;
                std::filesystem::create_directories( m_runDir );
                std::filesystem::current_path( m_runDir );
                }

            /// Unique tag shared by files placed next to the run
            /// directory, so runs never reuse parent-level names.
            const std::string& tag() const
                {
                return m_tag;
                }

            ~RunDirGuard()
                {
                std::filesystem::current_path( m_previous );
                std::error_code ec;
                std::filesystem::remove_all( m_runDir, ec );
                }
            RunDirGuard( const RunDirGuard& ) = delete;
            RunDirGuard& operator=( const RunDirGuard& ) = delete;

        private:
            std::filesystem::path m_previous;
            std::filesystem::path m_runDir;
            std::string m_tag;
        };

    } // namespace

TEST( RecipePathValidation, AcceptsPlainFileNames )
    {
    std::string path{ "sentinel" };
    EXPECT_TRUE( MakeSafeRecipePath( "tmp3.bin", path ) );
    EXPECT_EQ( "tmp3.bin", path );
    EXPECT_TRUE( MakeSafeRecipePath( "line1rec.bin", path ) );
    EXPECT_EQ( "line1rec.bin", path );
    EXPECT_TRUE( MakeSafeRecipePath( "recipe 1.bin", path ) );
    EXPECT_EQ( "recipe 1.bin", path );
    }

TEST( RecipePathValidation, RejectsTraversalSeparatorsAndDrives )
    {
    const char* badNames[]{ "..", "../evil.bin", "a/../../evil", "..\\evil.bin",
        "sub/evil.bin", "sub\\evil.bin", "/etc/passwd", "\\evil.bin",
        "C:\\evil.bin", "C:evil.bin", "C:/evil.bin",
        "\\\\server\\share\\evil.bin", "name..x", "evil/../evil.bin", "." };
    for ( const char* name : badNames )
        {
        ExpectRejectedRecipeName( name );
        }
    }

TEST( RecipePathValidation, RejectsEmptyNames )
    {
    ExpectRejectedRecipeName( "" );
    std::string path{ "sentinel" };
    EXPECT_FALSE( MakeSafeRecipePath( nullptr, path ) );
    EXPECT_TRUE( path.empty() );
    }

TEST( RecipePathValidation, RejectsWindowsDeviceNames )
    {
    // The predicate is compiled and verified on every
    // platform; only the MakeSafeRecipePath call site is
    // enabled on Windows.
    const char* reservedNames[]{ "CON", "con", "PRN", "AUX", "NUL", "nul.txt",
        "COM1", "com9.bin", "LPT3.LOG", "CON.txt", "COM1 .", "NUL ." };
    for ( const char* name : reservedNames )
        {
        EXPECT_TRUE( IsReservedWindowsDeviceName( name ) ) << name;
        }

    const char* otherNames[]{ "CONSOLE.log", "printer.exe", "c0nfig.txt",
        "null.cpp", "auxiliary.dat" };
    for ( const char* name : otherNames )
        {
        EXPECT_FALSE( IsReservedWindowsDeviceName( name ) ) << name;
        }

#ifdef _WIN32
    for ( const char* name : reservedNames )
        {
        ExpectRejectedRecipeName( name );
        }
    std::string path{ "sentinel" };
    EXPECT_TRUE( MakeSafeRecipePath( "CONSOLE.log", path ) );
    EXPECT_TRUE( MakeSafeRecipePath( "printer.exe", path ) );
    EXPECT_TRUE( MakeSafeRecipePath( "c0nfig.txt", path ) );
#endif
    }

TEST( RecipePathValidation, SaveReportsOpenFailure )
    {
    RunDirGuard guard{ "mcaRec_openfail" };

    // A directory cannot be opened as a recipe file, so the
    // save must report the failure instead of the success.
    std::filesystem::create_directory( "blocked.bin" );
    auto lineNo = 1;
    TRecipeManager lineMgr( lineNo );
    EXPECT_EQ( 1, lineMgr.SaveToFile( "blocked.bin" ) );
    }

TEST( RecipePathValidation, RejectsNonRegularLeaves )
    {
    RunDirGuard guard { "mcaRec_nonregular" };

    // An existing directory leaf is refused by the path
    // validation before any open, on every platform, so
    // neither save nor load reaches the file system call.
    std::filesystem::create_directory( "blocked.bin" );
    ExpectRejectedRecipeName( "blocked.bin" );

    auto lineNo = 1;
    TRecipeManager lineMgr( lineNo );
    EXPECT_EQ( 1, lineMgr.SaveToFile( "blocked.bin" ) );
    EXPECT_EQ( 1, lineMgr.LoadFromFile( "blocked.bin" ) );
    EXPECT_TRUE( std::filesystem::is_directory( "blocked.bin" ) );
    }

TEST( RecipePathValidation, ManagersRefuseUnsafeFileNames )
    {
    RunDirGuard guard{ "mcaRec_unsafe" };

    // Parent sentinel: refusing an unsafe name must not
    // create or modify any file above the run directory.
    // Both parent-level names reuse the guard's unique tag,
    // so the test can neither collide with nor destroy a
    // pre-existing parent-level file, and it removes only
    // files that it created itself.
    const std::string sentinelName{ "../" + guard.tag() + "_sentinel.bin" };
    const std::string evilName{ "../" + guard.tag() + "_evil.bin" };
    std::ofstream sentinel{ sentinelName, std::ios::binary | std::ios::trunc };
    sentinel << "sentinel";
    sentinel.close();

    auto lineNo = 1;
    TRecipeManager lineMgr( lineNo );
    EXPECT_EQ( 1, lineMgr.SaveToFile( evilName.c_str() ) );
    EXPECT_EQ( 1, lineMgr.LoadFromFile( evilName.c_str() ) );
    TMediumRecipeManager mediumMgr( TMediumRecipeManager::MT_CAUSTIC );
    EXPECT_EQ( 1, mediumMgr.SaveToFile( "sub/tmp1621_evil.bin" ) );
    EXPECT_EQ( 1, mediumMgr.LoadFromFile( "C:/tmp1621_evil.bin" ) );

    std::FILE* probe{ std::fopen( evilName.c_str(), "rb" ) };
    if ( nullptr != probe )
        {
        std::fclose( probe );
        FAIL() << "unsafe save created a file above the run dir";
        }
    EXPECT_EQ( "sentinel", ReadTextFile( sentinelName ) );
    std::remove( sentinelName.c_str() );
    }

TEST( RecipePathValidation, RejectsLeafSymbolicLinks )
    {
    namespace fs = std::filesystem;
    RunDirGuard guard{ "mcaRec_links" };

    std::ofstream target{ "target.bin", std::ios::binary | std::ios::trunc };
    target << "target-content";
    target.close();

    std::error_code ec;
    fs::create_symlink( "target.bin", "inside_link.bin", ec );
    if ( ec )
        {
        GTEST_SKIP() << "symbolic link creation unavailable: " << ec.message();
        }
    ExpectRejectedRecipeName( "inside_link.bin" );

    ec.clear();
    fs::create_symlink( "../outside1621_target.bin", "escape_link.bin", ec );
    if ( !ec )
        {
        ExpectRejectedRecipeName( "escape_link.bin" );
        }

    ec.clear();
    fs::create_symlink( "missing1621_target.bin", "dangling_link.bin", ec );
    if ( !ec )
        {
        ExpectRejectedRecipeName( "dangling_link.bin" );
        }

    // Refused manager access must leave the link target
    // intact and report the failure.
    auto lineNo = 1;
    TRecipeManager lineMgr( lineNo );
    EXPECT_EQ( 1, lineMgr.SaveToFile( "inside_link.bin" ) );
    EXPECT_EQ( 1, lineMgr.LoadFromFile( "inside_link.bin" ) );
    EXPECT_EQ( "target-content", ReadTextFile( "target.bin" ) );
    }
