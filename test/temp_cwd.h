#pragma once

#include <filesystem>
#include <random>
#include <string>
#include <system_error>

#ifdef LINUX_OS
#include <unistd.h>
#endif // LINUX_OS

#ifdef WIN_OS
#include <process.h>
#endif // WIN_OS

/// @brief Изоляция рабочего каталога теста.
///
/// Каталог вида <ctest_каталог>/ptusa_<имя_теста>_<pid>_<соль>
/// создаётся до тела теста, после теста текущий каталог
/// восстанавливается, а изолированный каталог удаляется вместе с
/// файлами параметров (#1652, #1658).
/// Случайная соль и режим 0700 исключают предсоздание каталога
/// другим процессом (CWE-377, cpp:S5443).
class TempCwd
    {
    public:
        explicit TempCwd( const std::string& test_name ) :
            m_previous{ std::filesystem::current_path() }
            {
            std::random_device rnd{};
            m_directory =
                m_previous /
                ( "ptusa_" + test_name + "_" + std::to_string( process_id() ) +
                    "_" + std::to_string( rnd() ) + std::to_string( rnd() ) );
            std::filesystem::remove_all( m_directory );
            std::filesystem::create_directories( m_directory );
            std::filesystem::permissions(
                m_directory, std::filesystem::perms::owner_all );
            std::filesystem::current_path( m_directory );
            }

        ~TempCwd()
            {
            std::error_code ignore{};
            std::filesystem::current_path( m_previous, ignore );
            std::filesystem::remove_all( m_directory, ignore );
            }

        TempCwd( const TempCwd& ) = delete;
        TempCwd& operator=( const TempCwd& ) = delete;

    private:
        static long process_id()
            {
#ifdef WIN_OS
            return _getpid();
#else
            return static_cast<long>( ::getpid() );
#endif // WIN_OS
            }

        std::filesystem::path m_previous;
        std::filesystem::path m_directory;
    };
