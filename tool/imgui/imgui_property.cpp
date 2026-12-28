// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT


#include "imgui_property.h"

#include <imgui.h>
#include <cstring>

using namespace motor::tool ;

//*************************************************************************
bool_t imgui_property::handle( motor::string_in_t sheet_name, motor::property::property_sheet_inout_t props ) noexcept 
{
    bool_t ret = false ;

    ImGui::BeginGroup() ;
    {
        ImGui::SeparatorText( sheet_name.c_str() );

        int_t id = 0 ;
        props.for_each( [&] ( motor::string_cref_t name, motor::property::iproperty_mtr_t p )
        {
            motor::string_t label = name + "##" + sheet_name + "##property" + motor::to_string( id++ ) ;

            // handle bool
            if( auto * const ptr = dynamic_cast< motor::property::bool_traits_ptr_t >( p ) )
            {
                if( ptr->get_hint() != motor::property::editor_hint::check_box ) return;

                bool_t value = ptr->get();
                if( ImGui::Checkbox( label.c_str(), &value ) )
                {
                    ptr->set( value );
                    ret = true;
                }
                return;
            }

            // handle int
            {
                auto * ptr = dynamic_cast<motor::property::int_traits_ptr_t>( p ) ;
                if ( ptr != nullptr )
                {
                    auto const & mm = ptr->get_min_max() ;
                    switch ( ptr->get_hint() )
                    {
                    case motor::property::editor_hint::slider:
                        {
                            int_t v = ptr->get() ;
                            if( ImGui::SliderInt( label.c_str(), &v, mm.get_min(), mm.get_max() ) )
                            {
                                ptr->set( v ) ;
                                ret = true ;
                            }
                            
                        }
                        break ;
                    default: break ;
                    }
                    return ;
                }
            }
            
            // handle float
            {
                auto * ptr = dynamic_cast<motor::property::float_traits_ptr_t>( p ) ;
                if ( ptr != nullptr )
                {
                    auto const & mm = ptr->get_min_max() ;
                    switch ( ptr->get_hint() )
                    {
                    case motor::property::editor_hint::slider:
                        {
                            float_t v = ptr->get() ;
                            if( ImGui::SliderFloat( label.c_str(), &v, mm.get_min(), mm.get_max() ) )
                            {
                                ptr->set( v ) ;
                                ret = true ;
                            }
                            
                        }
                        break ;
                    default: break ;
                    }
                    return ;
                }
            }

            // handle vector
            {
                auto * ptr = dynamic_cast<motor::property::vec2f_traits_ptr_t>( p ) ;
                if ( ptr != nullptr )
                {
                    auto mm = ptr->get_min_max() ;

                    ImGui::TextUnformatted( name.c_str() ) ;
                    ImGui::BeginGroup() ;

                    // configuration
                    {
                        motor::string_t label_ = "Configuration ##" + label ;
                        if ( ImGui::CollapsingHeader( label_.c_str() ) )
                        {
                            auto max_ = mm.get_max() ;
                            auto min_ = mm.get_min() ;

                            {
                                ImGui::Text( "Max Value" ) ;
                                motor::string_t const label__ = "max ##" + label_ ;
                                {
                                    float_t x = max_.x() ;
                                    motor::string_t const label_ = "x ##" + label__ ;
                                    if( ImGui::SliderFloat( label_.c_str(), &x, 0.0f, 100.0f ) )
                                    {
                                        max_.x( x ) ;
                                    }
                                    
                                }
                                {
                                    float_t y = max_.y() ;
                                    motor::string_t label_ = "y ##" + label__ ;
                                    if( ImGui::SliderFloat( label_.c_str(), &y, 0.0f, 100.0f ) )
                                    {
                                        max_.y( y ) ;
                                    }
                                    
                                }
                            }
                            mm = motor::property::vec2f_traits_t::min_max_t( min_, max_ ) ;
                            ptr->set_min_max( mm ) ;
                        }
                    }

                    // values
                    {
                        motor::string_t label_ = "Values ##" + label ;
                        if ( ImGui::CollapsingHeader( label_.c_str() ) )
                        {
                            switch ( ptr->get_hint() )
                            {
                            case motor::property::editor_hint::slider:
                            {
                                auto v = ptr->get() ;

                                {
                                    float_t x = v.x() ;
                                    motor::string_t label_ = "x##" + label ;
                                    if( ImGui::SliderFloat( label_.c_str(), &x, mm.get_min().x(), mm.get_max().x() ) )
                                    {
                                        v.x( x ) ;
                                        ret = true ;
                                    }
                                }
                                {
                                    float_t y = v.y() ;
                                    motor::string_t label_ = "y ##" + label ;
                                    if( ImGui::SliderFloat( label_.c_str(), &y, mm.get_min().y(), mm.get_max().y() ) )
                                    {
                                        v.y( y ) ;
                                        ret = true ;
                                    }
                                }

                                ptr->set( v ) ;
                            }
                            break ;
                            default: break ;
                            }
                        }
                    }

                    ImGui::EndGroup() ;
                    return ;
                }
            }

            // handle vector
            {
                auto * ptr = dynamic_cast< motor::property::vec3f_traits_ptr_t >( p ) ;
                if( ptr != nullptr )
                {
                    auto const & mm = ptr->get_min_max() ;
                    switch ( ptr->get_hint() )
                    {
                    case motor::property::editor_hint::slider:
                    {
                        auto v = ptr->get() ;

                        ImGui::BeginGroup() ;
                        ImGui::TextUnformatted( name.c_str() ) ;
                        {
                            float_t x = v.x() ;
                            motor::string_t label_ = "x##" + label ;
                            if( ImGui::SliderFloat( label_.c_str(), &x, mm.get_min().x(), mm.get_max().x() ) )
                            {
                                v.x( x ) ;
                                ret = true ;
                            }
                        }
                        {
                            float_t y = v.y() ;
                            motor::string_t label_ = "y ##" + label ;
                            if( ImGui::SliderFloat( label_.c_str(), &y, mm.get_min().y(), mm.get_max().y() ) )
                            {
                                v.y( y ) ;
                                ret = true ;
                            }
                        }
                        {
                            float_t z = v.z() ;
                            motor::string_t label_ = "z ##" + label ;
                            if( ImGui::SliderFloat( label_.c_str(), &z, mm.get_min().z(), mm.get_max().z() ) )
                            {
                                v.z( z ) ;
                                ret = true ;
                            }
                        }
                        ImGui::EndGroup() ;
                        ptr->set( v ) ;
                    }
                    break ;
                    default: break ;
                    }
                    return ;
                }
            }


            // handle vector
            {
                auto * ptr = dynamic_cast<motor::property::vec4f_traits_ptr_t>( p ) ;
                if ( ptr != nullptr )
                {
                    ImGui::TextUnformatted( name.c_str() ) ;
                    ImGui::BeginGroup() ;

                    auto mm = ptr->get_min_max() ;
                    {
                        motor::string_t label_ = "Configuration ##" + label ;
                        if( ImGui::CollapsingHeader( label_.c_str() ) )
                        {
                            auto max_ = mm.get_max() ;
                            auto min_ = mm.get_min() ;

                            {
                                ImGui::Text( "Max Value" ) ;
                                motor::string_t const label__ = "max ##" + label_ ;
                                {
                                    float_t x = max_.x() ;
                                    motor::string_t const label_ = "x ##" + label__ ;
                                    ImGui::SliderFloat( label_.c_str(), &x, 0.0f, 100.0f ) ;
                                    max_.x( x ) ;
                                }
                                {
                                    float_t y = max_.y() ;
                                    motor::string_t label_ = "y ##" + label__ ;
                                    ImGui::SliderFloat( label_.c_str(), &y, 0.0f, 100.0f ) ;
                                    max_.y( y ) ;
                                }
                                {
                                    float_t z = max_.z() ;
                                    motor::string_t label_ = "z ##" + label__ ;
                                    ImGui::SliderFloat( label_.c_str(), &z, 0.0f, 100.0f ) ;
                                    max_.z( z ) ;
                                }
                                {
                                    float_t w = max_.w() ;
                                    motor::string_t label_ = "w ##" + label__ ;
                                    ImGui::SliderFloat( label_.c_str(), &w, 0.0f, 100.0f ) ;
                                    max_.w( w ) ;
                                }
                            }
                            mm = motor::property::vec4f_traits_t::min_max_t( min_, max_ ) ;
                            ptr->set_min_max( mm ) ;
                        }
                    }


                    {
                        motor::string_t const label_ = "Values##"+label ;
                        if ( ImGui::CollapsingHeader( label_.c_str() ) )
                        {
                            switch ( ptr->get_hint() )
                            {
                            case motor::property::editor_hint::slider:
                            {
                                auto v = ptr->get() ;
                                {
                                    float_t x = v.x() ;
                                    motor::string_t label_ = "x ##" + label ;
                                    if( ImGui::SliderFloat( label_.c_str(), &x, mm.get_min().x(), mm.get_max().x() ) )
                                    {
                                        v.x( x ) ;
                                        ret = true ;
                                    }
                                }
                                {
                                    float_t y = v.y() ;
                                    motor::string_t label_ = "y ##" + label ;
                                    if( ImGui::SliderFloat( label_.c_str(), &y, mm.get_min().y(), mm.get_max().y() ) )
                                    {
                                        v.y( y ) ;
                                        ret = true ;
                                    }
                                }
                                {
                                    float_t z = v.z() ;
                                    motor::string_t label_ = "z ##" + label ;
                                    if( ImGui::SliderFloat( label_.c_str(), &z, mm.get_min().z(), mm.get_max().z() ) )
                                    {
                                        v.z( z ) ;
                                        ret = true ;
                                    }
                                }
                                {
                                    float_t w = v.w() ;
                                    motor::string_t label_ = "w ##" + label ;
                                    if( ImGui::SliderFloat( label_.c_str(), &w, mm.get_min().w(), mm.get_max().w() ) )
                                    {
                                        v.w( w ) ;
                                        ret = true ;
                                    }
                                }
                                ptr->set( v ) ;
                            }
                            break ;
                            default: break ;
                            }
                        }
                    }

                    ImGui::EndGroup() ;
                    return ;
                }
            }

            // handle string
            {
                auto * ptr = dynamic_cast<motor::property::string_property_ptr_t>( p ) ;
                if ( ptr != nullptr )
                {
                    switch ( ptr->get_hint() )
                    {
                    case motor::property::editor_hint::no_edit:
                    {
                        ImGui::TextUnformatted( ptr->get().c_str() ) ;
                        if ( ImGui::IsItemClicked() )
                        {
                            ptr->set_hint( motor::property::editor_hint::edit_box ) ;
                        }
                        break ;
                    }
                    case motor::property::editor_hint::edit_box:
                    {
                        char buf[ 256 ] ;
                        size_t const s = std::min( sizeof( buf ), ptr->get().size() ) ;
                        std::memcpy( buf, ptr->get().c_str(), s ) ;
                        buf[ s ] = '\0' ;
                        if ( ImGui::InputText( label.c_str(), buf, sizeof( buf ) ) )
                        {
                            ptr->set( motor::string_t( buf ) ) ;
                        }
                        if ( ImGui::IsKeyPressed( ImGuiKey_Enter ) )
                        {
                            ptr->set_hint( motor::property::editor_hint::no_edit ) ;
                        }
                        break ;
                    }
                    default: break ;
                    }
                    return ;
                }
            }

            // handle enum
            if( auto * const ptr = dynamic_cast< motor::property::any_enum_property_ptr_t >( p ) )
            {
                if( ptr->get_hint() != motor::property::editor_hint::combo_box ) return;

                auto const [ names, count ] = ptr->get_strings();
                if( names == nullptr || count == 0 ) return;

                size_t const selected = ptr->as_index();
                char_cptrc_t preview = selected < count ? names[ selected ] : nullptr;
                if( ImGui::BeginCombo( label.c_str(), preview ) )
                {
                    for( size_t n = 0; n < count; ++n )
                    {
                        if( names[ n ] == nullptr ) continue;

                        bool_t const is_selected = selected == n;
                        if( ImGui::Selectable( names[ n ], is_selected ) && !is_selected )
                        {
                            ptr->set_by_index( n );
                            ret = true;
                        }
                        if( is_selected ) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
            }
        } ) ;
    }
    ImGui::EndGroup() ;

    return ret ;
}