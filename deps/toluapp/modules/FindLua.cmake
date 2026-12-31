# Локальный модуль FindLua для сборки toluapp.
#
# Внутренний CMakeLists toluapp вызывает find_package(Lua REQUIRED).
# Стандартный модуль CMake ищет системную установку Lua и перезаписывает
# переменные LUA_LIBRARIES и LUA_INCLUDE_DIR, которые главный
# CMakeLists.txt задаёт для Lua из локальных исходников deps/lua (цель
# liblua). Этот модуль делает find_package(Lua) всегда возвращающим
# локальную Lua, поэтому toluapp собирается и линкуется против той же
# Lua, что и остальной проект, на любой платформе.
#
# Переменные LUA_LIBRARIES (имя цели liblua) и LUA_INCLUDE_DIR должен
# задать главный CMakeLists.txt до add_subdirectory(deps/toluapp).

if ( NOT LUA_LIBRARIES OR NOT LUA_INCLUDE_DIR )
    message( FATAL_ERROR
        "LUA_LIBRARIES и LUA_INCLUDE_DIR должны быть заданы главным "
        "CMakeLists.txt до добавления deps/toluapp." )
endif()

# find_package(Lua REQUIRED) считает поиск успешным по переменной Lua_FOUND
# (имя модуля - Lua). LUA_LIBRARIES и LUA_INCLUDE_DIR не трогаем: в них
# уже лежит локальная Lua.
set( Lua_FOUND TRUE )
set( LUA_LIBRARY ${LUA_LIBRARIES} )
