// OptiVerf / Interactive UI prototype. Settings exist only in memory.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <d2d1.h>
#include <dwrite.h>
#include <string>
#include <array>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <map>
#include <vector>
#include <utility>
#include "brand.h"

using Microsoft::WRL::ComPtr;
using namespace D2D1;
using Mat = Matrix3x2F;
using Pt = D2D1_POINT_2F;
using Box = D2D1_RECT_F;
using Stops = std::initializer_list<D2D1_GRADIENT_STOP>;
constexpr float pi = 3.14159265f, endTime = 9.85f;
constexpr unsigned white = 0xf3f6ff, blue = 0x98ddff, pink = 0xffb5d7, lilac = 0xcfbaff;
float sat(float v){return std::clamp(v,0.f,1.f);}
float mix(float a,float b,float u){return a+(b-a)*u;}
float smooth(float a,float b,float t){float u=sat((t-a)/(b-a));return u*u*(3-2*u);}
void check(HRESULT hr){if(FAILED(hr)) throw hr;}
#define PSAPI_VERSION 1
#include <psapi.h>
constexpr unsigned muted=0xabb3c8, dark=0x111425;
constexpr unsigned themes[4][2]={{0x8ddcff,0xffabd5},{0x9eabff,0xe1b4ff},{0xfbfcff,0xacb4c4},{0x8bf4c2,0x8ad8ff}};
constexpr const wchar_t* pages[]={L"Обзор",L"Rust",L"Windows",L"Память",L"Бэкап",L"Настройки"};
unsigned blend(unsigned l,unsigned r,float t){
    unsigned c=0;
    for(int s=0;s<24;s+=8)c|=unsigned(mix(float(l>>s&255),float(r>>s&255),sat(t)))<<s;
    return c;
}
struct Controls {
    bool flags[20]={true,true,false,true,true,true,false,false,true,false,true,true,false,true,true,true};
    int values[7]={1536,250,2,2,60,1024,100};
    int preset=1,theme=0;
    bool cleared=false;
    bool fixed(int n)const{return n==0?!flags[1]:flags[n==1?2:9];}
    int count()const{return int(fixed(0))+int(fixed(1))+int(fixed(2));}
    void fix(int n,bool on){if(n==0)flags[1]=!on;else flags[n==1?2:9]=on;}
};
struct Zone {int id; Box box;};
struct Model : Controls {
    bool diagnostics=false;
    unsigned frames=0;
    float elapsed=0;
    int page=0, hover=-1, filter=0, pressed=-1;
    float score=64, marker=114, slide=1, toastTime=0;
    const wchar_t* toast=L"";
    Controls saved{};
    bool hasSaved=false;
    std::vector<Zone> zones;
    void notify(const wchar_t* s){toast=s;toastTime=2;}
    void zone(int id,Box b){zones.push_back({id,b});}
    int hit(float x,float y)const{
        for(auto& z:zones)if(x>=z.box.left&&y>=z.box.top&&x<=z.box.right&&y<=z.box.bottom)return z.id;
        return -1;
    }
    void drag(int id,float x){
        constexpr int low[]={256,0,0,0,30,256,10},high[]={4096,1000,4,4,100,4096,100},step[]={256,50,1,1,5,256,5};
        for(auto& z:zones)if(z.id==id){
            int i=id-60;
            float f=sat((x-z.box.left)/(z.box.right-z.box.left));
            values[i]=low[i]+step[i]*int(std::round(f*(high[i]-low[i])/step[i]));
            if(i<5)preset=-1;
        }
    }
    void action(int id){
        if(id>=0&&id<6){slide=0;page=id;toastTime=0;}
        if(id==10){score=0;notify(L"Обзор обновлён");}
        if(id==11){bool on=count()!=3;for(int i=0;i<3;i++)fix(i,on);}
        if(id>=12&&id<15)fix(id-12,!fixed(id-12));
        if(id>=20&&id<23){
            const int v[][5]={{2048,0,0,0,35},{1536,250,2,2,60},{2048,500,4,4,100}};
            preset=id-20;std::copy_n(v[preset],5,values);
        }
        if(id==23)notify(L"Профиль применён в демо");
        if(id>=25&&id<29)filter=id-25;
        if(id>=30&&id<50)flags[id-30]=!flags[id-30];
        if(id>=50&&id<54)theme=id-50;
        if(id==54)cleared=!cleared;
        if(id==55){saved=*this;hasSaved=true;notify(L"Снимок сохранён до выхода");}
        if(id==56&&hasSaved){static_cast<Controls&>(*this)=saved;notify(L"Настройки демо восстановлены");}
        if(id==57){static_cast<Controls&>(*this)=Controls{};notify(L"Возвращены исходные значения");}
    }
    float targetY()const{return page==5?758:114+54.f*page;}
    bool update(float dt){
        auto move=[&](float& x,float dest,float speed){
            x+=(dest-x)*std::min(dt*speed,1.f);
            if(std::abs(x-dest)<.08f)x=dest;
            return x!=dest;
        };
        bool a=move(score,float(64+count()*12),9);
        bool b=move(marker,targetY(),17);
        slide=std::min(slide+dt*4,1.f);
        toastTime=std::max(toastTime-dt,0.f);
        return a||b||slide<1||toastTime>0;
    }
};


struct Canvas : Model {
    HWND hwnd{};
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> write;
    ComPtr<ID2D1PathGeometry> shapes[std::size(outlines)];
    ComPtr<ID2D1HwndRenderTarget> rt;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<ID2D1StrokeStyle> rounded;
    ComPtr<ID2D1LinearGradientBrush> tint, ice, rose, arc, bar, panel, hero;
    ComPtr<ID2D1Bitmap> light[4], dots;
    std::map<int,ComPtr<IDWriteTextFormat>> formats;
    const wchar_t* font=L"Segoe UI";
    float opacity=1;
    Mat base=Mat::Identity();

    void init(HWND h){
        hwnd=h;
        check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf()));
        check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(write.GetAddressOf())));
        ComPtr<IDWriteFontCollection> fonts;
        check(write->GetSystemFontCollection(&fonts));
        UINT32 index; BOOL exists;
        if(SUCCEEDED(fonts->FindFamilyName(font,&index,&exists)) && !exists)
            font=L"Liberation Sans";
        auto style=StrokeStyleProperties(D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_LINE_JOIN_ROUND);
        check(factory->CreateStrokeStyle(style,nullptr,0,&rounded));
        for(size_t i=0;i<std::size(outlines);i++){
            check(factory->CreatePathGeometry(&shapes[i]));
            ComPtr<ID2D1GeometrySink> g;
            check(shapes[i]->Open(&g));
            for(auto p=outlines[i];p->op!='!';++p){
                Pt a={p->a,p->b}, b={p->c,p->d}, c={p->e,p->f};
                switch(p->op){
                case 'M': g->BeginFigure(a,D2D1_FIGURE_BEGIN_FILLED); break;
                case 'L': g->AddLine(a); break;
                case 'Q': g->AddQuadraticBezier(QuadraticBezierSegment(a,b));break;
                case 'C': g->AddBezier(BezierSegment(a,b,c));break;
                case 'E': g->EndFigure(D2D1_FIGURE_END_OPEN);break;
                case 'Z': g->EndFigure(D2D1_FIGURE_END_CLOSED);break;
                }
            }
            check(g->Close());
        }
    }
    void gradient(ComPtr<ID2D1LinearGradientBrush>& out,Pt a,Pt b,Stops s){
        ComPtr<ID2D1GradientStopCollection> stops;
        check(rt->CreateGradientStopCollection(s.begin(),UINT(s.size()),&stops));
        check(rt->CreateLinearGradientBrush(LinearGradientBrushProperties(a,b),stops.Get(),
                                             out.ReleaseAndGetAddressOf()));
    }
    void texture(ComPtr<ID2D1Bitmap>& result,int side,const std::vector<UINT32>& data){
        auto props=BitmapProperties(PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
        check(rt->CreateBitmap(SizeU(side,side),data.data(),4*side,props,result.ReleaseAndGetAddressOf()));
    }
    // Soft premultiplied light textures are built once and scaled by Direct2D.
    void radial(int i,Stops stops){
        constexpr int n=320;
        std::vector<UINT32> pixels(n*n);
        for(int y=0;y<n;y++)for(int x=0;x<n;x++){
            float u=(x+.5f)*2/n-1,v=(y+.5f)*2/n-1;
            float radius=sat(std::sqrt(u*u+v*v));
            auto b=stops.begin()+1;
            while(b->position<radius)++b;
            auto a=b-1;
            float f=(radius-a->position)/(b->position-a->position);
            float alpha=255*mix(a->color.a,b->color.a,f);
            auto byte=[&](float lo,float hi){return UINT32(mix(lo,hi,f)*alpha+.5f);};
            pixels[y*n+x]=(UINT32(alpha+.5f)<<24)|(byte(a->color.r,b->color.r)<<16)
                         |(byte(a->color.g,b->color.g)<<8)|byte(a->color.b,b->color.b);
        }
        texture(light[i],n,pixels);
    }
    void create(int w,int h){
        if(rt)return;
        auto props=RenderTargetProperties();
        props.dpiX=props.dpiY=96;
        check(factory->CreateHwndRenderTarget(props,HwndRenderTargetProperties(hwnd,SizeU(w,h)),&rt));
        rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        check(rt->CreateSolidColorBrush(ColorF(white),brush.ReleaseAndGetAddressOf()));
        std::vector<UINT32> grid(256*256);
        for(int y=8;y<256;y+=16)for(int x=8;x<256;x+=16)
            for(int j=0;j<2;j++)for(int i=0;i<2;i++)grid[(y+j)*256+x+i]=0x20161a20;
        texture(dots,256,grid);
        gradient(tint,{0,0},{420,84},{{0,ColorF(0x91dfff)},{.27f,ColorF(0xcfe8ff)},
                {.49f,ColorF(0xffffff)},{.71f,ColorF(0xf5ddff)},{1,ColorF(0xffa4ce)}});
        gradient(arc,{13,32},{105,91},{{0,ColorF(0x90e9ff)},{.34f,ColorF(0x89c5ff)},
                 {.65f,ColorF(0xbda9ff)},{1,ColorF(0xffa9d7)}});
        gradient(ice,{38,46},{56,81},{{0,ColorF(0xb8eeff)},{.49f,ColorF(0x73beff)},{1,ColorF(0x694bad)}});
        gradient(rose,{47,88},{88,32},{{0,ColorF(0x95bbff)},{.48f,ColorF(0xe9dcff)},{1,ColorF(0xffb8db)}});
        palette();
        radial(0,{{0,ColorF(0x98e7ff)},{.36f,ColorF(0x55baff,.68f)},{.68f,ColorF(0x5868fa,.22f)},{1,ColorF(0x5868fa,0)}});
        radial(1,{{0,ColorF(0xffb5d7)},{.36f,ColorF(0xff77b5,.65f)},{.68f,ColorF(0xbd61ee,.22f)},{1,ColorF(0xbd61ee,0)}});
        radial(2,{{0,ColorF(0x000000)},{.26f,ColorF(0x010109,.95f)},{.65f,ColorF(0x030414,.56f)},{1,ColorF(0x010208,0.f)}});
        radial(3,{{0,ColorF(0xfffaff,.79f)},{.28f,ColorF(0xc9dcff,.36f)},{1,ColorF(0xba9cff,0)}});
    }
    ID2D1SolidColorBrush* ink(unsigned color,float alpha=1){
        brush->SetColor(ColorF(color,sat(alpha*opacity)));return brush.Get();
    }
    void bloom(int i,float x,float y,float a,float b,float alpha){
        if(alpha<=0 || a<=0 || b<=0)return;
        rt->DrawBitmap(light[i].Get(),{x-a,y-b,x+a,y+b},sat(alpha*opacity));
    }
    void rect(Box r,float radius,unsigned c,float alpha=1){
        rt->FillRoundedRectangle(RoundedRect(r,radius,radius),ink(c,alpha));
    }
    void outline(Box r,float radius,unsigned c,float alpha=1,float width=1){
        rt->DrawRoundedRectangle(RoundedRect(r,radius,radius),ink(c,alpha),width);
    }
    void dot(float x,float y,float r,unsigned c,float a=1){
        rt->FillEllipse(Ellipse({x,y},r,r),ink(c,a));
    }
    void ring(float x,float y,float r,unsigned c,float a=1,float width=1){
        rt->DrawEllipse(Ellipse({x,y},r,r),ink(c,a),width);
    }
    void line(float x,float y,float u,float v,unsigned c,float w=1.8f,float a=1){
        rt->DrawLine({x,y},{u,v},ink(c,a),w);
    }
    void text(const wchar_t* value,float x,float cy,int size,unsigned c=white,int weight=600,
              float alpha=1,float width=0){
        auto& f=formats[size*1000+weight+(width>0?100000:0)];
        if(!f){
            check(write->CreateTextFormat(font,nullptr,DWRITE_FONT_WEIGHT(weight),DWRITE_FONT_STYLE_NORMAL,
                       DWRITE_FONT_STRETCH_NORMAL,float(size),L"ru-ru",&f));
            f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            if(width>0)f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        rt->DrawText(value,UINT32(wcslen(value)),f.Get(),{x,cy-size,x+(width>0?width:1220),cy+size},
                     ink(c,alpha),D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
    }
    void transform(Mat m){rt->SetTransform(m*base);}
    void restore(){rt->SetTransform(base);}
    void glyph(int i,Mat m,ID2D1Brush* b,float a){
        if(a<=0)return;
        transform(m);b->SetOpacity(sat(a*opacity));rt->FillGeometry(shapes[i].Get(),b);
        b->SetOpacity(1);
    }
    ComPtr<ID2D1LinearGradientBrush> preview[4];
    ComPtr<ID2D1PathGeometry> wave[23];
    ComPtr<ID2D1PathGeometry> corner;
    unsigned a=blue,b=pink;
    int lastTheme=-1;
    void palette(){
        for(int i=0;i<4;i++){
            float x=274+i*227.f;
            gradient(preview[i],{x,236},{x+195,291},{{0,ColorF(themes[i][0])},
                     {.5f,ColorF(0x171625)},{1,ColorF(themes[i][1])}});
        }
        lastTheme=theme;a=themes[theme][0];b=themes[theme][1];
        gradient(panel,{120,60},{1180,743},{{0,ColorF(blend(0x040711,a,.175f))},{.36f,ColorF(0x090b12)},
             {.66f,ColorF(0x090910)},{1,ColorF(blend(0x070611,b,.19f))}});
        gradient(hero,{245,160},{1190,352},{{0,ColorF(blend(0x0b1020,a,.16f))},{.48f,ColorF(0x111322)},
             {.76f,ColorF(blend(0x111022,b,.08f))},{1,ColorF(blend(0x161120,b,.23f))}});
        gradient(bar,{0,0},{1,0},{{0,ColorF(a)},{.52f,ColorF(blend(a,b,.5f))},{1,ColorF(b)}});
    }
    void accent(Box r,float radius,float strength=1){
        bar->SetStartPoint({r.left,r.top});bar->SetEndPoint({r.right,r.bottom});
        bar->SetOpacity(strength*opacity);
        rt->FillRoundedRectangle(RoundedRect(r,radius,radius),bar.Get());
    }
    void icon(int id,float x,float y,float size,unsigned color){
        transform(Mat::Translation(-12,-12)*Mat::Scale(size/24,size/24)*Mat::Translation(x,y));
        if(id==ico_cpu){
            outline({5,5,19,19},3,color,1,1.8f);outline({9,9,15,15},.6f,color,1,1.5f);
            for(float q:{8.f,12.f,16.f}){
                line(q,2,q,5,color);line(q,19,q,22,color);line(2,q,5,q,color);line(19,q,22,q,color);
            }
        }else if(id==ico_disk){
            outline({2,14,22,20},2,color,1,1.6f);
            line(2,15,5,5,color);line(5,5,19,5,color);line(19,5,22,15,color);
            dot(6,17,1,color);dot(9,17,1,color);
        }else rt->DrawGeometry(shapes[id].Get(),ink(color),1.7f,rounded.Get());
        restore();
    }
    void curve(float x,float y,float rx,float ry,float start,float travel,float width,ID2D1Brush* color){
        if(std::abs(travel)<.001f)return;
        ComPtr<ID2D1PathGeometry> path;
        check(factory->CreatePathGeometry(&path));ComPtr<ID2D1GeometrySink> g;
        check(path->Open(&g));
        auto pt=[&](float v)->Pt{return {x+rx*std::cos(v),y+ry*std::sin(v)};};
        g->BeginFigure(pt(start),D2D1_FIGURE_BEGIN_HOLLOW);
        float step=travel/6, k=4.f/3*std::tan(step/4);
        for(int i=0;i<6;i++){
            float v=start+i*step,w=v+step;
            auto p=pt(v),q=pt(w);
            g->AddBezier(BezierSegment({p.x-k*rx*std::sin(v),p.y+k*ry*std::cos(v)},
                                       {q.x+k*rx*std::sin(w),q.y-k*ry*std::cos(w)},q));
        }
        g->EndFigure(D2D1_FIGURE_END_OPEN);check(g->Close());
        rt->DrawGeometry(path.Get(),color,width,rounded.Get());
    }
    void fold(float v,Mat m){
        constexpr Pt l[]={{211,3.5f},{211,3.5f},{211,3.5f},{226,3.5f},{226,3.5f},{226,3.5f},
                          {245.5f,61},{239.2f,78.5f},{237.5f,78.5f},{237.5f,78.5f},{211,3.5f}};
        constexpr Pt r[]={{237.5f,78.5f},{245.5f,61},{266,3.5f},{266,3.5f},{281,3.5f},{281,3.5f},
                          {281,3.5f},{253,78.5f},{253,78.5f},{253,78.5f},{237.5f,78.5f},{237.5f,78.5f},{237.5f,78.5f}};
        float loft=std::sin(pi*v);
        transform(Mat::Translation(150+17*loft,-15-24*loft)*m);
        for(int side=0;side<2;side++){
            auto color=side?rose.Get():ice.Get();
            if(v>=1){rt->FillGeometry(shapes[9+side].Get(),color);continue;}
            ComPtr<ID2D1PathGeometry> path;check(factory->CreatePathGeometry(&path));
            ComPtr<ID2D1GeometrySink> g;check(path->Open(&g));
            auto original=side?r:l;
            auto next=[&](float x,float y)->Pt{
                auto p=*original++;return {mix(p.x-150,x,v),mix(p.y+15,y,v)};
            };
            for(auto q=outlines[9+side];q->op!='Z';++q){
                Pt p=next(q->a,q->b);
                if(q->op=='M')g->BeginFigure(p,D2D1_FIGURE_BEGIN_FILLED);
                if(q->op=='L')g->AddLine(p);
                if(q->op=='Q')g->AddQuadraticBezier(QuadraticBezierSegment(p,next(q->c,q->d)));
            }
            g->EndFigure(D2D1_FIGURE_END_CLOSED);check(g->Close());
            rt->FillGeometry(path.Get(),ink(0xfdf1ff));color->SetOpacity(v);
            rt->FillGeometry(path.Get(),color);color->SetOpacity(1);
        }
        restore();
    }
    void word(float t,bool header=false){
        float fly=smooth(7.73f,8.85f,t);
        float k=mix(.82f,.34f,fly);
        auto m=header?Mat::Scale(.26f,.26f)*Mat::Translation(62,19):
            Mat::Translation(-210,-45)*Mat::Scale(k,k)*Mat::Translation(mix(610,38,fly),mix(402,32,fly*(1.55f-.55f*fly)));
        float fade=smooth(5.85f,6.24f,t);
        for(int i=0;i<8;i++){
            if(t>=5.85f&&(i==0||i==4))continue;
            float r=sat((t-1.89f-i*.125f)/.78f);
            float dy=112*std::pow(1-r,4.f)+14*fade;
            glyph(i,Mat::Translation(0,dy)*m,tint.Get(),sat(2*r)*(1-fade));
        }
        if(t>=5.85f){
            float p=smooth(6.05f,6.95f,t),q=smooth(6.30f,7,t);
            float x=mix(39,207.853f,p),y=mix(41,47.091f,p)+9*std::sin(pi*p);
            transform(Mat::Translation(x-57.853f,y-62.091f)*m);
            curve(57.853f,62.091f,mix(31,44.5f,p),mix(32.4f,44.5f,p),
                  -.77f-.59835f*q,-2*pi+.0001f+1.21058f*q,13.45f-.95f*p,arc.Get());
            fold(smooth(6.19f,7.09f,t),m);
        }
        float rise=sat((t-2.265f)/.78f);
        float u=smooth(5.95f,7.31f,t),glint=std::sin(pi*u),flash=smooth(3.56f,4.58f,t),pulse=std::sin(pi*flash);
        float sx=mix(195.75f,246,u)+26*glint,sy=mix(8,3.5f,u)-64*glint+112*std::pow(1-rise,4.f);
        float s=1+.29f*u+.14f*glint+.34f*pulse;
        auto at=Mat::Rotation(90*(flash+u))*Mat::Translation(sx,sy)*m;
        transform(Mat::Translation(sx,sy)*m);
        float glow=sat(2*rise)*(1-smooth(7.1f,7.46f,t));
        bloom(3,0,0,27+36*pulse,27+36*pulse,.74f*glow);
        bloom(3,0,0,60,1.8f,pulse*glow);
        glyph(11,Mat::Translation(-94,-22)*Mat::Scale(s*.632f,s*.632f)*at,
              ink(blend(0xf3faff,0xffc7e4,u)),sat(2*rise));
        restore();
    }

    void glass(Box r,int id=-1,bool active=false){
        float f=(r.left+r.top-200)/1600;
        unsigned tintColor=blend(a,b,f);
        rect(r,17,blend(0x0d0e17,tintColor,.053f),.88f);
        if(active|| (id>=0&&id==hover))accent(r,17,active?.14f:.08f);
        outline(r,17,active?tintColor:0xe1e6ff,active?.8f:.15f);
        if(id>=0)zone(id,r);
    }
    void button(int id,float x,float y,float w,const wchar_t* name,int image=-1,bool primary=false,float h=40){
        Box r{x,y-h/2,x+w,y+h/2};
        zone(id,r);
        if(primary)accent(r,11);
        else{rect(r,11,white,.045f);outline(r,11,white,.15f);}
        if(id==hover)rect(r,11,white,.1f);
        if(id==pressed)rect(r,11,0, .13f);
        unsigned fg=primary?dark:white;
        if(image>=0)icon(image,x+21,y,17,fg);
        float shift=image>=0?27.f:0;
        text(name,x+shift,y,14,fg,primary?700:600,1,w-shift);
    }
    void shell(float t){
        rect({0,0,1220,63},0,0x0b0d16,.75f);
        rect({0,63,206,804},0,0x0c101b,.71f);
        line(0,63,1220,63,white,1,.1f);line(206,63,206,804,white,1,.1f);
        float keep=opacity;opacity*=smooth(8.43f,9.05f,t);
        word(5,true);text(L"v1.0",183,33,12,muted);
        opacity=keep;
        dot(910,32,3.8f,a);text(L"Демо",922,31,14,muted);
        zone(70,{973,10,1080,53});if(hover==70)rect({973,10,1080,53},10,white,.08f);
        icon(ico_refresh,991,32,17,a);text(L"Заставка",1008,31,14);
        line(1089,20,1089,44,white,1,.14f);
        for(int i=0;i<3;i++){
            float x=1110+i*41.f;
            Box r{x-18,14,x+18,50};zone(71+i,r);
            if(hover==71+i)rect(r,9,i==2?0xff6582:white,.18f);
            icon(ico_min+i,x,32,17,white);
        }
        accent({15,marker-23,191,marker+23},12,.115f);
        outline({15,marker-23,191,marker+23},12,white,.22f);
        accent({16,marker-12,19,marker+12},1.5f);
        for(int i=0;i<6;i++){
            float y=i==5?758.f:114+54.f*i;
            Box r{15,y-23,191,y+23};zone(i,r);
            if(hover==i&&page!=i)rect(r,12,white,.05f);
            icon(ico_home+i,43,y,21,page==i?a:muted);
            text(pages[i],67,y,15,page==i?white:muted,page==i?700:500);
        }
        glass({15,583,191,708},3);
        text(L"Загрузка ОЗУ",30,607,13,muted);text(L"58%",145,607,14,a,700);
        const Pt plot[]={{0,26},{6,23},{10,25},{15,18},{24,20},{29,13},{37,25},{42,21},{47,23},
            {55,18},{62,20},{67,7},{72,22},{77,17},{85,21},{92,14},{99,17},{104,13},{108,18},
            {116,5},{123,15},{131,13},{136,18},{141,12},{150,13}};
        for(size_t i=1;i<std::size(plot);i++)line(28+plot[i-1].x,629+plot[i-1].y,28+plot[i].x,
                    629+plot[i].y,blend(a,b,i/24.f),1.85f);
        text(L"18,6 из 32 ГБ",30,685,13,muted);
        line(15,727,191,727,white,1,.12f);
    }
    void waves(){
        for(int i=0;i<23;i++){
            float k=i/22.f;
            auto& path=wave[i];
            if(!path){
            check(factory->CreatePathGeometry(&path));
            ComPtr<ID2D1GeometrySink> g;check(path->Open(&g));
            g->BeginFigure({556,310+34*k},D2D1_FIGURE_BEGIN_HOLLOW);
            g->AddBezier(BezierSegment({754,273+86*k},{862,386-48*k},{1040,302+10*k}));
            g->AddBezier(BezierSegment({1099,255+81*k},{1121,246+16*k},{1186,213+32*k}));
            g->EndFigure(D2D1_FIGURE_END_OPEN);check(g->Close());
            }
            rt->DrawGeometry(path.Get(),ink(blend(a,b,k),.21f),.85f);
        }
    }
    void dashboard(float t){
        button(10,1065,114,121,L"Обновить",ico_refresh,false,34);
        Box r{239,159,1186,347};
        hero->SetOpacity(opacity);rt->FillRoundedRectangle(RoundedRect(r,18,18),hero.Get());
        outline(r,18,white,.13f);
        rt->PushAxisAlignedClip({240,160,1185,346},D2D1_ANTIALIAS_MODE_ALIASED);
        waves();rt->PopAxisAlignedClip();
        float value=score*smooth(8.46f,9.76f,t);
        ring(339,253,59,0xbedaff,.14f,9);
        for(int j=0;j<60;j++){
            float v=pi*j/30;
            dot(339+48*std::cos(v),253+48*std::sin(v),1.02f,white,.3f);
        }
        bar->SetStartPoint({339,193});bar->SetEndPoint({339,313});bar->SetOpacity(opacity);
        curve(339,253,59,59,.75f*pi,2*pi*value/100,9,bar.Get());
        text(std::to_wstring(int(value+.5f)).c_str(),273,242,42,blend(a,b,.5f),750,1,132);
        text(L"из 100",274,274,13,muted,500,1,130);
        text(L"Индекс оптимизации",433,239,22,white,700);
        text(count()==3?L"Все рекомендации выполнены":L"Можно улучшить производительность",433,270,15,muted,500);
        button(11,900,253,254,count()==3?L"Вернуть исходный вид":L"Оптимизировать в 1 клик",
               count()==3?ico_back:ico_bolt,true,47);
        const wchar_t* labels[]={L"Процессор",L"Видеокарта",L"Оперативная память",L"Диск с Rust"};
        const wchar_t* names[]={L"Ryzen 5 5600X",L"GeForce RTX 3060",L"32 ГБ DDR4",L"Samsung 980 Pro"};
        const wchar_t* specs[]={L"6 ядер  ·  4,6 ГГц",L"12 ГБ  ·  Драйвер 566.36",L"3200 МГц  ·  XMP вкл.",L"NVMe SSD  ·  1 ТБ"};
        const int ico[]={ico_cpu,ico_gpu,ico_mem,ico_disk};
        for(int i=0;i<4;i++){
            float x=239+241.f*i;
            glass({x,365,x+224,486});
            icon(ico[i],x+30,396,23,blend(a,b,i/3.f));text(labels[i],x+51,396,14,muted);
            text(names[i],x+20,434,17,white,700);text(specs[i],x+20,461,13,muted,500);
        }
        glass({239,505,1186,771});
        text(L"Рекомендации",263,538,19,white,700);
        rect({429,526,454,550},7,0xffcbac,.12f);
        text(std::to_wstring(3-count()).c_str(),429,538,14,0xffcbac,700,1,25);
        const wchar_t* issues[]={L"Фоновая запись Xbox Game DVR включена",L"Выбран сбалансированный план питания",L"Быстрая загрузка Rust отключена"};
        const wchar_t* done[]={L"Фоновая запись Xbox Game DVR отключена",L"Выбран план высокой производительности",L"Быстрая загрузка Rust включена"};
        for(int i=0;i<3;i++){
            float y=592+66.f*i;
            if(i)line(264,y-33,1161,y-33,white,1,.09f);
            if(fixed(i))icon(ico_check,273,y,19,0x7affcc);
            else dot(273,y,3.75f,i==2?b:0xffbb95);
            text(fixed(i)?done[i]:issues[i],291,y,15,fixed(i)?muted:white);
            text(i==2?L"Rust":L"Windows",954,y,13,muted,500,1,80);
            button(12+i,1044,y,116,fixed(i)?L"Отменить":L"Исправить", -1,false,33);
        }
    }

    void heading(int id,float x,float y,const wchar_t* name){
        icon(id,x+11,y,21,a);text(name,x+32,y,18,white,700);
    }
    void toggle(int i,float x,float y,float width,const wchar_t* title){
        zone(i+30,{x-6,y-23,x+width+6,y+23});
        bool on=flags[i];float l=x+width-43;
        text(title,x,y,15,hover==i+30?a:white);
        Box bg{l,y-11,l+43,y+11};
        if(on)accent(bg,11);else rect(bg,11,white,.14f);
        outline(bg,11,white,hover==i+30?.6f:.17f);
        dot(l+(on?32.f:11.f),y,8,on?dark:0xd9ddeb);
    }
    void slider(int i,float x,float y,float width,const wchar_t* title){
        constexpr int low[]={256,0,0,0,30,256,10},high[]={4096,1000,4,4,100,4096,100};
        float f=float(values[i]-low[i])/(high[i]-low[i]);
        zone(i+60,{x,y-14,x+width,y+14});
        text(title,x,y-27,14);
        auto val=std::to_wstring(values[i])+(i==0||i==5?L" МБ":i==4||i==6?L"%":L"");
        text(val.c_str(),x+width-86,y-27,14,a,700,1,86);
        rect({x,y-2.5f,x+width,y+2.5f},2.5f,white,.16f);
        if(f>0)accent({x,y-2.5f,x+width*f,y+2.5f},2.5f);
        dot(x+width*f,y,12,b,.19f);dot(x+width*f,y,hover==i+60?8.5f:7,white);
    }
    void game(){
        button(23,966,114,220,L"Применить настройки",ico_check,true,44);
        const wchar_t* names[]={L"PvP",L"Баланс",L"Красиво"};
        const wchar_t* sub[]={L"Максимум FPS",L"Универсальный",L"Максимум качества"};
        int ids[]={ico_target,ico_tune,ico_cube};
        for(int i=0;i<3;i++){
            float x=239+321.f*i;glass({x,162,x+305,255},20+i,preset==i);
            icon(ids[i],x+34,209,26,a);text(names[i],x+61,197,18);text(sub[i],x+61,221,14,muted,500);
            ring(x+274,209,7.5f,muted,.55f);if(preset==i)dot(x+274,209,4.6f,b);
        }
        glass({239,273,704,771});heading(ico_tune,264,312,L"Графика и память");
        const wchar_t* rows[]={L"Буфер памяти · gc.buffer",L"Обломки · Max Gibs",L"Тени",L"Вода",L"Детализация деревьев"};
        for(int i=0;i<5;i++)slider(i,266,392+i*81.f,410,rows[i]);
        glass({722,273,1186,592});heading(ico_bolt,747,312,L"Производительность");
        const wchar_t* switches[]={L"Occlusion Culling",L"Optimized Loading",L"NVIDIA Reflex",L"Очистка памяти по клавише P"};
        for(int i=0;i<4;i++)toggle(8+i,747,373+i*56.f,414,switches[i]);
        glass({722,610,1186,771});heading(ico_file,747,650,L"Параметры запуска Steam");
        rect({747,682,1160,741},12,0x04040d,.56f);
        text((L"-high   -gc.buffer "+std::to_wstring(values[0])).c_str(),770,711,16,a);
    }
    void windowsPage(){
        const wchar_t* filters[]={L"Все",L"Базовые",L"Продвинутые",L"Службы"};
        for(int i=0;i<4;i++)button(25+i,239+i*171.f,181,157,filters[i],-1,i==filter);
        const wchar_t* titles[]={L"Игровой режим",L"Xbox Game DVR",L"План питания",L"Парковка ядер",
            L"Эффекты интерфейса",L"Ускорение графики",L"Диагностика Windows",L"SysMain"};
        const wchar_t* descriptions[]={L"Приоритет ресурсов для игры",L"Фоновая запись игровых моментов",
            L"Высокая производительность",L"Сон свободных ядер процессора",L"Плавные переходы и прозрачность",
            L"Аппаратное планирование GPU",L"Дополнительные данные о работе системы",L"Предзагрузка часто используемых программ"};
        int n=0;
        for(int i=0;i<8;i++){
            int category=i<3?1:i<6?2:3;
            if(filter&&category!=filter)continue;
            float x=239+482.f*(n%2),y=225+139.f*(n/2);n++;
            glass({x,y,x+465,y+122},i+30);
            toggle(i,x+24,y+40,415,titles[i]);
            text(descriptions[i],x+24,y+79,14,muted,500);
        }
    }
    void memory(){
        glass({239,159,1186,432});heading(ico_mem,266,200,L"Оперативная память");
        text(L"18,6 / 32 ГБ",266,254,31,white,700);
        button(54,936,225,222,cleared?L"Вернуть кэш":L"Очистить кэш",ico_clean,true,46);
        rect({266,300,1158,316},8,white,.1f);
        if(!cleared)rect({266,300,1013,316},8,b,.73f);
        rect({266,300,783,316},8,a);
        const wchar_t* names[]={L"Занято",L"Standby-кэш",L"Свободно"};
        const wchar_t* amounts[]={L"18,6 ГБ",cleared?L"0 ГБ":L"8,2 ГБ",cleared?L"13,4 ГБ":L"5,2 ГБ"};
        for(int i=0;i<3;i++){
            float x=267+i*297.f;dot(x+5,359,4,i==0?a:i==1?b:muted);
            text(names[i],x+20,358,15,muted);text(amounts[i],x,394,22,white,700);
        }
        glass({239,451,1186,771});heading(ico_game,266,493,L"Автоматический режим");
        toggle(12,266,557,888,L"Очищать кэш во время игры в Rust");
        slider(5,266,652,888,L"Порог свободной памяти");toggle(13,266,721,888,L"Сворачивать в трей");
    }
    void backup(){
        glass({239,159,704,430});glass({722,159,1186,430});
        heading(ico_backup,266,201,L"Снимок настроек");
        text(L"Хранится в памяти до закрытия программы",266,263,15,muted);
        text(hasSaved?L"Снимок создан":L"Снимков пока нет",266,306,20);
        button(55,266,369,269,L"Создать снимок",ico_backup,true,44);
        heading(ico_back,747,201,L"Восстановление");
        text(L"Только параметры этого демо",747,263,15,muted);
        if(hasSaved)button(56,747,369,270,L"Восстановить снимок",ico_back,false,44);
        else text(L"Сначала создайте снимок",747,306,18,muted);
        glass({239,449,1186,770});heading(ico_tune,266,492,L"Текущая конфигурация");
        button(57,933,493,227,L"Сбросить изменения",ico_back);
        const wchar_t* names[]={L"Выполнено рекомендаций",L"Быстрая загрузка Rust",L"Игровой режим Windows",L"NVIDIA Reflex"};
        for(int i=0;i<4;i++){
            float y=559+55.f*i;
            line(266,y-26,1158,y-26,white,1,.1f);text(names[i],266,y,16);
            auto value=i==0?std::to_wstring(count())+L" из 3":std::wstring(flags[i==1?9:i==2?0:10]?L"Вкл.":L"Выкл.");
            text(value.c_str(),1050,y,16,a,700,1,110);
        }
    }
    void settings(){
        glass({239,159,1186,352});heading(ico_shine,265,197,L"Тема интерфейса");
        const wchar_t* labels[]={L"Aurora",L"Nebula",L"Monochrome",L"Mint"};
        for(int i=0;i<4;i++){
            float x=264+i*227.f;
            glass({x,226,x+215,330},50+i,theme==i);
            preview[i]->SetOpacity(opacity);
            rt->FillRoundedRectangle(RoundedRect({x+10,236,x+205,291},10,10),preview[i].Get());
            rect({x+40,245,x+175,291},7,0x0b0d17,.43f);
            outline({x+40,245,x+175,291},7,white,.21f);
            for(float q=0;q<3;q++)dot(x+49+q*7,252,1.35f,white,.61f);
            text(labels[i],x+14,308,14);ring(x+191,308,6,muted);
            if(i==theme)dot(x+191,308,3.8f,b);
        }
        glass({239,372,704,708});heading(ico_settings,265,416,L"Приложение");
        toggle(15,266,485,409,L"Запускать вместе с Windows");
        toggle(13,266,553,409,L"Сворачивать в трей");
        text(L"Язык интерфейса",266,626,15);text(L"Русский",594,626,15,a);
        glass({722,372,1186,708});heading(ico_tune,748,416,L"Оформление");
        toggle(14,748,485,410,L"Точечная сетка");
        slider(6,748,576,410,L"Яркость подсветки");
        text(L"Заставка",748,642,15);button(70,986,642,172,L"Посмотреть",ico_refresh);
        text(L"OptiVerf v1.0   ·   by Vanyk56",242,750,14,muted);
        text(L"Демонстрация интерфейса. Настройки Windows и игры остаются без изменений.",560,750,14,muted,500);
    }
    void details(){
        switch(page){
        case 1:game();break;
        case 2:windowsPage();break;
        case 3:memory();break;
        case 4:backup();break;
        case 5:settings();break;
        }
    }

    void maskCorners(float x,float y){
        if(!corner){
            check(factory->CreatePathGeometry(&corner));
            ComPtr<ID2D1GeometrySink> g;check(corner->Open(&g));
            g->BeginFigure({0,0},D2D1_FIGURE_BEGIN_FILLED);
            g->AddLine({26,0});
            g->AddBezier(BezierSegment({11.64f,0},{0,11.64f},{0,26}));
            g->EndFigure(D2D1_FIGURE_END_CLOSED);check(g->Close());
        }
        for(float sx:{1.f,-1.f})for(float sy:{1.f,-1.f}){
            transform(Mat::Scale(sx,sy)*Mat::Translation(sx>0?x:1220-x,sy>0?y:804-y));
            rt->FillGeometry(corner.Get(),ink(0x080911));
        }
        restore();
    }
    void stats(){
        PROCESS_MEMORY_COUNTERS c{}; c.cb=sizeof(c);
        std::wstring mem=L"н/д",fps=L"пропуск";
        if(GetProcessMemoryInfo(GetCurrentProcess(),&c,sizeof(c))&&c.WorkingSetSize)
            mem=std::to_wstring((c.WorkingSetSize+524288)/1048576)+L" МиБ";
        if(elapsed>0)fps=std::to_wstring(int(frames/elapsed+.5f))+L" FPS";
        rect({284,11,858,53},11,0x10172b);
        outline({284,11,858,53},11,a,.36f);
        text((L"F3     ·     Рабочий набор  "+mem+L"      ·      Заставка  "+fps).c_str(),284,32,15,a,600,1,574);
    }
    void paint(float t,int w,int h){
        create(w,h);
        if(lastTheme!=theme)palette();
        zones.clear();
        base=Mat::Scale(w/1220.f,h/804.f);
        rt->BeginDraw();restore();
        rt->Clear(ColorF(0x080911));
        float reveal=smooth(7.84f,8.77f,t),exp=smooth(7.73f,8.85f,t);
        float x=200*(1-exp),y=150*(1-exp);
        opacity=1;
        if(t<8.85f){
            rt->PushAxisAlignedClip({x,y,1220-x,804-y},D2D1_ANTIALIAS_MODE_ALIASED);
            float light=smooth(.12f,1.47f,t);
            rect({0,0,1220,804},0,0);rect({0,0,1220,804},0,0x070715,light);
            float l=.5f-.5f*std::cos(pi*(t+.45f)/3.85f);
            float r=.5f-.5f*std::cos(pi*(t+.9f)/4.15f);
            bloom(0,167+112*l,200+372*l,510+75*l,415+60*l,.98f*light);
            bloom(1,1036-102*r,604-380*r,510+75*r,415+60*r,.98f*light);
            bloom(2,610,402,569,370,light);
            float by=smooth(4.65f,5.55f,t);
            text(L"by Vanyk56",0,607+(1-by)*23,17,0xf5ebff,500,by*(1-smooth(7.73f,8.15f,t)),1220);
            rt->PopAxisAlignedClip();
        }
        if(reveal>0){
            float amount=values[6]/100.f;
            opacity=reveal;
            panel->SetOpacity(opacity);
            rt->FillRectangle({0,0,1220,804},panel.Get());
            rect({0,0,1220,804},0,0x05060d,1-amount);
            if(flags[14]){
                rt->PushAxisAlignedClip({206,64,1220,804},D2D1_ANTIALIAS_MODE_ALIASED);
                for(float iy=66;iy<804;iy+=256)for(float ix=211;ix<1220;ix+=256)
                    rt->DrawBitmap(dots.Get(),{ix,iy,ix+256,iy+256},opacity*amount);
                rt->PopAxisAlignedClip();
            }
            shell(t);opacity*=.52f+.48f*smooth(0,1,slide);
            text(pages[page],239,114,30,white,720);
            if(page==0)dashboard(t);else details();
            opacity=1;
            if(toastTime>0){
                float alpha=sat(toastTime*4);
                rect({404,710,1018,764},16,0x080e1a,alpha);
                outline({404,710,1018,764},16,a,alpha*.45f);
                text(toast,404,737,16,a,600,alpha,614);
            }
        }
        word(t);
        if(exp<1)maskCorners(x,y);
        if(t>=endTime&&diagnostics)stats();
        outline({x+.7f,y+.7f,1219.3f-x,803.3f-y},26,white,.24f*smooth(.1f,.82f,t));
        HRESULT hr=rt->EndDraw();
        if(hr==static_cast<HRESULT>(D2DERR_RECREATE_TARGET)){
            rt.Reset();InvalidateRect(hwnd,nullptr,FALSE);
        }else check(hr);
    }
};

double clockSeconds(){
    static const double freq=[](){LARGE_INTEGER f;QueryPerformanceFrequency(&f);return double(f.QuadPart);}();
    LARGE_INTEGER t;QueryPerformanceCounter(&t);return t.QuadPart/freq;
}

struct App {
    Canvas ui;
    int w=1220,h=804,lastX=-1,lastY=-1,pressed=-1;
    double start=0,previous=0;
    float t=endTime;
    bool full=false;
    RECT savedRect{};
    HWND hwnd{};
    void shape(){
        float q=1-smooth(7.73f,8.85f,t);
        int x=int(std::round(200*q*w/1220)),y=int(std::round(150*q*h/804)),d=int(52*w/1220.f);
        if(lastX==x&&lastY==y)return;
        lastX=x;lastY=y;

        auto r=CreateRoundRectRgn(x,y,w-x+1,h-y+1,d,d);
        if(r&&!SetWindowRgn(hwnd,r,TRUE))DeleteObject(r);
    }
    void timer(){
        double now=clockSeconds();
        float dt=std::min(.06f,float(now-previous));previous=now;
        if(t<endTime){
            ui.elapsed=float(now-start);
            t=std::min(endTime,ui.elapsed);
        }
        bool active=t<endTime || ui.update(dt);
        shape();
        if(!active)KillTimer(hwnd,1);
        InvalidateRect(hwnd,nullptr,FALSE);
    }
    void run(bool skip){
        ui.hover=-1;ui.pressed=pressed=-1;ui.page=0;ui.marker=114;ui.slide=1;
        ui.frames=0;ui.elapsed=0;ui.toastTime=0;ui.score=float(64+12*ui.count());
        start=previous=clockSeconds();t=skip?endTime:0;
        shape();InvalidateRect(hwnd,nullptr,FALSE);
        if(skip)KillTimer(hwnd,1);else SetTimer(hwnd,1,16,nullptr);
    }
    int hit(int ix,int iy){
        if(t<endTime)return 74;
        return ui.hit(ix*1220.f/w,iy*804.f/h);
    }
    void action(int key){
        if(key==70)run(false);
        else if(key==71)ShowWindow(hwnd,SW_MINIMIZE);
        else if(key==72){
            RECT pos;
            if(!full){
                GetWindowRect(hwnd,&savedRect);
                MONITORINFO m{};m.cbSize=sizeof(m);
                GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&m);
                pos=m.rcWork;
                float z=std::min((pos.right-pos.left)/1220.f,(pos.bottom-pos.top)/804.f);
                int pw=int(1220*z),ph=int(804*z);
                pos.left+=(pos.right-pos.left-pw)/2;pos.top+=(pos.bottom-pos.top-ph)/2;
                pos.right=pos.left+pw;pos.bottom=pos.top+ph;
            }else pos=savedRect;
            full=!full;
            SetWindowPos(hwnd,nullptr,pos.left,pos.top,pos.right-pos.left,pos.bottom-pos.top,SWP_NOZORDER);
        }
        else if(key==73)DestroyWindow(hwnd);
        else if(key==74)run(true);
        else{
            ui.action(key);previous=clockSeconds();SetTimer(hwnd,1,16,nullptr);
            InvalidateRect(hwnd,nullptr,FALSE);
        }
    }
    LRESULT handle(UINT msg,WPARAM wp,LPARAM lp){
        switch(msg){
        case WM_CREATE:ui.init(hwnd);return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps;BeginPaint(hwnd,&ps);
            try{if(!IsIconic(hwnd)){
                ui.paint(t,w,h);
                if(t<endTime&&start>0)ui.frames++;
            }}
            catch(...){EndPaint(hwnd,&ps);throw;}
            EndPaint(hwnd,&ps);return 0;
        }
        case WM_TIMER:if(wp==1)timer();return 0;
        case WM_SIZE:
            if(wp!=SIZE_MINIMIZED&&LOWORD(lp)&&HIWORD(lp)){
                w=LOWORD(lp);h=HIWORD(lp);
                if(ui.rt&&FAILED(ui.rt->Resize(SizeU(w,h))))ui.rt.Reset();
                lastX=-1;shape();InvalidateRect(hwnd,nullptr,FALSE);
            }
            return 0;
        case WM_DPICHANGED:{
            auto rc=reinterpret_cast<RECT*>(lp);
            SetWindowPos(hwnd,nullptr,rc->left,rc->top,rc->right-rc->left,rc->bottom-rc->top,
                         SWP_NOZORDER|SWP_NOACTIVATE);return 0;
        }
        case WM_KEYDOWN:
            if(lp&(1L<<30))return 0;
            if(wp==VK_ESCAPE){if(t<endTime)run(true);else DestroyWindow(hwnd);}
            else if(wp==VK_SPACE||wp==VK_RETURN)run(t<endTime);
            else if(wp==VK_F3){
                ui.diagnostics=!ui.diagnostics;
                InvalidateRect(hwnd,nullptr,FALSE);
            }
            else if(wp=='R')run(false);
            else if(t>=endTime&&wp>='1'&&wp<='6')action(int(wp-'1'));
            return 0;
        case WM_MOUSEMOVE:{
            if(pressed>=60&&pressed<67){
                ui.drag(pressed,GET_X_LPARAM(lp)*1220.f/w);InvalidateRect(hwnd,nullptr,FALSE);return 0;
            }
            int target=hit(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
            SetCursor(LoadCursor(nullptr,target>=0?IDC_HAND:IDC_ARROW));
            if(target!=ui.hover){
                ui.hover=target;InvalidateRect(hwnd,nullptr,FALSE);
                TRACKMOUSEEVENT e{sizeof(e),TME_LEAVE,hwnd,0};TrackMouseEvent(&e);
            }
            return 0;
        }
        case WM_MOUSELEAVE:ui.hover=-1;InvalidateRect(hwnd,nullptr,FALSE);return 0;
        case WM_LBUTTONDOWN:
            pressed=hit(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
            ui.pressed=pressed;
            if(pressed>=60&&pressed<67)ui.drag(pressed,GET_X_LPARAM(lp)*1220.f/w);
            InvalidateRect(hwnd,nullptr,FALSE);
            if(pressed<0){ReleaseCapture();SendMessage(hwnd,WM_NCLBUTTONDOWN,HTCAPTION,0);}
            else SetCapture(hwnd);
            return 0;
        case WM_LBUTTONUP:{
            int down=pressed;pressed=-1;ReleaseCapture();
            if(down>=0&&down==hit(GET_X_LPARAM(lp),GET_Y_LPARAM(lp)))action(down);
            return 0;
        }
        case WM_CAPTURECHANGED:ui.pressed=pressed=-1;InvalidateRect(hwnd,nullptr,FALSE);return 0;
        case WM_DESTROY:KillTimer(hwnd,1);PostQuitMessage(0);return 0;
        }
        return DefWindowProc(hwnd,msg,wp,lp);
    }
};

LRESULT CALLBACK WindowProc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    App* app=reinterpret_cast<App*>(GetWindowLongPtr(h,GWLP_USERDATA));
    if(msg==WM_NCCREATE){
        app=static_cast<App*>(reinterpret_cast<CREATESTRUCT*>(lp)->lpCreateParams);
        app->hwnd=h;SetWindowLongPtr(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));
    }
    if(!app)return DefWindowProc(h,msg,wp,lp);
    try{return app->handle(msg,wp,lp);}
    catch(HRESULT hr){
        KillTimer(h,1);
        SetWindowLongPtr(h,GWLP_USERDATA,0);
        wchar_t error[160];
        wsprintfW(error,L"Ошибка инициализации или отрисовки OptiVerf (0x%08lX).",static_cast<unsigned long>(hr));
        MessageBoxW(h,error,L"OptiVerf",MB_OK|MB_ICONERROR);
        PostQuitMessage(1);return msg==WM_CREATE?-1:0;
    }
}
int launch(HINSTANCE instance){
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=WindowProc;
    wc.hInstance=instance;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));wc.lpszClassName=L"OptiVerfDemo";
    if(!RegisterClassExW(&wc))return 1;
    RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    int aw=work.right-work.left,ah=work.bottom-work.top;
    HDC screen=GetDC(nullptr);float dpi=GetDeviceCaps(screen,LOGPIXELSX)/96.f;ReleaseDC(nullptr,screen);
    float scale=std::min({dpi,aw*.94f/1220,ah*.92f/804});
    App app;
    int w=int(1220*scale),h=int(804*scale);
    HWND hwnd=CreateWindowExW(WS_EX_APPWINDOW,wc.lpszClassName,L"OptiVerf",
        WS_POPUP|WS_MINIMIZEBOX|WS_SYSMENU,work.left+(aw-w)/2,work.top+(ah-h)/2,
        w,h,nullptr,nullptr,instance,&app);
    if(!hwnd)return 1;
    app.shape();
    app.t=0;
    ShowWindow(hwnd,SW_SHOWNORMAL);UpdateWindow(hwnd);
    app.run(false);
    MSG msg{};
    while(GetMessage(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessage(&msg);}
    return int(msg.wParam);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int){
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 1;
    int result=launch(instance);CoUninitialize();return result;
}
