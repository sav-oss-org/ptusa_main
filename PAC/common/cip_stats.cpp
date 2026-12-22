#ifdef WIN_OS
#pragma warning( push )
#pragma warning( disable : 4996 )
#endif // WIN_OS
#include "cip_stats.h"

#include "data_path.h"
#include "log.h"

#include <fstream>
#include <sstream>
#include <string>

#ifdef PAC_PLCNEXT
#include <cerrno>
#include <cstdio>
#include <cstring>

#include <sys/stat.h>
#include <unistd.h>
#endif // PAC_PLCNEXT

cip_object_stats::cip_object_stats( const char* objname )
    {
    strcpy( objid, objname );
    strcpy( objlastacidwash, "Не известно" );
    strcpy( objlastwashprogram, "Не определено" );
    strcpy( objlastwash, "Не известно" );
    objcausticwashes = 0;
    changed = 0;
    }

cip_object_stats::~cip_object_stats()
    {
    }

void cip_object_stats::serialize( std::ostream& stream )
    {
    int sl;
    stream << objcausticwashes;
    sl = strlen( objid );
    stream << '#' << sl << '#';
    stream.write( objid, sl );
    sl = strlen( objlastwash );
    stream << '#' << sl << '#';
    stream.write( objlastwash, sl );
    sl = strlen( objlastwashprogram );
    stream << '#' << sl << '#';
    stream.write( objlastwashprogram, sl );
    sl = strlen( objlastacidwash );
    stream << '#' << sl << '#';
    stream.write( objlastacidwash, sl );
    stream << std::endl;
    }

void cip_object_stats::deserialize( std::istream& stream )
    {
    int sl;
    char comma;
    stream >> objcausticwashes >> comma >> sl >> comma;
    stream.read( objid, sl );
    if ( sl >= 0 && sl < MAX_ID_LENGTH * UNICODE_MULTIPLIER )
        {
        objid[ sl ] = '\0';
        }
    stream >> comma >> sl >> comma;
    stream.read( objlastwash, sl );
    if ( sl >= 0 && sl < MAX_FIELD_LENGTH * UNICODE_MULTIPLIER )
        {
        objlastwash[ sl ] = '\0';
        }
    stream >> comma >> sl >> comma;
    stream.read( objlastwashprogram, sl );
    if ( sl >= 0 && sl < MAX_FIELD_LENGTH * UNICODE_MULTIPLIER )
        {
        objlastwashprogram[ sl ] = '\0';
        }
    stream >> comma >> sl >> comma;
    stream.read( objlastacidwash, sl );
    if ( sl >= 0 && sl < MAX_FIELD_LENGTH * UNICODE_MULTIPLIER )
        {
        objlastacidwash[ sl ] = '\0';
        }
    }

void cip_object_stats::resetstats()
    {
    strcpy( objlastacidwash, "Не известно" );
    strcpy( objlastwashprogram, "Не определено" );
    strcpy( objlastwash, "Не известно" );
    objcausticwashes = 0;
    changed = 0;
    }


cip_object_stats* cip_stats::get_obj_stats( char* objid )
    {
    const auto ret = obj_stats.find( objid );
    if ( ret == obj_stats.end() )
        {
        char* keychar = new char[ MAX_ID_LENGTH * UNICODE_MULTIPLIER ];
        strcpy( keychar, objid );
        cip_object_stats* newos = new cip_object_stats( keychar );
        obj_stats.emplace( keychar, newos );
        return newos;
        }
    else
        {
        return ret->second;
        }
    }

cip_object_stats* cip_stats::stats_if_exists(
    char* objid, cip_object_stats* cip_if_empty )
    {
    const auto ret = obj_stats.find( objid );
    if ( ret == obj_stats.end() )
        {
        return cip_if_empty;
        }
    else
        {
        return ret->second;
        }
    }

cip_stats::cip_stats()
    {
    changed = false;
    lastchanged = get_sec();
    changespending = 0;
    strcpy( filename, "cipstats.base" );
    }

cip_stats::~cip_stats()
    {
    clear();
    }


void cip_stats::serialize( std::ostream& stream )
    {
    int reccount = obj_stats.size();
    stream << reccount << std::endl;
    for ( auto i = obj_stats.begin(); i != obj_stats.end(); ++i )
        {
        i->second->serialize( stream );
        }
    }

void cip_stats::deserialize( std::istream& stream )
    {
    int reccount;
    stream >> reccount;
    clear();
    for ( int i = 0; i < reccount; i++ )
        {
        char* obj_name = new char[ MAX_ID_LENGTH * UNICODE_MULTIPLIER ];
        cip_object_stats* cos = new cip_object_stats( "tmp" );
        cos->deserialize( stream );
        strcpy( obj_name, cos->objid );
        const auto res = obj_stats.emplace( obj_name, cos );
        if ( !res.second )
            {
            //A duplicate record: emplace keeps the existing
            //entry, so this key and value have no owner.
            delete[] obj_name;
            delete cos;
            }
        }
    }

void cip_stats::loadFromFile( const char* filename )
    {
    // Route the statistics file through the same validated path
    // machinery as the recipes (#1684): the PTUSA_PAC_DATA_DIR
    // root is applied here and a traversal or symbolic-link leaf
    // is refused instead of opened.
    std::string full_name;
    if ( !MakeSafeDataPath( filename, full_name, "stats" ) )
        {
        return;
        }
#ifdef PAC_PLCNEXT
    int open_errno{ 0 };
    FILE* statsFile = OpenDataFile( full_name, false, &open_errno );
    if ( nullptr == statsFile )
        {
        // A missing file clears nothing, as before; a refused
        // open, for example ELOOP on a leaf replaced by a link,
        // is reported and leaves the statistics untouched.
        if ( ENOENT != open_errno )
            {
            G_LOG->error( "cip_stats: stats file open failed: %s.",
                std::strerror( open_errno ) );
            }
        return;
        }
    // A regular-file leaf is seekable, but a failed seek or
    // tell must still not reach deserialize: the record count
    // read from a failed stream parses nothing useful.
    if ( 0 != fseek( statsFile, 0, SEEK_END ) )
        {
        G_LOG->error(
            "cip_stats: stats file seek failed: %s.", std::strerror( errno ) );
        fclose( statsFile );
        return;
        }
    const long size{ ftell( statsFile ) };
    if ( 0 > size )
        {
        G_LOG->error(
            "cip_stats: stats file tell failed: %s.", std::strerror( errno ) );
        fclose( statsFile );
        return;
        }
    fseek( statsFile, 0, SEEK_SET );
    std::string buffer( 0 < size ? static_cast<size_t>( size ) : 0, '\0' );
    if ( !buffer.empty() &&
         fread( &buffer[ 0 ], 1, buffer.size(), statsFile ) != buffer.size() )
        {
        // A short read leaves a partial record stream; parsing a
        // truncated buffer could trust a stale record count, so
        // the statistics are left at their default instead.
        fclose( statsFile );
        return;
        }
    fclose( statsFile );
    std::istringstream stream( buffer );
    deserialize( stream );
#else
    std::ifstream ifs( full_name, std::ios::binary );
    if ( ifs.good() )
        {
        deserialize( ifs );
        ifs.close();
        }
#endif // PAC_PLCNEXT
    }

void cip_stats::saveToFile( const char* filename )
    {
    // Shared validated path with the recipe files (#1684). The
    // serialization is buffered first, so a rejected name or a
    // refused open cannot truncate an existing statistics file.
    std::string full_name;
    if ( !MakeSafeDataPath( filename, full_name, "stats" ) )
        {
        return;
        }
    std::ostringstream buffer;
    serialize( buffer );
    const std::string text{ buffer.str() };
#ifdef PAC_PLCNEXT
    FILE* statsFile = OpenDataFile( full_name, true );
    if ( nullptr == statsFile )
        {
        G_LOG->error( "cip_stats: stats file open for save failed: %s.",
            std::strerror( errno ) );
        return;
        }
    if ( text.size() != fwrite( text.data(), 1, text.size(), statsFile ) )
        {
        G_LOG->error(
            "cip_stats: stats file write failed: %s.", std::strerror( errno ) );
        fclose( statsFile );
        return;
        }
    // OpenDataFile opens without O_TRUNC, so trim the tail a
    // longer previous serialization may have left behind.
    if ( 0 != ::ftruncate(
                  ::fileno( statsFile ), static_cast<off_t>( text.size() ) ) )
        {
        G_LOG->error( "cip_stats: stats file truncate failed: %s.",
            std::strerror( errno ) );
        }
    // chmod через system() исполнил бы синтаксис оболочки
    // из имени файла, поэтому режим ставится через fchmod
    // уже открытого дескриптора, как в mcaRec.
    if ( 0 != ::fchmod( ::fileno( statsFile ), 0777 ) )
        {
        G_LOG->error( "cip_stats: stats file permissions not set: %s.",
            std::strerror( errno ) );
        }
    fclose( statsFile );
#else
    std::ofstream ofs( full_name, std::ios::binary );
    ofs << text;
    ofs.close();
#endif // PAC_PLCNEXT
    }

void cip_stats::clear()
    {
    for ( auto i = obj_stats.begin(); i != obj_stats.end(); ++i )
        {
        //The map owns both the value and the key allocated in
        //get_obj_stats() and deserialize().
        delete i->second;
        delete[] i->first;
        }
    obj_stats.clear();
    changed = false;
    lastchanged = get_sec();
    changespending = 0;
    }

void cip_stats::evaluate()
    {
    if ( changed )
        {
        saveToFile( filename );
        confirm();
        }
    }

void cip_stats::apply()
    {
    changed = true;
    lastchanged = get_sec();
    changespending++;
    }

void cip_stats::confirm()
    {
    changed = false;
    changespending = 0;
    }
