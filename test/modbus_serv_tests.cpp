#include "modbus_serv_tests.h"
#include "lua_manager.h"
#include "PAC_info.h"

extern int isMsa;
void InitCipDevices();

namespace
    {
    /// Очищает реестр линий до и после теста и восстанавливает
    /// исходное значение `isMsa`.
    ///
    /// Метод `initline()` регистрирует линию в реестре и устанавливает
    /// `isMsa = 1`, а деструктор линии реестр не очищает. Объект класса
    /// нужно создавать до создания линии.
    class cip_line_registry_guard
        {
        public:
            cip_line_registry_guard()
                {
                reset();
                }

            ~cip_line_registry_guard()
                {
                reset();
                isMsa = prev_is_msa;
                }

        private:
            static void reset()
                {
                for ( auto*& line : cipline_tech_object::Mdls )
                    {
                    line = nullptr;
                    }
                cipline_tech_object::MdlsCNT = 0;
                }

            const int prev_is_msa{ isMsa };
        };
    }

TEST( ModbusServ, ModbusService )
    {
    cip_line_registry_guard lines_guard;
    auto L = lua_open();
    G_LUA_MANAGER->set_Lua( L );
    const auto BUFSIZE = 100;
    u_char buf[ BUFSIZE ] = { 0 };


    auto res = ModbusServ::ModbusService( BUFSIZE, buf, buf );
    // Ничего сервис не делает, так как первый байт - 0.
    EXPECT_EQ( res, 0 );

    isMsa = 0;
    buf[ 1 ] = 0x01;    // Read Coils.

    const auto bad_read_coils_str = R"(
function read_coils( n, start_idx, count )
    res[ #res + 1 ] = 0 --Добавляем новый элемент.
    return res
end)";
    ASSERT_EQ( 0, luaL_dostring( L, bad_read_coils_str ) );
    res = ModbusServ::ModbusService( BUFSIZE, buf, buf );
    EXPECT_EQ( res, 0 );

    const auto good_read_coils_str = R"(
function read_coils( n, start_idx, count )
    local res = {}
    for coil_n = start_idx, start_idx + count, 1 do
        --local cr_idx = ( n - 1 ) * 2 + 1
        local cr_idx = n

        res[ #res + 1 ] = 0 --Добавляем новый элемент.
        -- if coil_n == 0 then
        --     res[ #res ] = 1
        --elseif coil_n == 1 then
        --     res[ #res ] = 0
        --end
    end

    return res
end)";
    ASSERT_EQ( 0, luaL_dostring( L, good_read_coils_str ) );
    res = ModbusServ::ModbusService( BUFSIZE, buf, buf );
    EXPECT_EQ( res, 3 );

    isMsa = 0;
    buf[ 1 ] = 0x03; //Read Holding Registers.

    const auto bad_read_holding_registers_str = R"(
function read_holding_registers( n, start_idx, count )
    res[ #res + 1 ] = 0 --Добавляем новый элемент.
    return res
end)";
    ASSERT_EQ( 0, luaL_dostring( L, bad_read_holding_registers_str ) );
    res = ModbusServ::ModbusService( BUFSIZE, buf, buf );
    EXPECT_EQ( res, 0 );

    const auto good_read_holding_registers_str = R"(
function read_holding_registers( n, start_idx, count )
    local res = { }
    for coil_n = start_idx, start_idx + count, 1 do
        res[ #res + 1 ] = 0 --Добавляем новый элемент.
        res[ #res + 1 ] = 0
    end
    return res
end)";
    ASSERT_EQ( 0, luaL_dostring( L, good_read_holding_registers_str ) );
    res = ModbusServ::ModbusService( BUFSIZE, buf, buf );
    EXPECT_EQ( res, 3 );

    cipline_tech_object cip1( "CIP1", 1, 1, "CIP1", 1, 1, 200, 200, 200, 200 );
    InitCipDevices();
    cip1.initline();
    isMsa = 1;
    buf[ 0 ] = CoilGroups::C_MSA_RECIPES;   // Coil group.
    buf[ 1 ] = 0x03;                        // Read Holding Registers.
    buf[ 2 ] = 5;                           // Starting address,
    buf[ 3 ] = 24;                          // RC_PRG_START + 1 = 1303 + 1.
    buf[ 5 ] = 1;                           // Number of elements.
    res = ModbusServ::ModbusService( BUFSIZE, buf, buf );
    EXPECT_EQ( res, 5 );


    G_LUA_MANAGER->free_Lua();
    }

namespace
    {
    /// Читает до восьми дискретных состояний устройств (Read Coils,
    /// 0x01) и возвращает байт данных ответа.
    int msa_read_coils( u_char group, u_int start, u_char count )
        {
        u_char request[ 8 ]{};
        u_char answer[ 8 ]{};
        request[ 0 ] = group;
        request[ 1 ] = 0x01;
        request[ 2 ] = static_cast<u_char>( start >> 8 );
        request[ 3 ] = static_cast<u_char>( start & 0xFF );
        request[ 5 ] = count;

        const auto res =
            ModbusServ::ModbusService( sizeof( request ), request, answer );
        EXPECT_EQ( 4, res );
        return answer[ 3 ];
        }
    }

TEST( ModbusServ, ModbusService_msa_read_coils_device_state )
    {
    cip_line_registry_guard lines_guard;
    auto L = lua_open();
    G_LUA_MANAGER->set_Lua( L );

    cipline_tech_object cip1( "CIP1", 1, 1, "CIP1", 1, 1, 200, 200, 200, 200 );
    InitCipDevices();
    cip1.initline();
    isMsa = 1;

    // Клапаны линии 1: адреса 101 и 102 соответствуют LINE1V1 и LINE1V2.
    const u_int V_START{ 101 };
    auto v1 = V( "LINE1V1" );
    auto v2 = V( "LINE1V2" );

    v1->direct_set_state( valve::V_ON );
    v2->direct_set_state( valve::V_OFF );
    EXPECT_EQ( 0b01, msa_read_coils( C_V, V_START, 2 ) );

    v1->direct_set_state( valve::V_UPPER_SEAT );
    v2->direct_set_state( valve::V_LOWER_SEAT );
    EXPECT_EQ( 0b11, msa_read_coils( C_V, V_START, 2 ) );

    // Коды ошибок обратной связи не являются открытым положением клапана.
    v1->direct_set_state( valve::VX_OFF_FB_ERR );
    v2->direct_set_state( valve::VX_OFF_FB_ERR_MANUAL );
    EXPECT_EQ( 0b00, msa_read_coils( C_V, V_START, 2 ) );

    // Код ошибки IO-Link (-100) не является открытым положением клапана.
    v1->direct_set_state( -io_device::IOLINKSTATE::NOTCONNECTED );
    v2->direct_set_state( valve::V_ON );
    EXPECT_EQ( 0b10, msa_read_coils( C_V, V_START, 2 ) );

    // Клапан, остановленный вне конечных положений, не считается открытым.
    v1->direct_set_state( valve::V_STOP );
    EXPECT_EQ( 0b10, msa_read_coils( C_V, V_START, 2 ) );

    // Вне режима эмуляции расширенное состояние клапана в ручном режиме
    // отличается от положения клапана. Ответ содержит положение клапана.
    G_PAC_INFO()->emulation_off();
    v1->direct_set_state( valve::V_ON );
    v2->direct_set_state( valve::V_OFF );
    v1->set_cmd( "M", 0, 1 );
    v2->set_cmd( "M", 0, 1 );
    EXPECT_EQ( valve::VX_ON_FB_OK_MANUAL, v1->get_state() );
    EXPECT_EQ( valve::VX_OFF_FB_OK_MANUAL, v2->get_state() );
    EXPECT_EQ( 0b01, msa_read_coils( C_V, V_START, 2 ) );
    v1->set_cmd( "M", 0, 0 );
    v2->set_cmd( "M", 0, 0 );
    G_PAC_INFO()->emulation_on();

    // Насос подачи линии 1: адрес 103 соответствует LINE1M1.
    const u_int NP_ADDRESS{ 103 };
    auto np = M( "LINE1M1" );

    np->direct_set_state( 1 );
    EXPECT_EQ( 1, msa_read_coils( C_N, NP_ADDRESS, 1 ) );
    // Реверс насоса.
    np->direct_set_state( 2 );
    EXPECT_EQ( 1, msa_read_coils( C_N, NP_ADDRESS, 1 ) );
    // Ошибка насоса.
    np->direct_set_state( -1 );
    EXPECT_EQ( 0, msa_read_coils( C_N, NP_ADDRESS, 1 ) );
    np->direct_set_state( 0 );
    EXPECT_EQ( 0, msa_read_coils( C_N, NP_ADDRESS, 1 ) );

    // Без двигателя M1 устройством по адресу 1 служит клапан V101.
    const u_int NS_ADDRESS{ 1 };
    auto ns = V( "V101" );

    G_PAC_INFO()->emulation_off();
    ns->set_cmd( "M", 0, 1 );
    ns->direct_set_state( valve::V_OFF );
    EXPECT_EQ( valve::VX_OFF_FB_OK_MANUAL, ns->get_state() );
    EXPECT_EQ( 0, msa_read_coils( C_N, NS_ADDRESS, 1 ) );
    ns->direct_set_state( valve::V_ON );
    EXPECT_EQ( valve::VX_ON_FB_OK_MANUAL, ns->get_state() );
    EXPECT_EQ( 1, msa_read_coils( C_N, NS_ADDRESS, 1 ) );
    ns->set_cmd( "M", 0, 0 );
    G_PAC_INFO()->emulation_on();

    // Возвратный насос линии 1: адрес 100 + RETPUMP_STATE.
    const u_int RET_ADDRESS{ 100 + RETPUMP_STATE };
    cip1.dev_m_ret = np;
    cip1.state = 1;

    np->direct_set_state( -1 );
    EXPECT_EQ( 0, msa_read_coils( C_MSA_CONTROL, RET_ADDRESS, 1 ) );
    np->direct_set_state( 1 );
    EXPECT_EQ( 1, msa_read_coils( C_MSA_CONTROL, RET_ADDRESS, 1 ) );

    G_LUA_MANAGER->free_Lua();
    }
