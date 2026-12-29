/// @file lua_string.h
/// @brief Подготовка текста для передачи серверу в виде кода Lua.
#pragma once

#include <string>
#include <string_view>

/// @brief Экранирование текста для строкового литерала Lua.
///
/// Без экранирования одна кавычка в имени рецепта или операции делает
/// весь ответ контроллера некорректным, и сервер теряет все его теги.
///
/// @param text - исходный текст.
/// @param quote - кавычка, в которую заключен литерал.
///
/// @return - текст, который можно поместить между кавычками @p quote.
std::string escape_lua_string( std::string_view text, char quote );
