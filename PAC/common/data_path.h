#ifndef data_path_h__
#define data_path_h__

// Validated paths for project data files (recipes, statistics).
// The single place that combines the PTUSA_PAC_DATA_DIR root with
// a plain file name, so that no caller assembles the data path by
// hand (#1684, #1621).

#include <string>

#ifdef PAC_PLCNEXT
#include <cstdio>
#endif // PAC_PLCNEXT

/// Composes the validated data file path from a plain file
/// name. The name is refused when it carries a path separator,
/// a drive, a traversal, a Windows device name, a symbolic
/// link leaf or an existing non-regular leaf (directory, FIFO,
/// device). The what argument only labels the rejection log.
/// Returns false and clears path on every rejection.
bool MakeSafeDataPath( const char* fileName, std::string& path,
    const char* what );

#ifdef PAC_PLCNEXT
/// Opens the validated data file without following a leaf
/// symbolic link. Saves pass create as true and get a single
/// O_RDWR | O_CREAT | O_NOFOLLOW open: a missing regular file
/// is created, and a leaf replaced by a link fails with ELOOP
/// instead of colliding on O_EXCL with a regular file created
/// by another writer. Loads pass false and open O_RDONLY |
/// O_NOFOLLOW, so readable but non-writable data files stay
/// loadable. failed_errno, when not null, receives the errno
/// of a failed open or fdopen.
FILE* OpenDataFile( const std::string& path, bool create,
    int* failed_errno = nullptr );
#endif // PAC_PLCNEXT

/// True when the name base is a reserved Windows device name
/// (CON, NUL, COM1, LPT3 and friends, case-insensitive).
bool IsReservedWindowsDeviceName( const std::string& fileName );

#endif // data_path_h__
