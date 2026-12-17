// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include <motor/scene/node/logic_group.h>
#include <motor/scene/component/name_component.hpp>
#include <motor/wire/node/node.h>
#include <motor/wire/kit/time_node.hpp>

#include <motor/format/global.h>

namespace motor::demo
{
struct loader
{
    struct camera_sequence_item
    {
        motor::math::time_ms_t start;
        motor::math::time_ms_t end;
        motor::gfx::generic_camera_mtr_t cam;
    };
    using camera_sequence_t = motor::vector< camera_sequence_item > ;

    struct gltf_data
    {
        motor::scene::logic_group_mtr_t root = nullptr;

        motor::wire::time_node_mtr_t gltf_time_node = nullptr; // from the importer
        motor::wire::inode_mtr_t merger = nullptr;             // from the importer

        motor::vector< motor::format::scene_item::animation_data > animations;
        camera_sequence_t cam_sequence;
    };

    static gltf_data from_gltf( motor::io::location_in_t loc, motor::string_in_t prefix,
        motor::format::module_registry_mtr_t mod_reg, motor::io::database_mtr_t db )
    {
        gltf_data ret;

        motor::scene::logic_group_t root;
        root.add_component( motor::shared( motor::scene::name_component_t( prefix ) ) );

        // add imported scene
        {
            motor::scene::node_mtr_t imported_node = nullptr;

            auto rs = motor::shared( motor::scene::logic_group_t() );

            // make importer ready
            {
                // import the gltf asset.
                {
                    motor::property::property_sheet_t ps;
                    ps.add_property< motor::string_t >( "base_name", prefix );

                    auto item = mod_reg->import_from( loc, db, motor::shared( std::move( ps ) ) );

                    auto * ret_item = item.get();

                    if( auto * scene_item =
                            dynamic_cast< motor::format::scene_item_ptr_t >( ret_item );
                        scene_item != nullptr )
                    {
                        imported_node = motor::move( scene_item->root );

                        ret.gltf_time_node = motor::move( scene_item->start_node );
                        ret.merger = motor::move( scene_item->merger_node );

                        // camera sequence
                        {
                            for( auto & i : scene_item->camera_sequence )
                            {
                                motor::demo::loader::camera_sequence_item csi;
                                csi.cam = motor::move( i.cam );
                                csi.start = i.start;
                                csi.end = i.end;
                                ret.cam_sequence.emplace_back( csi );
                            }
                        }

                        ret.animations = std::move( scene_item->animations );
                    }
                    else
                    {
                        motor::log::global_t::critical( "Failed to load gltf file." );
                        std::exit( 1 );
                    }

                    ret_item->release();
                    motor::release( motor::move( ret_item ) );
                }

                motor::release( motor::move( mod_reg ) );
            }
            rs->add_child( motor::move( imported_node ) );
            root.add_child( motor::move( rs ) );
        }

        ret.root = motor::shared( std::move( root ) );

        return ret ;
    }
};
} // namespace motor::demo