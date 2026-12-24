#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <filesystem>
#include <imgui.h>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_sdlrenderer2.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <memory>
#include <string>
#include <ctime>
#include <sstream>
#include <future>
#include <chrono>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#endif
#include <vector>
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <imstb_truetype.h>
#include "titlebar.h"
using std::string;
const int SR=48000, FPS=30;
int W=960,H=540,PW=960,PH=540;
SDL_Renderer* R;
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <map>
#include <mutex>
static std::mutex pipeLock; static std::map<FILE*,HANDLE> procs;
#endif
static FILE* pipeOpen(const string& c,bool write){
#ifdef _WIN32
    std::lock_guard<std::mutex> g(pipeLock);
    SECURITY_ATTRIBUTES sa{sizeof sa,nullptr,TRUE}; HANDLE rd,wr; if(!CreatePipe(&rd,&wr,&sa,1<<20))return nullptr;
    HANDLE mine=write?wr:rd,theirs=write?rd:wr; SetHandleInformation(mine,HANDLE_FLAG_INHERIT,0);
    HANDLE nul=CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
    STARTUPINFOW si{};si.cb=sizeof si;si.dwFlags=STARTF_USESTDHANDLES;si.hStdInput=write?theirs:nul;si.hStdOutput=write?nul:theirs;si.hStdError=nul;
    wchar_t*w=(wchar_t*)SDL_iconv_string("UTF-16LE","UTF-8",c.c_str(),c.size()+1); std::wstring cmd=L"cmd.exe /S /C \""+std::wstring(w)+L"\""; SDL_free(w);
    PROCESS_INFORMATION pi{}; BOOL ok=CreateProcessW(nullptr,&cmd[0],nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi);
    CloseHandle(theirs);CloseHandle(nul); if(!ok){CloseHandle(mine);return nullptr;} CloseHandle(pi.hThread);
    FILE*f=_fdopen(_open_osfhandle((intptr_t)mine,write?0:_O_RDONLY),write?"wb":"rb"); procs[f]=pi.hProcess; return f;
#else
    return popen(c.c_str(),write?"w":"r");
#endif
}
static int pipeClose(FILE* f){
#ifdef _WIN32
    HANDLE h; {std::lock_guard<std::mutex> g(pipeLock);h=procs[f];procs.erase(f);}
    fclose(f); DWORD code=1; WaitForSingleObject(h,INFINITE); GetExitCodeProcess(h,&code); CloseHandle(h); return int(code);
#else
    return pclose(f);
#endif
}
struct Key{float t,v,x1=.33f,y1=0,x2=.67f,y2=1; int hold=0;};
static float bez(float a,float b,float s){float r=1-s;return 3*r*r*s*a+3*r*s*s*b+s*s*s;}
static float shape(const Key&k,float u){
    if(k.hold==1)return 0;
    if(k.hold==2){const float n=7.5625f,d=2.75f;if(u<1/d)return n*u*u;if(u<2/d){u-=1.5f/d;return n*u*u+.75f;}if(u<2.5f/d){u-=2.25f/d;return n*u*u+.9375f;}u-=2.625f/d;return n*u*u+.984375f;}
    if(k.hold==3)return u<=0?0.f:u>=1?1.f:powf(2,-10*u)*sinf((u*10-.75f)*2.0944f)+1;
    if(k.hold==4)return std::floor(u*6)/6;
    float lo=0,hi=1;for(int n=0;n<18;n++){float t=(lo+hi)/2;(bez(k.x1,k.x2,t)<u?lo:hi)=t;}
    return bez(k.y1,k.y2,lo);
}
struct Prop{
    float base=0; std::vector<Key> k;
    float at(float t)const{
        if(k.empty())return base;
        if(t<=k[0].t)return k[0].v;
        for(size_t i=0;i+1<k.size();i++) if(t<k[i+1].t){
            const Key&a=k[i];
            return a.v+(k[i+1].v-a.v)*shape(a,(t-a.t)/(k[i+1].t-a.t));
        }
        return k.back().v;
    }
    void put(float t,float v){if(k.empty())base=v;else set(t,v);}
    void set(float t,float v){
        for(auto&q:k) if(std::fabs(q.t-t)<.5f/FPS){q.v=v;return;}
        Key n; n.t=t; n.v=v; k.push_back(n);
        std::sort(k.begin(),k.end(),[](const Key&a,const Key&b){return a.t<b.t;});
    }
};
static bool useGpu=true;
struct Media{string path; bool visual,image; double dur; std::vector<float> pcm; std::future<std::vector<float>> job; float ar=0; bool big=false;};
static bool scrub=false;
static float ease_(float&v,float to,float sp){v+=(to-v)*(1-expf(-ImGui::GetIO().DeltaTime*sp));return v;}
static bool Btn(const char*l,const ImVec2&sz=ImVec2(0,0)){
    bool hit=ImGui::Button(l,sz); ImGuiStorage*st=ImGui::GetStateStorage(); ImGuiID id=ImGui::GetItemID();
    st->GetFloatRef(id,0); float*p=st->GetFloatRef(id+1,0),*h=st->GetFloatRef(id,0); ease_(*h,ImGui::IsItemHovered()?1.f:0.f,14); if(hit)*p=1; ease_(*p,0,7);
    ImVec2 a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax(); auto*dl=ImGui::GetWindowDrawList();
    if(*h>.01f){float g=3**h;dl->AddRect({a.x-g,a.y-g*.6f},{b.x+g,b.y+g*.6f},IM_COL32(198,244,50,int(170**h)),16,0,1.5f);}
    if(*p>.02f){float g=3+10*(1-*p);dl->AddRect({a.x-g,a.y-g*.6f},{b.x+g,b.y+g*.6f},IM_COL32(198,244,50,int(220**p)),18,0,2);}
    return hit;
}
static SDL_Texture* loadIcon(SDL_Renderer*r){
#ifdef _WIN32
    HICON ic=(HICON)LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1),IMAGE_ICON,256,256,0); if(!ic)return nullptr;
    BITMAPINFO bi{};bi.bmiHeader={sizeof(BITMAPINFOHEADER),256,-256,1,32,BI_RGB};void*px=nullptr;
    HDC dc=CreateCompatibleDC(nullptr);HBITMAP bm=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&px,nullptr,0);HGDIOBJ old=SelectObject(dc,bm);
    DrawIconEx(dc,0,0,ic,256,256,0,nullptr,DI_NORMAL);GdiFlush();
    SDL_Texture*t=SDL_CreateTexture(r,SDL_PIXELFORMAT_BGRA32,SDL_TEXTUREACCESS_STATIC,256,256);
    SDL_UpdateTexture(t,nullptr,px,256*4);SDL_SetTextureBlendMode(t,SDL_BLENDMODE_BLEND);SDL_SetTextureScaleMode(t,SDL_ScaleModeLinear);
    SelectObject(dc,old);DeleteObject(bm);DeleteDC(dc);DestroyIcon(ic);return t;
#else
    return nullptr;
#endif
}
static void drawText(const string&key,std::vector<uint8_t>&buf,float*box){
    size_t cut=key.find('\x1f'); string txt=key.substr(0,cut);
    int fn=0,sz=100,cr=255,cg=255,cbl=255,ol=3,sh=1,al=1; if(cut!=string::npos)sscanf(key.c_str()+cut+1,"%d %d %d %d %d %d %d %d",&fn,&sz,&cr,&cg,&cbl,&ol,&sh,&al);
    const char*files[4]={"C:/Windows/Fonts/segoeuib.ttf","C:/Windows/Fonts/impact.ttf","C:/Windows/Fonts/georgiab.ttf","C:/Windows/Fonts/consolab.ttf"};
    static std::vector<char> fonts[4]; fn=std::max(0,std::min(3,fn)); auto&font=fonts[fn];
    if(font.empty()){std::ifstream f(files[fn],std::ios::binary);if(f)font.assign(std::istreambuf_iterator<char>(f),{});}
    buf.assign(size_t(W)*H*4,0); stbtt_fontinfo fi; if(font.empty()||!stbtt_InitFont(&fi,(unsigned char*)font.data(),0))return;
    std::vector<int> cp; for(size_t i=0;i<txt.size();i++){int c=(unsigned char)txt[i];if(c>=0xC0&&c<0xE0&&i+1<txt.size())c=((c&31)<<6)|(txt[++i]&63);cp.push_back(c);}
    std::vector<std::vector<int>> rows(1); for(int c:cp){if(c=='\n')rows.emplace_back();else rows.back().push_back(c);}
    float sc=stbtt_ScaleForPixelHeight(&fi,H*.11f*sz/100.f),tw=0; int adv,lsb;
    auto width=[&](const std::vector<int>&r){float w=0;for(int c:r){stbtt_GetCodepointHMetrics(&fi,c,&adv,&lsb);w+=adv*sc;}return w;};
    for(auto&r:rows)tw=std::max(tw,width(r));
    if(tw>W*.9f){sc*=W*.9f/tw;tw=W*.9f;}
    const float lh=H*.12f*sz/100.f; float left=al==0?W*.05f:al==2?W*.95f-tw:(W-tw)/2;
    int base=H/2+int(H*.035f*sz/100.f-lh*(rows.size()-1)/2);
    std::vector<uint8_t> mask(size_t(W)*H,0);
    for(auto&r:rows){float x=left+(tw-width(r))*al*.5f;
    for(int c:r){int w,h,ox,oy;unsigned char*g=stbtt_GetCodepointBitmap(&fi,0,sc,c,&w,&h,&ox,&oy);
        for(int j=0;j<h;j++)for(int i=0;i<w;i++){int X=int(x)+ox+i,Y=base+oy+j;if(X<0||Y<0||X>=W||Y>=H)continue;uint8_t&m=mask[size_t(Y)*W+X];m=std::max(m,g[j*w+i]);}
        stbtt_FreeBitmap(g,nullptr); stbtt_GetCodepointHMetrics(&fi,c,&adv,&lsb);x+=adv*sc;}
    base+=int(lh);}
    auto stamp=[&](int dx,int dy,int rad,int R0,int G0,int B0,float op){
        for(int y=0;y<H;y++)for(int xx=0;xx<W;xx++){int m=mask[size_t(y)*W+xx];if(!m)continue;
            for(int j=-rad;j<=rad;j++)for(int i=-rad;i<=rad;i++){int X=xx+dx+i,Y=y+dy+j;if(i*i+j*j>rad*rad||X<0||Y<0||X>=W||Y>=H)continue;
                uint8_t*d=&buf[(size_t(Y)*W+X)*4];float a=m/255.f*op,da=d[3]/255.f,out=a+da*(1-a);if(out<=0||(rad&&a<da))continue;
                if(rad){d[0]=R0;d[1]=G0;d[2]=B0;d[3]=uint8_t(a*255);}
                else{const int col[3]={R0,G0,B0};for(int k=0;k<3;k++)d[k]=uint8_t((col[k]*a+d[k]*da*(1-a))/out);d[3]=uint8_t(out*255);}}}};
    int o=ol*H/540,off=std::max(2,H/120);
    if(sh)stamp(off,off,0,0,0,0,.6f); if(o>0)stamp(0,0,o,0,0,0,1); stamp(0,0,0,cr,cg,cbl,1);
    box[0]=std::max(0.f,left/W-.01f);box[2]=std::max(0.f,1-(left+tw)/W-.01f);box[1]=box[3]=std::max(0.f,.5f-.09f*sz/100.f-lh*(rows.size()-1)/2/H);
}
struct Dec{
    std::vector<uint8_t> out; float used[5]={}; Uint32 at=0; string drawn;
    FILE* p=nullptr; SDL_Texture* tex=nullptr; long next=0,last=-1; std::vector<uint8_t> buf;
    ~Dec(){if(p)pipeClose(p); if(tex)SDL_DestroyTexture(tex);}
    void open(const Media&m,long f){
        if(p)pipeClose(p); string s=std::to_string(W)+":"+std::to_string(H);
        p=pipeOpen(string("ffmpeg -v quiet ")+(useGpu&&m.big&&!m.image?"-hwaccel auto ":"")+"-ss "+std::to_string(double(f)/FPS)+" -i \""+m.path+"\" -an -vf \""+(m.image?"":"fps=30,")+
            "scale=iw*sar:ih,setsar=1,scale="+s+":force_original_aspect_ratio=decrease,format=rgba,pad="+s+":(ow-iw)/2:(oh-ih)/2:color=black@0\" -f rawvideo -pix_fmt rgba -",false);
        next=f;
    }
    void prime(const Media&m,double t){long f=m.image?0:long(t*FPS);if(m.image&&tex)return;if(!p||next!=f)open(m,f);}
    void upload(const float*a){
        if(!tex){tex=SDL_CreateTexture(R,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,W,H);SDL_SetTextureBlendMode(tex,SDL_BLENDMODE_BLEND);}
        std::copy(a,a+5,used);
        const bool color=a[0]||a[1]||a[2]||a[3], mirror=a[4]>0;
        if(!color&&!mirror){SDL_UpdateTexture(tex,nullptr,buf.data(),W*4);return;}
        out=buf;
        if(color){
            const int S=int((1+a[2])*256),C=int((1+a[1])*256);
            const int off[3]={int(128+a[0]*128+a[3]*40),int(128+a[0]*128),int(128+a[0]*128-a[3]*40)};
            for(size_t i=0;i+3<out.size();i+=4){
                if(!buf[i+3])continue;
                const int g=(77*buf[i]+150*buf[i+1]+29*buf[i+2])>>8;
                for(int k=0;k<3;k++){int v=g+(((buf[i+k]-g)*S)>>8);v=(((v-128)*C)>>8)+off[k];out[i+k]=uint8_t(std::max(0,std::min(255,v)));}}
        }
        if(mirror)for(int y=0;y<H;y++){uint32_t*r=(uint32_t*)out.data()+size_t(y)*W;std::reverse(r,r+W);}
        SDL_UpdateTexture(tex,nullptr,out.data(),W*4);
    }
    SDL_Texture* get(const Media&m,double t,const float*a,const string&txt,float*box){
        bool same=std::equal(a,a+5,used);
        if(!txt.empty()){if(!tex||txt!=drawn||!same){drawn=txt;drawText(txt,buf,box);upload(a);}return tex;}
        long f=m.image?0:long(t*FPS);
        if(f==last){if(!same&&tex)upload(a);return tex;}
        if(!p||f<next||f>next+60){if(scrub&&tex&&SDL_GetTicks()-at<150)return tex;at=SDL_GetTicks();open(m,f);}
        buf.resize(size_t(W)*H*4); bool ok=false;
        while(p&&next<=f){ if(fread(buf.data(),1,buf.size(),p)!=buf.size())break; next++; ok=true; }
        if(ok||!tex)upload(a);
        last=f; return tex;
    }
};
const int NP=9; const int GRID=12;
const char* PN[NP]={"Position X","Position Y","Scale X","Scale Y","Rotation","Opacity","Volume","Tilt X","Tilt Y"};
struct Clip{
    int media=0,track=0; float start=0,in=0,len=5,fin=0,fout=0,sdur=.5f; int sin_=0,sout=0; float cl=0,ct=0,cr=0,cb=0;
    Prop p[NP]; std::shared_ptr<Dec> dec; float spd=1,diss=0,adj[5]={}; float vs=0,vl=0,pop=0; string text,style="0 100 255 255 255 3 1 1"; bool mute=false,flipV=false;
    Clip(){p[2].base=p[3].base=p[5].base=p[6].base=1;}
    float fade(float l)const{float a=1,fi=std::min(fin,len),fo=std::min(fout,len);if(fi+fo>len&&fi+fo>0){float k=len/(fi+fo);fi*=k;fo*=k;}
        if(fi>0)a*=std::min(1.f,l/fi); if(fo>0)a*=std::min(1.f,(len-l)/fo); return std::max(0.f,a);}
    bool has(float t)const{return t>=start&&t<start+len;}
};
std::vector<Media> media; std::vector<Clip> clips; 
static ImVec2 fitOf(const Media&m){float a=m.ar>0?m.ar:float(W)/H,c=float(W)/H;return a>c?ImVec2(1,c/a):ImVec2(a/c,1);}
static ImVec2 uvOf(const Clip&c,float u,float v){ImVec2 f=fitOf(media[c.media]);return ImVec2(.5f+(u-.5f)*f.x,.5f+(v-.5f)*f.y);}
static int lanes(bool visual){int n=0;for(auto&c:clips)if(media[c.media].visual==visual)n=std::max(n,c.track+1);return n;}
static ImVec2 gridUV(const Clip&c,int i,int j){ImVec2 u=uvOf(c,c.cl+(1-c.cr-c.cl)*i/GRID,c.ct+(1-c.cb-c.ct)*j/GRID);if(c.flipV)u.y=1-u.y;return u;}
static void tidy(int moved){ // no overlaps on a track and no empty tracks
    if(moved>=0){Clip&m=clips[moved];bool hit=true;while(hit){hit=false;for(auto&o:clips)if(&o!=&m&&o.track==m.track&&media[o.media].visual==media[m.media].visual&&m.start<o.start+o.len-.001f&&o.start<m.start+m.len-.001f){m.track++;hit=true;break;}}}
    for(int v=0;v<2;v++){int k=0,n=lanes(v);for(int l=0;l<n;l++){bool used=false;for(auto&c:clips)if(media[c.media].visual==(v==1)&&c.track==l){c.track=k;used=true;}if(used)k++;}}
}

static int addMedia(const string&path){
    for(int i=0;i<(int)media.size();i++)if(media[i].path==path)return i;
    string e=path.substr(path.find_last_of('.')+1); for(auto&c:e)c=(char)tolower((unsigned char)c);
    Media m; m.path=path;
    m.image=e=="png"||e=="jpg"||e=="jpeg"||e=="bmp"||e=="webp";
    bool audio=e=="mp3"||e=="wav"||e=="ogg"||e=="flac"||e=="m4a"||e=="aac";
    m.visual=!audio;
    if(path=="text:")m.visual=m.image=true;
    m.dur=m.image?5:0;
    if(m.visual&&path!="text:")if(FILE*p=pipeOpen("ffprobe -v quiet -select_streams v:0 -show_entries stream=width,height,sample_aspect_ratio:stream_side_data=rotation -of default=nw=1 \""+path+"\"",false)){
        char ln[128];int w=0,h=0,n=0,d=0,rot=0,sn=1,sd=1;
        while(fgets(ln,sizeof ln,p)){sscanf(ln,"width=%d",&w);sscanf(ln,"height=%d",&h);sscanf(ln,"rotation=%d",&rot);if(sscanf(ln,"sample_aspect_ratio=%d:%d",&n,&d)==2&&n>0&&d>0){sn=n;sd=d;}}
        pipeClose(p); if(w>0&&h>0){m.big=(long long)w*h>1920LL*1200; m.ar=float(w)*sn/(float(h)*sd);if(std::abs(rot)%180==90)m.ar=1/m.ar;}
    }
    if(!m.image){
        if(FILE*p=pipeOpen("ffprobe -v quiet -show_entries format=duration -of csv=p=0 \""+path+"\"",false)){double d;if(fscanf(p,"%lf",&d)==1)m.dur=d;pipeClose(p);}
        m.job=std::async(std::launch::async,[path]{std::vector<float> out; if(FILE*p=pipeOpen("ffmpeg -v quiet -i \""+path+"\" -vn -f f32le -ac 2 -ar 48000 -",false)){
            float b[8192];size_t n;while((n=fread(b,4,8192,p))>0)out.insert(out.end(),b,b+n);pipeClose(p);} return out;});
    }
    media.push_back(std::move(m)); return (int)media.size()-1;
}
static void import(const string&path){addMedia(path);}
static void place(int i,float at,int lane){
    if(media[i].dur<=0)return; Clip c;c.media=i;c.len=(float)media[i].dur;c.track=lane;
    if(at<0){at=0;for(auto&o:clips)if(o.track==lane&&media[o.media].visual==media[i].visual)at=std::max(at,o.start+o.len);}
    c.start=at;clips.push_back(c);tidy((int)clips.size()-1);
}
const char*GN[6]={"Position","Scale","Rotation","Opacity","Volume","Perspective"}; const int GF[6]={0,2,4,5,6,7},GC[6]={2,2,1,1,1,2};
static int keyAt(const Prop&p,float t){for(int i=0;i<(int)p.k.size();i++)if(std::fabs(p.k[i].t-t)<.5f/FPS)return i;return -1;}
static void dropKeys(Clip&c,int g,float t){for(int i=GF[g];i<GF[g]+GC[g];i++){Prop&p=c.p[i];int k=keyAt(p,t);if(k>=0){p.base=p.k[k].v;p.k.erase(p.k.begin()+k);}}}
static bool diamond(bool on,bool animated){
    ImVec2 o=ImGui::GetCursorScreenPos();bool hit=ImGui::InvisibleButton("kf",{24,28});ImVec2 m(o.x+12,o.y+15);auto*dl=ImGui::GetWindowDrawList();
    ImU32 col=animated?IM_COL32(198,244,50,255):IM_COL32(150,150,150,255);
    if(on)dl->AddNgonFilled(m,8,col,4);else dl->AddNgon(m,8,col,4,2);
    if(ImGui::IsItemHovered())ImGui::SetTooltip(on?"Remove keyframe":"Add keyframe");
    return hit;
}
static void mix(float*out,long long from,int n){
    std::fill(out,out+n*2,0.f);
    for(auto&c:clips){ if(c.mute||c.start+c.len<=double(from)/SR||c.start>=double(from+n)/SR)continue; const auto&pcm=media[c.media].pcm; float g=0;
        for(int i=0;i<n;i++){
            float l=float(double(from+i)/SR-c.start); if(l<0||l>=c.len)continue;
            if(i%128==0||l*SR<1)g=std::max(0.f,c.p[6].at(c.in+l*c.spd))*c.fade(l);
            size_t s=size_t((c.in+l*c.spd)*double(SR))*2; if(s+1>=pcm.size())continue;
            out[i*2]+=pcm[s]*g; out[i*2+1]+=pcm[s+1]*g;
        } }
    for(int i=0;i<n*2;i++)out[i]=std::max(-1.f,std::min(1.f,out[i]));
}
// Computes the 4 corners of each visible layer; used by preview and export
template<class F> static void compose(float T,F draw){
    auto one=[&](Clip&c,float l,float mul){
        float s=c.in+l*c.spd;
        if(!c.dec)c.dec=std::make_shared<Dec>();
        float x=c.p[0].at(s)/1920,y=c.p[1].at(s)/1080,sx=c.p[2].at(s),sy=c.p[3].at(s),a=c.p[4].at(s)*0.0174533f;
        auto slide=[&](int d,float u){ float q=std::max(0.f,1-u/std::max(.01f,std::min(c.sdur,c.len/2))); q=q*q*q;
            if(d==1)x+=q; if(d==2)x-=q; if(d==3)y-=q; if(d==4)y+=q; };
        slide(c.sin_,l); slide(c.sout,c.len-l);
        ImVec2 v[(GRID+1)*(GRID+1)]; const ImVec2 f=fitOf(media[c.media]);
        const float rx=c.p[7].at(s)*0.0174533f,ry=c.p[8].at(s)*0.0174533f,fl=W*1.2f;
        for(int j=0;j<=GRID;j++)for(int i=0;i<=GRID;i++){
            float px=(c.cl+(1-c.cr-c.cl)*i/GRID-.5f)*W*f.x*sx,py=(c.ct+(1-c.cb-c.ct)*j/GRID-.5f)*H*f.y*sy;
            float z=px*sinf(ry); px*=cosf(ry); const float z2=py*sinf(rx)+z*cosf(rx); py=py*cosf(rx)-z*sinf(rx);
            const float k=fl/std::max(fl*.2f,fl+z2); px*=k;py*=k;
            v[j*(GRID+1)+i]=ImVec2(W*(.5f+x)+px*cosf(a)-py*sinf(a),H*(.5f+y)+px*sinf(a)+py*cosf(a));}
        float al=std::max(0.f,std::min(1.f,c.p[5].at(s)*c.fade(l)));
        SDL_Texture*tx=c.dec->get(media[c.media],s,c.adj,c.text.empty()?c.text:c.text+"\x1f"+c.style,&c.cl);
        draw(c,tx,v,(int)(al*mul*255));
    };
    for(int tr=0,n=lanes(true);tr<n;tr++) for(auto&c:clips){
        if(c.track!=tr||!c.has(T)||!media[c.media].visual)continue;
        float l=T-c.start,d=std::min(c.diss,c.len),mul=1;
        if(d>0&&l<d){mul=l/d;for(auto&o:clips)if(&o!=&c&&o.track==tr&&media[o.media].visual&&std::fabs(o.start+o.len-c.start)<.05f)one(o,o.len-1.f/FPS,1);}
        one(c,l,mul);
    }
}
static string snapshot(){
    std::ostringstream f; f<<clips.size()<<'\n';
    for(auto&c:clips){f<<c.media<<' '<<c.track<<' '<<c.start<<' '<<c.in<<' '<<c.len<<' '<<c.fin<<' '<<c.fout<<' '<<c.sdur<<' '<<c.sin_<<' '<<c.sout<<' '<<c.cl<<' '<<c.ct<<' '<<c.cr<<' '<<c.cb<<' '<<c.spd<<' '<<c.diss; for(float v:c.adj)f<<' '<<v; f<<' '<<std::quoted(c.text);
        for(int n=0;n<7;n++){Prop&p=c.p[n];f<<' '<<p.base<<' '<<p.k.size(); for(auto&k:p.k)f<<' '<<k.t<<' '<<k.v<<' '<<k.x1<<' '<<k.y1<<' '<<k.x2<<' '<<k.y2<<' '<<k.hold;} if(c.mute)f<<" m"; if(!c.text.empty())f<<" s "<<std::quoted(c.style);
            if(c.flipV||c.p[7].base||c.p[8].base||!c.p[7].k.empty()||!c.p[8].k.empty()){f<<" t "<<c.flipV;for(int n=7;n<9;n++){Prop&p=c.p[n];f<<' '<<p.base<<' '<<p.k.size();for(auto&k:p.k)f<<' '<<k.t<<' '<<k.v<<' '<<k.x1<<' '<<k.y1<<' '<<k.x2<<' '<<k.y2<<' '<<k.hold;}} f<<'\n';}
    return f.str();
}
static void restore(std::istream&f){
    size_t n=0; f>>n; clips.clear(); clips.resize(n);
    for(auto&c:clips){f>>c.media>>c.track>>c.start>>c.in>>c.len>>c.fin>>c.fout>>c.sdur>>c.sin_>>c.sout>>c.cl>>c.ct>>c.cr>>c.cb>>c.spd>>c.diss; for(float&v:c.adj)f>>v; f>>std::quoted(c.text);
        for(int n=0;n<7;n++){Prop&p=c.p[n];size_t m;f>>p.base>>m;p.k.resize(m);for(auto&k:p.k)f>>k.t>>k.v>>k.x1>>k.y1>>k.x2>>k.y2>>k.hold;} f>>std::ws; if(f.peek()=='m'){f.get();c.mute=true;} f>>std::ws; if(f.peek()=='s'){f.get();f>>std::quoted(c.style);} f>>std::ws; if(f.peek()=='t'){f.get();f>>c.flipV;for(int n=7;n<9;n++){Prop&p=c.p[n];size_t m;f>>p.base>>m;p.k.resize(m);for(auto&k:p.k)f>>k.t>>k.v>>k.x1>>k.y1>>k.x2>>k.y2>>k.hold;}}}
}
static string utf8(const wchar_t*w){char*u=SDL_iconv_string("UTF-8","UTF-16LE",(const char*)w,(SDL_wcslen(w)+1)*2);string r=u?u:"";SDL_free(u);return r;}
static string projPath="project.cflow"; static std::vector<float> marks;
static bool save(const string&path=projPath){
    namespace fs=std::filesystem; std::error_code e; fs::path dst=fs::u8path(path),tmp=fs::u8path(path+".tmp");
    { std::ofstream f(tmp); f<<media.size()<<'\n'; for(auto&m:media)f<<std::quoted(m.path)<<'\n'; f<<snapshot();
      f<<"K "<<marks.size(); for(float t:marks)f<<' '<<t; f<<'\n'; f.flush(); if(!f)return false; }
    fs::rename(tmp,dst,e); return !e;
}
static bool load(const string&path=projPath){
    std::ifstream f(std::filesystem::u8path(path)); size_t n; if(!(f>>n)||n>100000)return false; clips.clear(); media.clear(); marks.clear();
    for(size_t i=0;i<n;i++){string s;f>>std::quoted(s);addMedia(s);} restore(f);
    string tag; size_t k=0; if(f>>tag&&tag=="K"&&f>>k&&k<10000){marks.resize(k);for(float&t:marks)f>>t;}
    return true;
}
static string pickProject(bool saving){
#ifdef _WIN32
    wchar_t b[1024]=L"";OPENFILENAMEW o{};o.lStructSize=sizeof o;o.lpstrFile=b;o.nMaxFile=1024;o.lpstrFilter=L"ColorFlow project\0*.cflow\0";o.lpstrDefExt=L"cflow";
    o.Flags=OFN_NOCHANGEDIR|(saving?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    return (saving?GetSaveFileNameW(&o):GetOpenFileNameW(&o))?utf8(b):"";
#else
    return "project.cflow";
#endif
}
static std::vector<string> pickFiles(){
    std::vector<string> r;
#ifdef _WIN32
    static wchar_t b[32768];b[0]=0;OPENFILENAMEW o{};o.lStructSize=sizeof o;o.lpstrFile=b;o.nMaxFile=32768;
    o.lpstrFilter=L"Media\0*.mp4;*.mov;*.mkv;*.webm;*.avi;*.mp3;*.wav;*.ogg;*.m4a;*.flac;*.png;*.jpg;*.jpeg;*.webp;*.bmp\0All files\0*.*\0";
    o.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_ALLOWMULTISELECT|OFN_EXPLORER;
    if(GetOpenFileNameW(&o)){string dir=utf8(b);wchar_t*p=b+wcslen(b)+1;if(!*p)r.push_back(dir);for(;*p;p+=wcslen(p)+1)r.push_back(dir+"\\"+utf8(p));}
#endif
    return r;
}
static string pickSave(int fmt){
#ifdef _WIN32
    const wchar_t*ext[3]={L"mp4",L"mp3",L"wav"},*fl[3]={L"MP4\0*.mp4\0",L"MP3\0*.mp3\0",L"WAV\0*.wav\0"};
    wchar_t b[1024]=L"export";OPENFILENAMEW o{};o.lStructSize=sizeof o;o.lpstrFile=b;o.nMaxFile=1024;o.lpstrFilter=fl[fmt];o.lpstrDefExt=ext[fmt];o.Flags=OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR;
    return GetSaveFileNameW(&o)?utf8(b):"";
#else
    return fmt==0?"export.mp4":fmt==1?"export.mp3":"export.wav";
#endif
}
static string videoCodec(bool hevc){ // NVIDIA, Intel or AMD; falls back to the CPU if none works
    static string best[2]; string&out=best[hevc];
    if(useGpu){
        if(!out.empty())return out;
        for(const char*v:{"nvenc","qsv","amf"}){string e=string(hevc?"hevc_":"h264_")+v;
            if(FILE*f=pipeOpen("ffmpeg -v quiet -f lavfi -i color=s=640x360:d=0.2 -pix_fmt yuv420p -c:v "+e+" -f null - && echo ok",false)){char t[16]={0};bool ok=fgets(t,16,f)&&t[0]=='o';pipeClose(f);
                if(ok)return out="-c:v "+e+(hevc?" -tag:v hvc1 -b:v 8M":" -b:v 10M");}}
    }
    return hevc?"-c:v libx265 -preset fast -crf 23 -tag:v hvc1":"-c:v libx264 -preset superfast -crf 20";
}
int main(){
    #ifdef _WIN32
    {wchar_t p[32768];DWORD n=GetModuleFileNameW(nullptr,p,32768);std::wstring dir(p,n);dir.erase(dir.find_last_of(L'\\'));SetCurrentDirectoryW(dir.c_str());
     std::vector<wchar_t> old(32768);GetEnvironmentVariableW(L"PATH",old.data(),32768);SetEnvironmentVariableW(L"PATH",(dir+L";"+old.data()).c_str());}
#endif
    SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO);
    SDL_Window*win=SDL_CreateWindow("ColorFlow 1.1.0",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,1400,850,SDL_WINDOW_RESIZABLE);
    tb::Init(win); SDL_SetWindowMinimumSize(win,1000,650);
    R=SDL_CreateRenderer(win,-1,SDL_RENDERER_ACCELERATED|SDL_RENDERER_PRESENTVSYNC);
    SDL_AudioSpec want{}; want.freq=SR; want.format=AUDIO_F32SYS; want.channels=2; want.samples=1024;
    SDL_AudioDeviceID dev=SDL_OpenAudioDevice(nullptr,0,&want,nullptr,0); SDL_PauseAudioDevice(dev,0);
    ImGui::CreateContext(); ImGui_ImplSDL2_InitForSDLRenderer(win,R); ImGui_ImplSDLRenderer2_Init(R);
    ImGuiIO&io0=ImGui::GetIO(); ImGuiStyle&st=ImGui::GetStyle(); st.FrameRounding=st.GrabRounding=6;
    const ImVec4 black(.039f,.039f,.039f,1),white(1,1,1,1),lime(.776f,.957f,.196f,1),dim(.25f,.31f,.07f,1),gray(.11f,.11f,.11f,1);
    st.Colors[ImGuiCol_WindowBg]=black; st.Colors[ImGuiCol_Text]=white;
    for(int c:{ImGuiCol_Button,ImGuiCol_FrameBg,ImGuiCol_Header,ImGuiCol_TitleBg,ImGuiCol_TitleBgActive})st.Colors[c]=gray;
    for(int c:{ImGuiCol_ButtonHovered,ImGuiCol_FrameBgHovered,ImGuiCol_HeaderHovered,ImGuiCol_ButtonActive,ImGuiCol_FrameBgActive})st.Colors[c]=dim;
    st.Colors[ImGuiCol_SliderGrab]=st.Colors[ImGuiCol_SliderGrabActive]=st.Colors[ImGuiCol_PlotHistogram]=lime;
    const ImU32 LIME=IM_COL32(198,244,50,255),WHITE=IM_COL32_WHITE;
    float T=0,zoom=80,zoomTo=80,scroll=0,scrollTo=0; int sel=-1,prop=0,drag=0; bool playing=false,run=true;
    bool home=true,crop=false; int hd=-1,dragV=2; std::vector<string> hist; string cur=snapshot();
    if(FILE*f=fopen("C:/Windows/Fonts/segoeui.ttf","rb")){fclose(f);io0.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf",18);}
    st.WindowPadding={12,10};st.FramePadding={10,6};st.ItemSpacing={8,8};st.WindowRounding=14;st.FrameRounding=st.GrabRounding=16;st.ChildRounding=12;st.WindowBorderSize=1;
    st.Colors[ImGuiCol_Border]=ImVec4(.16f,.16f,.16f,1);
    st.Colors[ImGuiCol_ChildBg]=ImVec4(.055f,.055f,.055f,1);st.Colors[ImGuiCol_PopupBg]=ImVec4(.08f,.08f,.08f,.98f);st.Colors[ImGuiCol_CheckMark]=lime;
    st.PopupRounding=12;st.GrabMinSize=14;st.ScrollbarRounding=12;st.ScrollbarSize=10;
    ImFont*big=io0.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf",18),*serif=nullptr;
    if(FILE*f=fopen("C:/Windows/Fonts/segoeuib.ttf","rb")){fclose(f);serif=io0.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeuib.ttf",60);big=io0.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeuib.ttf",56);}
    std::vector<std::shared_ptr<Dec>> thumbs; bool lock=true; float ktime=0; int tab=0,lastTab=0; bool snapOn=true,magnet=true,hasClip=false,wasHome=true,rec=false; Clip clipb; float raw=0,guide=-1,page=0,tabA=1,recAt=0,level=0; SDL_AudioDeviceID mic=0; std::string micName; std::vector<float> take; std::vector<string> redo;
    int ask=-1,kill_=-1,order=0; bool kfSel=false; int kfClip=-1; std::vector<std::pair<int,Key>> kclip; Uint32 enterAt=SDL_GetTicks();
    auto in=[&](float delay){float k=std::max(0.f,std::min(1.f,((SDL_GetTicks()-enterAt)/1000.f-delay)/.55f));return 1-(1-k)*(1-k)*(1-k);};
    Uint32 splashStart=SDL_GetTicks(),splashEnd=splashStart+2200; enterAt=splashEnd-250; string toast; float cutAt=0,cutFx=0; int dirty=4; Uint32 toastAt=0,autoAt=0; int rate=0,codec=0; auto say=[&](const string&m){toast=m;toastAt=SDL_GetTicks();};
    long long written=0; string exOut; Uint32 exStart=0; bool exCancel=false; FILE*ex=nullptr; int exF=0,exN=0; SDL_Texture*target=nullptr;
    auto total=[&]{float e=0;for(auto&c:clips)e=std::max(e,c.start+c.len);return e;};
    auto reset=[&]{for(auto&c:clips)c.dec.reset();};
    auto stop=[&]{playing=false;SDL_ClearQueuedAudio(dev);};
    auto stopRec=[&]{
        if(!rec)return; rec=false; SDL_CloseAudioDevice(mic); stop(); if(take.empty())return;
        string path="voice_"+std::to_string((long long)time(nullptr))+".wav"; std::ofstream f(path,std::ios::binary);
        auto u32=[&](uint32_t v){f.write((char*)&v,4);}; auto u16=[&](uint16_t v){f.write((char*)&v,2);};
        uint32_t n=uint32_t(take.size()*4); f<<"RIFF";u32(36+n);f<<"WAVEfmt ";u32(16);u16(3);u16(2);u32(SR);u32(SR*8);u16(8);u16(32);f<<"data";u32(n);
        f.write((char*)take.data(),n); f.close(); place(addMedia(path),recAt,0);
    };
    int lm=-1,lt=0; float ls=0;
    struct Ghost{float start,len;int track;bool visual;float life;}; std::vector<Ghost> ghosts;
    auto findSel=[&]{int best=-1;float d=1e9f;for(int i=0;i<(int)clips.size();i++)if(clips[i].media==lm){float q=std::fabs(clips[i].start-ls)+std::abs(clips[i].track-lt)*.5f+(i==sel?0:.01f);if(q<d){d=q;best=i;}}return best;};
    while(run){
        tb::Idle(win,playing||ex||rec);
        SDL_Event e; while(SDL_PollEvent(&e)){ImGui_ImplSDL2_ProcessEvent(&e);
            if(e.type==SDL_QUIT)run=false; if(SDL_GetTicks()<splashEnd&&(e.type==SDL_MOUSEBUTTONDOWN||e.type==SDL_KEYDOWN)){splashEnd=SDL_GetTicks();enterAt=splashEnd;continue;} if(e.type==SDL_MOUSEBUTTONUP||e.type==SDL_KEYDOWN||e.type==SDL_KEYUP||e.type==SDL_TEXTINPUT||e.type==SDL_DROPFILE)dirty=4;
            if(e.type==SDL_DROPFILE){if(!ex){stop();import(e.drop.file);home=false;}SDL_free(e.drop.file);}}
        ImGui_ImplSDLRenderer2_NewFrame(); ImGui_ImplSDL2_NewFrame(); ImGui::NewFrame();
        tb::Draw(win,"ColorFlow 1.1.0",playing||ex||rec);
        for(auto&m:media)if(m.job.valid()&&m.job.wait_for(std::chrono::seconds(0))==std::future_status::ready)m.pcm=m.job.get();
        if(rec){float b[4096];Uint32 n;level*=.9f;while((n=SDL_DequeueAudio(mic,b,sizeof b))>0){take.insert(take.end(),b,b+n/4);for(Uint32 i=0;i<n/4;i++)level=std::max(level,std::fabs(b[i]));}}
        if(rec&&(home||ex))stopRec();
        if(sel>=0&&sel<(int)clips.size()){lm=clips[sel].media;ls=clips[sel].start;lt=clips[sel].track;}
        ImGuiIO&io=ImGui::GetIO(); bool play=false,split=false,del=false;
        if(!io.WantTextInput&&!ex&&!home){
            if(io.KeyCtrl&&ImGui::IsKeyPressed(ImGuiKey_Z)&&!hist.empty()){redo.push_back(cur);cur=hist.back();hist.pop_back();std::istringstream f(cur);restore(f);sel=findSel();}
            play=ImGui::IsKeyPressed(ImGuiKey_Space,false); split=ImGui::IsKeyPressed(ImGuiKey_B,false)||(ImGui::IsKeyPressed(ImGuiKey_S,false)&&!io.KeyCtrl); del=ImGui::IsKeyPressed(ImGuiKey_Delete)||ImGui::IsKeyPressed(ImGuiKey_Backspace,false); if(ImGui::IsKeyPressed(ImGuiKey_Home)){stop();T=0;scrollTo=0;} if(ImGui::IsKeyPressed(ImGuiKey_End)){stop();T=total();} if(del&&kfSel&&sel>=0&&sel<(int)clips.size()){for(int g=0;g<6;g++)dropKeys(clips[sel],g,ktime);del=false;kfSel=false;say("Keyframe removed");}
            if(io.KeyCtrl&&ImGui::IsKeyPressed(ImGuiKey_S,false)){
                string p=io.KeyShift?pickProject(true):projPath;
                if(!p.empty()){if(save(p)){projPath=p;say("Project saved");}else say("Could not save the project");}}
            if(ImGui::IsKeyPressed(ImGuiKey_M,false)&&!io.KeyCtrl){bool gone=false;for(size_t i=0;i<marks.size();i++)if(std::fabs(marks[i]-T)<.1f){marks.erase(marks.begin()+i);gone=true;break;}if(!gone)marks.push_back(T);say(gone?"Marker removed":"Marker added");}
            if(io.KeyCtrl&&io.KeyShift&&ImGui::IsKeyPressed(ImGuiKey_V,false)&&hasClip&&sel>=0&&sel<(int)clips.size()){Clip&c=clips[sel];
                for(int i=0;i<NP;i++){c.p[i]=clipb.p[i];for(auto&k:c.p[i].k)k.t+=c.in-clipb.in;}
                for(int i=0;i<5;i++)c.adj[i]=clipb.adj[i];
                c.fin=clipb.fin;c.fout=clipb.fout;c.diss=clipb.diss;c.sin_=clipb.sin_;c.sout=clipb.sout;c.sdur=clipb.sdur;c.mute=clipb.mute;c.flipV=clipb.flipV;if(!c.text.empty()&&!clipb.text.empty())c.style=clipb.style;
                if(c.text.empty()&&clipb.text.empty()){c.cl=clipb.cl;c.ct=clipb.ct;c.cr=clipb.cr;c.cb=clipb.cb;}
                say("Properties pasted");}
            if(sel!=kfClip)kfSel=false; bool onSel=sel>=0&&sel<(int)clips.size();
            if(io.KeyCtrl&&ImGui::IsKeyPressed(ImGuiKey_C,false)&&kfSel&&onSel){kclip.clear();for(int i=0;i<NP;i++){int j=keyAt(clips[sel].p[i],ktime);if(j>=0)kclip.push_back({i,clips[sel].p[i].k[j]});}say("Keyframe copied");}
            else if(io.KeyCtrl&&ImGui::IsKeyPressed(ImGuiKey_C,false)&&onSel)kclip.clear();
            if(io.KeyCtrl&&!io.KeyShift&&ImGui::IsKeyPressed(ImGuiKey_V,false)&&!kclip.empty()&&onSel){Clip&c=clips[sel];
                if(c.has(T)){float t=c.in+(T-c.start)*c.spd;for(auto&kv:kclip){Prop&p=c.p[kv.first];p.set(t,kv.second.v);int j=keyAt(p,t);if(j>=0){Key q=kv.second;q.t=p.k[j].t;p.k[j]=q;}}say("Keyframe pasted");}
                else say("Move the playhead over the selected clip");}
            if(!kfSel&&io.KeyCtrl&&ImGui::IsKeyPressed(ImGuiKey_C,false)&&sel>=0&&sel<(int)clips.size()){clipb=clips[sel];clipb.dec.reset();hasClip=true;}
            if(io.KeyCtrl&&!io.KeyShift&&ImGui::IsKeyPressed(ImGuiKey_V,false)&&hasClip&&kclip.empty()){Clip c=clipb;c.start=T;clips.push_back(c);sel=(int)clips.size()-1;tidy(sel);}
            if(ImGui::IsKeyPressed(ImGuiKey_N,false))snapOn=!snapOn;
            bool q=ImGui::IsKeyPressed(ImGuiKey_Q,false),w=ImGui::IsKeyPressed(ImGuiKey_W,false);
            if((q||w)&&sel>=0&&sel<(int)clips.size()&&clips[sel].has(T)&&T>clips[sel].start+.05f){
                Clip&c=clips[sel];float l=T-c.start,end=c.start+c.len,gone=q?l:c.len-l;
                if(q){c.in+=l*c.spd;c.len-=l;if(!magnet||c.track)c.start=T;}else c.len=l;
                if(magnet&&c.track==0&&media[c.media].visual)for(auto&o:clips)if(&o!=&c&&o.track==0&&media[o.media].visual&&o.start>=end-.01f)o.start-=gone;}
            if(io.KeyShift&&ImGui::IsKeyPressed(ImGuiKey_Z,false)&&!io.KeyCtrl&&total()>0){zoomTo=std::max(5.f,std::min(400.f,(io.DisplaySize.x-130)/total()));scrollTo=0;}
            if(ImGui::IsKeyPressed(ImGuiKey_P,false))magnet=!magnet;
            if(io.KeyCtrl&&ImGui::IsKeyPressed(ImGuiKey_Y)&&!redo.empty()){hist.push_back(cur);cur=redo.back();redo.pop_back();std::istringstream f(cur);restore(f);sel=findSel();}
            if(io.KeyCtrl&&ImGui::IsKeyPressed(ImGuiKey_D,false)&&sel>=0&&sel<(int)clips.size()){Clip c=clips[sel];c.dec.reset();c.start+=c.len;clips.push_back(c);sel=(int)clips.size()-1;tidy(sel);}
            if(ImGui::IsKeyPressed(ImGuiKey_LeftArrow)){stop();T=std::max(0.f,T-1.f/FPS);}
            if(ImGui::IsKeyPressed(ImGuiKey_RightArrow)){stop();T+=1.f/FPS;}
            if(io.KeyCtrl&&ImGui::IsKeyPressed(ImGuiKey_O,false)){stop();thumbs.clear();hasClip=false;if(load()){cur=snapshot();hist.clear();redo.clear();}sel=-1;kfSel=false;}
        }
        ImVec2 D(io.DisplaySize.x,io.DisplaySize.y-tb::H); float top=D.y*.6f; // area below the title bar
        auto begin=[&](const char*n,float x,float y,float w,float h){float o_=1-in(n[0]=='L'?0.f:n[0]=='T'?.18f:n[2]=='o'?.12f:.06f);
            if(n[0]=='L')x-=o_*w; else if(n[0]=='T')y+=o_*h; else if(n[2]=='o')x+=o_*w; else y-=o_*h;ImGui::SetNextWindowPos({x,y+tb::H});ImGui::SetNextWindowSize({w,h});
            ImGui::Begin(n,nullptr,ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoCollapse|(n[0]=='T'?ImGuiWindowFlags_NoScrollWithMouse:0));};
        if(home){
            ImGui::SetNextWindowPos({0,tb::H});ImGui::SetNextWindowSize(D);ImGui::Begin("Home",nullptr,ImGuiWindowFlags_NoDecoration);
            order=0; auto mid=[&](float w){ImGui::SetCursorPosY(ImGui::GetCursorPosY()+30*(1-in(.07f*order++)));ImGui::SetCursorPosX((D.x-w)/2);};
            ImGui::TextColored(lime,"~ ColorFlow");
            auto line=[&](ImFont*f,const char*t,ImVec4 col){ImGui::PushFont(f);mid(ImGui::CalcTextSize(t).x);ImGui::TextColored(col,"%s",t);ImGui::PopFont();};
            ImGui::SetCursorPosY(D.y*.18f+(1-page)*60); line(big,"Edit your videos",white); line(serif,"way faster",lime); line(big,"and animate everything.",white);
            ImGui::Dummy({0,16});
            {ImVec2 p=ImGui::GetCursorScreenPos();float t=float(ImGui::GetTime()),k=in(.3f);
             for(int i=0;i<25;i++){float h=(3+11*std::fabs(sinf(t*2.2f+i*.55f))*(1-std::fabs(i-12)/16.f))*k,x=D.x/2-150+i*12.f;
                 ImGui::GetWindowDrawList()->AddRectFilled({x,p.y+14-h},{x+5,p.y+14+h},IM_COL32(198,244,50,200),3);}
             ImGui::Dummy({0,32});}
            mid(280); ImGui::PushStyleColor(ImGuiCol_Button,lime);ImGui::PushStyleColor(ImGuiCol_Text,black); bool fresh=Btn("New project",{280,48}); if(fresh){marks.clear();projPath="project.cflow";std::error_code e;std::filesystem::copy_file("project.cflow","previous.cflow",std::filesystem::copy_options::overwrite_existing,e);} ImGui::PopStyleColor(2); if(fresh){clips.clear();media.clear();thumbs.clear();hasClip=false;hist.clear();cur=snapshot();sel=-1;T=0;home=false;}
            mid(280); if(Btn("Open project file...",{280,40})){string p=pickProject(false);if(!p.empty()){thumbs.clear();hasClip=false;if(load(p)){projPath=p;cur=snapshot();hist.clear();redo.clear();sel=-1;home=false;}else say("This file is not a valid project");}}
            static Uint32 autoFor=~0u; static bool hasAuto=false; if(autoFor!=enterAt){autoFor=enterAt;hasAuto=std::filesystem::exists("autosave.cflow");}
            if(hasAuto){mid(280); if(Btn("Recover autosave",{280,40})){thumbs.clear();hasClip=false;if(load("autosave.cflow")){projPath="project.cflow";cur=snapshot();hist.clear();redo.clear();sel=-1;home=false;}else say("Autosave is damaged");}}
            mid(280); if(Btn("Open saved project",{280,48})){thumbs.clear();hasClip=false;load();cur=snapshot();home=false;}
            ImGui::Dummy({0,20}); float cw=std::min(330.f,(D.x-80)/3);
            auto card=[&](const char*id,const char*title,const std::vector<string>&lines){ImGui::BeginChild(id,{cw,std::max(1.f,190*in(.45f))},true);ImGui::TextColored(lime,"%s",title);ImGui::Separator();for(auto&l:lines)ImGui::TextUnformatted(l.c_str());ImGui::EndChild();};
            std::vector<string> last={"No saved project yet."};
            static std::vector<string> cache; static Uint32 cacheFor=~0u; if(cacheFor!=enterAt){cacheFor=enterAt;std::ifstream f("project.cflow");size_t n=0;if(f>>n){last={std::to_string(n)+" item(s) in library"};for(size_t i=0;i<n&&i<5;i++){string q;f>>std::quoted(q);if(q!="text:")last.push_back(q.substr(q.find_last_of("/\\")+1));}} cache=last;} last=cache;
            mid(cw*3+16);card("a","Last project",last);ImGui::SameLine();
            card("b","How it works",{"1. Import into the library","2. Drag to the timeline","3. Add keyframes and effects","4. Export in 1080p MP4"});ImGui::SameLine();
            card("c","Shortcuts",{"Space   play / pause","B or S   split","Ctrl+D   duplicate","Ctrl+Z / Y   undo / redo","Ctrl+S   save"});
            ImGui::End();
        } else {
        ImGui::BeginDisabled(ex!=nullptr);
        begin("Library",0,0,270,top);
        ImGui::PushStyleColor(ImGuiCol_Button,lime);ImGui::PushStyleColor(ImGuiCol_Text,black);
        if(Btn("+ Import",{120,0}))for(auto&f:pickFiles())import(f);
        ImGui::PopStyleColor(2);ImGui::SameLine();
        bool wantText=Btn("+ Text",{100,0});
        auto addText=[&]{Clip c;int m=-1;for(int i=0;i<(int)media.size();i++)if(media[i].path=="text:")m=i;if(m<0)m=addMedia("text:");c.media=m;c.text="Your text";c.start=T;c.track=lanes(true);clips.push_back(c);sel=(int)clips.size()-1;tab=0;};
        if(wantText)addText();
        if(media.empty())ImGui::TextWrapped("Import videos, music and images. Then drag them to the timeline.");
        ImGui::SeparatorText("Voiceover"); ImGui::SetNextItemWidth(-1);
        if(ImGui::BeginCombo("##mic",micName.empty()?"System default mic":micName.c_str())){
            if(ImGui::Selectable("System default mic",micName.empty()))micName="";
            for(int i=0;i<SDL_GetNumAudioDevices(1);i++){const char*n=SDL_GetAudioDeviceName(i,1);if(n&&ImGui::Selectable(n,micName==n))micName=n;}
            ImGui::EndCombo();}
        if(Btn(rec?"Stop recording":"Record",{-1,0})){
            if(rec)stopRec();
            else{SDL_AudioSpec w{};w.freq=SR;w.format=AUDIO_F32SYS;w.channels=2;w.samples=1024;
                mic=SDL_OpenAudioDevice(micName.empty()?nullptr:micName.c_str(),1,&w,nullptr,0);
                if(mic){rec=true;take.clear();recAt=T;SDL_PauseAudioDevice(mic,0);play=!playing;}
                else ImGui::OpenPopup("micerr");}
        }
        if(ImGui::BeginPopup("micerr")){ImGui::Text("Could not open this microphone.");ImGui::EndPopup();}
        if(rec){ImGui::ProgressBar(std::min(1.f,level),{-1,8},"");{ImVec2 p=ImGui::GetCursorScreenPos();float k=.5f+.5f*sinf(float(ImGui::GetTime())*5);
            ImGui::GetWindowDrawList()->AddCircleFilled({p.x+8,p.y+10},4+2*k,IM_COL32(232,64,64,int(150+105*k)));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX()+22);ImGui::Text("REC %.1fs",take.size()/2.f/SR);}}
        ImGui::Separator();
        thumbs.resize(media.size()); bool made=false;
        for(int i=0;i<(int)media.size();i++){Media&m=media[i];if(m.path=="text:")continue;ImGui::PushID(i);
            string nm=m.path.substr(m.path.find_last_of("/\\")+1);float*in_=ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("in"),0);ease_(*in_,1,10);ImGui::SetCursorPosX(ImGui::GetCursorPosX()+40*(1-*in_));
            ImVec2 a=ImGui::GetCursorScreenPos();
            Btn("##item",{-1,96});
            if(ImGui::BeginDragDropSource()){ImGui::SetDragDropPayload("M",&i,sizeof i);ImGui::TextUnformatted(nm.c_str());ImGui::EndDragDropSource();}
            auto*dl=ImGui::GetWindowDrawList();
            if(m.visual&&!ex){if(!thumbs[i]&&!made){made=true;thumbs[i]=std::make_shared<Dec>();float z[5]={},box[4];Dec&d=*thumbs[i];d.get(m,0,z,"",box);if(d.p){pipeClose(d.p);d.p=nullptr;}}
                if(thumbs[i]&&thumbs[i]->tex)dl->AddImage((ImTextureID)(intptr_t)thumbs[i]->tex,{a.x+8,a.y+6},{a.x+136,a.y+78});}
            else dl->AddText({a.x+12,a.y+32},LIME,"AUDIO");
            char d[16];snprintf(d,16,"%.1fs",m.dur);dl->AddText({a.x+146,a.y+10},WHITE,d);
            dl->PushClipRect(a,{a.x+236,a.y+96},true);dl->AddText({a.x+8,a.y+78},WHITE,nm.c_str());dl->PopClipRect();
            if(Btn("Add to timeline",{-90,0}))place(i,-1,0); ImGui::SameLine(); if(Btn("Remove",{-1,0})){int uses=0;for(auto&c:clips)uses+=c.media==i;if(uses)ask=i;else kill_=i;}
            ImGui::PopID();}
        ImGui::End();
        if(ask>=0)ImGui::OpenPopup("Remove media?");
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha,ImGui::IsPopupOpen("Remove media?")?std::max(.05f,tb::FadeIn("remove")):1.f);
        if(ImGui::BeginPopupModal("Remove media?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){ImGui::Text("This also removes its clips from the timeline.\nThis cannot be undone.");
            if(Btn("Remove",{140,0})){kill_=ask;ask=-1;ImGui::CloseCurrentPopup();} ImGui::SameLine(); if(Btn("Keep",{140,0})){ask=-1;ImGui::CloseCurrentPopup();} ImGui::EndPopup();}
        ImGui::PopStyleVar();
        if(!ex&&kill_>=0&&kill_<(int)media.size()){stop();
            for(int i=(int)clips.size()-1;i>=0;i--){if(clips[i].media==kill_)clips.erase(clips.begin()+i);else if(clips[i].media>kill_)clips[i].media--;}
            media.erase(media.begin()+kill_); if(kill_<(int)thumbs.size())thumbs.erase(thumbs.begin()+kill_);
            tidy(-1); sel=-1;lm=-1;hasClip=false;kfSel=false;hist.clear();redo.clear();cur=snapshot();kill_=-1;say("Removed from library");}
        begin("Preview",270,0,D.x-630,top);
        if(Btn("Home")){stop();if(!clips.empty())save();home=true;} ImGui::SameLine();
                play|=Btn(playing?"Pause":"Play"); ImGui::SameLine();
        split|=Btn("Split"); ImGui::SameLine(); del|=Btn("Delete"); 
        if(Btn("Save as")){string p=pickProject(true);if(!p.empty()){if(save(p)){projPath=p;say("Project saved");}else say("Could not save the project");}}
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Ctrl+Shift+S   |   M: marker   |   Ctrl+Shift+V: paste properties"); ImGui::SameLine();
        ImGui::Checkbox("Crop",&crop); ImGui::SameLine(); ImGui::Checkbox("Snap (N)",&snapOn); ImGui::SameLine(); ImGui::Checkbox("Magnet (P)",&magnet); ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button,lime);ImGui::PushStyleColor(ImGuiCol_Text,black);
        bool doExport=false;static int fmt=0,res=0,ratio=0;
        if(Btn("Export"))ImGui::OpenPopup("Export"); ImGui::PopStyleColor(2);
        static float pop_=0; if(!ImGui::IsPopupOpen("Export"))pop_=0; else ease_(pop_,1,14);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha,std::max(.05f,pop_));ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{8,2+6*pop_});
        if(ImGui::BeginPopup("Export")){ImGui::SetNextItemWidth(180);ImGui::Combo("Format",&fmt,"MP4 video\0MP3 audio\0WAV audio\0");
            if(fmt==0){ImGui::SetNextItemWidth(180);ImGui::Combo("Resolution",&res,"1080p\0""720p (faster)\0");}
            if(fmt==0){
                ImGui::SetNextItemWidth(180);ImGui::Combo("Codec",&codec,"H.264\0H.265\0");
                ImGui::SetNextItemWidth(180);ImGui::Combo("Bitrate",&rate,"Auto\0""8 Mbps\0""10 Mbps\0""12 Mbps\0""20 Mbps\0");
                auto preset=[&](int ar,int br){ratio=ar;res=0;codec=0;rate=br;PW=ar==0?960:540;PH=ar==1?960:540;W=PW;H=PH;reset();};
                ImGui::Checkbox("Hardware acceleration (GPU)",&useGpu);
                if(Btn("YouTube"))preset(0,3); ImGui::SameLine(); if(Btn("TikTok / Reels"))preset(1,2); ImGui::SameLine(); if(Btn("Square post"))preset(2,1);}
            if(Btn("Save as...",{-1,0})){doExport=true;ImGui::CloseCurrentPopup();}ImGui::EndPopup();}
        ImGui::PopStyleVar(2);
        ImGui::SameLine();ImGui::SetNextItemWidth(80);
        if(ImGui::Combo("##ratio",&ratio,"16:9\0""9:16\0""1:1\0")){PW=ratio==0?960:540;PH=ratio==1?960:540;W=PW;H=PH;reset();}
        string outPath=doExport&&total()>0?pickSave(fmt):"";
        if(!outPath.empty()){
            for(auto&m:media)if(m.job.valid())m.pcm=m.job.get();
            stop(); std::vector<float> a(size_t(total()*SR)*2); mix(a.data(),0,(int)a.size()/2);
            std::ofstream("audio.f32",std::ios::binary).write((char*)a.data(),a.size()*4);
            const string in=" -f f32le -ar 48000 -ac 2 -i audio.f32 ";
            if(fmt){ if(FILE*f=pipeOpen("ffmpeg -v error -y"+in+(fmt==1?"-c:a libmp3lame -b:a 192k":"-c:a pcm_s16le")+" \""+outPath+"\"",false)){char b[64];while(fgets(b,64,f)){}say(pipeClose(f)?"Export failed: check disk space and FFmpeg":"Export finished");} remove("audio.f32"); }
            else{
                W=res?PW*4/3:PW*2;H=res?PH*4/3:PH*2;reset(); exF=0; exN=int(total()*FPS);
                target=SDL_CreateTexture(R,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_TARGET,W,H);
                string vc=videoCodec(codec==1); say(vc.find("nvenc")!=string::npos?"Exporting with NVIDIA GPU":vc.find("qsv")!=string::npos?"Exporting with Intel GPU":vc.find("amf")!=string::npos?"Exporting with AMD GPU":"Exporting with CPU");
                if(rate){const char*br[5]={"","8M","10M","12M","20M"};size_t q=vc.find(" -crf ");if(q!=string::npos)vc.erase(q,8);size_t z=vc.find(" -b:v ");if(z!=string::npos)vc.erase(z);vc+=string(" -b:v ")+br[rate];}
                exOut=outPath;exStart=SDL_GetTicks();exCancel=false;
                ex=pipeOpen("ffmpeg -v error -y -f rawvideo -pix_fmt rgba -s "+std::to_string(W)+"x"+std::to_string(H)+" -r 30 -i -"+in+vc+" -pix_fmt yuv420p -c:a aac \""+outPath+"\"",true);
            }
        }
        ImGui::SameLine(); ImGui::Text("%.2fs",T);
        {ImVec2 av=ImGui::GetContentRegionAvail(),o=ImGui::GetCursorScreenPos();
         float k=std::max(.01f,std::min(av.x/W,av.y/H)*.92f),pw=k*W,ph=k*H; o.x+=(av.x-pw)/2;
         auto*dl=ImGui::GetWindowDrawList(); ImVec2 end(o.x+pw,o.y+ph);
         dl->AddRectFilled(o,end,IM_COL32(0,0,0,255)); dl->AddRect(o,end,LIME);
         {static float glow=0;ease_(glow,playing?1.f:0.f,6);float k=glow*(.7f+.3f*sinf(float(ImGui::GetTime())*3));
          if(k>.01f)for(int i=1;i<=4;i++)dl->AddRect({o.x-i*2.f,o.y-i*2.f},{end.x+i*2.f,end.y+i*2.f},IM_COL32(198,244,50,int(k*90/i)),float(i*2),0,2);}
         if(!ex){
            std::vector<std::pair<int,std::vector<ImVec2>>> quads;
            dl->PushClipRect(o,end,true);
            compose(T,[&](Clip&c,SDL_Texture*t,ImVec2*v,int a){
                auto at=[&](int i,int j){ImVec2 p=v[j*(GRID+1)+i];return ImVec2(o.x+p.x*pw/W,o.y+p.y*ph/H);};
                for(int j=0;j<GRID;j++)for(int i=0;i<GRID;i++)dl->AddImageQuad((ImTextureID)(intptr_t)t,at(i,j),at(i+1,j),at(i+1,j+1),at(i,j+1),
                    gridUV(c,i,j),gridUV(c,i+1,j),gridUV(c,i+1,j+1),gridUV(c,i,j+1),IM_COL32(255,255,255,a));
                quads.push_back({int(&c-clips.data()),{at(0,0),at(GRID,0),at(GRID,GRID),at(0,GRID)}});});
            dl->PopClipRect();
            std::vector<ImVec2> h;
            for(auto&q:quads)if(q.first==sel){auto&v=q.second; dl->AddQuad(v[0],v[1],v[2],v[3],LIME,2);
                h=v; for(int i=0;i<4;i++)h.push_back({(v[i].x+v[(i+1)%4].x)/2,(v[i].y+v[(i+1)%4].y)/2});
                for(auto&p:h){p.x=std::max(o.x,std::min(end.x,p.x));p.y=std::max(o.y,std::min(end.y,p.y));}
                static float grow[8]={}; for(int i=crop?4:0;i<8;i++){bool on=hd==i&&io.MouseDown[0]; bool near_=hypotf(io.MousePos.x-h[i].x,io.MousePos.y-h[i].y)<16;
                    ease_(grow[i],on||near_?1.f:0.f,18); if(near_||on)ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    dl->AddCircleFilled(h[i],7+5*grow[i],IM_COL32(0,0,0,160));dl->AddCircleFilled(h[i],6+4*grow[i],i<4?WHITE:LIME);}}
            ImVec2 back=ImGui::GetCursorScreenPos(); ImGui::SetCursorScreenPos(o); ImGui::InvisibleButton("canvas",{pw,ph});
            ImVec2 m=io.MousePos;
            if(sel>=0&&sel<(int)clips.size()&&clips[sel].has(T)&&ImGui::IsItemHovered()){Clip&c=clips[sel];float s=c.in+(T-c.start)*c.spd;
                if(io.MouseWheel!=0){float f=powf(1.08f,io.MouseWheel);c.p[2].put(s,c.p[2].at(s)*f);c.p[3].put(s,c.p[3].at(s)*f);dirty=4;}
                if(ImGui::IsMouseDoubleClicked(0)){for(int i=0;i<4;i++){c.p[i].k.clear();c.p[i].base=i<2?0.f:1.f;}say("Fitted to screen");}}
            if(ImGui::IsItemActivated()){hd=-1;
                for(int i=crop?4:0;i<(int)h.size();i++)if(hypotf(m.x-h[i].x,m.y-h[i].y)<16)hd=i;
                if(hd<0){sel=-1;for(auto&q:quads){int pos=0;for(int i=0;i<4;i++){ImVec2 a=q.second[i],b=q.second[(i+1)%4];pos+=(b.x-a.x)*(m.y-a.y)-(b.y-a.y)*(m.x-a.x)>0;}
                    if(pos==0||pos==4){sel=q.first;hd=8;}}}
            }
            if(ImGui::IsItemActive()&&sel>=0&&hd>=0&&(io.MouseDelta.x||io.MouseDelta.y)){
                Clip&c=clips[sel]; float s=c.in+(T-c.start)*c.spd,k2=W/pw;
                if(hd==8){c.p[0].put(s,c.p[0].at(s)+io.MouseDelta.x*1920/pw);c.p[1].put(s,c.p[1].at(s)+io.MouseDelta.y*1080/ph);}
                else{
                    float sx=c.p[2].at(s),sy=c.p[3].at(s),a=c.p[4].at(s)*0.0174533f;
                    auto local=[&](ImVec2 q){float dx=(q.x-o.x)*k2-W*(.5f+c.p[0].at(s)/1920),dy=(q.y-o.y)*k2-H*(.5f+c.p[1].at(s)/1080);
                        return ImVec2(dx*cosf(a)+dy*sinf(a),-dx*sinf(a)+dy*cosf(a));};
                    ImVec2 l=local(m),l0=local({m.x-io.MouseDelta.x,m.y-io.MouseDelta.y});
                    if(hd<4){float f=hypotf(l.x,l.y)/std::max(1.f,hypotf(l0.x,l0.y));c.p[2].put(s,sx*f);c.p[3].put(s,sy*f);}
                    else{ // 4 top, 5 right, 6 bottom, 7 left
                        bool vert=hd==4||hd==6; float sign=(hd==5||hd==6)?1.f:-1.f;
                        float&own=hd==4?c.ct:hd==5?c.cr:hd==6?c.cb:c.cl; float other=hd==4?c.cb:hd==5?c.cl:hd==6?c.ct:c.cr;
                        float dist=sign*(vert?l.y:l.x),dist0=sign*(vert?l0.y:l0.x),size=vert?H*fitOf(media[c.media]).y:W*fitOf(media[c.media]).x,sc=vert?sy:sx;
                        if(crop)own=std::max(0.f,std::min(.9f-other,own-(dist-dist0)/(size*std::max(.01f,sc))));
                        else c.p[vert?3:2].put(s,std::max(.02f,sc+(dist-dist0)/(size*std::max(.05f,.5f-own))));
                    }
                }
            }
            ImGui::SetCursorScreenPos(back);
         }}
        ImGui::End();

        begin("Properties",D.x-360,0,360,top);
        if(sel>=0&&sel<(int)clips.size()){
            Clip&c=clips[sel]; float s=c.in+std::max(0.f,std::min(c.len,T-c.start))*c.spd;
            const char*tabs[5]={"Video","Audio","Animate","Adjust","Speed"};
            for(int i=0;i<5;i++){if(i)ImGui::SameLine(0,4);bool on=tab==i;if(on){ImGui::PushStyleColor(ImGuiCol_Button,lime);ImGui::PushStyleColor(ImGuiCol_Text,black);}
                if(Btn(tabs[i]))tab=i; if(on){ImGui::PopStyleColor(2);
                    static float ux=0,uw=0; ImVec2 a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax(); float rx=a.x-ImGui::GetWindowPos().x; if(uw<=0){ux=rx;uw=b.x-a.x;} ease_(ux,rx,16); ease_(uw,b.x-a.x,16);
                    float px=ImGui::GetWindowPos().x+ux; ImGui::GetWindowDrawList()->AddRectFilled({px+6,b.y+2},{px+uw-6,b.y+5},LIME,2);}}
            if(tab!=lastTab){lastTab=tab;tabA=0;} tabA+=(1-tabA)*(1-expf(-io.DeltaTime*12));
            ImGui::Dummy({0,6+(1-tabA)*30});
            if(tab==2){
                ImGui::SeparatorText("Fade"); ImGui::SliderFloat("Fade in",&c.fin,0,std::min(10.f,c.len),"%.1fs",ImGuiSliderFlags_AlwaysClamp); ImGui::SliderFloat("Fade out",&c.fout,0,std::min(10.f,c.len),"%.1fs",ImGuiSliderFlags_AlwaysClamp); ImGui::SliderFloat("Dissolve in",&c.diss,0,2,"%.1fs");
                ImGui::SeparatorText("Slide"); const char*dirs="None\0Right\0Left\0Top\0Bottom\0";
                ImGui::Combo("Slide in",&c.sin_,dirs); ImGui::Combo("Slide out",&c.sout,dirs); ImGui::SliderFloat("Duration",&c.sdur,.1f,2,"%.1fs");
                ImGui::SeparatorText("One-click presets");
                auto zoomKeys=[&](float a,float b,float d){for(int i=2;i<4;i++){float base=c.p[i].base;c.p[i].k.clear();c.p[i].set(c.in,base*a);c.p[i].set(c.in+d*c.spd,base*b);c.p[i].k[0].x1=.34f;c.p[i].k[0].y1=b>a?1.4f:0;}};
                if(Btn("Zoom in"))zoomKeys(1,1.25f,c.len); ImGui::SameLine(); if(Btn("Zoom out"))zoomKeys(1.25f,1,c.len); ImGui::SameLine(); if(Btn("Pop"))zoomKeys(.3f,1,.4f);
                if(Btn("Clear zoom")){c.p[2].k.clear();c.p[3].k.clear();}
            }
            if(tab==3){const char*an[4]={"Brightness","Contrast","Saturation","Temperature"};
                for(int i=0;i<4;i++)ImGui::SliderFloat(an[i],&c.adj[i],-1,1,"%.2f");
                {const char*fn[5]={"Vivid","Warm","Cold","Vintage","Cinema"};const float fv[5][4]={{0,.15f,.35f,0},{0,0,.1f,.5f},{0,0,0,-.5f},{.05f,-.15f,-.35f,.35f},{-.05f,.25f,-.15f,-.1f}};
                ImGui::SeparatorText("Filters");for(int i=0;i<5;i++){if(i)ImGui::SameLine();if(ImGui::SmallButton(fn[i]))std::copy(fv[i],fv[i]+4,c.adj);}}
                bool mir=c.adj[4]>0;if(ImGui::Checkbox("Mirror",&mir))c.adj[4]=mir;
                if(Btn("Black & white"))c.adj[2]=-1; ImGui::SameLine(); if(Btn("Reset"))for(float&v:c.adj)v=0;}
            if(tab==4){float old=c.spd;if(ImGui::SliderFloat("Speed##value",&c.spd,.25f,4,"%.2fx",ImGuiSliderFlags_Logarithmic)){c.spd=std::max(.25f,std::min(4.f,c.spd));float was=c.len;c.len*=old/c.spd;
                for(auto&o:clips)if(&o!=&c&&o.track==c.track&&media[o.media].visual==media[c.media].visual&&o.start>=c.start+was-.01f)o.start+=c.len-was;}
                ImGui::TextDisabled("Audio pitch changes with speed.");}
            if(tab<2){
            if(tab==0&&!c.text.empty()){char b[1000];snprintf(b,sizeof b,"%s",c.text.c_str());if(ImGui::InputTextMultiline("Text",b,sizeof b,{0,80})&&b[0])c.text=b;
                ImGui::TextDisabled("Shift+Enter: new line");
                int v[8]={0,100,255,255,255,3,1,1};sscanf(c.style.c_str(),"%d %d %d %d %d %d %d %d",v,v+1,v+2,v+3,v+4,v+5,v+6,v+7);
                float col[3]={v[2]/255.f,v[3]/255.f,v[4]/255.f};bool sh=v[6],ch=false;
                ch|=ImGui::Combo("Font",&v[0],"Segoe\0Impact\0Georgia\0Consolas\0");ch|=ImGui::SliderInt("Size",&v[1],40,250,"%d%%");
                ch|=ImGui::ColorEdit3("Color",col);ch|=ImGui::SliderInt("Outline",&v[5],0,8);ch|=ImGui::Checkbox("Shadow",&sh);
                ch|=ImGui::Combo("Align",&v[7],"Left\0Center\0Right\0");
                if(ch){char t[96];snprintf(t,sizeof t,"%d %d %d %d %d %d %d %d",v[0],v[1],int(col[0]*255),int(col[1]*255),int(col[2]*255),v[5],int(sh),v[7]);c.style=t;}}
            if(tab==1){prop=6;ImGui::Checkbox("Mute",&c.mute);ImGui::SameLine();
                if(Btn("Normalize")){Media&m=media[c.media];if(m.job.valid())m.pcm=m.job.get();
                    float pk=0;for(size_t i=size_t(c.in*double(SR))*2,e=std::min(m.pcm.size(),size_t((c.in+c.len*c.spd)*double(SR))*2);i<e;i++)pk=std::max(pk,std::fabs(m.pcm[i]));
                    if(pk>.001f){c.p[6].k.clear();c.p[6].base=std::min(4.f,.89f/pk);say("Audio normalized");}else say("This clip has no audio");}} else if(prop==6)prop=0;
            else if(Btn("Keyframe all"))for(int i:{0,1,2,3,4,5,7,8})c.p[i].set(s,c.p[i].at(s));
            if(tab==0){ImGui::SameLine();ImGui::Checkbox("Uniform scale",&lock);
                ImVec2 f=fitOf(media[c.media]);float z=0;if(Btn("Fit"))z=1;ImGui::SameLine();if(Btn("Fill"))z=1/std::min(f.x,f.y);
                if(z>0)for(int i=0;i<4;i++){c.p[i].k.clear();c.p[i].base=i<2?0:z;}
                bool mh=c.adj[4]>0; if(Btn(mh?"Mirrored: on":"Mirror"))c.adj[4]=!mh; ImGui::SameLine(); if(Btn(c.flipV?"Flipped: on":"Flip vertical"))c.flipV=!c.flipV;
                ImGui::SameLine(); if(Btn("Reset perspective"))for(int i=7;i<9;i++){c.p[i].k.clear();c.p[i].base=0;}}
            for(int g=0;g<6;g++){if((tab==0)==(g==4))continue;ImGui::PushID(g);int f=GF[g];
                bool on=false,anim=false;for(int i=f;i<f+GC[g];i++){on|=keyAt(c.p[i],s)>=0;anim|=!c.p[i].k.empty();}
                if(diamond(on,anim)){prop=f;if(on)dropKeys(c,g,s);else for(int i=f;i<f+GC[g];i++)c.p[i].set(s,c.p[i].at(s));}
                ImGui::SameLine();ImGui::SetNextItemWidth(190);
                float v[2]={c.p[f].at(s),GC[g]>1?c.p[f+1].at(s):0},old=v[0];float speed=g==5?.5f:g==1||g>2?.01f:1.f;
                int n=(g==0||g==5||(g==1&&!lock))?2:1;
                float mn=g==5?-70.f:0.f,mx=g==5?70.f:g==3?1.f:4.f; bool lim=g>=3;
                if(ImGui::DragScalarN(GN[g],ImGuiDataType_Float,v,n,speed,lim?&mn:nullptr,lim?&mx:nullptr,"%.2f",lim?ImGuiSliderFlags_AlwaysClamp:0)){prop=f;
                    if(g==1&&lock){v[1]=c.p[3].at(s)*(std::fabs(old)>.001f?v[0]/old:1);n=2;}
                    for(int i=0;i<n;i++){if(anim)c.p[f+i].set(s,v[i]);else c.p[f+i].base=v[i];}}
                ImGui::PopID();}
            {float prev=-1e9f,next=1e9f;for(auto&q:c.p)for(auto&k:q.k){if(k.t<s-.5f/FPS)prev=std::max(prev,k.t);if(k.t>s+.5f/FPS)next=std::min(next,k.t);}
             if(Btn("< Prev key")&&prev>-1e8f){stop();T=c.start+(prev-c.in)/c.spd;} ImGui::SameLine();
             if(Btn("Next key >")&&next<1e8f){stop();T=c.start+(next-c.in)/c.spd;}}
            Prop&p=c.p[prop]; int ki=-1; for(int i=0;i<(int)p.k.size();i++)if(p.k[i].t<=s+.001f)ki=i;
            int grp=0;for(int g=0;g<6;g++)if(GF[g]==prop)grp=g;
            ImGui::SeparatorText((string(GN[grp])+" curve").c_str());
            if(ki>=0){ Key&k=p.k[ki];
                struct Ease{const char*name;float x1,y1,x2,y2;int mode;};
                static const Ease E[]={{"Linear",.33f,.33f,.67f,.67f,0},{"Smooth",.42f,0,.58f,1,0},{"Ease in",.55f,0,1,1,0},{"Ease out",0,0,.45f,1,0},{"Sine",.37f,0,.63f,1,0},
                    {"Quad",.45f,0,.55f,1,0},{"Cubic",.65f,0,.35f,1,0},{"Quart",.76f,0,.24f,1,0},{"Expo",.87f,0,.13f,1,0},{"Circ",.85f,0,.15f,1,0},
                    {"Fast start",.16f,1,.3f,1,0},{"Fast end",.7f,0,.84f,0,0},{"Overshoot",.34f,1.56f,.64f,1,0},{"Anticipate",.36f,0,.66f,-.56f,0},{"Back",.68f,-.6f,.32f,1.6f,0},
                    {"Bounce",0,0,1,1,2},{"Elastic",0,0,1,1,3},{"Steps",0,0,1,1,4},{"Hold",0,0,1,1,1}};
                const float gw=ImGui::GetContentRegionAvail().x; auto*dl=ImGui::GetWindowDrawList();
                auto plot=[&](const Key&key,ImVec2 at,float w,float h,float th){ImVec2 pts[41];for(int n=0;n<41;n++){float u=n/40.f;pts[n]={at.x+u*w,at.y+h-shape(key,u)*h};}dl->AddPolyline(pts,41,LIME,0,th);};
                for(int i=0;i<IM_ARRAYSIZE(E);i++){ImGui::PushID(100+i);if(i%5)ImGui::SameLine(0,4);ImVec2 at=ImGui::GetCursorScreenPos();const float bw=(gw-16)/5;
                    Key t{0,0,E[i].x1,E[i].y1,E[i].x2,E[i].y2,E[i].mode};
                    if(ImGui::Button("##e",{bw,40})){k.x1=t.x1;k.y1=t.y1;k.x2=t.x2;k.y2=t.y2;k.hold=t.hold;}
                    if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",E[i].name);
                    plot(t,{at.x+8,at.y+10},bw-16,20,1.5f);ImGui::PopID();}
                bool rm=Btn("Remove keyframe"); ImGui::SameLine();
                if(Btn("Apply to all"))for(int i=GF[grp];i<GF[grp]+GC[grp];i++)for(auto&q:c.p[i].k){q.x1=k.x1;q.y1=k.y1;q.x2=k.x2;q.y2=k.y2;q.hold=k.hold;}
                const float S=110; ImVec2 o=ImGui::GetCursorScreenPos();
                auto P=[&](float x,float y){return ImVec2(o.x+10+x*(gw-20),o.y+S*(1.7f-y));};
                dl->AddRectFilled(o,{o.x+gw,o.y+S*2.4f},IM_COL32(20,20,20,255),8);
                for(int i=0;i<=4;i++){dl->AddLine(P(i/4.f,0),P(i/4.f,1),IM_COL32(60,60,60,255));dl->AddLine(P(0,i/4.f),P(1,i/4.f),IM_COL32(60,60,60,255));}
                plot(k,P(0,0),gw-20,S,3);
                if(ki+1<(int)p.k.size()){float u=std::max(0.f,std::min(1.f,(s-k.t)/(p.k[ki+1].t-k.t)));dl->AddCircleFilled(P(u,shape(k,u)),6,IM_COL32(255,170,40,255));}
                if(k.hold==0){float*h_[2][2]={{&k.x1,&k.y1},{&k.x2,&k.y2}};
                    for(int i=0;i<2;i++){float&x=*h_[i][0],&y=*h_[i][1];ImVec2 q=P(x,y);
                        dl->AddLine(P((float)i,(float)i),q,WHITE);dl->AddCircleFilled(q,8,WHITE);
                        ImGui::SetCursorScreenPos({q.x-11,q.y-11});ImGui::PushID(i);ImGui::InvisibleButton("h",{22,22});
                        if(ImGui::IsItemActive()){x=std::max(0.f,std::min(1.f,x+io.MouseDelta.x/(gw-20)));y=std::max(-.7f,std::min(1.7f,y-io.MouseDelta.y/S));}
                        ImGui::PopID();}}
                ImGui::SetCursorScreenPos(o);ImGui::Dummy({gw,S*2.4f});
                if(k.hold==0){float b4[4]={k.x1,k.y1,k.x2,k.y2};
                    if(ImGui::DragFloat4("Bezier",b4,.01f,-.7f,1.7f,"%.2f",ImGuiSliderFlags_AlwaysClamp)){k.x1=std::max(0.f,std::min(1.f,b4[0]));k.y1=b4[1];k.x2=std::max(0.f,std::min(1.f,b4[2]));k.y2=b4[3];}}
                for(int i=GF[grp]+1;i<GF[grp]+GC[grp];i++){int j=keyAt(c.p[i],k.t);if(j>=0){Key q=k;q.v=c.p[i].k[j].v;c.p[i].k[j]=q;}}
                if(rm)dropKeys(c,grp,k.t);
            } else ImGui::TextDisabled("Click <> to add a keyframe");
            }
        } else ImGui::TextWrapped("Import or drop video, images, MP3 or WAV, then select a clip.");
        ImGui::End();

        begin("Timeline",0,top,D.x,D.y-top);
        {auto*dl=ImGui::GetWindowDrawList(); ImVec2 o=ImGui::GetCursorScreenPos(); float x0=o.x+50; const float RH=54;
         if(ImGui::IsWindowHovered()&&io.MouseWheel!=0){ if(io.KeyCtrl){float at=(io.MousePos.x-x0)/zoom+scroll;zoomTo=std::max(5.f,std::min(400.f,zoomTo*powf(1.2f,io.MouseWheel)));scrollTo=std::max(0.f,at-(io.MousePos.x-x0)/zoomTo);}
             else scrollTo=std::max(0.f,scrollTo-io.MouseWheel*100/zoom); }
         if(ImGui::IsWindowHovered()&&ImGui::IsMouseDragging(2,0)){scrollTo=std::max(0.f,scrollTo-io.MouseDelta.x/zoom);scroll=scrollTo;}
         if(drag&&io.MouseDown[0]){float push=io.MousePos.x>D.x-60?1.f:(io.MousePos.x<x0+30&&io.MousePos.x>0)?-1.f:0.f;scrollTo=std::max(0.f,scrollTo+push*500*io.DeltaTime/zoom);}
         float ease=1-expf(-io.DeltaTime*14); zoom+=(zoomTo-zoom)*ease; scroll+=(scrollTo-scroll)*ease;
         auto X=[&](float t){return x0+(t-scroll)*zoom;};
         float mt=std::max(0.f,(io.MousePos.x-x0)/zoom+scroll);
         int vr=drag==2?dragV:lanes(true)+1,rows=vr+lanes(false)+1;
         auto rowOf=[&](Clip&c){return media[c.media].visual?vr-1-c.track:vr+c.track;};
         ImGui::InvisibleButton("tl",{std::max(1.f,ImGui::GetContentRegionAvail().x),24+RH*(rows+1)});
         int row=int(std::floor((io.MousePos.y-o.y-24)/RH));
         int before=sel;
         if(ImGui::IsItemActivated()){drag=1; dragV=vr; kfSel=false;
             if(io.MousePos.y>=o.y+24){int was=sel;sel=-1;float best=1e9f,mx=io.MousePos.x;
                 for(int i=0;i<(int)clips.size();i++){Clip&c=clips[i];if(rowOf(c)!=row)continue;float L=X(c.start),Rr=X(c.start+c.len);if(mx<L-9||mx>Rr+9)continue;
                     float d=(mx>=L&&mx<=Rr?0.f:10.f)-(i==was?1.f:0.f);if(d<best){best=d;sel=i;float g=std::min(18.f,(Rr-L)/3+2);drag=mx>Rr-g?3:mx<L+g?4:2;}}}
         }
         if(ImGui::IsItemActivated()&&sel>=0&&sel==before&&rowOf(clips[sel])==row){Clip&c=clips[sel]; float ky=io.MousePos.y-(o.y+24+row*RH+RH-11);
             for(auto&q:c.p)for(auto&k:q.k){float x=c.start+(k.t-c.in)/c.spd;if(hypotf(X(x)-io.MousePos.x,ky)<=8){drag=5;kfSel=true;kfClip=sel;ktime=k.t;T=x;stop();}}}
         if(ImGui::IsItemActivated()&&sel>=0)raw=clips[sel].start;
         auto nearT=[&](float t,bool head){float best=-1,d=9/zoom;auto test=[&](float e){if(std::fabs(t-e)<d){d=std::fabs(t-e);best=e;}};
             test(0);if(head)test(T);for(float t:marks)test(t);for(int i=0;i<(int)clips.size();i++)if(i!=sel||drag==1){test(clips[i].start);test(clips[i].start+clips[i].len);}return best;};
         guide=-1; if(ImGui::IsItemActive()&&snapOn&&(drag==1||drag==3||drag==4)){float g=nearT(mt,drag!=1);if(g>=0)mt=guide=g;}
         for(float t:marks)ImGui::GetWindowDrawList()->AddLine({X(t),o.y},{X(t),o.y+24+rows*RH},IM_COL32(255,170,40,220),2);
         if(ImGui::BeginDragDropTarget()){if(auto*pl=ImGui::AcceptDragDropPayload("M")){int i=*(const int*)pl->Data;place(i,mt,std::max(0,media[i].visual?vr-1-row:row-vr));}ImGui::EndDragDropTarget();}
         if(ImGui::IsItemActive()){
             if(drag==5&&sel>=0){ if(ImGui::IsMouseDragging(0,4)){Clip&c=clips[sel];float nt=std::max(c.in,std::min(c.in+c.len*c.spd,c.in+(mt-c.start)*c.spd));
                 bool busy=false;for(auto&q:c.p){int a=keyAt(q,ktime),b=keyAt(q,nt);if(a>=0&&b>=0&&a!=b)busy=true;}
                 if(!busy){for(auto&q:c.p){int a=keyAt(q,ktime);if(a>=0)q.k[a].t=nt;}ktime=nt;T=c.start+(nt-c.in)/c.spd;}}}
             else if(drag==1){T=mt;stop();}
             else if(sel>=0){Clip&c=clips[sel]; bool vis=media[c.media].visual,img=media[c.media].image;
                 if(drag==2){raw+=io.MouseDelta.x/zoom; float st_=std::max(0.f,raw),g=snapOn?nearT(st_,true):-1;
                     if(g>=0)st_=guide=g; else if(snapOn&&(g=nearT(st_+c.len,true))>=0&&g>=c.len){st_=g-c.len;guide=g;}
                     c.start=st_; c.track=std::max(0,vis?vr-1-row:row-vr);}
                 else if(drag==3){c.len=std::max(.1f,mt-c.start); if(!img)c.len=std::max(.1f,std::min(c.len,((float)media[c.media].dur-c.in)/c.spd));}
                 else{float n=std::max(std::max(0.f,img?0.f:c.start-c.in/c.spd),std::min(mt,c.start+c.len-.1f)),d=n-c.start;c.start=n;c.len-=d;if(!img)c.in+=d*c.spd;}
             }
         }
         if(ImGui::IsItemDeactivated()){if(drag>1&&drag<5&&sel>=0)tidy(sel);drag=0;}
         dl->PushClipRect({x0,o.y},{o.x+D.x,o.y+D.y},true);
         for(int s=(int)scroll;X((float)s)<D.x;s++){char b[16];snprintf(b,16,"%ds",s); if(zoom>30||s%5==0)dl->AddText({X((float)s),o.y},WHITE,b);}
         for(int i=0;i<(int)clips.size();i++){Clip&c=clips[i]; float y=o.y+24+rowOf(c)*RH;
             if(X(c.start+c.len)<x0-40||X(c.start)>D.x+40){c.vs=c.start;c.vl=c.len;continue;} float sp=drag>1?45.f:16.f; if(c.vl<=0)c.vs=c.start; ease_(c.vs,c.start,sp);ease_(c.vl,c.len,sp);ease_(c.pop,i==sel?1.f:0.f,18);
             ImVec2 a(X(c.vs),y-2*c.pop),b(X(c.vs+c.vl),y+RH-4+2*c.pop);
             dl->AddRectFilled(a,b,!media[c.media].visual?IM_COL32(70,90,20,255):IM_COL32(45,45,45,255),6);
             dl->AddRect(a,b,i==sel?LIME:IM_COL32(110,110,110,255),6,0,i==sel?2.f:1.f);
             const auto&pcm=media[c.media].pcm;
             if(media[c.media].visual&&c.text.empty()&&c.media<(int)thumbs.size()&&thumbs[c.media]&&thumbs[c.media]->tex){
                 ImVec2 u0=uvOf(c,0,0),u1=uvOf(c,1,1);float tw_=(RH-4)*16/9.f;dl->PushClipRect(a,b,true);
                 for(float x=a.x+std::max(0.f,std::floor((x0-a.x)/tw_))*tw_;x<std::min(b.x,D.x);x+=tw_)dl->AddImage((ImTextureID)(intptr_t)thumbs[c.media]->tex,{x,a.y},{x+tw_,b.y},u0,u1);
                 dl->PopClipRect();}
             if(!pcm.empty()){bool au=!media[c.media].visual;float amp=au?(RH-20)*.5f:8,mid=b.y-amp-3;
                 for(float x=std::max(a.x,x0);x<std::min(b.x,D.x);x+=2){size_t q=size_t((c.in+(x-a.x)/zoom*c.spd)*double(SR))*2,e=std::min(pcm.size(),q+size_t(2/zoom*c.spd*SR)*2);if(q>=pcm.size())break;
                     float h=0;for(size_t j=q,st=std::max<size_t>(16,((e-q)/64)&~size_t(1));j<e;j+=st)h=std::max(h,std::fabs(pcm[j]));h=std::min(1.f,h)*amp;dl->AddLine({x,mid-h},{x,mid+h+1},IM_COL32(198,244,50,200),1);}}
             const string&n=c.text.empty()?media[c.media].path:c.text; string nm=n.substr(n.find_last_of("/\\")+1); std::replace(nm.begin(),nm.end(),'\n',' ');
             dl->PushClipRect(a,b,true); dl->AddText({a.x+(i==sel?18.f:6.f),a.y+4},WHITE,nm.c_str()); dl->PopClipRect();
             bool over=ImGui::IsWindowHovered()&&io.MousePos.x>a.x-9&&io.MousePos.x<b.x+9&&io.MousePos.y>a.y&&io.MousePos.y<b.y;
             float hv=tb::Anim(ImGui::GetID((void*)(intptr_t)(i+1)),over?1.f:0.f);
             if(hv>.01f)dl->AddRect({a.x-2*hv,a.y-2*hv},{b.x+2*hv,b.y+2*hv},IM_COL32(198,244,50,int(150*hv)),8,0,1.5f);
             if(i==sel||over){float g=std::min(14.f,(b.x-a.x)/3);for(int sd=0;sd<2;sd++){float gx=sd?b.x-g:a.x;dl->AddRectFilled({gx,a.y},{gx+g,b.y},i==sel?LIME:IM_COL32(255,255,255,120),6);
                 dl->AddLine({gx+g/2,a.y+14},{gx+g/2,b.y-14},IM_COL32(0,0,0,255),2);
                 if(over&&std::fabs(io.MousePos.x-(sd?b.x:a.x))<std::min(18.f,(b.x-a.x)/3+8))ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);}}
             for(auto&q:c.p)for(auto&k:q.k){float l=(k.t-c.in)/c.spd;if(l<0||l>c.len)continue;ImVec2 d(X(c.start+l),b.y-7);
                 dl->AddNgonFilled(d,7,kfSel&&i==sel&&std::fabs(k.t-ktime)<.5f/FPS?WHITE:LIME,4);dl->AddNgon(d,7,IM_COL32(0,0,0,255),4,1.5f); if(kfSel&&i==sel&&std::fabs(k.t-ktime)<.5f/FPS)dl->AddCircle(d,11,WHITE,0,2);
                 if(std::fabs(io.MousePos.x-d.x)<8&&std::fabs(io.MousePos.y-d.y)<9){string t="Keyframe:";for(int g=0;g<6;g++){bool h=false;for(int j=GF[g];j<GF[g]+GC[g];j++)h|=keyAt(c.p[j],k.t)>=0;if(h)t+=string(" ")+GN[g];}
                     ImGui::SetTooltip("%s (drag to move)",t.c_str());}}}
         if(guide>=0)dl->AddLine({X(guide),o.y},{X(guide),o.y+24+RH*rows},IM_COL32(0,255,110,255),2);
         static float head=0; if(playing||drag==1||std::fabs(head-T)>30)head=T; else ease_(head,T,22);
         dl->AddLine({X(head),o.y},{X(head),o.y+24+RH*rows},LIME,2);dl->AddTriangleFilled({X(head)-7,o.y},{X(head)+7,o.y},{X(head),o.y+10},LIME);
         if(cutFx>.02f){float w=26*(1-cutFx);dl->AddRectFilled({X(cutAt)-w,o.y+24},{X(cutAt)+w,o.y+24+RH*rows},IM_COL32(255,255,255,int(90*cutFx)),8);ease_(cutFx,0,8);}
         for(auto&g:ghosts){float y=o.y+24+(g.visual?vr-1-g.track:vr+g.track)*RH+(RH-4)/2,k=g.life,cx=X(g.start+g.len/2),hw=g.len*zoom/2*(.6f+.4f*k);
             dl->AddRectFilled({cx-hw,y-(RH-4)/2*k},{cx+hw,y+(RH-4)/2*k},IM_COL32(232,64,64,int(190*k)),6);g.life-=io.DeltaTime*3.5f;}
         ghosts.erase(std::remove_if(ghosts.begin(),ghosts.end(),[](const Ghost&g){return g.life<=0;}),ghosts.end());
         if(ImGui::GetDragDropPayload()&&row>=0&&row<rows&&ImGui::IsMouseHoveringRect({x0,o.y+24},{o.x+D.x,o.y+24+RH*rows})){
             float y=o.y+24+row*RH,k=.5f+.5f*sinf(float(ImGui::GetTime())*7);
             dl->AddRectFilled({x0,y},{o.x+D.x,y+RH-4},IM_COL32(198,244,50,int(20+30*k)),6);
             dl->AddLine({X(mt),y},{X(mt),y+RH-4},IM_COL32(198,244,50,255),3);}
         if(playing){float hx=X(head);for(int i=1;i<=3;i++)dl->AddLine({hx-i*3.f,o.y+10},{hx-i*3.f,o.y+24+RH*rows},IM_COL32(198,244,50,70/i),3);}
         scrub=drag==1&&!ex;
         dl->PopClipRect();
         for(int i=0;i<rows;i++)dl->AddText({o.x,o.y+30+i*RH},LIME,i<vr?"Video":"Audio");}
        ImGui::End(); ImGui::EndDisabled(); }

        if(del&&sel>=0&&sel<(int)clips.size()){Clip gone=clips[sel];clips.erase(clips.begin()+sel);sel=-1;
            ghosts.push_back({gone.start,gone.len,gone.track,media[gone.media].visual,1.f});
            if(magnet&&gone.track==0&&media[gone.media].visual)for(auto&c:clips)if(c.track==0&&media[c.media].visual&&c.start>gone.start)c.start=std::max(0.f,c.start-gone.len);
            tidy(-1);}
        if(split){
            auto can=[&](int i){return i>=0&&i<(int)clips.size()&&clips[i].has(T)&&T>clips[i].start+1.f/FPS&&T<clips[i].start+clips[i].len-1.f/FPS;};
            int k=can(sel)?sel:-1; if(k<0)for(int i=0;i<(int)clips.size();i++)if(can(i)&&(k<0||(media[clips[i].media].visual&&(!media[clips[k].media].visual||clips[i].track>clips[k].track))))k=i;
            if(k>=0){Clip b=clips[k]; float l=T-b.start; b.start=T; b.in+=l*b.spd; b.len-=l; b.fin=0; b.sin_=0; b.vs=T; b.vl=b.len*.85f;
                clips[k].dec.reset(); clips[k].len=l; clips[k].vl=l*.85f; clips[k].fout=0; clips[k].sout=0; clips.push_back(b); sel=(int)clips.size()-1; cutAt=T; cutFx=1; say("Cut");}
        }
        if(play){ if(playing)stop(); else if(total()>0){if(T>=total())T=0; playing=true; written=(long long)(T*SR); SDL_ClearQueuedAudio(dev);} }
        if(playing){
            while(SDL_GetQueuedAudioSize(dev)<SR/10*8){float b[2048];mix(b,written,1024);SDL_QueueAudio(dev,b,sizeof b);written+=1024;}
            T=float(std::max(0.0,double(written-(long long)SDL_GetQueuedAudioSize(dev)/8)/SR));
            if(!dev)T+=io.DeltaTime;
            if(T>=total()){T=total();stop();}
            if((T-scroll)*zoom>D.x-150)scrollTo=T;
        }
        if(ex){ImGui::PushStyleVar(ImGuiStyleVar_Alpha,std::max(.05f,tb::FadeIn("exporting")));ImGui::Begin("Exporting");ImGui::ProgressBar(tb::Anim(ImGui::GetID("progress"),float(exF)/std::max(1,exN),8),{300,0});
            {ImVec2 a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();float fill=(b.x-a.x)*exF/std::max(1,exN);
             if(fill>1){auto*d=ImGui::GetWindowDrawList();float x=a.x+std::fmod(float(ImGui::GetTime())*180,fill+40)-40;
                 d->PushClipRect(a,{a.x+fill,b.y},true);d->AddRectFilled({x,a.y},{x+26,b.y},IM_COL32(255,255,255,90),8);d->PopClipRect();}}
            float el=(SDL_GetTicks()-exStart)/1000.f;ImGui::Text("Frame %d of %d   |   about %.0f s left",exF,exN,exF?el*(exN-exF)/exF:0.f);
            if(Btn("Cancel")){exCancel=true;exN=exF;}ImGui::End();ImGui::PopStyleVar();}
        if(!home&&!ex&&!clips.empty()&&SDL_GetTicks()-autoAt>30000){autoAt=SDL_GetTicks();if(!save("autosave.cflow"))say("Autosave failed");}
        if(!toast.empty()&&SDL_GetTicks()-toastAt<2500){float t=(SDL_GetTicks()-toastAt)/1000.f,k=std::min(1.f,std::min(t*5,(2.5f-t)*4)),e=1-(1-k)*(1-k)*(1-k);
            ImVec2 ts=ImGui::CalcTextSize(toast.c_str());float w=(ts.x+36)*e,cx=io.DisplaySize.x/2,y=io.DisplaySize.y-60*e;auto*f=ImGui::GetForegroundDrawList();
            f->AddRectFilled({cx-w/2,y},{cx+w/2,y+36},IM_COL32(198,244,50,int(255*e)),18);f->PushClipRect({cx-w/2,y},{cx+w/2,y+36},true);f->AddText({cx-ts.x/2,y+18-ts.y/2},IM_COL32(10,10,10,255),toast.c_str());f->PopClipRect();}
        if(home!=wasHome){page=0;wasHome=home;enterAt=SDL_GetTicks();} page+=(1-page)*(1-expf(-io.DeltaTime*8));
        if(page<.995f)ImGui::GetForegroundDrawList()->AddRectFilled({0,tb::H},io.DisplaySize,IM_COL32(10,10,10,int((1-page)*255)));
        if(playing&&!ex)for(auto&c:clips)if(c.text.empty()&&media[c.media].visual&&c.start>T&&c.start-T<1.5f){if(!c.dec)c.dec=std::make_shared<Dec>();c.dec->prime(media[c.media],c.in);}
        if(SDL_GetTicks()<splashEnd+350){Uint32 now=SDL_GetTicks();float t=(now-splashStart)/1000.f,al=now<splashEnd?1.f:1-(now-splashEnd)/350.f;
            auto cl=[](float v){return std::max(0.f,std::min(1.f,v));}; auto back=[&](float v){v=cl(v)-1;return 1+2.7f*v*v*v+1.7f*v*v;};
            ImVec2 D_=ImGui::GetIO().DisplaySize,m(D_.x/2,D_.y/2-40);auto*f=ImGui::GetForegroundDrawList();int A=int(255*al);
            f->AddRectFilled({0,0},D_,IM_COL32(10,10,10,A));
            float e=back(t/.6f),hw=64*e,hh=64*back((t-.08f)/.6f);
            for(int i=3;i>0;i--){float g=i*9+4*sinf(t*4);f->AddRectFilled({m.x-hw-g,m.y-hh-g},{m.x+hw+g,m.y+hh+g},IM_COL32(198,244,50,int(12*al*cl(t))),34+g);}
            static SDL_Texture*logo=loadIcon(R);
            if(logo)f->AddImage((ImTextureID)(intptr_t)logo,{m.x-hw,m.y-hh},{m.x+hw,m.y+hh},{0,0},{1,1},IM_COL32(255,255,255,A));
            float tk=cl((t-.55f)/.5f),ty=m.y+96+20*(1-tk)*(1-tk);ImFont*ft=ImGui::GetFont();ImVec2 ts=ft->CalcTextSizeA(34,9999,0,"ColorFlow");
            f->AddText(ft,34,{m.x-ts.x/2,ty},IM_COL32(255,255,255,int(A*tk)),"ColorFlow");
            for(int i=0;i<9;i++){float h=4+14*std::fabs(sinf(t*5+i*.7f))*tk,x=m.x-52+i*13;f->AddRectFilled({x,ty+64-h},{x+6,ty+64+h},IM_COL32(198,244,50,int(A*tk)),3);}
            float pr=cl(t/2.1f);pr=pr*pr*(3-2*pr);f->AddRectFilled({m.x-110,ty+100},{m.x+110,ty+104},IM_COL32(40,40,40,A),2);f->AddRectFilled({m.x-110,ty+100},{m.x-110+220*pr,ty+104},IM_COL32(198,244,50,A),2);}
        ImGui::Render();
        for(Uint32 t0=SDL_GetTicks();ex&&SDL_GetTicks()-t0<100;){
            SDL_SetRenderTarget(R,target); SDL_SetRenderDrawColor(R,0,0,0,255); SDL_RenderClear(R);
            compose(float(exF)/FPS,[&](Clip&c,SDL_Texture*t,ImVec2*v,int a){
                for(int j=0;j<GRID;j++)for(int i=0;i<GRID;i++){SDL_Vertex q[4];const int ci[4]={i,i+1,i+1,i},cj[4]={j,j,j+1,j+1};
                    for(int n=0;n<4;n++){ImVec2 p=v[cj[n]*(GRID+1)+ci[n]],u=gridUV(c,ci[n],cj[n]);q[n]={{p.x,p.y},{255,255,255,(Uint8)a},{u.x,u.y}};}
                    const int id[6]={0,1,2,0,2,3}; SDL_RenderGeometry(R,t,q,4,id,6);}});
            static std::vector<uint8_t> px; px.resize(size_t(W)*H*4); SDL_RenderReadPixels(R,nullptr,SDL_PIXELFORMAT_RGBA32,px.data(),W*4);
            bool fail=fwrite(px.data(),1,px.size(),ex)!=px.size(); SDL_SetRenderTarget(R,nullptr);
            if(++exF>=exN||fail){bool bad=pipeClose(ex)!=0||fail;ex=nullptr;remove("audio.f32");
                if(exCancel||bad){std::error_code e;std::filesystem::remove(std::filesystem::u8path(exOut),e);}
                say(exCancel?"Export cancelled":bad?"Export failed: try H.264, Auto bitrate, and check disk space":"Export finished");SDL_DestroyTexture(target);W=PW;H=PH;reset();}
        }
        if(dirty>0&&!home&&!ImGui::IsAnyItemActive()&&!io.MouseDown[0]){dirty--;string now=snapshot();if(now!=cur){hist.push_back(cur);if(hist.size()>100)hist.erase(hist.begin());cur=now;redo.clear();}}
        SDL_SetRenderDrawColor(R,10,10,10,255); SDL_RenderClear(R);
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(),R); SDL_RenderPresent(R);
    }
    if(!clips.empty())save(); thumbs.clear();hasClip=false; reset(); SDL_Quit(); return 0;
}
