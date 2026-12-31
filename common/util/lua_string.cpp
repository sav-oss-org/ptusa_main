#include "lua_string.h"

//-----------------------------------------------------------------------------
std::string escape_lua_string( std::string_view text, char quote )
    {
    std::string result;
    result.reserve( text.size() );

    for ( const char symbol : text )
        {
        switch ( symbol )
            {
            // Литерал Lua не может занимать несколько строк.
            case '\n':
                result += "\\n";
                break;

            case '\r':
                result += "\\r";
                break;

            case '\0':
                // Три цифры: иначе цифра после символа войдет в его код.
                result += "\\000";
                break;

            default:
                // Другой вид кавычек литерал не завершает и остается как есть.
                if ( symbol == quote || symbol == '\\' )
                    {
                    result += '\\';
                    }
                result += symbol;
                break;
            }
        }

    return result;
    }
//-----------------------------------------------------------------------------
bool needs_lua_escaping( std::string_view text, char quote )
    {
    for ( const char symbol : text )
        {
        if ( symbol == quote || symbol == '\\' || symbol == '\n' ||
             symbol == '\r' || symbol == '\0' )
            {
            return true;
            }
        }

    return false;
    }
//-----------------------------------------------------------------------------
