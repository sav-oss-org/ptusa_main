#pragma once

#include <string>

#include <open62541/plugin/log_stdout.h>
#include <open62541/server.h>
#include <open62541/server_config_default.h>
#include <open62541/types_generated.h>

#include "device/device.h"
#include "device/manager.h"
#include "tech_def.h"

class OPCUA_server
    {
    public:
        static OPCUA_server& get_instance();

        UA_StatusCode init( short int port = 4841 );

        /// @brief Set user name and password required from OPC UA clients.
        ///
        /// Empty user name allows anonymous connections. Credentials must be
        /// set before init(), otherwise they apply after the server restart.
        ///
        /// @param user - user name required from clients.
        /// @param user_password - password required from clients.
        void set_credentials( const std::string& user,
            const std::string& user_password );

        /// @brief User name required from OPC UA clients.
        const std::string& get_user() const;

        /// @brief Password required from OPC UA clients.
        const std::string& get_password() const;

        void create_dev_objects();

        void create_PAC_info();

        UA_StatusCode start();

        void evaluate();

        virtual void shutdown();

        virtual UA_StatusCode init_all_and_start()
            {
            if ( auto status = init(); status != UA_STATUSCODE_GOOD )
                return status;

            create_dev_objects();
            create_PAC_info();

            return start();
            }

        static UA_StatusCode read_state( UA_Server* server,
            const UA_NodeId* sessionId, void* sessionContext,
            const UA_NodeId* nodeId, void* nodeContext,
            UA_Boolean sourceTimeStamp, const UA_NumericRange* range,
            UA_DataValue* dataValue );

        static UA_StatusCode write_state( UA_Server* server,
            const UA_NodeId* sessionId, void* sessionContext,
            const UA_NodeId* nodeId, void* nodeContext,
            const UA_NumericRange* range,
            const UA_DataValue* value );

        static UA_StatusCode read_value( UA_Server* server,
            const UA_NodeId* sessionId, void* sessionContext,
            const UA_NodeId* nodeId, void* nodeContext,
            UA_Boolean sourceTimeStamp, const UA_NumericRange* range,
            UA_DataValue* dataValue );

        static UA_StatusCode write_value( UA_Server* server,
            const UA_NodeId* sessionId, void* sessionContext,
            const UA_NodeId* nodeId, void* nodeContext,
            const UA_NumericRange* range,
            const UA_DataValue* value );


        static UA_StatusCode read_PAC_info_value( UA_Server*, const UA_NodeId*, void*,
            const UA_NodeId*, void*, UA_Boolean, const UA_NumericRange*,
            UA_DataValue* dataValue );

        static UA_StatusCode method_set_state( UA_Server* server,
            const UA_NodeId* sessionId, void* sessionContext,
            const UA_NodeId* methodId, void* methodContext,
            const UA_NodeId* objectId, void* objectContext,
            size_t inputSize, const UA_Variant* input,
            size_t outputSize, UA_Variant* output );

        static UA_StatusCode method_set_value( UA_Server* server,
            const UA_NodeId* sessionId, void* sessionContext,
            const UA_NodeId* methodId, void* methodContext,
            const UA_NodeId* objectId, void* objectContext,
            size_t inputSize, const UA_Variant* input,
            size_t outputSize, UA_Variant* output );

        static UA_StatusCode method_on( UA_Server* server,
            const UA_NodeId* sessionId, void* sessionContext,
            const UA_NodeId* methodId, void* methodContext,
            const UA_NodeId* objectId, void* objectContext,
            size_t inputSize, const UA_Variant* input,
            size_t outputSize, UA_Variant* output );

        static UA_StatusCode method_off( UA_Server* server,
            const UA_NodeId* sessionId, void* sessionContext,
            const UA_NodeId* methodId, void* methodContext,
            const UA_NodeId* objectId, void* objectContext,
            size_t inputSize, const UA_Variant* input,
            size_t outputSize, UA_Variant* output );

        virtual ~OPCUA_server();

        //Explicitly delete the copy constructors.
        OPCUA_server( OPCUA_server const& ) = delete;
        OPCUA_server( OPCUA_server&& ) = delete;
        OPCUA_server& operator=( OPCUA_server const& ) = delete;
        OPCUA_server& operator=( OPCUA_server&& ) = delete;

        UA_Server* get_server() const;

#ifndef PTUSA_TEST
    private:
#endif
        OPCUA_server() = default;

        void add_device_methods( const UA_NodeId& deviceId, device* dev );

        UA_Server* server = nullptr;

        std::string user;     // User name required from clients.
        std::string password; // Password required from clients.

        bool is_dev_objects_created = false;
        bool is_PAC_info_created = false;
    };

#define G_OPCUA_SERVER OPCUA_server::get_instance()
