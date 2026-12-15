#if !defined WIN_OS && \
    !( defined LINUX_OS && defined PAC_PC ) && \
	!( defined LINUX_OS && defined PAC_PLCNEXT )
#error You must define OS!
#endif

#include "base_mem.h"
#include "log.h"

#ifdef LINUX_OS
#include <unistd.h>
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>

#ifdef WIN_OS
#include <windows.h>
#include <fileapi.h>
#include <io.h>
#endif

namespace
{
    /// Абсолютный вид пути на момент обращения: относительный путь
    /// разрешается относительно текущего каталога процесса, абсолютный
    /// возвращается как есть (#1689).
    std::filesystem::path absolute_now( const std::filesystem::path& path )
        {
        std::error_code ec;
        auto resolved = std::filesystem::absolute( path, ec );
        if ( ec )
            {
            return path.lexically_normal();
            }
        return resolved.lexically_normal();
        }
}
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
SRAM::SRAM( const std::filesystem::path& file_name, u_int size ) :
    total_size( size )
    {
    // Путь хранится в заданном виде: относительный путь разрешается
    // относительно текущего каталога процесса при каждом обращении,
    // а не замораживается в конструкторе (#1689). Иначе синглтон
    // params_manager привязывается к каталогу изолированного теста,
    // который тот удаляет вместе с TempCwd.
    file_path = file_name.lexically_normal();
    tmp_path = file_path.string() + ".tmp";

    // Каталог хранения подготавливается сразу, чтобы проверка свободного
    // места в params_manager::evaluate() и первое сохранение не завершались
    // с ошибкой из-за его отсутствия.
    ensure_storage_dir();

    params_data = new std::byte[ total_size ];
    memset( params_data, 0, total_size );
    }
//-----------------------------------------------------------------------------
void SRAM::ensure_storage_dir()
    {
    const std::filesystem::path directory =
        absolute_now( file_path ).parent_path();

    if ( directory.empty() )
        {
        return;
        }

    std::error_code ec;
    if ( !std::filesystem::exists( directory, ec ) )
        {
        std::filesystem::create_directories( directory, ec );
        if ( ec )
            {
            G_LOG->error( "SRAM() - ERROR: Can't create storage directory"
                " (%s) : %s.\n", directory.string().c_str(),
                strerror( ec.value() ) );
            return;
            }

        G_LOG->notice( "SRAM() - Storage directory (%s) created.",
            directory.string().c_str() );
        }

    // Права записи проверяются до создания файлов, чтобы причина отказа
    // была видна в журнале до первой попытки сохранения.
#ifdef WIN_OS
    if ( _access( directory.string().c_str(), 2 ) != 0 )
        {
        G_LOG->error(
            "SRAM() - ERROR: Can't write to storage directory (%s).",
            directory.string().c_str() );
        }
#else
    if ( access( directory.string().c_str(), W_OK | X_OK ) != 0 )
        {
        // errno нужно сохранить до обращения к другим функциям, иначе он
        // может быть перезаписан.
        const int err{ errno };

        G_LOG->error(
            "SRAM() - ERROR: Can't write to storage directory (%s) : %s"
            " (uid=%d, gid=%d).\n", directory.string().c_str(),
            strerror( err ), static_cast<int>( geteuid() ),
            static_cast<int>( getegid() ) );
        }
#endif // WIN_OS
    }
//-----------------------------------------------------------------------------
SRAM::~SRAM()
    {
    if ( params_data )
        {
        delete[] params_data;
        params_data = nullptr;
        }
    }
//-----------------------------------------------------------------------------
int SRAM::load_data()
    {
    zero_fill();

    // Путь разрешается здесь, чтобы все операции и сообщения об ошибках
    // использовали один и тот же абсолютный адрес (#1689).
    const std::filesystem::path path = absolute_now( file_path );

    if ( std::error_code ec; !std::filesystem::exists( path, ec ) )
        {
        G_LOG->notice( "SRAM() - File (%s) not found.",
            path.string().c_str() );
        return 1;
        }
    else
        {
        G_LOG->notice( "SRAM() - File (%s) found, loading.",
            path.string().c_str() );
        auto f = fopen( path.string().c_str(), "rb" );

        if ( f )
            {
            fseek( f, 0, SEEK_SET );
            auto res = fread( get_data(), sizeof( std::byte ), get_size(), f );
            fclose( f );
            f = nullptr;

            if ( res == 0 )
                {
                G_LOG->error( "Error reading device (%s) : %s.\n",
                    path.string().c_str(), strerror( errno ) );
                return 3;
                }
            // Если прочитано меньше, чем нужно, то выдаем предупреждение, но
            // продолжаем работу. Далее, в функции
            // `params_manager::get_instance()->final_init()` будет
            // проверяться CRC и при несоответствии будет выдана ошибка.
            if ( res < get_size() )
                {
                G_LOG->warning(
                    "SRAM() - Warning: fread (%s) read %zu of %u bytes.",
                    path.string().c_str(), res, get_size() );
                }
            }
        else
            {
            G_LOG->error(
                "SRAM() - ERROR: Can't open device (%s) : %s.\n",
                path.string().c_str(), strerror( errno ) );
            return 2;
            }
        }

    return 0;
    }
//-----------------------------------------------------------------------------
int SRAM::safe_save()
    {
    std::chrono::high_resolution_clock::time_point start;
    if ( G_DEBUG )
        {
        start = std::chrono::high_resolution_clock::now();
        }

    // Схема атомарного сохранения:
    //    1. записать данные во временный файл
    //    2. fsync( temp )
    //    3. rename( temp, target )
    //    4. fsync( directory ) - для Linux

    // Путь разрешается один раз, чтобы создание временного файла,
    // перемещение и сообщения об ошибках использовали один и тот же
    // абсолютный адрес (#1689).
    const std::filesystem::path path = absolute_now( file_path );
    const std::filesystem::path temp_path = absolute_now( tmp_path );

    // Каталог хранилища мог стать недоступен к моменту сохранения,
    // например, если процесс сменил рабочую директорию. Поэтому его
    // наличие гарантируется прямо перед созданием временного файла
    // (#1689).
    ensure_storage_dir();

    if ( FILE* temp = fopen( temp_path.string().c_str(), "w+b" ); !temp )
        {
        // errno нужно сохранить до обращения к другим
        // функциям, иначе он может быть перезаписан.
        const int err = errno;

        if ( !error_logged )
            {
            G_LOG->error( "SRAM() - ERROR: Can't open file (%s) : %s.\n",
                temp_path.string().c_str(), strerror( err ) );
            error_logged = true;
            }

        last_error_msg = "cannot create temporary file ("
            + temp_path.string() + ") : " + strerror( err );

        return 1;
        }
    else
        {
        // После успешного создания файла ошибка может появиться снова, поэтому
        // сообщение разрешается повторить.
        error_logged = false;

        if ( auto res =
            fwrite( get_data(), sizeof( std::byte ), get_size(), temp );
            res != get_size() )
            {
            // Формируем текст о частичной записи один раз:
            // он идёт и в лог, и наружу через get_last_error().
            last_error_msg =
                "write error: wrote " + std::to_string( res )
                + " of " + std::to_string( get_size() )
                + " bytes";
            G_LOG->error( "SRAM() - ERROR: fwrite (%s): %s",
                temp_path.string().c_str(), last_error_msg.c_str() );
            fclose( temp );
            return 2;
            }

        fflush( temp );

        auto fd =
#ifdef WIN_OS
            _fileno( temp );
#else
            fileno( temp );
#endif

#ifdef WIN_OS
        auto hFile = (HANDLE)_get_osfhandle( fd );

        if ( hFile != INVALID_HANDLE_VALUE )
            {
            if ( !FlushFileBuffers( hFile ) )
                {
                G_LOG->error(
                    "SRAM() - ERROR: FlushFileBuffers (%s) failed (%lu).",
                    path.string().c_str(), GetLastError() );

                last_error_msg =
                    "flush of the temporary file failed";

                fclose( temp );
                return 2;
                }
            }
#else
        fsync( fd );
#endif

        fclose( temp );
        temp = nullptr;

#ifdef WIN_OS
        MoveFileExA( temp_path.string().c_str(), path.string().c_str(),
            MOVEFILE_REPLACE_EXISTING );
#else
        std::error_code ec;
        std::filesystem::rename( temp_path, path, ec );
        if ( ec )
            {
            G_LOG->error( "SRAM() - ERROR: Can't rename (%s) to (%s) : %s.\n",
                temp_path.string().c_str(), path.string().c_str(),
                ec.message().c_str() );
            last_error_msg =
                "cannot replace the parameters file : "
                + ec.message();
            return 3;
            }

        if ( auto dir = open( temp_path.parent_path().string().c_str(), O_RDONLY );
            dir != -1 )
            {
            fsync( dir );
            close( dir );
            }
#endif

        if ( G_DEBUG )
            {
            auto end = std::chrono::high_resolution_clock::now();
            const auto duration = std::chrono::duration_cast<
                std::chrono::microseconds>( end - start ).count();
            G_LOG->debug( "SRAM::safe_save() - write time: %lld us (%s).",
                static_cast<long long>( duration ),
                path.string().c_str() );
            }
        }

    last_error_msg.clear();

    return 0;
    }
//-----------------------------------------------------------------------------
const std::string& SRAM::get_last_error() const
    {
    return last_error_msg;
    }
//-----------------------------------------------------------------------------
std::byte* SRAM::get_data()
    {
    return params_data;
    }
//-----------------------------------------------------------------------------
void SRAM::zero_fill()
    {
    if ( params_data )
        {
        memset( params_data, 0, total_size );
        }
    }
//-----------------------------------------------------------------------------
u_int SRAM::get_size() const
    {
    return total_size;
    }
//-----------------------------------------------------------------------------
std::filesystem::path SRAM::get_directory() const
    {
    return absolute_now( file_path ).parent_path();
    }
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
