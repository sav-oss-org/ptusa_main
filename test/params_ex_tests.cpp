#include "params_ex_tests.h"

#include "PAC_info.h"
#include "lua_manager.h"

#ifdef LINUX_OS
#include <cerrno>
#include <unistd.h>
#endif

#include <random>
#include <memory>

#ifdef WIN_OS
#include <process.h>
#endif

using namespace ::testing;

namespace
    {
    // Изоляция рабочего каталога теста. Каталог вида
    // <ctest_каталог>/ptusa_<имя_теста>_<pid>_<соль> создаётся до
    // тела теста, после теста текущий каталог восстанавливается,
    // а изолированный каталог удаляется вместе с файлами
    // параметров (#1652).
    // Случайная соль и режим 0700 исключают предсоздание каталога
    // другим процессом (CWE-377, cpp:S5443).
    class TempCwd
    {
    public:
        explicit TempCwd( const std::string& test_name )
            : m_previous { std::filesystem::current_path() }
        {
            std::random_device rnd {};
            m_directory = m_previous /
                ( "ptusa_" + test_name + "_" +
                    std::to_string( process_id() ) + "_" +
                    std::to_string( rnd() ) + std::to_string( rnd() ) );
            std::filesystem::remove_all( m_directory );
            std::filesystem::create_directories( m_directory );
            std::filesystem::permissions( m_directory,
                std::filesystem::perms::owner_all );
            std::filesystem::current_path( m_directory );
        }

        ~TempCwd()
        {
            std::error_code ignore {};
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
    }

TEST( params_manager, was_successful_init )
    {
    // Признак успешной инициализации - поле объекта, а не класса, поэтому он
    // проверяется на собственном экземпляре. Иначе тест зависит от того,
    // какие тесты вызывали params_manager::init() раньше него.
    params_manager pm;
    EXPECT_FALSE( pm.was_successful_init() );

    // Флаг должен повторять результат загрузки памяти независимо от того,
    // есть ли ./eeprom.bin и ./nvram.bin в рабочем каталоге.
    const int res = pm.init( 0 );
    EXPECT_EQ( pm.was_successful_init(), res == 0 );
    }

TEST( params_manager, evaluate )
    {
    TempCwd cwd { "params_manager.evaluate" };

    auto pm = params_manager::get_instance();
    pm->init( 0x12345678 );
    pm->par->save( 1, 0xDEADBEEF );
    EXPECT_EQ( 0xDEADBEEF, pm->par[ 0 ][ params_manager::P_IS_RESET_PARAMS ] );

    pm->save();
    pm->evaluate();
    }

TEST( params_manager, evaluate_saves_after_intervals )
    {
    TempCwd cwd { "params_manager.evaluate_saves_after_intervals" };

    auto pm = params_manager::get_instance();
    pm->init( 0x12345678 );

    // Интервалы сохранения обнуляются, чтобы evaluate() сразу доходил до
    // проверки свободного места и сохранения параметров.
    auto* info = G_PAC_INFO();
    const auto stable_delay = info->par[ PAC_info::P_STABLE_SAVE_DELAY_MS ];
    const auto min_interval = info->par[ PAC_info::P_MIN_SAVE_INTERVAL_MS ];
    info->par[ PAC_info::P_STABLE_SAVE_DELAY_MS ] = 0;
    info->par[ PAC_info::P_MIN_SAVE_INTERVAL_MS ] = 0;

    pm->save();
    EXPECT_EQ( 0, pm->evaluate() );

    info->par[ PAC_info::P_STABLE_SAVE_DELAY_MS ] = stable_delay;
    info->par[ PAC_info::P_MIN_SAVE_INTERVAL_MS ] = min_interval;
    }

TEST( params_manager, final_init_devices_before_user_init_params )
    {
    // Пользовательская функция user_init_params() вызывается из
    // init_params() технологических объектов, поэтому параметры
    // устройств из описания main.io задаются раньше. Иначе значения из
    // user_init_params() перезаписываются при сбросе параметров (#1391).
    TempCwd cwd { "params_manager.final_init_devices_before_user" };

    auto L = lua_open();
    G_LUA_MANAGER->set_Lua( L );
    // Обе функции пишут одно значение: должно остаться значение,
    // заданное последней функцией, то есть user_init_params().
    ASSERT_EQ( 0, luaL_dostring( L, R"(
        value = ""
        system = {}
        function system:init_devices_params()
            value = "main.io"
        end
        function init_params()
            value = "user_init_params"
        end
        )" ) );

    auto pm = params_manager::get_instance();
    pm->init( 0 );
    // Обнулённая контрольная сумма вызывает сброс параметров к значениям
    // по умолчанию, как команда RESET_PARAMS (system 101).
    pm->reset_CRC_mem();
    pm->final_init();

    lua_getglobal( L, "value" );
    EXPECT_STREQ( "user_init_params", lua_tostring( L, -1 ) );
    lua_pop( L, 1 );

    G_LUA_MANAGER->free_Lua();
    }

TEST( params_manager, reserve_params_region )
    {
    auto pm = params_manager::get_instance();
    int start_pos;

    // Запрос большего количества параметров, чем есть в памяти. Результат
    // должен быть `nullptr`.
    auto data = pm->reserve_params_region(
        static_cast<int>( params_manager::CONSTANTS::C_TOTAL_PARAMS_SIZE ) + 1,
        start_pos );
    EXPECT_EQ( data, nullptr );
    }

namespace
    {
    FILE* bad_fopen( [[maybe_unused]] const char* filename,
        [[maybe_unused]] const char* mode )
        {
        return nullptr;
        }

    size_t bad_fread( [[maybe_unused]] void* ptr,
        [[maybe_unused]] size_t size,
        [[maybe_unused]] size_t count,
        [[maybe_unused]] FILE* stream )
        {
        return 0;
        }

#ifdef LINUX_OS
    int bad_access( [[maybe_unused]] const char* pathname,
        [[maybe_unused]] int mode )
        {
        errno = EACCES;
        return -1;
        }

    size_t bad_fwrite( [[maybe_unused]] const void* ptr,
        [[maybe_unused]] size_t size,
        [[maybe_unused]] size_t count,
        [[maybe_unused]] FILE* stream )
        {
        return 0;
        }
#endif

    const auto DATA_SIZE = 1024;
    }

TEST( SRAM, constructor )
    {
    TempCwd cwd { "SRAM.constructor" };

    SRAM sram( "test_sram1.bin", DATA_SIZE );

    // Нет файла с параметрами, поэтому загрузка должна завершиться с ошибкой.
    EXPECT_EQ( 1, sram.load_data() );
    }

TEST( SRAM, load )
    {
    TempCwd cwd { "SRAM.load" };

    auto test_file = "test_sram2.bin";

    SRAM good_sram( test_file, DATA_SIZE );

    // Нет файла с параметрами, поэтому загрузка должна завершиться с ошибкой.
    EXPECT_EQ( 1, good_sram.load_data() );

    // Создаём файл с параметрами, чтобы проверить успешную загрузку.
    auto file = fopen( test_file, "wb" );
    fclose( file );

    // Подменяем функцию `fopen` на фиктивную, которая всегда возвращает
    // `nullptr`. Тест должен завершиться с ошибкой, так как файл не может
    // быть открыт.
    auto fopen_hook = subhook_new( reinterpret_cast<void*>( &fopen ),
        reinterpret_cast<void*>( &bad_fopen ), SUBHOOK_64BIT_OFFSET );
    subhook_install( fopen_hook );
    EXPECT_EQ( 2, good_sram.load_data() );
    subhook_remove( fopen_hook );
    subhook_free( fopen_hook );

    // Подменяем функцию `fread` на фиктивную, которая всегда возвращает 0.
    // Тест должен завершиться с ошибкой, так как файл не может быть прочитан.
    auto fread_hook = subhook_new( reinterpret_cast<void*>( &fread ),
        reinterpret_cast<void*>( &bad_fread ), SUBHOOK_64BIT_OFFSET );
    subhook_install( fread_hook );
    EXPECT_EQ( 3, good_sram.load_data() );
    subhook_remove( fread_hook );
    subhook_free( fread_hook );

    // Записываем данные в файл, чтобы проверить успешную загрузку.
    file = fopen( test_file, "wb" );
    std::array<std::byte, DATA_SIZE> data = {};
    fwrite( data.data(), sizeof( std::byte ), data.size(), file );
    fclose( file );

    EXPECT_EQ( 0, good_sram.load_data() );

    std::filesystem::remove( test_file );
    }

TEST( SRAM, safe_save )
    {
    TempCwd cwd { "SRAM.safe_save" };

    SRAM good_sram( "test_sram3.bin", DATA_SIZE );

    auto fopen_hook = subhook_new( reinterpret_cast<void*>( &fopen ),
        reinterpret_cast<void*>( &bad_fopen ), SUBHOOK_64BIT_OFFSET );
    subhook_install( fopen_hook );

    EXPECT_EQ( 1, good_sram.safe_save() );

    // Текст ошибки доступен вызывающему коду через get_last_error().
    EXPECT_FALSE( good_sram.get_last_error().empty() );

    subhook_remove( fopen_hook );
    subhook_free( fopen_hook );
    }

TEST( SRAM, safe_save_create_error_logged_once )
    {
    SRAM good_sram( "test_sram4.bin", DATA_SIZE );

    auto fopen_hook = subhook_new( reinterpret_cast<void*>( &fopen ),
        reinterpret_cast<void*>( &bad_fopen ), SUBHOOK_64BIT_OFFSET );
    subhook_install( fopen_hook );

    testing::internal::CaptureStdout();

    // Сохранение выполняется циклически, поэтому второе обращение к закрытому
    // каталогу не должно приводить к повторному сообщению.
    EXPECT_EQ( 1, good_sram.safe_save() );
    EXPECT_EQ( 1, good_sram.safe_save() );

    subhook_remove( fopen_hook );
    subhook_free( fopen_hook );

    auto output = testing::internal::GetCapturedStdout();

    const std::string marker = "Can't open file";
    size_t count = 0;
    for ( auto pos = output.find( marker );
        pos != std::string::npos; pos = output.find( marker, pos + 1 ) )
        {
        count++;
        }

    EXPECT_EQ( 1u, count );

    // Путь в сообщении должен быть абсолютным, иначе невозможно понять,
    // в каком каталоге запрещена запись.
    auto expected = ( std::filesystem::current_path()
        / "test_sram4.bin.tmp" ).lexically_normal().string();
    EXPECT_NE( std::string::npos, output.find( expected ) );
    }

#ifdef LINUX_OS
TEST( SRAM, safe_save_write_error )
    {
    TempCwd cwd { "SRAM.safe_save_write_error" };

    SRAM sram( "test_sram9.bin", DATA_SIZE );

    auto fwrite_hook = subhook_new( reinterpret_cast<void*>( &fwrite ),
        reinterpret_cast<void*>( &bad_fwrite ), SUBHOOK_64BIT_OFFSET );
    subhook_install( fwrite_hook );

    EXPECT_EQ( 2, sram.safe_save() );

    const auto error = sram.get_last_error();
    EXPECT_NE( std::string::npos, error.find( "write error" ) );

    subhook_remove( fwrite_hook );
    subhook_free( fwrite_hook );

    std::filesystem::remove( "test_sram9.bin.tmp" );
    }
#endif // LINUX_OS

TEST( SRAM, get_directory )
    {
    TempCwd cwd { "SRAM.get_directory" };

    SRAM sram( "subdir/test_sram5.bin", DATA_SIZE );

    // Каталог хранения возвращается в абсолютном виде: относительный
    // путь разрешается относительно текущего каталога процесса.
    EXPECT_EQ( std::filesystem::current_path() / "subdir",
        sram.get_directory() );

    std::filesystem::remove( sram.get_directory() );
    }

TEST( SRAM, relative_path_follows_current_directory )
    {
    // Регрессия #1689: SRAM, сконструированный в изолированном каталоге
    // теста, должен оставаться рабочим и после удаления этого каталога.
    // Относительный путь разрешается при каждом обращении, поэтому
    // сохранение не привязывается к несуществующему каталогу TempCwd.
    std::unique_ptr< SRAM > sram{};

    {
    TempCwd cwd { "SRAM.relative_path_follows_current_directory" };

    sram = std::make_unique< SRAM >( "test_sram10.bin", DATA_SIZE );
    EXPECT_EQ( 0, sram->safe_save() );
    EXPECT_TRUE( std::filesystem::exists( "test_sram10.bin" ) );
    }

    // Каталог TempCwd удален; сохранение должно пройти в текущий
    // каталог без ошибки.
    EXPECT_EQ( 0, sram->safe_save() );
    EXPECT_TRUE( std::filesystem::exists( "test_sram10.bin" ) );

    std::filesystem::remove( "test_sram10.bin" );
    std::filesystem::remove( "test_sram10.bin.tmp" );
    }

TEST( SRAM, relative_nested_path_dir_recreated )
    {
    // Регрессия #1689: относительный путь во вложенный каталог.
    // Если после конструирования объект перенесен в каталог, где
    // вложенного пути нет, то сохранение должно создать каталог
    // хранилища заново.
    std::unique_ptr< SRAM > sram{};

    {
    TempCwd cwd { "SRAM.relative_nested_path_dir_recreated" };

    sram = std::make_unique< SRAM >( "subdir_1690/test_sram12.bin",
        DATA_SIZE );
    EXPECT_EQ( 0, sram->safe_save() );
    }

    // Текущий каталог не содержит subdir_1690; сохранение должно
    // создать его автоматически.
    EXPECT_EQ( 0, sram->safe_save() );
    EXPECT_TRUE( std::filesystem::exists( "subdir_1690/test_sram12.bin" ) );

    std::filesystem::remove_all( "subdir_1690" );
    }

TEST( SRAM, storage_directory_created )
    {
    TempCwd cwd { "SRAM.storage_directory_created" };

    const std::filesystem::path directory{ "test_storage_dir/nested" };

    std::filesystem::remove_all( "test_storage_dir" );

    SRAM sram( directory / "test_sram6.bin", DATA_SIZE );

    // Если каталог хранения отсутствует, то он создается автоматически,
    // чтобы файлы параметров можно было разместить в новом каталоге без
    // ручных действий на контроллере.
    EXPECT_TRUE( std::filesystem::exists( sram.get_directory() ) );

    // Перед созданием файлов права на запись в каталог проверяются, поэтому
    // сохранение в созданный каталог должно завершиться успешно.
    EXPECT_EQ( 0, sram.safe_save() );
    EXPECT_TRUE(
        std::filesystem::exists( directory / "test_sram6.bin" ) );

    std::filesystem::remove_all( "test_storage_dir" );
    }

TEST( SRAM, storage_directory_create_error_logged )
    {
    // Обычный файл на пути к каталогу хранения приводит к ошибке его
    // создания, о которой конструктор должен сообщить в журнал.
    const char* blocker = "test_sram7.bin";

    auto file = fopen( blocker, "wb" );
    fclose( file );

    testing::internal::CaptureStdout();

    SRAM sram( std::filesystem::path( blocker ) / "nested/test.bin",
        DATA_SIZE );

    auto output = testing::internal::GetCapturedStdout();

    std::filesystem::remove( blocker );

    EXPECT_NE( std::string::npos,
        output.find( "Can't create storage directory" ) );

    // Сообщение должно содержать абсолютный путь каталога, иначе причину
    // отказа невозможно найти в файловой системе контроллера.
    auto expected = ( std::filesystem::current_path() / blocker / "nested" )
        .lexically_normal().string();
    EXPECT_NE( std::string::npos, output.find( expected ) );
    }

TEST( SRAM, storage_directory_write_error_logged )
    {
#ifdef LINUX_OS
    auto access_hook = subhook_new( reinterpret_cast<void*>( &access ),
        reinterpret_cast<void*>( &bad_access ), SUBHOOK_64BIT_OFFSET );
    subhook_install( access_hook );

    testing::internal::CaptureStdout();

    // Права на запись проверяются до создания файлов, поэтому об отказе
    // конструктор сообщает сразу при создании объекта.
    SRAM sram( "test_sram8.bin", DATA_SIZE );

    auto output = testing::internal::GetCapturedStdout();

    subhook_remove( access_hook );
    subhook_free( access_hook );

    EXPECT_NE( std::string::npos,
        output.find( "Can't write to storage directory" ) );

    // Причина отказа и пользователь, под которым запущен процесс, позволяют
    // отличить случай «каталог создан от root» от других отказов.
    EXPECT_NE( std::string::npos, output.find( "Permission denied" ) );
    EXPECT_NE( std::string::npos, output.find( "(uid=" ) );
#else
    GTEST_SKIP() << "Checking uses hooking of access() on POSIX only.";
#endif // LINUX_OS
    }
