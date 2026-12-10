#include "PAC_dev_tests.h"

TEST( device_manager_invariant, finds_all_nodes_when_names_sorted_by_strcmp )
    {
    G_DEVICE_MANAGER()->clear_io_devices();

    // EPLANNER выдаёт имена узлов упорядоченными по strcmp: A1, A10,
    // A2, а не естественной сортировкой A1, A2, A10.
    G_DEVICE_MANAGER()->add_io_device( device::DT_NODE, device::DST_NODE,
        "A1", "", "" );
    G_DEVICE_MANAGER()->add_io_device( device::DT_NODE, device::DST_NODE,
        "A10", "", "" );
    G_DEVICE_MANAGER()->add_io_device( device::DT_NODE, device::DST_NODE,
        "A2", "", "" );

    EXPECT_EQ( 0, G_DEVICE_MANAGER()->check_devices_invariant() );

    // Двоичный поиск находит каждый узел независимо от порядка поиска.
    EXPECT_NE( nullptr, G_DEVICE_MANAGER()->get_node( "A1" ) );
    EXPECT_NE( nullptr, G_DEVICE_MANAGER()->get_node( "A10" ) );
    EXPECT_NE( nullptr, G_DEVICE_MANAGER()->get_node( "A2" ) );

    G_DEVICE_MANAGER()->clear_io_devices();
    }

TEST( device_manager_invariant, rejects_nodes_with_natural_name_order )
    {
    G_DEVICE_MANAGER()->clear_io_devices();

    // Естественный порядок A1, A2, A10 ломает двоичный поиск по strcmp:
    // 'A2' предшествует 'A10', хотя по strcmp 'A10' меньше 'A2'.
    G_DEVICE_MANAGER()->add_io_device( device::DT_NODE, device::DST_NODE,
        "A1", "", "" );
    G_DEVICE_MANAGER()->add_io_device( device::DT_NODE, device::DST_NODE,
        "A2", "", "" );
    G_DEVICE_MANAGER()->add_io_device( device::DT_NODE, device::DST_NODE,
        "A10", "", "" );

    EXPECT_EQ( 1, G_DEVICE_MANAGER()->check_devices_invariant() );

    G_DEVICE_MANAGER()->clear_io_devices();
    }

TEST( device_manager_invariant, detects_foreign_device_in_type_range )
    {
    G_DEVICE_MANAGER()->clear_io_devices();

    // add_io_device лишь дополняет project_devices и сдвигает end_pos
    // своего типа, поэтому при чередовании типов диапазон DT_DI [0..2]
    // оказывается прерван: под индексом 1 стоит узел, а не DI.
    G_DEVICE_MANAGER()->add_io_device( device::DT_DI, device::DST_DI,
        "F1", "", "" );
    G_DEVICE_MANAGER()->add_io_device( device::DT_NODE, device::DST_NODE,
        "A1", "", "" );
    G_DEVICE_MANAGER()->add_io_device( device::DT_DI, device::DST_DI,
        "F2", "", "" );

    EXPECT_EQ( 1, G_DEVICE_MANAGER()->check_devices_invariant() );

    G_DEVICE_MANAGER()->clear_io_devices();
    }
