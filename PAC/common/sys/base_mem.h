/// @file base_mem.h
/// @brief Содержит описания классов, которые реализуют аппаратную часть PAC -
/// различную память - на абстрактном уровне.
///

#pragma once

#include <cstddef>
#include <string>

#include "console.h"
#include "s_types.h"

#include "smart_ptr.h"
#include <filesystem>
//-----------------------------------------------------------------------------
/// @brief Интерфейс доступа к памяти.
class i_memory
    {
    public:
        virtual ~i_memory() = default;

        /// @brief Загрузка массива байт.
        ///
        /// @return > 0 - ошибка.
        /// @return = 0 - ОК.
        virtual int load_data() = 0;

        /// @brief Безопасное сохранение данных.
        /// @return - результат.
        virtual int safe_save() = 0;

        /// @brief Описание ошибки последнего сохранения.
        ///
        /// @return описание ошибки или пустая строка, если
        /// сохранение удалось.
        virtual const std::string& get_last_error() const = 0;

        /// @brief Получение размера памяти в байтах.
        ///
        /// @return - размер памяти в байтах.
        virtual u_int get_size() const = 0;

        virtual void zero_fill() = 0;

        virtual std::byte* get_data() = 0;

        /// @brief Каталог, в котором выполняется сохранение данных.
        ///
        /// @return путь к каталогу хранения файла данных.
        virtual std::filesystem::path get_directory() const = 0;
    };
//-----------------------------------------------------------------------------
/// @brief Работа с энергонезависимой ОЗУ (Static Memory).
///
/// Имеет ограничения на количество циклов записи/чтения - 1 миллион.
class SRAM : public i_memory
    {
    public:
        SRAM( const std::filesystem::path& file_name, u_int size );

        ~SRAM() override;

        /// @brief Метод интерфейса @ref i_memory.
        int load_data() override;

        int safe_save() override;

        std::byte* get_data() override;

        void zero_fill() override;

        u_int get_size() const override;

        std::filesystem::path get_directory() const override;

        /// @brief Описание ошибки последнего сохранения.
        const std::string& get_last_error() const override;

    private:
        SRAM( const SRAM& ) = delete;
        SRAM( SRAM&& ) = delete;
        SRAM& operator=( const SRAM& ) = delete;
        SRAM& operator=( SRAM&& ) = delete;

        /// @brief Подготовка каталога хранения файла данных.
        ///
        /// Создает каталог, если он отсутствует, и проверяет права записи в него
        /// для текущего процесса. Вызывается из конструктора, чтобы файлы
        /// параметров можно было разместить в новом каталоге без ручных действий
        /// на контроллере, а проблема с правами была видна в журнале до первой
        /// попытки сохранения.
        void ensure_storage_dir();

        /// Пути хранятся в заданном виде: относительный путь разрешается
        /// относительно текущего каталога процесса при каждом обращении,
        /// а в сообщениях об ошибках используется абсолютный путь (#1689).
        std::filesystem::path file_path;
        std::filesystem::path tmp_path;

        /// Сообщение об ошибке создания временного файла выводится один раз,
        /// так как сохранение выполняется циклически.
        bool error_logged{ false };

        /// Описание последней ошибки safe_save(); пусто, если
        /// сохранение удалось.
        std::string last_error_msg;

        u_int total_size;

        /// Рабочий массив параметров.
        std::byte* params_data{};
    };
