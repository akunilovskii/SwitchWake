#include "ui.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SYNTHESIS_H

namespace wake {
namespace {
using Color = uint32_t;
constexpr Color rgb(unsigned hex) {
    return 0xff000000 | ((hex & 255) << 16) | (hex & 0xff00) | (hex >> 16);
}
constexpr Color Ink = rgb(0x101F34), Mint = rgb(0x4DECBD), Teal = rgb(0x006F57);
constexpr Color Muted = rgb(0x4B5C71), Pale = rgb(0xEFF7F5), White = rgb(0xFFFFFF);
constexpr Color Red = rgb(0xAC3540), Rule = rgb(0xCFDFDD), Light = rgb(0xB9CCD9);
constexpr int Rail = 370, Left = 426, Right = 1224, Span = Right - Left;
constexpr float Pi = 3.14159265f;

size_t nextChar(const std::string& text, size_t pos, unsigned& cp) {
    unsigned char byte = text[pos++];
    if (byte < 128) {cp = byte; return pos;}
    unsigned n = byte < 224 ? 1 : byte < 240 ? 2 : 3;
    cp = byte & (63 >> n);
    while (n-- && pos < text.size()) cp = cp * 64 + (text[pos++] & 63);
    return pos;
}
} // namespace

struct Canvas {
    FT_Library library{};
    FT_Face face{};
    uint32_t* buf = nullptr;
    unsigned stride = 0;
    void blend(int x, int y, Color color, int alpha) {
        if (unsigned(x) >= Width || unsigned(y) >= Height || alpha <= 0) return;
        uint32_t& dest = buf[stride*y+x];
        if (alpha >= 255) {dest = color; return;}
        const unsigned a = alpha, b = 256 - a;
        uint32_t rb = (((color & 0xff00ff) * a + (dest & 0xff00ff) * b) >> 8) & 0xff00ff;
        uint32_t g = (((color & 0xff00) * a + (dest & 0xff00) * b) >> 8) & 0xff00;
        dest = 0xff000000 | rb | g;
    }
    void rect(int x, int y, int w, int h, int r, Color c) {
        for (int row = 0; row < h; ++row) {
            float dy = std::max(0.f, float(r) - std::min(row,h-1-row) - .5f);
            float inset = r - std::sqrt(std::max(0.f, float(r*r) - dy*dy));
            int d = int(inset);
            std::fill_n(buf + (row+y)*stride+x+d+1, std::max(0,w-2*d-2), c);
            int opacity = int((d+1-inset)*255);
            blend(x+d,y+row,c,opacity);
            blend(x+w-d-1,y+row,c,opacity);
        }
    }
    void dot(int x, int y, int r, Color c) {rect(x-r,y-r,r*2,r*2,r,c);}
    void stroke(float ax,float ay,float bx,float by,float width, Color c) {
        float dx = bx-ax, dy = by-ay;
        float length = dx*dx+dy*dy;
        if (length < 0.001f) return;
        float radius = width/2;
        for (int y = int(std::min(ay,by)-radius-1); y <= std::max(ay,by)+radius+1; ++y)
            for (int x = int(std::min(ax,bx)-radius-1); x <= std::max(ax,bx)+radius+1; ++x) {
                const float t = std::clamp(((x-ax)*dx+(y-ay)*dy)/length,0.f,1.f);
                const float u = x-ax-t*dx, v = y-ay-t*dy;
                blend(x,y,c,int((radius+.5f-std::sqrt(u*u+v*v))*255));
            }
    }
    void arc(int cx,int cy,int radius,int start,int end,float w,Color c) {
        float angle = start*Pi/180;
        float x = cx + radius*std::cos(angle), y = cy + radius*std::sin(angle);
        int steps = std::max(1,(end-start+5)/6);
        for (int i = 1; i <= steps; ++i) {
            angle = (start+(end-start)*float(i)/steps)*Pi/180;
            float nx = cx + radius*std::cos(angle), ny = cy + radius*std::sin(angle);
            stroke(x,y,nx,ny,w,c);
            x=nx; y=ny;
        }
    }
    int glyphs(const std::string& s, int size, bool bold, int x, int baseline, Color color) {
        FT_Set_Pixel_Sizes(face,0,size);
        int start = x;
        for (size_t i = 0; i < s.size();) {
            unsigned cp;
            i = nextChar(s,i,cp);
            if (FT_Load_Char(face,cp,FT_LOAD_DEFAULT)) continue;
            auto g = face->glyph;
            if (bold) FT_GlyphSlot_Embolden(g);
            if (color && !FT_Render_Glyph(g,FT_RENDER_MODE_NORMAL)) {
                for (unsigned y=0; y<g->bitmap.rows; ++y)
                    for (unsigned col=0; col<g->bitmap.width; ++col)
                        blend(x+g->bitmap_left+col,baseline-g->bitmap_top+y,color,
                              g->bitmap.buffer[y*g->bitmap.pitch+col]);
            }
            x += (g->advance.x + 32) >> 6;
        }
        return x-start;
    }
    int width(const std::string& s, int size, bool bold=false) {return glyphs(s,size,bold,0,0,0);}
    void label(int x, int baseline, const std::string& s, int size, Color color, bool bold=false, int limit=0) {
        if (limit) {
            while (size > 17 && width(s,size,bold) > limit) size--;
            if (width(s,size,bold) > limit) {
                std::string fit;
                unsigned cp;
                for (size_t i=0; i<s.size();) {
                    i = nextChar(s,i,cp);
                    if (width(s.substr(0,i)+"...",size,bold) > limit) break;
                    fit = s.substr(0,i);
                }
                glyphs(fit+"...",size,bold,x,baseline,color);
                return;
            }
        }
        glyphs(s,size,bold,x,baseline,color);
    }
    int paragraph(int x,int y,const std::string& s,int size,int limit,int leading,Color color) {
        std::string line;
        for (size_t start=0; start<=s.size();) {
            size_t end = s.find_first_of(" \n",start);
            auto word = s.substr(start,end-start);
            std::string trial = line.empty() ? word : line+" "+word;
            if (!line.empty() && width(trial,size)>limit) {
                label(x,y,line,size,color,false,limit);
                y += leading;
                line = word;
            } else line = trial;
            if (end == std::string::npos || s[end] == '\n') {
                label(x,y,line,size,color,false,limit);
                y += leading;
                line.clear();
            }
            if (end == std::string::npos) break;
            start = end+1;
        }
        return y;
    }
    void key(int x,int y,const std::string& s,Color fill,Color ink) {
        dot(x,y,17,fill);
        label(x-width(s,20,true)/2,y+7,s,20,ink,true);
    }
    void illustration(bool connected) {
        constexpr Color dark = rgb(0x183647), line = rgb(0x2B5661);
        dot(185,340,137,dark);
        for (auto radius : {112,133}) arc(185,340,radius,0,360,1.1f,line);
        // A gamepad with two rounded grips, a d-pad, buttons and wake waves.
        for (int sign : {-1,1}) {
            stroke(185+sign*67,340,185+sign*84,404,58,White);
            stroke(185+sign*67,340,185+sign*84,404,46,Ink);
        }
        rect(82,299,206,87,42,White);
        rect(88,305,194,75,36,Ink);
        for (int sign : {-1,1}) stroke(185+sign*70,352,185+sign*82,400,37,Ink);
        stroke(111,340,143,340,9,Mint);
        stroke(127,324,127,356,9,Mint);
        for (int sign : {-1,1}) {
            dot(243+sign*14,340,6,Mint);
            dot(243,340+sign*14,6,White);
        }
        for (int sign : {-1,1}) dot(185+sign*9,357,3,Light);
        for (int i=0;i<3;++i) arc(185,291,19+i*17,224,316,5,connected || i==0 ? Mint : rgb(0x4C9587));
        dot(185,287,4,Mint);
    }
};

Canvas* makeCanvas(const void* font,size_t length) {
    auto* c = new Canvas();
    if (FT_Init_FreeType(&c->library) ||
        FT_New_Memory_Face(c->library,static_cast<const FT_Byte*>(font),length,0,&c->face)) {
        closeCanvas(c);
        return nullptr;
    }
    return c;
}

void closeCanvas(Canvas* c) {
    if (!c) return;
    if (c->face) FT_Done_Face(c->face);
    if (c->library) FT_Done_FreeType(c->library);
    delete c;
}

std::vector<Hit> render(Canvas& c, uint32_t* pixels, unsigned stride, const View& v) {
    c.buf=pixels; c.stride=stride;
    std::vector<Hit> hits;
    for (int row=0;row<Height;++row) std::fill_n(pixels+row*stride,Width,White);
    c.rect(0,0,Rail,Height,0,Ink);
    c.rect(38,48,56,56,14,Mint);
    c.arc(66,78,15,-45,225,4.5f,Ink);
    c.stroke(66,68,66,79,4.5f,Ink);
    c.arc(66,72,13,235,305,2.5f,Ink);
    c.label(109,87,"SwitchWake",33,White,true,232);
    c.label(38,147,v.t("Wake your Switch with","Пробуждение Switch"),23,Light,false,305);
    c.label(38,178,v.t("a Bluetooth controller","с Bluetooth-геймпада"),23,Light,false,305);
    c.illustration(v.page == Page::Scan || v.page == Page::Review || v.state.mode == Mode::Enabled);
    c.rect(38,554,294,1,0,rgb(0x344D61));
    c.label(38,601,std::string("SwitchWake  ")+Version,20,Light);
    c.rect(38,628,154,54,14,rgb(0x223E53));
    c.key(67,655,"X",White,Ink);
    c.label(96,663,v.t("Русский","English"),21,White,true,86);
    hits.push_back({38,628,154,54,Choice::Language,-1});
    const bool warning=v.page==Page::Failure || (v.page==Page::Home && v.state.issue!=Problem::None);
    c.label(Left,72,v.heading(),23,warning ? Red : Teal,true);
    if ((v.page==Page::Home && !v.managed() && !warning) || v.page==Page::Prepare ||
        v.page==Page::Scan || v.page==Page::List || v.page==Page::Review) {
        int step=(v.page==Page::Scan || v.page==Page::List)?2:v.page==Page::Review?3:1;
        for (int n=0;n<3;++n) c.rect(Right-155+54*n,57,47,8,4,n<step?Teal:Rule);
    }
    c.label(Left,142,v.title(),44,Ink,true,Span);
    int bottom=c.paragraph(Left,192,v.instructions(),24,Span,33,Muted);
    int rowY=std::max(270,bottom+10);
    if (v.page==Page::Review || v.page==Page::Scan || v.page==Page::Confirm ||
        (v.page==Page::Home && !v.managed() && !warning) || v.page==Page::Prepare) {
        c.rect(Left,rowY,Span,100,20,Pale);
        std::string line1,line2;
        if (v.page==Page::Scan) {
            line1=v.nearby.devices.empty() ? v.t("Searching nearby","Идёт поиск") :
                v.t("Public devices found: ","Найдено устройств с публичным адресом: ") + std::to_string(v.nearby.devices.size());
            line2=std::to_string(v.remaining)+v.t(" s remaining"," с до завершения");
            c.arc(Right-54,rowY+50,27,0,360,5,Rule);
            c.arc(Right-54,rowY+50,27,-90,-90+int(360*v.remaining/16),5,Teal);
        } else if (v.page==Page::Confirm || v.page==Page::Review) {
            line1=(v.page==Page::Review && !v.picked.name.empty())?v.picked.name:v.t("Controller","Геймпад");
            line2=display(v.page==Page::Review?v.picked.address:v.state.peer);
        } else {
            line1=v.t("Ready to set up","Можно начать настройку");
            line2=v.t("Bluetooth driver and MissionControl verified","Драйвер Bluetooth и MissionControl проверены");
            c.dot(Right-54,rowY+50,22,Teal);
            c.stroke(Right-64,rowY+50,Right-57,rowY+57,4,White);
            c.stroke(Right-57,rowY+57,Right-44,rowY+43,4,White);
        }
        c.label(Left+26,rowY+42,line1,25,Ink,true,Span-130);
        c.label(Left+26,rowY+77,line2,21,Muted,false,Span-130);
        rowY+=122;
    } else if (v.page==Page::Done || v.page==Page::Failure) {
        if (!v.backup.empty()) {
            c.label(Left,rowY+15,v.t("Backup folder","Папка резервной копии"),20,Teal,true);
            c.label(Left,rowY+47,v.backup,21,Muted,false,Span);
            rowY+=79;
        } else if (v.detail && v.page==Page::Failure) {
            char code[24];
            std::snprintf(code,sizeof(code),"0x%08X",v.detail);
            c.label(Left,rowY+15,code,22,Muted);
            rowY+=55;
        }
    }
    auto rows = v.rows();
    const int count=int(rows.size());
    int visible=std::max(1,std::min(count,(630-rowY)/83));
    int top=std::clamp(v.selected-visible+1,0,count-visible);
    if (count>visible) {
        auto fraction=std::to_string(v.selected+1)+" / "+std::to_string(count);
        c.label(Right-c.width(fraction,20),rowY-13,fraction,20,Muted);
    }
    for (int i=top;i<top+visible;++i,rowY+=83) {
        const Row& row=rows[i];
        bool focus=i==v.selected;
        Color accent=row.destructive?Red:Teal;
        auto fg=focus?White:(row.destructive?Red:Ink);
        c.rect(Left,rowY,Span,73,16,focus?accent:Rule);
        if (!focus) c.rect(Left+2,rowY+2,Span-4,69,14,White);
        int x=Left+24;
        c.label(x,rowY+(row.note.empty()?45:32),row.label,24,fg,true,Span-100);
        if (!row.note.empty()) c.label(x,rowY+58,row.note,19,focus?White:Muted,false,Span-95);
        if (focus) c.key(Right-41,rowY+36,"A",White,accent);
        else {
            c.stroke(Right-44,rowY+29,Right-37,rowY+36,3,Muted);
            c.stroke(Right-37,rowY+36,Right-44,rowY+43,3,Muted);
        }
        hits.push_back({Left,rowY,Span,73,row.action,i});
    }
    c.rect(Left,631,Span,1,0,Rule);
    c.key(Left+17,673,"A",Ink,White);
    c.label(Left+46,681,v.t("Select","Выбрать"),22,Ink);
    bool canGoBack = v.page!=Page::Home && v.page!=Page::Done &&
        !(v.page==Page::Failure && (v.problem==Problem::Rollback || v.problem==Problem::Power || v.problem==Problem::ScanStop));
    if (canGoBack) {
        c.key(Left+230,673,"B",Ink,White);
        c.label(Left+259,681,v.t("Back","Назад"),22,Ink);
        hits.push_back({Left+200,640,180,70,Choice::Back,-1});
    }
    c.key(Right-110,673,"+",Ink,White);
    c.label(Right-80,681,v.t("Exit","Выход"),22,Ink);
    hits.push_back({Right-140,640,140,70,Choice::Exit,-1});
    return hits;
}
} // namespace wake
