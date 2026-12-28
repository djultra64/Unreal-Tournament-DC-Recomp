#include "options.h"
#include "typography.h"
#include "dream/render/display_list.h"
#include <SDL3/SDL.h>

#include <cmath>
#include <string_view>

namespace utdc::native {
namespace {
using namespace dream::render;
using type::Font;
using controls::Action;
using controls::Device;
using Color = std::uint32_t;
using Text = std::string_view;
constexpr Color white = 0xffe6e6e8u, amber = 0xffffbf52u, silver = 0xffb8baca;
constexpr auto layer = static_cast<unsigned>(ListType::Translucent);

void label(Frame& f, Text s, float x, float y, float h, Color color, float align = .5f,
           float maxWidth = 580, Font font = Font::Small) {
    float w = type::width(font,s,h);
    if (w > maxWidth) {
        h *= maxWidth/w;
        w = maxWidth;
    }
    type::text(f,font,s,x-w*align,y,h,color);
}

// Untextured triangle strips in the same coordinate system as the menu.
// The controller is drawn at output resolution without a bitmap or font file.
struct Art {
    Frame& f;
    float z = 3.f;

    void quad(float x1,float y1,float x2,float y2,float x3,float y3,float x4,float y4,
              Color top, Color bottom) {
        Polygon p;
        p.pcw=0x828c0112; p.isp=0x84000000; p.tsp=0x94900000;
        p.count=4;
        p.first=static_cast<unsigned>(f.vertices.size());
        z += .01f;
        f.vertices.insert(f.vertices.end(), {{x1,y1,z,0,0,top},{x2,y2,z,0,0,top},
                                            {x3,y3,z,0,0,bottom},{x4,y4,z,0,0,bottom}});
        f.lists[layer].push_back(p);
        f.max_z = std::max(f.max_z,z);
        ++f.strips;
    }
    void line(float x, float y, float w, float h, Color c) {
        quad(x,y,x+w,y,x,y+h,x+w,y+h,c,c);
    }
    void disc(float x, float y, float r, Color a, Color b) {
        Polygon p;
        p.pcw=0x828c0112; p.isp=0x84000000; p.tsp=0x94900000;
        p.first=static_cast<unsigned>(f.vertices.size());
        z += .01f;
        for (int i=0;i<=16;++i) {
            const float t = float(i)*.19634954f;
            const float dx=r*std::cos(t),dy=r*std::sin(t);
            f.vertices.push_back({x-dx,y-dy,z,0,0,a});
            f.vertices.push_back({x-dx,y+dy,z,0,0,b});
        }
        p.count=34;
        f.lists[layer].push_back(p);
        f.max_z = std::max(f.max_z,z);
        ++f.strips;
    }
};

void controller_art(Frame& f) {
    using namespace controls;
    Art a{f};
    constexpr Color edge = 0xffb1b6cd, low = 0xff303449, black = 0xff0c0c1a, steel = 0xff686f85;
    for (int side : {-1,1}) {
        const float d = float(side);
        auto X = [d](float x){return 320+d*x;};
        a.disc(X(85),111,22,edge,low);
        a.line(X(85)-27,103,54,16,black);
        a.line(X(85)-25,104,50,4,steel);
        a.quad(X(45),135,X(125),139,X(97),259,X(152),242,edge,low);
        a.disc(X(125),251,28,steel,black);
        a.quad(X(51),155,X(124),151,X(100),261,X(151),246,steel,low);
        a.disc(X(80),159,52,edge,steel);
    }
    a.quad(232,110,408,110,238,210,402,210,edge,steel);
    a.quad(248,114,392,114,263,219,377,219,0xff8e95aa,low);
    for (float x : {296.f,344.f}) {
        a.line(x-9,148,18,8,black);
        a.line(x-8,148,16,3,low);
    }
    a.disc(320,130,11,black,steel);
    a.disc(320,130,8,0xff3866aa,black);
    a.line(316,129,8,2,amber);
    for (float x : {241.f,367.f}) {
        const float y=x<300 ? 153.f : 207.f;
        a.disc(x,y,28,steel,low);
        a.disc(x,y,23,black,steel);
        a.disc(x,y-2,18,0xff575c6b,black);
        a.disc(x,y-3,14,0xff222533,low);
    }
    a.disc(273,207,24,low,steel);
    a.line(254,200,38,14,black);
    a.line(266,188,14,38,black);
    a.line(256,201,34,10,low);
    a.line(268,190,10,34,low);
    auto button = [&](float x,float y,Color ink, Text name){
        a.disc(x,y,12,low,black);
        a.disc(x,y-1,10,steel,black);
        label(f,name,x,y-9,16,ink);
    };
    button(405,130,amber,"Y");
    button(428,153,0xffff7268,"B");
    button(382,153,0xff71cdff,"X");
    button(405,176,0xff85ff9c,"A");

    auto legend = [&](int side,int row,Text tag,Text title) {
        const float x=side<0 ? 155.f : 485.f;
        const float y=86+float(row)*29;
        label(f,title,x,y,17,white,side<0 ? 1.f:0.f,139);
        label(f,tag,x+float(side<0 ? 20:-20),y,15,amber,.5f,30);
    };
    auto bound = [&](int side,int row,int buttonCode,Text tag){
        const auto& pad = activeBindings.pad;
        const auto it = std::find(pad.begin(),pad.end(),buttonCode);
        legend(side,row,tag,it==pad.end() ? "-" : action_label(Action(it-pad.begin())));
    };
    bound(-1,0,trigger_left,"LT");
    bound(-1,1,SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,"LB");
    legend(-1,2,"LS",activeBindings.right_move ? "Aim" : "Move");
    bound(-1,3,SDL_GAMEPAD_BUTTON_START,"Start");
    legend(-1,4,"RS",activeBindings.right_move ? "Move" : "Aim");
    bound(1,0,trigger_right,"RT");
    bound(1,1,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,"RB");
    bound(1,2,SDL_GAMEPAD_BUTTON_NORTH,"Y");
    bound(1,3,SDL_GAMEPAD_BUTTON_WEST,"X");
    bound(1,4,SDL_GAMEPAD_BUTTON_EAST,"B");
    bound(1,5,SDL_GAMEPAD_BUTTON_SOUTH,"A");
}

std::pair<Text,std::string> option(const Editor& e,int i) {
    if (e.page == Page::Video) {
        const auto& s=e.settings;
        switch (i) {
            case 0: return {"Resolution",std::to_string(s.height*(s.wide?16:4)/(s.wide?9:3))+
                                        " x "+std::to_string(s.height)};
            case 1: return {"Aspect Ratio",s.wide ? "16:9" : "4:3"};
            case 2: return {"Frame Rate",s.fps=="original"?"Original":s.fps=="60"?"60 FPS":"Unlocked"};
            case 3: return {"Display Mode",s.fullscreen ? "Fullscreen" : "Windowed"};
            case 4: return {"VSync",s.vsync ? "On" : "Off"};
            case 5: return {"Practice Bots",s.bots<0 ? "Game Default" : std::to_string(s.bots)};
            case 6: return {"Unlock All",s.unlock ? "On" : "Off"};
            default: return {"Start Game",s.quick ? "Babylon" : "Main Menu"};
        }
    }
    if (i<e.actions())
        return {controls::action_label(Action(i)),e.capture && i==e.row ? "..." :
                controls::binding_label(e.bindings,e.device(),Action(i))};
    const bool pad=e.page==Page::Pad;
    if (i==e.actions()) return {pad?"Stick Sensitivity":"Mouse Sensitivity",
        std::to_string(pad?e.bindings.stick_sensitivity:e.bindings.mouse_sensitivity)+"%"};
    if (i==e.rows()-1) return {"Reset Defaults",""};
    if (e.strength_row(i)) return {"Vibration Strength",std::to_string(e.bindings.rumble)+"%"};
    if (e.test_row(i)) return {"Test Vibration",""};
    if (!pad && i==e.actions()+2) return {"Slope Look",e.bindings.slope_look?"On":"Off"};
    if (!pad) return {"Invert Mouse",e.bindings.mouse_y < 0?"On":"Off"};
    if (i==e.actions()+3) return {"Dead Zone", std::to_string(e.bindings.deadzone)+"%"};
    if (i==e.actions()+4) return {"Layout",e.settings.dual?"Dual Stick":"Classic"};
    if (i==e.actions()+1) return {"Move Stick",e.bindings.right_move?"Right":"Left"};
    return {"Invert Aim",e.settings.invert?"On":"Off"};
}

Text hint(const Editor& e) {
    if (e.capture) return e.page==Page::Pad ? "Press a button or trigger. Back cancels." :
                                             "Press a key or mouse button. Esc cancels.";
    if (e.row>=e.rows()) return e.row==e.rows()?"Save changes and return":"Discard changes";
    if (e.page==Page::Video) {
        constexpr std::array hints{"Set rendering resolution","16:9 expands the view horizontally",
            "Choose a frame rate","Switch between fullscreen and windowed",
            "Sync to the display to prevent tearing",
            "Initial bot count in Game Setup","Open practice maps and tournaments",
            "Choose where to start next time"};
        return hints[e.row];
    }
    if (e.page==Page::Pad && e.row==e.actions()+4 && controls::match_locked())
        return "Change the layout from Main Menu";
    if (e.strength_row(e.row)) return e.bindings.rumble ?
        "Also enable Vibration in Miscellaneous" : "Vibration is off for all controllers";
    if (e.test_row(e.row)) return e.test_hint && SDL_GetTicks()<e.test_until ?
        e.test_hint : "Try this strength before saving";
    if (e.row<e.actions() && !e.can_capture()) return "Rebind this device from Main Menu";
    if (e.page==Page::Pad && !e.settings.dual && e.row<e.actions())
        return "Select Dual Stick below to use these bindings";
    if (e.row<e.actions()) return "Select an action to change its binding";
    if (e.row==e.rows()-1) return "Restore the default controls";
    if (e.page==Page::Keys && e.row==e.actions()+2) return "Match the view to the ground as you move";
    return "Use Left and Right to adjust";
}

void draw_page(Frame& f,const Editor& e) {
    if (e.page == Page::Quit) {
        label(f,"Quit to desktop?",320,191,29,white,.5f,500,Font::Body);
        label(f,"No",258,248,26,e.row==0?amber:white,.5f,104,Font::Body);
        label(f,"Yes",382,248,26,e.row==1?amber:white,.5f,104,Font::Body);
        label(f,e.row==1?"Exit Unreal Tournament":"Return to Main Menu",12,430,17,white,0,400);
        return;
    }
    const bool video=e.page==Page::Video;
    label(f,video?"Video & Game":e.page==Page::Pad?"Button Bindings":"Keyboard & Mouse",
          320,31,34,amber,.5f,533,Font::Title);
    const int first=e.first;
    const int last=std::min(first+Editor::visible,e.rows());
    const float size = video?23.f:20.f;
    const float top = float(e.top()), dy=float(e.step());
    const auto color = [&](int i){return i==e.row?amber:white;};
    if (e.row<e.rows()) {
        const float y=top+float(e.row-first)*dy;
        Art a{f};
        a.line(65,y-2,510,size+4,0x99363773);
        a.line(65,y-2,3,size+4,amber);
        a.line(572,y-2,3,size+4,amber);
    }
    for (int i=first; i<last; ++i) {
        const auto [name,value]=option(e,i);
        const float y=top+float(i-first)*dy;
        if (value.empty()) label(f,name,320,y,size,color(i),.5f,435,Font::Body);
        else {
            label(f,name,301,y,size,color(i),1,215,Font::Body);
            label(f,value,428,y,size,color(i),.5f,184,Font::Body);
            if (e.row==i && i>=e.actions() && !(e.page==Page::Pad && i==e.actions()+4 && controls::match_locked())) {
                label(f,"<",324,y,size,amber);
                label(f,">",538,y,size,amber);
            }
        }
    }
    if (!video) label(f,std::to_string(e.row<e.rows()?e.row+1:e.rows())+" / "+
                        std::to_string(e.rows()),536,365,17,silver);
    label(f,"Accept",252,390,24,color(e.rows()),.5f,130,Font::Body);
    label(f,"Cancel",389,390,24,color(e.rows()+1),.5f,130,Font::Body);
    label(f,hint(e),12,430,17,white,0,410);
}

void footer(Frame& f) {
    const bool gamepad=controls::method()==Device::Gamepad;
    label(f,gamepad?"A":"Enter",442,430,17,amber,.5f,53);
    label(f,"Select",494,430,17,white,.5f,58);
    label(f,gamepad?"B":"Esc",550,430,17,amber);
    label(f,"Back",597,430,17,white);
}
} // namespace

void Editor::draw(Frame& frame, Screen shown) const {
    const bool editing = page != Page::None && shown.page == screen.page;
    const bool optionsPage = shown.name==options;
    const bool padPage = shown.name==controller;
    const bool mainPage = shown.name==mainMenu;
    const bool ready=type::begin(frame);
    if (shown.page && (ready || mainPage)) {
        auto& list=frame.lists[layer];
        // Both front end and pause draw this strip. Only the front end
        // uses a header image. Pause draws the player number as glyphs.
        const auto strip=std::find_if(list.begin(),list.end(),[&](const Polygon& p){
            return p.count==4 && p.tsp==0x2c9024dbu && frame.vertices[p.first].y>=422;
        });
        const float footerY=strip==list.end() ? 0 : frame.vertices[strip->first].y;
        const bool parent=footerY==422 && ready;
        // The footer slides out before the main labels fade. Follow the
        // stock row's opacity even when the small footer font is gone.
        if ((mainPage && !editing) || (parent && (optionsPage || padPage || mainPage))) {
            Color quitColor=0;
            const bool padFocus=padPage && shown.selected==presetId;
            const bool newFocus=optionsPage && destination(shown)!=Page::None;
            const bool quitFocus=mainPage && shown.selected==homepageId;
            // Retain the animated background, footer strip and native widgets.
            std::erase_if(list,[&](const Polygon& p) {
                if (p.count!=4) return false;
                const auto& v=frame.vertices[p.first];
                if (v.z<1 || v.z>100) return false;
                if (p.tsp==0x2c9024dbu && v.y==footerY) return false;
                if (v.y>=419) return editing || padFocus || newFocus || quitFocus ||
                                      (!mainPage && v.x>=450);
                if (editing) return !(page==Page::Quit && v.y<74);
                if (v.y<74) return false;
                if (mainPage) {
                    if (v.y!=271 || !type::glyph(frame,p)) return false;
                    quitColor=v.base;
                    return true;
                }
                if (padPage) {
                    if (p.tsp==0x2c9024dbu) return false;
                    return v.y<305 || (v.y==310 && v.x<310);
                }
                return (v.y==240 || v.y==275) && type::glyph(frame,p);
            });
            if (editing) draw_page(frame,*this);
            else if (mainPage) {
                if (quitColor) label(frame,"Quit Game",320,271,25,quitColor,.5f,425,Font::Body);
                if (parent && quitFocus) label(frame,"Exit to desktop",12,430,17,white,0,400);
            } else if (padPage) {
                controller_art(frame);
                label(frame,"Button Bindings",211,310,18,padFocus?amber:white,.5f,204);
                if (padFocus) label(frame,"Change buttons, sticks and vibration",12,430,17,white,0,400);
            } else {
                label(frame,"Keyboard & Mouse",320,240,25,shown.selected==keyboardId?amber:white,.5f,490,Font::Body);
                label(frame,"Video & Game",320,275,25,shown.selected==videoId?amber:white,.5f,490,Font::Body);
                if (newFocus) label(frame,shown.selected==keyboardId?"Set keys and mouse controls":
                    "Video, startup and practice settings",12,430,17,white,0,400);
            }
            if (!mainPage || editing || (parent && quitFocus)) footer(frame);
        }
        if (footerY && ready && controls::method()==Device::Keyboard) {
            // Only substitute the two stock footer icons. Preserve the
            // original context-sensitive action text on all other pages.
            std::array<float, 2> anchors{};
            std::erase_if(list,[&](const Polygon& p) {
                if (p.count!=4 || p.tsp!=0x949004c9u) return false;
                const auto& v=frame.vertices[p.first];
                if (v.y!=footerY+10 || v.z<1 || (v.x!=455 && v.x!=555)) return false;
                anchors[v.x==555]=v.x;
                return true;
            });
            for (int i : {0,1})
                if (anchors[i]) label(frame,i?"Esc":"Enter",anchors[i]+15,footerY+8,16,amber,1,42);
        }
    }
    type::finish(frame);
}
} // namespace utdc::native
