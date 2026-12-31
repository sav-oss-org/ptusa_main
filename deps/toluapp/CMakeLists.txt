if(CMAKE_VERSION VERSION_GREATER_EQUAL "4.0")
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()

# Внутренний toluapp вызывает find_package(Lua REQUIRED). Стандартный
# модуль FindLua ищет системную установку Lua и перезаписывает
# LUA_LIBRARIES/LUA_INCLUDE_DIR, которые главный CMakeLists.txt задаёт для
# локальной Lua из deps/lua. Модуль modules/FindLua.cmake возвращает ту
# же локальную Lua, поэтому toluapp линкуется против неё.
list( INSERT CMAKE_MODULE_PATH 0 "${CMAKE_CURRENT_LIST_DIR}/modules" )

set(BUILD_SHARED_LIBS OFF)
add_subdirectory(toluapp)
