// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT


#include "sprite_editor.h"
#include "imgui_custom.h"

#include <motor/gfx/camera/generic_camera.h>
#include <motor/gfx/sprite/sprite_render_2d.h>
#include <motor/graphics/object/framebuffer_object.h>

#include <motor/format/future_items.hpp>
#include <motor/format/global.h>
#include <motor/format/motor/motor_structs.h>
#include <motor/format/motor/motor_module.h>

#include <motor/math/vector/vector2.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>

using namespace motor::tool ;

struct sprite_editor::sprite_render_pimpl
{
    bool_t initialized = false ;
    bool_t renderer_configured = false ;
    motor::graphics::framebuffer_object_t fb ;
    motor::gfx::sprite_render_2d_t sr ;
    motor::gfx::generic_camera_t cam ;
    motor::graphics::image_object_t sheets ;

    motor::graphics::image_t::dims_t dims ;
    std::chrono::steady_clock::time_point last_tick = std::chrono::steady_clock::now() ;
    double preview_ms = 0.0 ;

    motor::graphics::state_object_t so ;
};

namespace
{
    template< typename Frames, typename Selection >
    size_t preview_frame( Frames const & frames, Selection const & selected,
        bool const use_selection, size_t const elapsed_ms ) noexcept
    {
        auto const count = use_selection ? selected.size() : frames.size() ;
        auto index = [&]( size_t i ) { return use_selection ? selected[i] : i ; } ;
        size_t duration = 0 ;
        size_t first = size_t(-1) ;
        for( size_t i = 0; i < count; ++i )
        {
            auto const idx = index( i ) ;
            if( idx >= frames.size() ) continue ;
            if( first == size_t(-1) ) first = idx ;
            duration += frames[idx].duration ;
        }
        if( duration == 0 ) return first ;
        size_t t = elapsed_ms % duration ;
        for( size_t i = 0; i < count; ++i )
        {
            auto const idx = index( i ) ;
            if( idx >= frames.size() ) continue ;
            if( t < frames[idx].duration ) return idx ;
            t -= frames[idx].duration ;
        }
        return first ;
    }
}

//********************************************************************************************
sprite_editor::sprite_editor( void_t ) noexcept 
{
    _mod_reg = motor::format::global::register_default_modules(
        motor::shared( motor::format::module_registry_t(), "mod registry" ) ) ;

    _srp = motor::memory::global_t::alloc< sprite_editor::sprite_render_pimpl >() ;
    _srp->sr = std::move( motor::gfx::sprite_render_2d_t()
        .init( "sprite_editor.sprite_render_2d", "sprite_editor.sheets" ) ) ;
}

//********************************************************************************************
sprite_editor::sprite_editor( motor::io::database_mtr_safe_t db ) noexcept 
{
    _db = db ;
    _mod_reg = motor::format::global::register_default_modules(
        motor::shared( motor::format::module_registry_t(), "mod registry" ) ) ;

    _srp = motor::memory::global_t::alloc< sprite_editor::sprite_render_pimpl >() ;
    _srp->sr = std::move( motor::gfx::sprite_render_2d_t()
        .init( "sprite_editor.sprite_render_2d", "sprite_editor.sheets" ) ) ;
}

//********************************************************************************************
sprite_editor::sprite_editor( this_rref_t rhv ) noexcept 
{
    ss_loc = std::move( rhv.ss_loc ) ;
    _db = motor::move( rhv._db ) ;
    _sprite_sheets = std::move( rhv._sprite_sheets ) ;
    _loads = std::move( rhv._loads ) ;
    _mod_reg = motor::move( rhv._mod_reg ) ;
    _srp = motor::move( rhv._srp ) ;
}

//********************************************************************************************
sprite_editor::this_ref_t sprite_editor::operator = ( this_rref_t rhv ) noexcept
{
    if( this == &rhv ) return *this ;
    for( auto & ss : _sprite_sheets ) motor::memory::release_ptr( ss.img ) ;
    motor::memory::release_ptr( _db ) ;
    _cur_item = 0 ;
    _cur_sel_box = _cur_sel_ani = _cur_sel_frame = _cur_hovered_frame = _cur_hovered_frame_rel = size_t(-1) ;
    _pivot_ani_frame_sel.clear() ;
    ss_loc = std::move( rhv.ss_loc ) ;
    _db = motor::move( rhv._db ) ;
    _sprite_sheets = std::move( rhv._sprite_sheets ) ;
    _loads = std::move( rhv._loads ) ;
    
    motor::memory::release_ptr( _mod_reg ) ;
    _mod_reg = motor::move( rhv._mod_reg ) ;

    motor::memory::global_t::dealloc( _srp ) ;
    _srp = motor::move( rhv._srp ) ;

    return *this ;
}

//********************************************************************************************
sprite_editor::~sprite_editor( void_t ) noexcept 
{
    for ( auto & ss : _sprite_sheets )
    {
        motor::memory::release_ptr( ss.img ) ;
    }

    motor::memory::global_t::dealloc( _srp ) ;
    motor::memory::release_ptr( _mod_reg ) ;
    motor::memory::release_ptr( motor::move( _db ) ) ;
}

//********************************************************************************************
void_t sprite_editor::add_sprite_sheet( motor::string_cref_t name, motor::io::location_cref_t loc ) noexcept 
{
    this_t::load_item_t ss ;
    ss.disp_name = name ;
    ss.name = "motor.tool.sprite_editor." + name ;
    ss.loc = loc ;

    ss.fitem = _mod_reg->import_from( loc, _db ) ;

    std::lock_guard< std::mutex > lk( _mtx_loads ) ;
    _loads.emplace_back( std::move( ss ) ) ;
}

//********************************************************************************************
void_t sprite_editor::store( motor::io::database_mtr_safe_t db ) noexcept 
{
    motor::format::motor_document doc ;
        
    for( auto const & tss : _sprite_sheets )
    {
        motor::format::motor_document_t::sprite_sheet_t ss ;
        ss.name = tss.name ;
        if( !tss.hits.empty() || !tss.damages.empty() )
            motor::log::global::warning( "[Sprite Editor] : sheet-wide Hit/Damage edits are not saved: " + tss.name ) ;

        {
                motor::format::motor_document_t::sprite_sheet_t::image_t img ;
                img.src = tss.img_loc.as_string() ;
                ss.image = img ;
        }

        ss.sprites.reserve( tss.sprites.size() ) ;
        for( auto const & ts : tss.sprites )
        {
            motor::format::motor_document_t::sprite_sheet_t::sprite_t sp ;
            sp.name = ts.name ;
            sp.collision = ts.collision ;
            sp.hits = ts.stored_hits ;
            sp.animation.rect = tss.bounds[ ts.bound_idx ] ;
            sp.animation.pivot = tss.anim_pivots[ ts.pivot_idx ] ;

            ss.sprites.emplace_back( sp ) ;
        }
        
        for( auto const & ta : tss.animations )
        {
            motor::format::motor_document_t::sprite_sheet_t::animation_t ani ;
            ani.name = ta.name ;
            ani.object = ta.object ;

            for( auto const & tf : ta.frames )
            {
                motor::format::motor_document_t::sprite_sheet_t::animation_t::frame_t fr ;
                fr.sprite = tss.sprites[ tf.sidx ].name ;
                fr.duration = tf.duration ;
                ani.frames.emplace_back( std::move( fr ) ) ;
            }

            ss.animations.emplace_back( std::move( ani ) ) ;
        }

        doc.sprite_sheets.emplace_back( ss ) ;
    }
        
    auto item = _mod_reg->export_to( ss_loc, db, 
        motor::shared( motor::format::motor_item_t( std::move( doc ) ) ) ) ;

    motor::memory::release_ptr( item.get() ) ;
}

//********************************************************************************************
void_t sprite_editor::on_update( void_t ) noexcept
{
    // checking future items
    decltype( _loads ) loads ;

    {
        std::lock_guard< std::mutex > lk( _mtx_loads ) ;
        loads = std::move( _loads ) ;
    }

    for ( auto & item : loads )
    {
        auto const res = item.fitem.wait_for( std::chrono::milliseconds( 0 ) ) ;
        if ( res != std::future_status::ready )
        {
            std::lock_guard< std::mutex > lk( _mtx_loads ) ;
            _loads.emplace_back( std::move( item ) ) ;
            continue ;
        }

        motor::format::item_mtr_t ir = item.fitem.get() ;
        
        // imported image
        if ( auto ii = dynamic_cast<motor::format::image_item_mtr_t>( ir ); ii != nullptr )
        {
            motor::graphics::image_t img = std::move( *ii->img ) ;

            auto iter = std::find_if( _sprite_sheets.begin(), _sprite_sheets.end(), [&] ( this_t::sprite_sheet_cref_t sh )
            {
                return sh.name == item.name ;
            } ) ;

            if ( iter != _sprite_sheets.end() )
            {
                iter->dims = motor::math::vec2ui_t( img.get_dims() ) ;

                motor::memory::release_ptr( iter->img ) ;
                iter->img = motor::shared( std::move( motor::graphics::image_object_t( iter->name, std::move( img ) )
                    .set_wrap( motor::graphics::texture_wrap_mode::wrap_s, motor::graphics::texture_wrap_type::clamp_border )
                    .set_wrap( motor::graphics::texture_wrap_mode::wrap_t, motor::graphics::texture_wrap_type::clamp_border )
                    .set_filter( motor::graphics::texture_filter_mode::min_filter, motor::graphics::texture_filter_type::nearest )
                    .set_filter( motor::graphics::texture_filter_mode::mag_filter, motor::graphics::texture_filter_type::nearest ) ) ) ;

                iter->img_configured = false ;
                iter->zoom = -0.5f ;
            }
            else 
            {
                motor::log::global::error("[Sprite Editor] : no sprite sheet for image : " + item.name ) ;
            }

            motor::memory::release_ptr( ii->img ) ;
        }

        // imported motor file
        else if ( auto ni = dynamic_cast<motor::format::motor_item_mtr_t>( ir ); ni != nullptr )
        {
            ss_loc = item.loc ;

            motor::format::motor_document_t doc = ni->doc ;

            for ( auto const & ss : doc.sprite_sheets )
            {
                this_t::sprite_sheet_t tss ;
                tss.name = ss.name ;
                tss.dname = ss.name ;
                tss.dims = motor::math::vec2ui_t( 1 ) ;

                // load image
                {
                    this_t::load_item_t li ;
                    li.disp_name = ss.name ;
                    li.name = ss.name ;
                    li.loc = ss.image.src ; //motor::io::location_t::from_path( motor::io::path_t( ss.image.src ) ) ; 

                    li.fitem = _mod_reg->import_from( li.loc, _db ) ;

                    {
                        std::lock_guard< std::mutex > lk( _mtx_loads ) ;
                        _loads.emplace_back( std::move( li ) ) ;
                    }

                    tss.img_loc = ss.image.src ;
                    tss.img = nullptr ;
                    tss.img_configured = false ;
                }

                for ( auto const & s : ss.sprites )
                {
                    this_t::sprite_sheet_t::sprite_t ts ;
                    ts.name = s.name ;
                    ts.collision = s.collision ;
                    ts.stored_hits = s.hits ;
                    ts.bound_idx = tss.bounds.size() ;
                    ts.pivot_idx = tss.anim_pivots.size() ;

                    tss.sprites.emplace_back( std::move( ts ) ) ;
                    tss.bounds.emplace_back( s.animation.rect ) ;
                    tss.anim_pivots.emplace_back( s.animation.pivot ) ;
                }

                for ( auto const & a : ss.animations )
                {
                    this_t::sprite_sheet::animation_t ta ;
                    ta.name = a.name ;
                    ta.object = a.object ;
                    for ( auto const & f : a.frames )
                    {
                        this_t::sprite_sheet_t::animation_frame_t taf ;
                        taf.duration = f.duration ;
                        auto const iter = std::find_if( tss.sprites.begin(), tss.sprites.end(), [&] ( this_t::sprite_sheet_t::sprite_cref_t s )
                        {
                            return s.name == f.sprite ;
                        } ) ;
                        taf.sidx = std::distance( tss.sprites.begin(), iter ) ;

                        if ( taf.sidx < tss.sprites.size() ) ta.frames.emplace_back( std::move( taf ) ) ;
                    }
                    tss.animations.emplace_back( std::move( ta ) ) ;
                }

                if ( ss.animations.size() == 0 )
                {
                    this_t::sprite_sheet::animation_t ta ;
                    ta.name = "empty" ;
                    tss.animations.emplace_back( std::move( ta ) ) ;
                }

                _sprite_sheets.emplace_back( std::move( tss ) ) ;
            }
        }

        motor::memory::release_ptr( ir ) ;
    }
}

//********************************************************************************************
void_t sprite_editor::on_tool( motor::graphics::gen4::frontend_ptr_t fe, motor::tool::imgui_frontend_ptr_t imgui ) noexcept
{
    auto const now = std::chrono::steady_clock::now() ;
    double const dt_ms = std::chrono::duration< double, std::milli >( now - _srp->last_tick ).count() ;
    _srp->last_tick = now ;
    if( !_srp->initialized )
    {
        _srp->cam = motor::gfx::generic_camera_t() ;
        _srp->cam.set_dims( 200.0f, 200.0f, 1.0f, 100.0f ) ;
        _srp->cam.orthographic() ;
        _srp->cam.look_at( motor::math::vec3f_t( 0.0f, 0.0f, 50.0f ),
                        motor::math::vec3f_t( 0.0f, 1.0f, 0.0f ), motor::math::vec3f_t( 0.0f, 0.0f, 0.0f )) ;
        
        // init framebuffer
        {
            motor::graphics::framebuffer_object_t fb( "sprite_editor.framebuffer" ) ;
            fb.set_target( motor::graphics::color_target_type::rgba_uint_8 ).resize( 512, 512 ) ;
            
            _srp->fb = motor::graphics::framebuffer_object_t( std::move( fb ) ) ;
            fe->configure<motor::graphics::framebuffer_object>( &_srp->fb) ;
        }

        // make image with all sprite sheet layers
        {
            motor::graphics::image_object_t image = motor::graphics::image_object_t( 
                "sprite_editor.sheets", motor::graphics::image_t{} )
                .set_type( motor::graphics::texture_type::texture_2d_array )
                .set_wrap( motor::graphics::texture_wrap_mode::wrap_s, motor::graphics::texture_wrap_type::repeat )
                .set_wrap( motor::graphics::texture_wrap_mode::wrap_t, motor::graphics::texture_wrap_type::repeat )
                .set_filter( motor::graphics::texture_filter_mode::min_filter, motor::graphics::texture_filter_type::nearest )
                .set_filter( motor::graphics::texture_filter_mode::mag_filter, motor::graphics::texture_filter_type::nearest );

            _srp->sheets = std::move( image ) ;
        }

        // state object
        {
            motor::graphics::state_object_t so = motor::graphics::state_object_t(
                "sprite_editor.root_render_state" ) ;

            {
                motor::graphics::render_state_sets_t rss ;

                rss.depth_s.do_change = true ;
                rss.depth_s.ss.do_activate = false ;
                rss.depth_s.ss.do_depth_write = false ;

                //rss.polygon_s.do_change = true ;
                rss.polygon_s.ss.do_activate = true ;
                rss.polygon_s.ss.ff = motor::graphics::front_face::counter_clock_wise ;
                rss.polygon_s.ss.cm = motor::graphics::cull_mode::back ;
                rss.polygon_s.ss.fm = motor::graphics::fill_mode::fill ;
                   
                rss.clear_s.do_change = true ;
                rss.clear_s.ss.do_activate = true ;
                rss.clear_s.ss.do_depth_clear = true ;
                rss.clear_s.ss.do_color_clear = true ;

                rss.view_s.do_change = true ;
                rss.view_s.ss.do_activate = true ;
                rss.view_s.ss.vp = motor::math::vec4ui_t( 0,0, 512,512) ;
                so.add_render_state_set( rss ) ;
            }
            _srp->so = std::move( so ) ;
            fe->configure<motor::graphics::state_object>( &( _srp->so) ) ;
        }

        _srp->initialized = true ;
    }

    bool_t rebuild_layers = false ;
    for( auto & ss : _sprite_sheets )
    {
        if( ss.img == nullptr || ss.img_configured ) continue ;
        fe->configure<motor::graphics::image_object>( ss.img ) ;
        ss.img_configured = true ;
        rebuild_layers = true ;
    }
    if( rebuild_layers )
    {
        auto & image = _srp->sheets.image() ;
        image.clear_data() ;
        for( auto & ss : _sprite_sheets )
        {
            if( ss.img == nullptr ) continue ;
            auto const layer = image.get_dims().z() ;
            image.append( ss.img->image() ) ;
            ss.layer = image.get_dims().z() > layer ? layer : size_t(-1) ;
        }
        _srp->dims = image.get_dims() ;
        if( _srp->dims.z() != 0 )
        {
            fe->configure<motor::graphics::image_object>( &_srp->sheets ) ;
            // The render object resolves its texture binding during configuration.
            if( !_srp->renderer_configured )
            {
                _srp->sr.configure( fe ) ;
                _srp->renderer_configured = true ;
            }
        }
    }

    ImGui::Begin( "Sprite Editor" ) ;

    if( _sprite_sheets.size() == 0 )
    {
        ImGui::Text( "No Sprite Sheets" ) ;
        ImGui::End() ;
        return ;
    }

    {
        ImGui::BeginGroup() ;
        
        {
            if( ImGui::Button( "Export" ) )
            {
                this_t::store( motor::unique( _db ) ) ;
            }

            if( _cur_mode == this_t::mode::pivot )
            {
                ImGui::SameLine() ;
                if( ImGui::Button( "Reset Pivots" ) )
                {
                    for( auto const & s : _sprite_sheets[_cur_item].sprites )
                    {
                        auto const & b = _sprite_sheets[_cur_item].bounds[s.bound_idx] ;
                        _sprite_sheets[_cur_item].anim_pivots[s.pivot_idx] = (b.zw() + b.xy())/2 ;
                    }
                }
            }
            if( ImGui::Checkbox( "Play Animation", &_play_animation ) )
            {
            }
        }

        // sprite sheets list box
        {
            ImGui::SetNextItemWidth( ImGui::GetWindowWidth() * 0.3f ) ;
            ImGui::LabelText( "", "Sprite Sheets" ) ;

            motor::vector< const char * > names( _sprite_sheets.size() ) ;
            for( size_t i=0; i<_sprite_sheets.size(); ++i ) names[i] = _sprite_sheets[i].dname.c_str() ;
        
            ImGui::SetNextItemWidth( ImGui::GetWindowWidth() * 0.3f ) ;
            if( ImGui::ListBox( "##sprite_sheets", &_cur_item, names.data(), names.size() ) )
            {
                _cur_sel_ani = 0 ;
                _cur_sel_box = _cur_sel_frame = _cur_hovered_frame = _cur_hovered_frame_rel = size_t(-1) ;
                _pivot_ani_frame_sel.clear() ;
                _srp->preview_ms = 0.0 ;
            }
            if( _sprite_sheets[_cur_item].img == nullptr || _sprite_sheets[_cur_item].layer == size_t(-1) )
            {
                ImGui::TextUnformatted( "Not ready yet" ) ;
                ImGui::EndGroup() ;
                ImGui::End() ;
                return ;
            }

            {
                auto const & cur_sheet = _sprite_sheets[ _cur_item ] ;
                if( cur_sheet.animations.size() == 0 ) _cur_sel_ani = size_t( -1 ) ;
                _cur_sel_ani = std::min( _cur_sel_ani, cur_sheet.animations.size() - 1 ) ;
            }
        }

        _cur_hovered = size_t(-1) ;

        if( _cur_mode == this_t::mode::bounds )
        {
            ImGui::SetNextItemWidth( ImGui::GetWindowWidth() * 0.3f ) ;
            ImGui::LabelText( "", "Boxes" ) ;

            // bounding boxes in the list
            {
                size_t i = 0 ;
                motor::vector< motor::string_t > names( _sprite_sheets[_cur_item].sprites.size() ) ;
                for( auto const & s : _sprite_sheets[_cur_item].sprites )
                {
                    auto const & b = _sprite_sheets[_cur_item].bounds[s.bound_idx] ;
                    names[i] = motor::to_string(i) + "( " + motor::to_string(b.x()) + ", " + motor::to_string(b.y()) + ", "
                        + motor::to_string(b.z()) + ", " + motor::to_string(b.w()) + " )";
                    names[i] = s.name ;
                    ++i ;
                }

                int sel = _cur_sel_box ;
                static size_t double_clicked = size_t(-1) ;
                ImGui::SetNextItemWidth( ImGui::GetWindowWidth() * 0.3f ) ;
                int hovered = -1 ;
                size_t item_edited = size_t(-1);

                {
                    if( motor::tool::imgui_custom::ListBox( "##bounds", &sel, &hovered, double_clicked, names, item_edited ) )
                    {
                    }
                    _cur_sel_box = sel ;
                }

                if( item_edited != size_t(-1) )
                {
                    auto & sprites = _sprite_sheets[_cur_item].sprites ;
                    auto const iter = std::find_if( sprites.begin(), sprites.end(), [&]( motor::tool::sprite_editor_t::sprite_sheet_t::sprite_cref_t s )
                    {
                        return s.name == names[item_edited] ;
                    } ) ;

                    // only empty or unique names
                    if( !names[item_edited].empty() && iter == sprites.end() )
                    {
                        _sprite_sheets[_cur_item].sprites[item_edited].name = names[item_edited] ;
                    }
                    sel = 0 ;
                    double_clicked = size_t(-1) ;
                }
                if( hovered != -1 )
                {
                    //motor::log::global_t::status( motor::to_string(hovered) ) ;
                    _cur_hovered = size_t(hovered) ;
                }
            }
        }
        else if( _cur_mode == this_t::mode::pivot )
        {
            auto & cur_sheet = _sprite_sheets[_cur_item] ;

            // animations in the list
            {
                size_t i = 0 ;
                motor::vector< motor::string_t > names( _sprite_sheets[_cur_item].animations.size() ) ;
                for( auto const & a : cur_sheet.animations )
                {
                    names[i] = a.name + "##" + motor::to_string(i) ;
                    ++i ;
                }

                int sel = int_t(_cur_sel_ani) ;
                static size_t double_clicked = size_t(-1) ;
                int hovered = -1 ;
                size_t item_edited = size_t(-1);

                {
                    ImGui::Text("Animations") ;
                    ImGui::SetNextItemWidth( ImGui::GetWindowWidth() * 0.3f ) ;

                    if( motor::tool::imgui_custom::ListBox( "##animations", &sel, &hovered, double_clicked, names, item_edited ) )
                    {
                    }
                    if( _cur_sel_ani != size_t(sel) )
                    {
                        _cur_sel_frame = _cur_hovered_frame = _cur_hovered_frame_rel = size_t(-1) ;
                        _pivot_ani_frame_sel.clear() ;
                        _srp->preview_ms = 0.0 ;
                    }
                    _cur_sel_ani = size_t( sel ) ;
                }
            }

            // bounding boxes in the list for selected animation
            {
                _cur_sel_ani = std::min( _cur_sel_ani, cur_sheet.animations.size()-1 ) ;
                auto & animations = cur_sheet.animations ;
                auto & cur_ani = animations[_cur_sel_ani] ;

                size_t i = 0 ;
                motor::vector< std::pair< motor::string_t, bool_t > > names( cur_ani.frames.size() ) ;
                motor::vector< size_t > ids( cur_ani.frames.size() ) ;
                for( auto const & f : cur_ani.frames )
                {
                    if( f.sidx == size_t(-1) ) continue ;

                    auto const & s = cur_sheet.sprites[ f.sidx ] ;
                    names[i].first = s.name + "##frame_" + motor::to_string(i) ;
                    names[i].second = false ;
                    ids[i] = f.sidx ;
                    ++i ;
                }

                for( auto & s : _pivot_ani_frame_sel )
                {
                    if( s < names.size() ) names[s].second = true ;
                }

                int sel = int_t( std::min( _cur_sel_frame, cur_ani.frames.size()-1) ) ; 
                static size_t double_clicked = size_t(-1) ;
                
                int hovered = int( _cur_hovered_frame_rel < cur_ani.frames.size() ? _cur_hovered_frame_rel :size_t(-1) ) ;
                size_t item_edited = size_t(-1);

                {
                    ImGui::Text("Frames") ;
                    
                    ImGui::SetNextItemWidth( ImGui::GetWindowWidth() * 0.3f ) ;

                    if( motor::tool::imgui_custom::ListBox( "##frames", &sel, &hovered, double_clicked, names, item_edited ) )
                    {}

                    {
                        _pivot_ani_frame_sel.clear() ;
                        for( size_t i=0; i<names.size(); ++i ) 
                        {
                            if( names[i].second ) _pivot_ani_frame_sel.emplace_back( i ) ;
                        }
                    }

                    // needs to be reset if mouse is not over the list
                    {
                        bool_t const list_hovered = ImGui::IsItemHovered() ;
                        if( !list_hovered ) 
                        {
                            hovered = -1 ;
                        }
                    }

                    _cur_sel_frame = std::min( size_t(sel), cur_ani.frames.size()-1) ;
                    _cur_hovered_frame_rel = hovered ;
                    _cur_hovered_frame = hovered != size_t(-1) ? ids[hovered] : size_t(-1) ;
                }
            }
        }
        else if( _cur_mode == this_t::mode::hit )
        {
        }
        else if( _cur_mode == this_t::mode::damage )
        {
        }
        else if( _cur_mode == this_t::mode::animation )
        {
            auto & cur_sheet = _sprite_sheets[_cur_item] ;

            // animations in the list
            {
                size_t i = 0 ;
                motor::vector< motor::string_t > names( _sprite_sheets[_cur_item].animations.size() ) ;
                for( auto const & a : cur_sheet.animations )
                {
                    names[i] = a.name + "##" + motor::to_string(i) ;
                    ++i ;
                }

                int sel = int_t(_cur_sel_ani) ;
                static size_t double_clicked = size_t(-1) ;
                int hovered = -1 ;
                size_t item_edited = size_t(-1);

                {
                    ImGui::Text("Animations") ;
                    ImGui::SameLine() ;
                    if( ImGui::Button("+##addanimation") )
                    {
                        auto & animations = cur_sheet.animations ;
                        motor::tool::sprite_editor_t::sprite_sheet_t::animation_t a ;

                        size_t number = 0 ;
                        auto iter = animations.begin() ;
                        while( iter != animations.end() )
                        {
                            a.name = "new animation " + motor::to_string( number++ ) ;

                            iter = std::find_if( animations.begin(), animations.end(), [&]( motor::tool::sprite_editor_t::sprite_sheet_t::animation_cref_t a_ )
                            {
                                return a_.name == a.name ;
                            } ) ;
                        }
                        animations.emplace_back( std::move( a ) ) ;
                    }
                    ImGui::SameLine() ;
                    if( ImGui::Button("-##removeanimation") )
                    {
                        // remove animation
                    }
                    ImGui::SetNextItemWidth( ImGui::GetWindowWidth() * 0.3f ) ;

                    if( motor::tool::imgui_custom::ListBox( "##animations", &sel, &hovered, double_clicked, names, item_edited ) )
                    {
                    }
                    if( _cur_sel_ani != size_t(sel) )
                    {
                        _cur_sel_frame = _cur_hovered_frame = _cur_hovered_frame_rel = size_t(-1) ;
                        _pivot_ani_frame_sel.clear() ;
                        _srp->preview_ms = 0.0 ;
                    }
                    _cur_sel_ani = size_t( sel ) ;
                }

                if( item_edited != size_t(-1) )
                {
                    auto & animations = cur_sheet.animations ;
                    auto const iter = std::find_if( animations.begin(), animations.end(), [&]( motor::tool::sprite_editor_t::sprite_sheet_t::animation_cref_t a )
                    {
                        return a.name == names[item_edited] ;
                    } ) ;

                    // only empty or unique names
                    if( !names[item_edited].empty() && iter == animations.end() )
                    {
                        animations[item_edited].name = names[item_edited] ;
                    }
                    double_clicked = size_t(-1) ;
                }
                if( hovered != -1 )
                {
                    // need hover for animations
                    //_cur_hovered = size_t(hovered) ;
                }
            }

            // bounding boxes in the list for selected animation
            {
                _cur_sel_ani = std::min( _cur_sel_ani, cur_sheet.animations.size()-1 ) ;
                auto & animations = cur_sheet.animations ;
                auto & cur_ani = animations[_cur_sel_ani] ;

                size_t i = 0 ;
                motor::vector< std::pair< motor::string_t, int_t > > names_values( cur_ani.frames.size() ) ;
                motor::vector< size_t > ids( cur_ani.frames.size() ) ;
                for( auto const & f : cur_ani.frames )
                {
                    if( f.sidx == size_t(-1) ) continue ;

                    auto const & s = cur_sheet.sprites[ f.sidx ] ;
                    names_values[i].first = s.name + "##frame_" + motor::to_string(i) ;
                    names_values[i].second = f.duration ;
                    ids[i] = f.sidx ;
                    ++i ;
                }

                int sel = int_t( std::min( _cur_sel_frame, cur_ani.frames.size()-1) ) ; 
                static size_t double_clicked = size_t(-1) ;
                
                int hovered = int( _cur_hovered_frame_rel < cur_ani.frames.size() ? _cur_hovered_frame_rel :size_t(-1) ) ;
                size_t item_edited = size_t(-1);

                {
                    ImGui::Text("Frames") ;
                    ImGui::SameLine() ;
                    if( ImGui::Button("+##addframe") )
                    {
                        if( cur_sheet.sprites.size() > 0 )
                        {
                            // add frame
                            motor::tool::sprite_editor_t::sprite_sheet_t::animation_frame_t f ;
                            f.duration = 50 ;
                            f.sidx = size_t(0) ;
                            cur_ani.frames.emplace_back( f ) ;
                        }
                    }
                    ImGui::SameLine() ;
                    if( ImGui::Button("-##removeframe") )
                    {
                        if( _cur_sel_frame < cur_ani.frames.size() )
                        {
                            auto const iter = cur_ani.frames.begin() + _cur_sel_frame ;
                            cur_ani.frames.erase( iter ) ;
                            names_values.erase( names_values.begin() + _cur_sel_frame ) ;
                            ids.erase( ids.begin() + _cur_sel_frame ) ;
                            _pivot_ani_frame_sel.clear() ;
                            sel = cur_ani.frames.empty() ? -1 : int( std::min( _cur_sel_frame, cur_ani.frames.size()-1 ) ) ;
                            hovered = -1 ;
                        }
                    }
                    ImGui::SetNextItemWidth( ImGui::GetWindowWidth() * 0.3f ) ;

                    //if( motor::tool::imgui_custom::ListBox( "##frames", &sel, &hovered, double_clicked, names, item_edited ) )
                    {
                        bool_t value_changed = false ;
                        if( motor::tool::imgui_custom::ListBoxWithInputInt( "##frames", &sel, &hovered, 
                            double_clicked, names_values, item_edited, value_changed ) )
                        {}

                        if( value_changed && size_t(sel) < cur_ani.frames.size() )
                        {
                            cur_ani.frames[sel].duration = size_t( std::max( 0, names_values[sel].second ) ) ;
                        }
                    }

                    // needs to be reset if mouse is not over the list
                    {
                        bool_t const list_hovered = ImGui::IsItemHovered() ;
                        if( !list_hovered ) 
                        {
                            hovered = -1 ;
                        }
                    }

                    _cur_sel_frame = std::min( size_t(sel), cur_ani.frames.size()-1) ;

                    if( item_edited != size_t(-1) )
                    {
                        auto & frames = cur_ani.frames ;
                        auto & sprites = cur_sheet.sprites;
                        auto const iter = std::find_if( sprites.begin(), sprites.end(), 
                            [&]( motor::tool::sprite_editor_t::sprite_sheet_t::sprite_cref_t s )
                        {
                            return s.name == names_values[item_edited].first ;
                        } ) ;

                        // need to be a name from the sprites
                        if( iter != sprites.end() )
                        {
                            frames[item_edited].sidx = std::distance( sprites.begin(), iter ) ;
                        }
                        double_clicked = size_t(-1) ;
                    }
                    _cur_hovered_frame_rel = hovered ;
                    _cur_hovered_frame = hovered != size_t(-1) ? ids[hovered] : size_t(-1) ;
                }
            }
        }

        ImGui::EndGroup() ;
    }

    
    ImGui::SameLine() ; 

    // tabs
    {
        auto & ss = _sprite_sheets[_cur_item] ;

        ImGui::BeginGroup() ;

        ImGuiTabBarFlags tab_bar_flags = ImGuiTabBarFlags_None;
        if (ImGui::BeginTabBar("MyTabBar", tab_bar_flags))
        {
            if( ImGui::BeginTabItem("Bounds") )
            {
                this_t::show_image( imgui, _cur_item ) ;
                this_t::handle_mouse_drag_for_bounds( _bounds_drag_info, ss.bounds ) ;
                _cur_mode = this_t::mode::bounds ;
                this_t::handle_mouse_drag_for_anim_pivot( _cur_item ) ;

                motor::math::vec4ui_t res ;
                if( this_t::handle_rect( _bounds_drag_info, res ) )
                {
                    this_t::sprite_sheet_t::sprite_t ts ;
                    ts.name = motor::to_string( ss.sprites.size() ) ;
                    ts.bound_idx = ss.bounds.size() ;
                    ts.pivot_idx = ss.anim_pivots.size() ;
                    ss.sprites.emplace_back( std::move( ts ) ) ;

                    ss.bounds.emplace_back( res ) ;
                    ss.anim_pivots.emplace_back( res.xy() + (res.zw() - res.xy()) / motor::math::vec2ui_t(2) ) ;
                }


                // draw rect for current mouse position
                if( _image_hovered )
                {
                    motor::math::vec4f_t r( _cur_pixel, _cur_pixel ) ;
                    auto const rect = this_t::image_rect_to_window_rect( _cur_item, r ) ;
                    this_t::draw_rect_for_scale( rect ) ;
                }

                // draw rects
                {
                    auto const idx = this_t::draw_rects( ss.bounds, _cur_sel_box, _cur_hovered, motor::math::vec4ui_t(255, 255, 255, 150), 
                        motor::math::vec4ui_t(0, 0, 255, 150) ) ;

                    if( idx != size_t(-1) )
                    {
                        auto const r = this_t::image_rect_to_window_rect( _cur_item, ss.bounds[idx] ) ;
                        this_t::draw_scales( r, ss.bounds[idx] ) ;
                    }
                }

                // draw currently building rect when user
                // presses the mouse button
                if( _bounds_drag_info.mouse_down_rect )
                {
                    auto const rect0 = this_t::rearrange_mouse_rect( _bounds_drag_info.cur_rect ) ;
                    auto const rect = this_t::image_rect_to_window_rect( _cur_item, rect0 ) ;
                    this_t::draw_rect( rect ) ;
                }

                ImGui::EndTabItem() ;
            }

            if( ImGui::BeginTabItem("Pivot") )
            {
                this_t::show_image( imgui, _cur_item ) ;
                _cur_mode = this_t::mode::pivot ;

                this_t::handle_mouse_drag_for_anim_pivot( _cur_item ) ;

                bool_t const is_image_hovered = ImGui::IsItemHovered() ;

                // draw rect for current mouse position
                if( _image_hovered )
                {
                    motor::math::vec4f_t r( _cur_pixel, _cur_pixel ) ;
                    auto const rect = this_t::image_rect_to_window_rect( _cur_item, r ) ;
                    this_t::draw_rect_for_scale( rect ) ;
                }

                // bounds in animation
                motor::vector< motor::math::vec4ui_t > bounds ;
                if( _cur_sel_ani != size_t(-1) && _sprite_sheets[_cur_item].animations.size() > 0 )
                {
                    auto const & sheet = _sprite_sheets[_cur_item] ;
                    auto const & animation = sheet.animations[_cur_sel_ani] ;
                    auto const & frames = animation.frames ;
                    bounds.reserve( frames.size() ) ;
                    for( auto const & f : frames )
                    {
                        auto const & bb = sheet.bounds[ sheet.sprites[ f.sidx ].bound_idx ] ;
                        bounds.emplace_back( bb ) ;
                    }
                }

                // draw rects
                {
                    auto const idx = this_t::draw_rects( ss.bounds, size_t(-1), _cur_hovered_frame, motor::math::vec4ui_t(150, 150, 150, 150), 
                        motor::math::vec4ui_t(0, 0, 255, 150) ) ;

                    if( idx != size_t(-1) )
                    {
                        if( ImGui::IsMouseClicked( ImGuiMouseButton_Left ) && 
                            ImGui::IsKeyDown( ImGuiKey_LeftCtrl) )
                        {
                            // assign the currently clicked to the currently selected
                            int bp = 0 ;
                        }

                        _cur_hovered_frame = idx ;
                    }
                    else if( is_image_hovered )
                    {
                        _cur_hovered_frame = size_t(-1) ;
                    }
                }

                // draw animation rects
                {
                    size_t const idx = this_t::draw_rects( bounds, _cur_sel_frame, _cur_hovered_frame_rel, motor::math::vec4ui_t(255, 255, 255, 150), 
                        motor::math::vec4ui_t(0, 255, 0, 150) ) ;
                    if( idx != size_t(-1) )
                    {
                        if( ImGui::IsMouseClicked( ImGuiMouseButton_Left ) && !ImGui::IsKeyDown( ImGuiKey_LeftCtrl ) )
                            _cur_sel_frame = idx ;
                        _cur_hovered_frame_rel = idx ;
                    }
                    else if( is_image_hovered )
                    {
                        _cur_hovered_frame_rel = size_t(-1) ;
                    }
                }

                // draw pivots
                {
                    this_t::draw_points( ss.anim_pivots ) ;
                }
                

                ImGui::EndTabItem() ;
            }

            if( ImGui::BeginTabItem("Hit") )
            {
                this_t::show_image( imgui, _cur_item ) ;
                _cur_mode = this_t::mode::hit ;

                this_t::handle_mouse_drag_for_bounds( _hits_drag_info, ss.hits ) ;

                motor::math::vec4ui_t res ;
                if( this_t::handle_rect( _hits_drag_info, res ) )
                {
                    res = res ;
                    ss.hits.emplace_back( res ) ;
                }

                
                // draw bound rects
                {
                    this_t::draw_rects( ss.bounds ) ;
                }

                // draw bound rects
                {
                    this_t::draw_rects( ss.hits, _cur_sel_box, _cur_hovered, motor::math::vec4ui_t(255, 0, 0, 150), 
                        motor::math::vec4ui_t(0, 255, 255, 150) ) ;
                }

                // draw currently building rect when user
                // presses the mouse button
                if( _hits_drag_info.mouse_down_rect )
                {
                    auto const rect0 = this_t::rearrange_mouse_rect( _hits_drag_info.cur_rect ) ;
                    auto const rect = this_t::image_rect_to_window_rect( _cur_item, rect0 ) ;
                    this_t::draw_rect( rect ) ;
                }

                ImGui::EndTabItem() ;
            }

            if( ImGui::BeginTabItem("Damage") )
            {
                this_t::show_image( imgui, _cur_item ) ;
                _cur_mode = this_t::mode::damage ;

                this_t::handle_mouse_drag_for_bounds( _damages_drag_info, ss.damages ) ;

                motor::math::vec4ui_t res ;
                if( this_t::handle_rect( _damages_drag_info, res ) )
                {
                    res = res ;
                    ss.damages.emplace_back( res ) ;
                }

                
                // draw bound rects
                {
                    this_t::draw_rects( ss.bounds ) ;
                }

                // draw bound rects
                {
                    this_t::draw_rects( ss.damages, _cur_sel_box, _cur_hovered, motor::math::vec4ui_t(255, 0, 0, 150), 
                        motor::math::vec4ui_t(0, 255, 255, 150) ) ;
                }

                // draw currently building rect when user
                // presses the mouse button
                if( _damages_drag_info.mouse_down_rect )
                {
                    auto const rect0 = this_t::rearrange_mouse_rect( _damages_drag_info.cur_rect ) ;
                    auto const rect = this_t::image_rect_to_window_rect( _cur_item, rect0 ) ;
                    this_t::draw_rect( rect ) ;
                }

                ImGui::EndTabItem() ;
            }

            if( ImGui::BeginTabItem("Animation") )
            {
                this_t::show_image( imgui, _cur_item ) ;
                _cur_mode = this_t::mode::animation ;


                bool_t const is_image_hovered = ImGui::IsItemHovered() ;

                // draw rect for current mouse position
                if( _image_hovered )
                {
                    motor::math::vec4f_t r( _cur_pixel, _cur_pixel ) ;
                    auto const rect = this_t::image_rect_to_window_rect( _cur_item, r ) ;
                    this_t::draw_rect_for_scale( rect ) ;
                }

                // bounds in animation
                motor::vector< motor::math::vec4ui_t > bounds ;
                if( _cur_sel_ani != size_t(-1) && _sprite_sheets[_cur_item].animations.size() > 0 )
                {
                    auto const & sheet = _sprite_sheets[_cur_item] ;
                    auto const & animation = sheet.animations[_cur_sel_ani] ;
                    auto const & frames = animation.frames ;
                    bounds.reserve( frames.size() ) ;
                    for( auto const & f : frames )
                    {
                        auto const & bb = sheet.bounds[ sheet.sprites[ f.sidx ].bound_idx ] ;
                        bounds.emplace_back( bb ) ;
                    }
                }

                // draw rects
                {
                    auto const idx = this_t::draw_rects( ss.bounds, size_t(-1), _cur_hovered_frame, motor::math::vec4ui_t(150, 150, 150, 150), 
                        motor::math::vec4ui_t(0, 0, 255, 150) ) ;

                    if( idx != size_t(-1) )
                    {
                        if( ImGui::IsMouseClicked( ImGuiMouseButton_Left ) && 
                            ImGui::IsKeyDown( ImGuiKey_LeftCtrl) && 
                            _cur_sel_ani != size_t(-1) &&
                            _cur_sel_frame < ss.animations[_cur_sel_ani].frames.size() )
                        {
                            auto & cur_sheet = _sprite_sheets[_cur_item] ;
                            auto & cur_sprites = cur_sheet.sprites ;

                            auto const iter = std::find_if( cur_sprites.begin(), cur_sprites.end(), 
                                [&]( motor::tool::sprite_editor_t::sprite_sheet_t::sprite_cref_t s )
                                {
                                    return s.bound_idx == idx ;
                                } ) ;

                            if( iter == cur_sprites.end() )
                            {
                                motor::log::global_t::error("Upsy. Sprite not found for selected rect.") ;
                            }
                            else
                            {
                                cur_sheet.animations[_cur_sel_ani].frames[_cur_sel_frame].sidx = std::distance( cur_sprites.begin(), iter ) ;
                            }
                            
                        }

                        _cur_hovered_frame = idx ;
                    }
                    else if( is_image_hovered )
                    {
                        _cur_hovered_frame = size_t(-1) ;
                    }
                }

                // draw animation rects
                {
                    size_t const idx = this_t::draw_rects( bounds, _cur_sel_frame, _cur_hovered_frame_rel, motor::math::vec4ui_t(255, 255, 255, 150), 
                        motor::math::vec4ui_t(0, 255, 0, 150) ) ;
                    if( idx != size_t(-1) )
                    {
                        if( ImGui::IsMouseClicked( ImGuiMouseButton_Left ) && !ImGui::IsKeyDown( ImGuiKey_LeftCtrl ) )
                            _cur_sel_frame = idx ;
                        _cur_hovered_frame_rel = idx ;
                    }
                    else if( is_image_hovered )
                    {
                        _cur_hovered_frame_rel = size_t(-1) ;
                    }
                }

                ImGui::EndTabItem() ;
            }

            ImGui::EndTabBar() ;
        }

        ImGui::EndGroup() ;
    }


    
    #if 0
    {
        ImGui::BeginTooltip() ;
            
        //ImGui::Text("rect: (%.2f, %.2f), (%.2f, %.2f)", a.x, a.y, b.x, b.y ) ;
        ImGui::Text("image pixel: (%d, %d)", _cur_pixel.x(), _cur_pixel.y() ) ;
        //ImGui::Text("pixel ratio: 1 : %d", ratio ) ;

        ImGui::EndTooltip() ;
    }
    #endif

    ImGui::End() ;

    // second window for sprite observation based on
    // current mode
    {
        char buf[128];
        if( _cur_mode == this_t::mode::pivot )
        {
            sprintf( buf, "Pivot###ObservationWindow" );
        }
        else if( _cur_mode == this_t::mode::animation )
        {
            sprintf( buf, "Animation###ObservationWindow" );
        }
        else
        {
            sprintf( buf, "Observation Window###ObservationWindow" );
        }
        
        ImGui::SetNextWindowSize( ImVec2( 256, 256 ), ImGuiCond_FirstUseEver ) ;
        ImGui::SetNextWindowSizeConstraints( ImVec2( 100, 100 ), ImVec2( FLT_MAX, FLT_MAX ) ) ;
        ImGui::Begin( buf ) ;
        if( _cur_sel_ani != size_t(-1) )
        {
            auto const avail = ImGui::GetContentRegionAvail() ;
            float_t const side = std::min( avail.x, avail.y ) ;
            ImGui::SetCursorPos( ImGui::GetCursorPos() + ImVec2( (avail.x-side)*0.5f, (avail.y-side)*0.5f ) ) ;
            if( side > 0.0f )
                ImGui::Image( imgui->texture( "sprite_editor.framebuffer.0" ), ImVec2( side, side ) ) ;
        }
        else
        {
            ImGui::Text("No animation selected") ;
        }
        
        ImGui::End() ;
    }

    // Sprite geometry is sized in normalized atlas coordinates; preserve square texels.
    auto const scale = motor::math::vec2f_t( _srp->dims.xy() ) *
        ( 3000.0f / float_t( std::max( _srp->dims.x(), _srp->dims.y() ) ) ) ;
    if( _cur_mode == this_t::mode::pivot && !_play_animation )
    {
        auto & cur_sheet = _sprite_sheets[_cur_item] ;
        auto & cur_ani = cur_sheet.animations[_cur_sel_ani] ;

        for( auto const & idx : _pivot_ani_frame_sel )
        {
            if( idx >= cur_ani.frames.size() ) continue ;
            
            auto const b = cur_sheet.bounds[ cur_sheet.sprites[ cur_ani.frames[idx].sidx ].bound_idx ] ;
            auto const p = cur_sheet.anim_pivots[ cur_sheet.sprites[ cur_ani.frames[idx].sidx ].pivot_idx ] ;

            auto const p2 = ((motor::math::vec2f_t( p ) - motor::math::vec2f_t(b.xy())) - 
                            (motor::math::vec2f_t( b.zw() ) - motor::math::vec2f_t( b.xy() ) ) / motor::math::vec2f_t( 2 )).floor() ;

            motor::math::vec4f_t const rect = motor::math::vec4f_t( b ) / motor::math::vec4f_t( _srp->dims.xy(), _srp->dims.xy() ) ;
            motor::math::vec2f_t const pivot = motor::math::vec2f_t( p2 ) / motor::math::vec2f_t( _srp->dims.xy() ) ;

            _srp->sr.draw( 0, motor::math::vec2f_t(), motor::math::mat2f_t().identity(), 
                    scale, rect, cur_sheet.layer, pivot,
                motor::math::vec4f_t(1.0f,1.0f,1.0f,0.3f) ) ;
        }

        fe->use( &(_srp->fb) ) ;
        fe->push( &( _srp->so ) ) ;
        {
            _srp->sr.set_view_proj( _srp->cam.mat_view(), _srp->cam.mat_proj() ) ;
            _srp->sr.prepare_for_rendering() ;
            _srp->sr.prepare_for_rendering( fe ) ;
            _srp->sr.render( fe, 0 ) ;
        }
        fe->pop( motor::graphics::gen4::backend::pop_type::render_state ) ;
        fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer ) ;
    }
    else if( _cur_mode == this_t::mode::animation || _play_animation )
    {
        auto const & cur_sheet = _sprite_sheets[ _cur_item ] ;
        _cur_sel_ani = std::min( _cur_sel_ani, cur_sheet.animations.size() - 1 ) ;

        if( _cur_sel_ani != size_t(-1) )
        {
            auto & cur_sheet = _sprite_sheets[_cur_item] ;
            auto & cur_ani = cur_sheet.animations[_cur_sel_ani] ;
        
            if( _play_animation ) _srp->preview_ms += dt_ms ;
            auto const idx = preview_frame( cur_ani.frames, _pivot_ani_frame_sel,
                _cur_mode == this_t::mode::pivot && _pivot_ani_frame_sel.size() > 1,
                size_t( _srp->preview_ms ) ) ;

            if( cur_ani.frames.size() > idx )
            {
                auto const b = cur_sheet.bounds[ cur_sheet.sprites[ cur_ani.frames[idx].sidx ].bound_idx ] ;
                auto const p = cur_sheet.anim_pivots[ cur_sheet.sprites[ cur_ani.frames[idx].sidx ].pivot_idx ] ;

                auto const p2 = ((motor::math::vec2f_t( p ) - motor::math::vec2f_t(b.xy())) - 
                                (motor::math::vec2f_t( b.zw() ) - motor::math::vec2f_t( b.xy() ) ) / motor::math::vec2f_t( 2 )).floor() ;

                motor::math::vec4f_t const rect = motor::math::vec4f_t( b ) / motor::math::vec4f_t( _srp->dims.xy(), _srp->dims.xy() ) ;
                motor::math::vec2f_t const pivot = motor::math::vec2f_t( p2 ) / motor::math::vec2f_t( _srp->dims.xy() ) ;
            

                _srp->sr.draw( 0, motor::math::vec2f_t(), motor::math::mat2f_t().identity(), 
                    scale, rect, cur_sheet.layer, pivot, motor::math::vec4f_t(1.0f) ) ;

            
                fe->use( &( _srp->fb ) ) ;
                fe->push( &( _srp->so ) ) ;
                {
                    _srp->sr.set_view_proj( _srp->cam.mat_view(), _srp->cam.mat_proj() ) ;
                    _srp->sr.prepare_for_rendering() ;
                    _srp->sr.prepare_for_rendering( fe ) ;
                    _srp->sr.render( fe, 0 ) ;
                }
                fe->pop( motor::graphics::gen4::backend::pop_type::render_state ) ;
                fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer ) ;
            }
        }
    }
}

//********************************************************************************************
void_t sprite_editor::handle_mouse( int_t const selected )
{
    auto & ss = _sprite_sheets[selected] ;
    auto const & io = ImGui::GetIO() ;
    motor::math::vec2f_t const idims( ss.dims ) ;
    auto const fit_xy = idims / _crdims ;
    float_t const fit = std::max( fit_xy.x(), fit_xy.y() ) ;
    if( ss.zoom < 0.0f ) ss.zoom = fit ;

    auto const screen_to_image_axes = motor::math::vec2f_t( 1.0f, -1.0f ) ;
    auto const mouse = motor::math::vec2f_t( io.MousePos.x, io.MousePos.y ) ;
    auto const offset = ( mouse - _croff - _crdims * 0.5f ) * screen_to_image_axes ;
    if( _image_hovered && io.MouseWheel != 0.0f )
    {
        float_t const next = std::clamp( ss.zoom * std::pow( io.KeyCtrl ? 0.5f : 0.9f, io.MouseWheel ),
            std::min( fit, 1.0f / 200.0f ), fit * 2.0f ) ;
        // Keep origin + offset * zoom fixed under the pointer, even at a zoom limit.
        ss.origin += offset * ( ss.zoom - next ) ;
        ss.zoom = next ;
    }
    if( ImGui::IsItemActive() && ImGui::IsMouseDown( ImGuiMouseButton_Middle ) &&
        !ImGui::IsMouseClicked( ImGuiMouseButton_Middle ) )
    {
        ss.origin -= motor::math::vec2f_t( io.MouseDelta.x, io.MouseDelta.y ) * screen_to_image_axes * ss.zoom ;
    }

    _pixel_ratio = 1.0f / ss.zoom ;
    if( _image_hovered )
    {
        auto const pixel = ( ss.origin + offset * ss.zoom + idims * 0.5f ).floored() ;
        _image_hovered = pixel.greater_equal_than( motor::math::vec2f_t( 0.0f ) ).all() &&
            pixel.less_than( idims ).all() ;
        _cur_pixel = pixel.max_ed( motor::math::vec2f_t( 0.0f ) ).min_ed( idims - 1.0f ) ;
    }
}

//********************************************************************************************
void_t sprite_editor::handle_mouse_drag_for_bounds( this_t::rect_drag_info_ref_t info, motor::vector< motor::math::vec4ui_t > & rects ) 
{
    ImGuiIO& io = ImGui::GetIO() ;
    auto & ss = _sprite_sheets[_cur_item] ;

    bool_t const in_cr = _image_hovered ;

    // handle mouse dragging
    {
        if( in_cr && !info.mouse_down_rect )
        {
            if( io.MouseDown[0] )
            {
                // start dragging
                if( !info.mouse_down_drag )
                {
                    size_t idx = size_t(-1) ;
                    for( size_t i=0; i<rects.size(); ++i )
                    {
                        if( this_t::is_ip_mouse_in_bound( rects[i] ) )
                        {
                            idx = i ;
                            break ;
                        }
                    }

                    if( idx != size_t(-1) ) 
                    {
                        info.drag_idx = idx ;
                        info.mouse_down_drag = true ;
                        info.drag_begin = _cur_pixel ;
                    }
                }
                // do dragging
                else if( info.drag_idx != size_t(-1) )
                {
                    std::array< bool_t, 8 > corners = {false,false,false,false,false,false,false,false} ;
                    bool_t drag_rect = !this_t::intersect_bound_location( info.drag_begin, rects[info.drag_idx], corners ) ;

                    auto dif = motor::math::vec2i_t( _cur_pixel ) - motor::math::vec2i_t( info.drag_begin ) ;

                    auto rect = motor::math::vec4ui_t( rects[info.drag_idx] ) ;

                    if( drag_rect )
                    {
                        auto xy0 = motor::math::vec2i_t( rect.xy() ) + dif ;
                        if( xy0.x() < 0 ) dif.x( dif.x() + -xy0.x() ) ;
                        if( xy0.y() < 0 ) dif.y( dif.y() + -xy0.y() ) ;
                        xy0 = motor::math::vec2i_t( rect.xy() ) + dif ;

                        auto const xy1 = rect.zw() + dif ;

                        rect = motor::math::vec4ui_t( xy0, xy1 ) ;
                    }
                    else if( corners[0] )
                    {
                        auto const xy0 = motor::math::vec2i_t( rect.xy() ) + dif ;
                        auto const xy1 = rect.zw() ;
                        rect = motor::math::vec4ui_t( xy0, xy1 ) ;
                    }
                    else if( corners[2] )
                    {
                        auto const xy = motor::math::vec2i_t( rect.xw() ) + dif ;
                        auto const xy0 = motor::math::vec2ui_t( xy.x(), rect.y() ) ;
                        auto const xy1 = motor::math::vec2ui_t( rect.z(), xy.y() ) ;
                        rect = motor::math::vec4ui_t( xy0, xy1 ) ;
                    }
                    else if( corners[4] )
                    {
                        auto const xy0 = rect.xy() ;
                        auto const xy1 = motor::math::vec2i_t( rect.zw() ) + dif ;
                        rect = motor::math::vec4ui_t( xy0, xy1 ) ;
                    }
                    else if( corners[6] )
                    {
                        auto const xy = motor::math::vec2i_t( rect.zy() ) + dif ;
                        auto const xy0 = motor::math::vec2ui_t( rect.x(), xy.y() ) ;
                        auto const xy1 = motor::math::vec2ui_t( xy.x(), rect.w() ) ;
                        rect = motor::math::vec4ui_t( xy0, xy1 ) ;
                    }

                    if( (motor::math::vec2i_t(rect.zw()) - motor::math::vec2i_t(rect.xy())).less_than( motor::math::vec2ui_t( 1, 1 ) ).any() ) 
                    {
                        return ;
                    }

                    rects[ info.drag_idx ] = rect ;

                    info.drag_begin = _cur_pixel ;
                }
            }
            else if( io.MouseReleased[0] && info.mouse_down_drag )
            {
                info.drag_idx = size_t(-1 ) ;
                info.mouse_down_drag = false ;
            }
        }
        else if( io.MouseReleased[0] && info.mouse_down_drag ) 
        {
            info.drag_idx = size_t(-1 ) ;
            info.mouse_down_drag = false ;
        }
    }
}

//********************************************************************************************
void_t sprite_editor::handle_mouse_drag_for_anim_pivot( int_t const selection ) 
{
    ImGuiIO& io = ImGui::GetIO() ;
    auto & ss = _sprite_sheets[selection] ;

    bool_t const in_cr = _image_hovered ;

    if( !in_cr ) return ;

    if( io.MouseDown[0] )
    {
        // start dragging
        if( !_mouse_down_drag_anim )
        {
            size_t idx = size_t(-1) ;
            for( size_t i=0; i<ss.anim_pivots.size(); ++i )
            {
                //if( this_t::is_ip_mouse_in_bound( motor::math::vec4ui_t( ss.anim_pivots[i], ss.anim_pivots[i]) ) )
                if( this_t::is_ip_mouse_in_bound( ss.bounds[i] ) )
                {
                    idx = i ;
                    break ;
                }
            }

            if( idx != size_t(-1) ) 
            {
                _drag_idx_anim = idx ;
                _mouse_down_drag_anim = true ;
                _drag_begin_anim = _cur_pixel ;
            }
        }
        // do dragging
        else
        {
            ss.anim_pivots[_drag_idx_anim] += motor::math::vec2i_t(_cur_pixel) - motor::math::vec2i_t(_drag_begin_anim) ;
            _drag_begin_anim = _cur_pixel ;
        }
    }
    else if( _mouse_down_drag_anim )
    {
        _drag_idx_anim = size_t(-1) ;
        _mouse_down_drag_anim = false ;
    }
}

//********************************************************************************************
void_t sprite_editor::show_image( motor::tool::imgui_frontend_ptr_t imgui, int_t const selected )
{
    auto const avail = ImGui::GetContentRegionAvail() ;
    ImGui::InvisibleButton( "##sheet_view", ImVec2( std::max( 1.0f, avail.x * 0.99f ),
        std::max( 1.0f, avail.y * 0.99f ) ), ImGuiButtonFlags_MouseButtonMiddle ) ;
    auto const lo = ImGui::GetItemRectMin() ;
    auto const hi = ImGui::GetItemRectMax() ;
    _croff = motor::math::vec2f_t( lo.x, lo.y ) ;
    _crdims = motor::math::vec2f_t( hi.x - lo.x, hi.y - lo.y ) ;
    _image_hovered = ImGui::IsItemHovered() ;
    ImGui::SetItemKeyOwner( ImGuiKey_MouseWheelY ) ;
    this_t::handle_mouse( selected ) ;

    auto const & ss = _sprite_sheets[selected] ;
    auto const view = this_t::compute_cur_view_rect( selected ) ;
    auto const dims = motor::math::vec2f_t( ss.dims ) ;
    ImVec2 const uv0( 0.5f + view.x() / dims.x(), 0.5f - view.w() / dims.y() ) ;
    ImVec2 const uv1( 0.5f + view.z() / dims.x(), 0.5f - view.y() / dims.y() ) ;
    ImGui::GetWindowDrawList()->AddImage( imgui->texture( ss.name ), lo, hi, uv0, uv1 ) ;
}

//********************************************************************************************
bool_t sprite_editor::handle_rect( this_t::rect_drag_info_ref_t info, motor::math::vec4ui_ref_t res  ) 
{
    if( _bounds_drag_info.mouse_down_drag ) return false;

    ImGuiIO& io = ImGui::GetIO() ;
    auto & ss = _sprite_sheets[_cur_item] ;

    if( !ImGui::IsWindowHovered() ) return false ;
    
    bool_t const in_cr = _image_hovered ;
        
    if( in_cr && io.MouseDown[0] && !info.mouse_down_rect )
    {
        info.mouse_down_rect = true ;
        info.cur_rect = motor::math::vec4ui_t( _cur_pixel, _cur_pixel ) ;
    }

    else if( io.MouseDown[0] )
    {        
        info.cur_rect.zw( _cur_pixel ) ;
        
        return false ;
    }

    else if( io.MouseReleased[0] && info.mouse_down_rect )
    {
        info.mouse_down_rect = false ;
        info.cur_rect.zw( _cur_pixel ) ;

        if( (info.cur_rect.zw() - info.cur_rect.xy()).less_than( motor::math::vec2ui_t(1,1) ).any() ) 
            return false ;

        res = this_t::rearrange_mouse_rect( info.cur_rect ) ;
        info.cur_rect = motor::math::vec4ui_t() ;

        return true ;
    }
    return false ;
}

//********************************************************************************************
motor::math::vec4ui_t sprite_editor::rearrange_mouse_rect( motor::math::vec4ui_cref_t vin ) const 
{
    uint_t const x0 = std::min( vin.x(), vin.z() ) ;
    uint_t const x1 = std::max( vin.x(), vin.z() ) ;

    uint_t const y0 = std::min( vin.y(), vin.w() ) ;
    uint_t const y1 = std::max( vin.y(), vin.w() ) ;

    return motor::math::vec4ui_t( x0, y0, x1, y1 ) ;
}

//********************************************************************************************
motor::math::vec4f_t sprite_editor::compute_cur_view_rect( int_t const selection ) const 
{
    auto & ss = _sprite_sheets[ selection ] ;

    // This is what we want to see!
    // world space window rect bottom left, top right
    return motor::math::vec4f_t( _crdims, _crdims ) * 
        motor::math::vec4f_t( ss.zoom ) * motor::math::vec4f_t( -0.5f, -0.5f, 0.5f, 0.5f ) +
        motor::math::vec4f_t( ss.origin, ss.origin ) ;
}

//********************************************************************************************
motor::math::vec4f_t sprite_editor::image_rect_to_window_rect( int_t const selection, 
                motor::math::vec4f_cref_t image_rect ) const
{
    auto & ss = _sprite_sheets[selection] ;

    auto const a = image_rect.xy() + motor::math::vec2f_t( ss.dims ) * motor::math::vec2f_t( -0.5f ) ;

    auto const b = a + (image_rect.zw() - image_rect.xy()) + 1 ;

    motor::math::vec4f_t const wrect = this_t::compute_cur_view_rect( selection ) ;
                                        
    auto const y = motor::math::vec2f_t( 0.0f, (wrect.zw() - wrect.xy()).y() ) ;

    motor::math::vec2f_t const xy = (a - wrect.xy() - y ) / ss.zoom ;
    motor::math::vec2f_t const wh = (b - a ).absed() / ss.zoom ;
                   
    motor::math::vec2f_t const xy_ = xy * motor::math::vec2f_t( 1.0f, -1.0f ) + _croff ;

    return motor::math::vec4f_t( xy_, wh ) ;
}

bool_t sprite_editor::is_window_rect_inside_content_region( motor::math::vec4f_ref_t rect, bool_t const fix_coords ) const 
{
    float_t const left = std::max( rect.x(), _croff.x() ) ;
    float_t const right = std::min( rect.x() + rect.z(), _croff.x() + _crdims.x() ) ;
    float_t const top = std::max( rect.y() - rect.w(), _croff.y() ) ;
    float_t const bottom = std::min( rect.y(), _croff.y() + _crdims.y() ) ;
    if( right <= left || bottom <= top ) return false ;
    if( fix_coords ) rect = motor::math::vec4f_t( left, bottom, right-left, bottom-top ) ;
    return true ;
}

void_t sprite_editor::draw_rect( motor::math::vec4f_cref_t rect, motor::math::vec4ui_cref_t color) 
{
    ImVec2 const a_( rect.x(), rect.y() - rect.w() ) ;
    ImVec2 const b_( rect.x() + rect.z(), rect.y() ) ;

    ImGui::GetWindowDrawList()->AddRect( a_, b_, IM_COL32( color.x(), color.y(), color.z(), color.w() ) ) ;
    ImGui::GetWindowDrawList()->AddRectFilled( a_, b_, IM_COL32( color.x(), color.y(), color.z(), color.w() ) ) ;
}

void_t sprite_editor::draw_rect_info( motor::math::vec4f_cref_t rect, motor::math::vec4ui_cref_t img_rect ) noexcept
{
    ImGui::BeginTooltip() ;
    ImGui::Text( "Img Rect: %d %d %d %d", img_rect.x(), img_rect.y(), img_rect.z(), img_rect.w() ) ;
    ImGui::EndTooltip() ;
}

size_t sprite_editor::draw_rects( motor::vector< motor::math::vec4ui_t > const & rects, size_t const selected, size_t const hovered,
        motor::math::vec4ui_cref_t color, motor::math::vec4ui_cref_t over_color) 
{
    size_t ret = size_t( -1 ) ;

    for( size_t i=0; i<rects.size(); ++i )
    {
        auto rect = this_t::image_rect_to_window_rect( _cur_item, rects[i] ) ;

        if( !this_t::is_window_rect_inside_content_region( rect ) ) continue ;

        // if mouse on a rect, draw scales
        if( this_t::is_ip_mouse_in_bound( rects[i] ) )
        {
            this_t::draw_rect( rect, over_color ) ;
            this_t::draw_rect_info( rect, rects[i] ) ;
            ret = i ;
        }
        else if( hovered == i || selected == i )
            this_t::draw_rect( rect, over_color ) ;
        else
        {
            this_t::draw_rect( rect, color ) ;
        }
    }
    return ret ;
}

void_t sprite_editor::draw_points( motor::vector< motor::math::vec2ui_t > const & points, 
    motor::math::vec4ui_cref_t color ) 
{
    for( size_t i=0; i<points.size(); ++i )
    {
        motor::math::vec4f_t rect( points[i], points[i] ) ;
        rect = this_t::image_rect_to_window_rect( _cur_item, rect  ) ;

        if( !this_t::is_window_rect_inside_content_region( rect ) ) continue ;

        // if mouse on a rect, draw scales
        if( this_t::is_ip_mouse_in_bound( motor::math::vec4ui_t( points[i], points[i] ) ) )
        {
            this_t::draw_rect( rect, motor::math::vec4ui_t(255,255,0,255) ) ;

            this_t::draw_scales( rect, motor::math::vec4ui_t( points[i], points[i] ) ) ;
        }
        else
        {
            this_t::draw_rect( rect, color ) ;
        }
    }
}

void_t sprite_editor::draw_rect_for_scale( motor::math::vec4f_cref_t rect, motor::math::vec4ui_cref_t color ) 
{
    ImVec2 const a_( rect.x(), rect.y() - rect.w() ) ;
    ImVec2 const b_( rect.x() + rect.z(), rect.y() ) ;

    auto dl = ImGui::GetWindowDrawList() ;
    dl->PushClipRect( ImVec2( _croff.x(), _croff.y() ), ImVec2( _croff.x()+_crdims.x(), _croff.y()+_crdims.y() ), true ) ;
    dl->AddRectFilled( a_, b_, IM_COL32( color.x(), color.y(), color.z(), color.w() ) ) ;
    dl->PopClipRect() ;
}

void_t sprite_editor::draw_scales( motor::math::vec4f_cref_t rect, motor::math::vec4ui_cref_t prect, motor::math::vec4ui_t color ) 
{
    float_t const wh = float_t( _pixel_ratio ) * 1.0f ;

    std::array< bool_t, 8 > corners = {false,false,false,false,false,false,false,false} ;
    this_t::intersect_bound_location( _cur_pixel, prect, corners ) ;

    std::array< motor::math::vec4ui_t, 8 > colors = 
    {
        corners[0] ? motor::math::vec4ui_t( 255, 0, 0, 255  ) : color,
        corners[1] ? motor::math::vec4ui_t( 255, 0, 0, 255  ) : color,
        corners[2] ? motor::math::vec4ui_t( 255, 0, 0, 255  ) : color,
        corners[3] ? motor::math::vec4ui_t( 255, 0, 0, 255  ) : color,
        corners[4] ? motor::math::vec4ui_t( 255, 0, 0, 255  ) : color,
        corners[5] ? motor::math::vec4ui_t( 255, 0, 0, 255  ) : color,
        corners[6] ? motor::math::vec4ui_t( 255, 0, 0, 255  ) : color,
        corners[7] ? motor::math::vec4ui_t( 255, 0, 0, 255  ) : color,
    } ;

    // bottom left
    {
        motor::math::vec4f_t r( rect.x(), rect.y(), wh, wh ) ;
        if( this_t::is_window_rect_inside_content_region( r, false ) )
        {
            this_t::draw_rect_for_scale( r, colors[0] ) ;
        }
    }
    // top left
    {
        motor::math::vec4f_t r( rect.x(), rect.y()-rect.w()+wh, wh, wh ) ;
        if( this_t::is_window_rect_inside_content_region( r, false ) )
        {
            this_t::draw_rect_for_scale( r, colors[2] ) ;
        }
    }

    // top right
    {
        motor::math::vec4f_t r( rect.x()+rect.z()-wh, rect.y()-rect.w()+wh, wh, wh ) ;
        if( this_t::is_window_rect_inside_content_region( r, false ) )
        {
            this_t::draw_rect_for_scale( r, colors[4] ) ;
        }
    }

    // bottom right
    {
        motor::math::vec4f_t r( rect.x()+rect.z()-wh, rect.y(), wh, wh ) ;
        if( this_t::is_window_rect_inside_content_region( r, false ) )
        {
            this_t::draw_rect_for_scale( r, colors[6] ) ;
        }
    }
}

bool_t sprite_editor::is_ip_mouse_in_bound( motor::math::vec4ui_cref_t rect ) const 
{
    if( !_image_hovered ) return false ;
    if( uint_t( _cur_pixel.x() ) < rect.x() || uint_t( _cur_pixel.x() ) > rect.z() ) return false ;
    if( uint_t( _cur_pixel.y() ) < rect.y() || uint_t( _cur_pixel.y() ) > rect.w() ) return false ;
    return true ;
}

bool_t sprite_editor::intersect_bound_location( motor::math::vec2ui_cref_t cur_pixel, motor::math::vec4ui_cref_t rect, std::array< bool_t, 8 > & hit ) const 
{
    motor::math::vec2ui_t const cp = cur_pixel ;

    // bottom lect
    if( cp.equal( rect.xy() ).all() )
    {
        hit[0] = true ;
        return true ;
    }
    // top left
    else if( cp.equal( rect.xw() ).all() ) 
    {
        hit[2] = true ;
        return true ;
    }
    // top right
    else if( cp.equal( rect.zw() ).all() ) 
    {
        hit[4] = true ;
        return true ;
    }
    // bottom right
    else if( cp.equal( rect.zy() ).all() ) 
    {
        hit[6] = true ;
        return true ;
    }
    // left
    else if( cp.x() == rect.x() ) 
    {
        hit[1] = true ;
        return true ;
    }
    // top
    else if( cp.y() == rect.w() ) 
    {
        hit[3] = true ;
        return true ;
    }
    // right
    else if( cp.x() == rect.z() ) 
    {
        hit[5] = true ;
        return true ;
    }
    // bottom
    else if( cp.y() == rect.y() ) 
    {
        hit[7] = true ;
        return true ;
    }

    return false ;
}

void_t sprite_editor::display_animations_and_frames( void_t ) noexcept 
{
}