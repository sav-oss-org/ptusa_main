#ifdef PAC_PLCNEXT
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#endif

#include "data_path.h"

#include "log.h"

#ifdef PAC_PLCNEXT
#include <cerrno>
#include <cstring>

#include <fcntl.h>
#include <unistd.h>
#endif // PAC_PLCNEXT

#include <cctype>
#include <filesystem>
#include <string>
#include <system_error>

namespace
    {

    /// Emits the rejection diagnostic for a data file name.
    void RejectDataFileName( const char* what, const char* reason )
        {
        G_LOG->error( "data_path: %s file name rejected: %s.", what, reason );
        }

    /// Checks lexically that composedPath stays inside rootPath.
    /// absolute() and relative() consult the current working
    /// directory, so no existing file is required here.
    bool IsInsideRoot( const std::filesystem::path& rootPath,
        const std::filesystem::path& composedPath )
        {
        std::error_code ec;
        const std::filesystem::path rootAbs{ std::filesystem::absolute(
            rootPath, ec ) };
        if ( ec )
            {
            return false;
            }
        const std::filesystem::path composedAbs{ std::filesystem::absolute(
            composedPath, ec ) };
        const std::filesystem::path inside{ std::filesystem::relative(
            composedAbs, rootAbs, ec ) };
        return !ec && !inside.empty() &&
               !( inside.begin() != inside.end() &&
                   *inside.begin() == std::filesystem::path{ ".." } );
        }

    } // namespace

bool MakeSafeDataPath(
    const char* fileName, std::string& path, const char* what )
    {
    path.clear();
    if ( nullptr == fileName || '\0' == fileName[ 0 ] )
        {
        RejectDataFileName( what, "the name is empty" );
        return false;
        }
    const std::string name{ fileName };
    if ( std::string::npos != name.find_first_of( "/\\:" ) )
        {
        RejectDataFileName(
            what, "the name contains a path separator or a drive" );
        return false;
        }
    if ( std::string::npos != name.find( ".." ) )
        {
        RejectDataFileName(
            what, "the name contains a parent directory traversal" );
        return false;
        }
    if ( name == "." )
        {
        RejectDataFileName( what, "the name refers to the directory itself" );
        return false;
        }
#ifdef _WIN32
    // Windows resolves reserved device names to devices,
    // not files, even with an extension, so a plain-looking
    // leaf still leaves the file system.
    if ( IsReservedWindowsDeviceName( name ) )
        {
        RejectDataFileName(
            what, "the name is a reserved Windows device name" );
        return false;
        }
#endif // _WIN32
#ifdef PAC_PLCNEXT
    const char* rootText{ PTUSA_PAC_DATA_DIR "/" };
#else
    const char* rootText{ "" };
#endif // PAC_PLCNEXT
    // Rebuild the path from the last component only, then
    // normalize it, so that no directory component of the
    // external name can reach the file system calls.
    const std::filesystem::path leaf{
        std::filesystem::path{ name }.filename().lexically_normal()
    };
    if ( leaf.empty() || leaf.string() != name )
        {
        RejectDataFileName( what, "the name is not a plain file name" );
        return false;
        }
    const std::filesystem::path rootPath{
        std::filesystem::path{ rootText }.lexically_normal()
    };
    const std::filesystem::path rootBase{
        rootPath.empty() ? std::filesystem::path{ "." } : rootPath
    };
    const std::filesystem::path composedPath{
        ( rootBase / leaf ).lexically_normal()
    };
    if ( !IsInsideRoot( rootBase, composedPath ) )
        {
        RejectDataFileName( what, "the resulting path escapes the data root" );
        return false;
        }
    std::error_code sec;
    const bool leaf_is_link{ std::filesystem::is_symlink( composedPath, sec ) };
    // Only the missing leaf of a new save is an expected
    // inspection miss; any other error leaves the symlink
    // check inconclusive, so the name is refused instead
    // of being opened through a link that escaped notice.
    if ( sec && std::errc::no_such_file_or_directory != sec )
        {
        RejectDataFileName( what, "the symbolic link check failed" );
        return false;
        }
    if ( leaf_is_link )
        {
        RejectDataFileName( what, "the name is a symbolic link" );
        return false;
        }
    std::error_code typeSec;
    const bool leaf_is_regular{ std::filesystem::is_regular_file(
        composedPath, typeSec ) };
    // A missing leaf stays acceptable, only a save creates it;
    // any other inspection error makes the type inconclusive
    // and refuses the name, as with the symbolic link check.
    if ( typeSec && std::errc::no_such_file_or_directory != typeSec )
        {
        RejectDataFileName( what, "the regular file check failed" );
        return false;
        }
    // An existing non-regular leaf (directory, FIFO, device)
    // would open on POSIX and fail later as an unseekable
    // stream, so the path validation refuses it up front.
    if ( !leaf_is_regular && !typeSec )
        {
        RejectDataFileName( what, "the name is not a regular file" );
        return false;
        }
    path = composedPath.generic_string();
    return true;
    }

#ifdef PAC_PLCNEXT
FILE* OpenDataFile( const std::string& path, bool create, int* failed_errno )
    {
    // Loads open read-only, so a data file that is readable
    // but not writable, for example mode 0444 deployed by
    // another service, stays loadable as ifstream was.
    int flags{ ( create ? O_RDWR : O_RDONLY ) | O_NOFOLLOW };
    if ( create )
        {
        flags |= O_CREAT;
        }
    int fd{ ::open( path.c_str(), flags, 0666 ) };
    if ( -1 == fd && nullptr != failed_errno )
        {
        *failed_errno = errno;
        }
    if ( -1 == fd ) return nullptr;
    FILE* file{ fdopen( fd, create ? "r+b" : "rb" ) };
    if ( nullptr == file )
        {
        // close() can clobber errno, so the fdopen error is
        // captured first and restored for the caller.
        const int fdopen_errno{ errno };
        ::close( fd );
        if ( nullptr != failed_errno )
            {
            *failed_errno = fdopen_errno;
            }
        errno = fdopen_errno;
        }
    return file;
    }
#endif // PAC_PLCNEXT

bool IsReservedWindowsDeviceName( const std::string& fileName )
    {
    static const char* const reserved_names[]{ "con", "prn", "aux", "nul",
        "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
        "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8",
        "lpt9" };
    std::string base{ fileName.substr( 0, fileName.find( '.' ) ) };
    while ( !base.empty() && ( ' ' == base.back() || '.' == base.back() ) )
        {
        base.pop_back();
        }
    for ( char& c : base )
        {
        c = static_cast< char >(
            std::tolower( static_cast< unsigned char >( c ) ) );
        }
    for ( const char* reserved : reserved_names )
        {
        if ( base == reserved )
            {
            return true;
            }
        }
    return false;
    }
