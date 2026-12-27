#include "rec.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <unordered_map>

namespace rec {
namespace {
using Color=unsigned;
constexpr Color ink=0xffffff, sub=0xb8bcbf, blue=0x66c0f4, coral=0xff6577, bg=0x191e26,
                deep=0x0e141b, card=0x232932, stroke=0x363e48, dim=0x3d4450, selectedFill=0x1767bb,
                accentBlue=0x1a9fff, bodyText=0xdcdedf;
struct Glyph {int x,y,w,h,step;std::vector<unsigned char> data;};
using Font=std::unordered_map<unsigned,Glyph>;
const Font& font(){
    static const Font glyphs=[](){
        Font f;
        std::ifstream in(app_directory()/"ui/type.bin",std::ios::binary);
        unsigned char header[11];
        while(in.read(reinterpret_cast<char*>(header),sizeof(header))){
            int code=header[0]+header[1]*256, size=header[4]+header[5]*256;
            auto& g=f[size*65536+code];
            g.x=static_cast<signed char>(header[6]);g.y=static_cast<signed char>(header[7]);
            g.w=header[8];g.h=header[9];g.step=header[10];g.data.resize(g.w*g.h);
            if(!in.read(reinterpret_cast<char*>(g.data.data()),g.data.size()))
                throw std::runtime_error("Invalid FrameORec font");
        }
        if(f.empty())throw std::runtime_error("Missing FrameORec ui/type.bin");
        return f;
    }();
    return glyphs;
}
const Glyph& glyph(int size,unsigned code) {
    auto& all=font();
    auto found=all.find(size*65536+code);
    return found!=all.end()?found->second:all.at(size*65536+'?');
}
std::vector<unsigned> unpack(const std::string& str){
    std::vector<unsigned> result;
    for(std::size_t i=0;i<str.size();){
        unsigned c=static_cast<unsigned char>(str[i++]);
        int more=c<128?0:c<224?1:c<240?2:3;
        if(more) c&=127>>(more+1);
        while(more-- && i<str.size())c=c*64+(str[i++]&63);
        result.push_back(c<65536?c:'?');
    }
    return result;
}
struct Canvas {
    Image& im;
    std::vector<Zone>& zones;
    int hover;
    Language lang=Language::ru;
    void pixel(int x,int y,Color color,int alpha=255){
        if(x<0||x>=im.width||y<0||y>=im.height||alpha<=0)return;
        auto p=im.pixel(x,y);
        if(alpha>=255||!p[3]) {
            p[0]=color>>16;p[1]=(color>>8)&255;p[2]=color&255;p[3]=static_cast<unsigned char>(alpha);
        } else {
            for(int i=0;i<3;i++)p[i]=(p[i]*(255-alpha)+((color>>(16-i*8))&255)*alpha)/255;
            p[3]=std::max(int(p[3]),alpha);
        }
    }
    void framedBox(int x,int y,int w,int h,int radius,Color fill,Color border=0){
        if(w<=0||h<=0)return;
        radius=std::min({radius,w/2,h/2});
        int previous=radius;
        for(int j=0;j<h;++j){
            int d=radius-std::min(j,h-1-j);
            int pad=d>0?int(std::lround(radius-std::sqrt(radius*radius-(d-.5f)*(d-.5f)))):0;
            int edge=std::max(1,previous-pad);
            if(j>h/2 && pad>previous && border)
                for(int i=previous;i<pad;i++){
                    pixel(x+i,y+j-1,border);pixel(x+w-i-1,y+j-1,border);
                }
            for(int i=pad;i<w-pad;++i)
                pixel(x+i,y+j,border && (!j||j==h-1||i<pad+edge||i>=w-pad-edge)?border:fill);
            previous=pad;
        }
    }
    void box(int x,int y,int w,int h,int radius,Color fill){
        if(w<=0||h<=0)return;
        radius=std::min({radius,w/2,h/2});
        // Only the four corners need subpixel coverage.
        for(int j=0;j<h;++j){
            const float dy=radius-.5f-std::min(j,h-1-j);
            const int inset=dy>0?radius:0;
            for(int i=0;i<inset;++i){
                const float dx=radius-.5f-i;
                const int a=int(255*std::clamp(radius+.5f-std::sqrt(dy*dy+dx*dx),0.f,1.f));
                pixel(x+i,y+j,fill,a);
                pixel(x+w-1-i,y+j,fill,a);
            }
            for(int i=inset;i<w-inset;++i)pixel(x+i,y+j,fill);
        }
    }
    void disc(int cx,int cy,int r,Color color){
        for(int y=-r;y<=r;++y)for(int x=-r;x<=r;++x)
            pixel(cx+x,cy+y,color,int(255*std::clamp(r+.5f-std::sqrt(float(x*x+y*y)),0.f,1.f)));
    }
    void line(int x,int y,int a,int b,Color color,int thickness=2){
        int n=std::max({std::abs(a-x),std::abs(b-y),1});
        for(int i=0;i<=n;++i)disc(x+(a-x)*i/n,y+(b-y)*i/n,thickness/2,color);
    }
    // Return the left edge so the next label can sit beside a right-aligned timer.
    int label(int x,int y,const std::string& str,int size,Color color=ink,int align=0,int bound=960,
              int extra=0,int digitWidth=0){
        auto codes=unpack(str);
        auto advance=[&](unsigned c,const Glyph& g){
            return (digitWidth && c>='0' && c<='9'?digitWidth:g.step)+extra;
        };
        int w=0;
        for(auto c:codes) w+=advance(c,glyph(size,c));
        if(w>bound){
            const int end=glyph(size,8230).step;
            while(!codes.empty()&&w+end>bound) {
                const auto c=codes.back();
                w-=advance(c,glyph(size,c));codes.pop_back();
            }
            codes.push_back(8230);w+=end;
        }
        x-=align==1?w/2:align==2?w:0;
        const int left=x;
        for(auto code:codes){
            auto& g=glyph(size,code);
            const int step=advance(code,g),offset=(step-extra-g.step)/2;
            for(int j=0;j<g.h;++j)for(int i=0;i<g.w;++i)
                if(auto a=g.data[j*g.w+i])pixel(x+offset+i+g.x,y+j+g.y,color,a);
            x+=step;
        }
        return left;
    }
    Color rect(int id,int x,int y,int w,int h,Color fill,int radius=4,Color hoverFill=0x464d58){
        if(id)zones.push_back({id,x,y,w,h});
        if(id && id==hover) {
            if(fill==selectedFill || fill==0x166acc) fill=0x237cd2;
            else if(fill==0xc42e43) fill=0xd13447;
            else fill=hoverFill;
        }
        box(x,y,w,h,radius,fill);
        return fill;
    }
    void button(int id,int x,int y,int w,int h,const std::string& str,bool selected=false,int size=18){
        rect(id,x,y,w,h,selected?selectedFill:dim);
        label(x+w/2,y+h/2-1,str,size,selected?ink:bodyText,1,w-12);
    }
    void micIcon(int x,int y,Color color,bool off,Color cutout=0){
        box(x-6,y-16,13,22,6,color);
        // Fixed arc samples keep the same edge coverage on x87 and ARM.
        static constexpr signed char arc[][2]={
            {12,0},{11,0},{11,1},{11,2},{11,3},{10,4},{10,5},{9,6},{9,7},{8,7},
            {7,8},{6,9},{5,9},{5,9},{4,10},{3,10},{2,10},{1,10},{0,11},
            {-1,10},{-2,10},{-3,10},{-4,10},{-5,9},{-6,9},{-6,9},{-7,8},
            {-8,7},{-9,7},{-9,6},{-10,5},{-10,4},{-11,3},{-11,2},{-11,1},{-11,0},{-12,0}
        };
        for(auto [dx,dy]:arc)disc(x+dx,y+dy,1,color);
        line(x,y+11,x,y+16,color);line(x-6,y+16,x+6,y+16,color);
        if(off && cutout)line(x-15,y-15,x+14,y+14,cutout,6);
        if(off)line(x-15,y-15,x+14,y+14,sub,3);
    }
    void logo(int x,int y,int scale){
        // The tab icon's mark on a 20-unit grid. Snap the horizontal strokes
        // to whole pixels at both header sizes and smooth the angled ends.
        for(int row=0;row<20*scale;++row){
            const float v=(row+.5f)/scale;
            const float left=std::max(0.f,4.f-v)*scale;
            float right=4.75f;
            if(v<5) right=20.65f-.5f*v;
            else if(v>=7 && v<11) right=14.8f-.53f*(v-7);
            else if(v>16.4f) right-=.5f*(v-16.4f);
            // A slope of .53 at pixel midpoints needs 200 steps. Quantize once
            // per row so x87 and ARM agree on half-alpha rounding.
            constexpr int steps=200;
            const int begin=int(left*steps+.5f),end=int(right*scale*steps+.5f);
            for(int col=begin/steps;col*steps<end;++col){
                const int cover=std::min((col+1)*steps,end)-std::max(col*steps,begin);
                pixel(x+col,y+row,ink,(255*cover+steps/2)/steps);
            }
        }
        disc(x+int(15.6f*scale),y+int(15.5f*scale),int(4.45f*scale+.5f),0xff5150);
    }
    void switchTrack(int x,int y,bool on){
        box(x,y,56,32,16,on?accentBlue:dim);
        box(x+(on?24:0),y,32,32,16,ink);
    }
    void toggle(int id,int x,int y,int w,const std::string& name,bool on){
        const Color row=rect(id,x,y,w,70,card,0);
        if(id==microphone)micIcon(x+35,y+35,on?blue:sub,!on);
        else {
            box(x+24,y+17,21,36,4,sub);box(x+18,y+23,33,24,5,on?blue:sub);box(x+20,y+25,29,20,3,row);
            box(x+25,y+33,19,4,2,on?blue:sub);
        }
        label(x+68,y+34,name,20);
        switchTrack(x+w-78,y+19,on);
    }
};
std::string timer(int elapsed){
    char s[32];
    snprintf(s,sizeof s,"%02d:%02d:%02d",elapsed/3600,elapsed/60%60,elapsed%60);
    return s;
}
std::string decimal(std::string value,Language lang){
    if(lang!=Language::en)std::replace(value.begin(),value.end(),'.',',');
    return value;
}
std::string space(double gb,Language lang,bool compact=false){
    const bool tb=compact && gb>=1000.;
    char num[40];snprintf(num,sizeof num,"%.1f",tb?gb/1000.:gb);
    return (gb<0?"—":decimal(num,lang))+" "+(tb?ui::tb(lang):ui::gb(lang));
}
std::string status(const State& s,Language lang){
    switch(s.phase) {
        case Phase::starting:return ui::starting(lang);
        case Phase::recording:return ui::recording(lang);
        case Phase::finishing:return ui::saving(lang);
        case Phase::exporting:return ui::exporting(lang);
        case Phase::error:return ui::failed(lang);
        default:return ui::ready(lang);
    }
}
void primary(Canvas& c,const State& s,int x,int y,int w,int h){
    const auto lang=c.lang;
    bool stop=s.active(), cancel=s.phase==Phase::starting;
    bool enabled=!s.busy()||stop||cancel;
    const auto text=stop?ui::stop(lang):cancel?ui::cancel(lang):!enabled?ui::saving(lang):ui::start(lang);
    const Color color=c.rect(enabled?record:none,x,y,w,h,stop?0xc42e43:enabled?0x166acc:dim);
    const int center=x+w/2, mid=y+h/2;
    if(enabled){
        int dx=14;
        for(auto code:unpack(text)) dx+=glyph(24,code).step;
        dx=dx/2+6;
        if(stop||cancel) {
            c.box(center-dx-11,mid-11,22,22,5,ink);
        } else {
            c.disc(center-dx,mid,13,ink);
            c.disc(center-dx,mid,10,color);
            c.disc(center-dx,mid,6,ink);
        }
    }
    c.label(center+(enabled?19:0),mid-1,text,24,enabled?ink:sub,1,w-18);
}
void homePage(Canvas& c,App& app){
    const auto lang=c.lang;
    const auto& s=app.state;
    const auto& a=app.settings;
    const auto accent=s.active()?coral:blue;
    c.box(28,154,500,362,6,deep);
    c.box(52,179,10,10,1,accent);
    c.label(75,182,"STEAMVR",16,accent,0,180,2);
    c.label(500,182,ui::fullScreen(lang),18,sub,2);
    c.label(278,275,timer(s.elapsed),68,ink,1,458);
    const int kbps=std::array{3200,6000,10000,18000}[a.quality]*(a.width==1920?3:2)/3;
    auto detail=s.message.empty()?status(s,lang):s.message(lang);
    if(s.message.empty() && s.phase==Phase::idle && s.gb>0 && a.codec!=3) {
        int minutes=int(std::max(0.,s.gb-.27)*8000000/(kbps+160)/60/(a.mp4?2:1));
        char remaining[128];
        snprintf(remaining,sizeof remaining,ui::estimate(lang),minutes/60,minutes%60);
        detail=remaining;
    }
    c.label(278,346,detail,20,s.phase==Phase::error||s.active()?coral:bodyText,1,450);
    primary(c,s,52,414,452,78);
    c.box(548,154,384,362,5,card);
    c.toggle(microphone,548,154,384,ui::microphone(lang),a.mic);
    c.toggle(wrist,548,236,384,ui::wrist(lang),a.wrist);
    const Color folderRow=c.rect(s.busy()?none:folder,548,318,384,100,card);
    c.box(570,350,34,27,3,blue);c.box(570,345,17,8,2,blue);c.box(572,353,30,22,1,folderRow);
    c.label(620,348,ui::folder(lang),18,sub);
    c.label(620,383,a.directory.filename().empty()?"/":a.directory.filename().string(),20,ink,0,251);
    if(!s.busy()){c.line(896,360,903,367,blue);c.line(903,367,896,374,blue);}
    c.rect(qualityShortcut,548,430,384,86,card);
    c.label(570,454,ui::quality(lang),16,sub);
    const char* names[]={ui::lowest(lang),ui::low(lang),ui::medium(lang),ui::high(lang)};
    c.label(570,486,names[a.quality],22);
    char rate[40];snprintf(rate,sizeof rate,"%g",std::round(kbps/100.)/10.);
    c.label(910,483,(a.codec==3||(s.busy()&&s.encoder=="x264"))?"CRF "+std::to_string(std::array{30,26,23,19}[a.quality]):
        decimal(rate,lang)+" "+ui::mbps(lang),18,blue,2);
    for (int y:{230,312,424})c.box(570,y,340,1,0,stroke);
    c.box(28,536,904,78,5,card);
    const std::string enc=(!s.busy()||s.encoder.empty())?std::array{ui::autoIris(lang),"H.264 · Iris","HEVC · Iris","x264 · CPU"}[a.codec]:
        s.encoder=="x264"?"x264 · CPU":s.encoder=="hevc"?"HEVC · Iris":"H.264 · Iris";
    std::string values[]={a.width==1920?"1920 × 1080":"1280 × 720",std::to_string(a.fps)+" FPS",enc,space(s.gb,lang)};
    const char* labels[]={ui::resolutionLabel(lang),ui::rateLabel(lang),ui::encoderLabel(lang),ui::spaceLabel(lang)};
    for(int i=0;i<4;i++){
        int x=54+i*222;
        if(i)c.box(x-30,553,1,44,0,stroke);
        c.label(x,559,labels[i],14,sub,0,184,1);
        c.label(x,589,values[i],22,i==3?blue:ink);
    }
}
void videoPage(Canvas& c,App& app){
    const auto lang=c.lang;
    const auto& a=app.settings;
    int y=150;
    auto row=[&](const std::string& title,int id,int active,std::initializer_list<std::string> opts){
        int i=0,count=int(opts.size());
        c.label(34,y+19,title,18,bodyText);
        for(const auto& opt:opts){
            int x=254+678*i/count, x2=254+678*(i+1)/count;
            c.rect(app.state.busy()?0:id+i,x,y,x2-x-2,43,i==active?selectedFill:0x333b47,2);
            c.label((x+x2)/2-1,y+20,opt,18,i==active?ink:bodyText,1,x2-x-10);
            ++i;
        }
        y+=56;
    };
    auto seconds=[lang](int n){return std::to_string(n)+" "+ui::seconds(lang);};
    auto mb=[lang](int n){return std::to_string(n)+" "+ui::mb(lang);};
    row(ui::resolution(lang),resolution,a.width==1920?0:1,{"1080p","720p"});
    row(ui::frequency(lang),frequency,a.fps==60?0:a.fps==30?1:a.fps==24?2:3,{"60 FPS","30 FPS","24 FPS","20 FPS"});
    row(ui::codec(lang),codec,a.codec,{ui::automatic(lang),"Iris · H.264","Iris · HEVC","CPU · x264"});
    row(ui::quality(lang),quality,a.quality,{ui::minimum(lang),ui::low(lang),ui::medium(lang),ui::high(lang)});
    row(ui::keyframes(lang),keyframe,a.gop==4?2:a.gop-1,{seconds(1),seconds(2),seconds(4)});
    row(ui::cpuMode(lang),cores,a.all,{ui::game(lang),ui::cores(lang)});
    row(ui::format(lang),format,a.mp4,{ui::mkv(lang),"MKV  +  MP4"});
    row(ui::discord(lang),discord,a.discord==0?0:a.discord==20?1:a.discord==50?2:a.discord==100?3:4,
        {ui::off(lang),mb(20),mb(50),mb(100),mb(200)});
    c.label(480,610,app.state.busy()?ui::locked(lang):
        ui::notice(lang),16,blue,1);
}
void folderPage(Canvas& c,App& app){
    const auto lang=c.lang;
    const auto& b=app.browser;
    c.button(userHome,28,155,192,50,ui::homeFolder(lang));
    c.button(downloads,232,155,218,50,ui::videos(lang));
    c.button(media,462,155,194,50,ui::drives(lang));
    c.button(parent,668,155,264,50,ui::up(lang));
    c.label(34,237,b.current.string(),20,blue,0,886);
    for(int i=0;i<5 && b.first+i<int(b.entries.size());++i){
        const int y=265+51*i;
        const Color row=c.rect(entry+i,28,y,904,46,card);
        c.box(46,y+15,24,18,2,blue);c.box(46,y+12,12,5,2,blue);c.box(48,y+17,20,14,1,row);
        c.label(87,y+22,b.entries[b.first+i].filename().string(),18,ink,0,780);
        c.line(900,y+16,907,y+23,blue);c.line(907,y+23,900,y+30,blue);
    }
    if(b.entries.empty())c.label(480,377,ui::empty(lang),20,sub,1);
    c.button(previous,28,552,74,58,"←",false,26);
    c.button(next,112,552,74,58,"→",false,26);
    c.label(210,580,b.error.empty()?std::to_string(1+b.first/5)+" / "+std::to_string(std::max(1,int((b.entries.size()+4)/5))):b.error(lang),18,sub,0,332);
    if(!app.state.busy())c.button(choose,554,552,378,58,ui::choose(lang),true,20);
    else c.label(740,581,ui::wait(lang),18,sub,1);
}
}

void dashboard(App& app,Image& image) {
    std::fill(image.rgba.begin(),image.rgba.end(),0);
    app.zones.clear();
    const auto lang=app.settings.language;
    Canvas c{image,app.zones,app.hover,lang};
    c.box(0,0,dashW,dashH,12,bg);
    c.logo(32,25,2);c.label(90,43,"FrameORec",30);
    c.box(280,31,1,27,0,stroke);c.label(304,44,ui::title(lang),14,sub,0,175,2);
    for(int i=0;i<int(ui::languages.size());++i){
        c.rect(language+i,488+i*68,23,62,44,bg,0);
        if(i)c.box(484+i*68,34,1,21,0,stroke);
        c.label(519+i*68,44,ui::languages[i],18,lang==Language(i)?blue:sub,1);
    }
    const auto& s=app.state;
    auto accent=s.active()||s.phase==Phase::error?coral:blue;
    c.label(892,44,status(s,lang),18,accent,2,193);
    c.disc(915,45,6,accent==blue?accentBlue:accent);
    c.box(28,134,904,1,0,stroke);
    const char* tabs[]={ui::general(lang),ui::video(lang),ui::storage(lang),ui::fit(lang)};
    for(int i=0;i<4;i++){
        const bool current=i==int(app.page);
        c.rect(home+i,32+224*i,88,222,46,bg,0);
        if(current)c.box(32+224*i,132,222,3,0,accentBlue);
        c.label(143+224*i,107,tabs[i],20,current?ink:sub,1);
    }
    if(app.page==Page::home) homePage(c,app);
    if(app.page==Page::video) videoPage(c,app);
    if(app.page==Page::storage) folderPage(c,app);
    if(app.page==Page::fit && app.fitter) {
        auto& img=app.fitter->draw();
        for(int y=0;y<img.height;++y)for(int x=0;x<img.width;++x){
            auto p=img.pixel(x,y);
            c.pixel(24+x,172+y,(unsigned(p[0])<<16)|(unsigned(p[1])<<8)|p[2],p[3]);
        }
        c.label(699,213,ui::wrist(lang),24);
        c.label(699,267,"01",16,blue);c.label(741,267,ui::raise(lang),18);
        c.label(699,308,"02",16,blue);c.label(741,308,ui::resize(lang),18);
        c.label(741,334,ui::reposition(lang),18);
        c.label(699,378,"03",16,blue);c.label(741,378,ui::saveFit(lang),18);
        c.label(741,404,ui::saveFitEnd(lang),18);
        c.box(699,440,214,1,0,stroke);
        c.label(699,479,ui::discard(lang),16,sub);
        c.label(699,504,ui::discard2(lang),16,sub);
        c.label(699,529,ui::discard3(lang),16,sub);
    }
}
void wristPanel(App& app,Image& image) {
    std::fill(image.rgba.begin(),image.rgba.end(),0);
    app.wristZones.clear();
    const auto lang=app.settings.language;
    Canvas c{image,app.wristZones,app.wristHover,lang};
    const auto& s=app.state;
    constexpr int pad=16, gap=12, col=(wristW-2*pad)/3;
    c.box(0,0,wristW,wristH,12,bg);
    c.logo(21,16,1);
    c.label(53,25,"FrameORec",20);
    const bool red=s.active() || s.phase==Phase::error;
    c.disc(485,26,6,red?coral:accentBlue);
    int right=467;
    if(s.active())right=c.label(right,25,timer(s.elapsed),24,ink,2,142,0,15)-gap;
    c.label(right,25,status(s,lang),18,red?coral:blue,2,right-180);

    // Both text rows share the same three centers, independent of language and units.
    c.box(pad,52,3*col,82,5,card);
    auto reading=[&](int i,const char* name,const std::string& value,Color color){
        const int x=pad+col*i;
        if(i)c.box(x,68,1,50,0,stroke);
        c.label(x+col/2,72,name,16,sub,1,col-12,1);
        c.label(x+col/2,105,value,34,color,1,col-8,-1,22);
    };
    reading(0,"CPU",s.cpu<0?"—":std::to_string(s.cpu)+"%",ink);
    reading(1,ui::cpuTemp(lang),s.temp<0?"—":std::to_string(s.temp)+"°C",ink);
    reading(2,ui::spaceLabel(lang),space(s.gb,lang,true),s.gb>=0 && s.gb<2?coral:blue);

    // Center the gap between the two hit targets on the last column separator.
    constexpr int y=wristH-pad-70, split=pad+2*col;
    primary(c,s,pad,y,2*col-gap/2,70);
    const Color row=c.rect(microphone,split+gap/2,y,col-gap/2,70,card,4,stroke);
    const bool mic=app.settings.mic;
    c.micIcon(split+46,y+35,mic?blue:sub,!mic,row);
    c.switchTrack(split+83,y+19,mic);
}
void indicator(Image& image) {
    std::fill(image.rgba.begin(),image.rgba.end(),0);
    std::vector<Zone> none;
    Canvas c{image,none,0};
    c.framedBox(0,0,150,56,25,0x200f19,0xff606e);
    c.disc(33,28,12,0xff606e);
    c.label(91,26,"REC",26,0xf1f7fc,1,90,2);
}
void snapshot(const fs::path& path,const Image& img){
    std::ofstream out(path,std::ios::binary);
    out<<"P6\n"<<img.width<<" "<<img.height<<"\n255\n";
    std::vector<char> rgb;
    rgb.reserve(img.width*img.height*3);
    for(size_t i=0;i<img.rgba.size();i+=4)
        for(size_t j=0;j<3;++j) rgb.push_back(char(img.rgba[i+j]));
    out.write(rgb.data(),rgb.size());
}
}
