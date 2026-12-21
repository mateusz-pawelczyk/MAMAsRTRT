#include "K2World.h"
#include <fstream>
#include <filesystem>
#include <sstream>
#include <iomanip>
#include <algorithm>
using namespace DirectX;
namespace fs=std::filesystem;
static K2Vec ks(K2Vec p,K2Vec b={},float s=1){
    return {float((double(p.x)-b.x)/s),float((double(p.z)-b.z)/s),float((double(p.y)-b.y)/s)};
}
void K2World::Setup(){
    // LH world (+right,+up,+forward) to right-handed KS (+right,+forward,+up).
    // Candidates along the line of sight to the big matte instance.
    float best=-1;
    auto target=prims.at(1001).p0;
    for(float a:{2.f,1.8f,2.2f,2.4f,1.6f}){
        K2Vec b={target.x+a,.9555f,target.z-a};
        float gap=b.y;
        for(auto& p:prims){
            if(p.kind) continue;
            auto d=XMVectorSubtract(XMLoadFloat3(&b),XMLoadFloat3(&p.p0));
            gap=(std::min)(gap,XMVectorGetX(XMVector3Length(d))-p.p1.x);
        }
        if(gap>best){best=gap; center=b;}
    }
    if(best<.12f) throw std::runtime_error("No safe Kerr location");
    scale=(std::min)(.085f,best/4.01f);
    fingerprint=14695981039346656037ull;
    for(auto& p:prims){
        auto bytes=reinterpret_cast<unsigned char*>(&p);
        for(size_t i=0;i<sizeof p;++i) fingerprint=(fingerprint^bytes[i])*1099511628211ull;
        p.p0=ks(p.p0,center,scale);
        if(p.kind){ p.p1=ks(p.p1,center,scale); p.p2=ks(p.p2,center,scale); }
        else p.p1.x/=scale;
    }
    prims.erase(std::remove_if(prims.begin(),prims.end(),[](auto& p){
        if(!p.kind) return false;
        auto a=XMLoadFloat3(&p.p0);
        auto n=XMVector3Cross(XMVectorSubtract(XMLoadFloat3(&p.p1),a),XMVectorSubtract(XMLoadFloat3(&p.p2),a));
        return XMVectorGetX(XMVector3LengthSq(n))==0;
    }),prims.end());
    K2Build(prims,nodes);
    gpu.Upload(prims,nodes,mats);
    ready=true;
}
void K2World::Pose(FPSCamera& cam,unsigned i,float offset){
    pose=i; frame=0;
    if(!i) cam.Preview(48.5f+offset,43.5f+offset,44+offset,1.011f,48+offset);
    if(i==1) cam.Preview(49.5f,46,52,1.011f,48);
    if(i==2) cam.Preview(49.45f,49.45f,48,1.011f,48);
}
K2Constants K2World::Camera(FPSCamera& cam,unsigned w,unsigned h){
    K2Constants c={};
    auto inv=XMMatrixInverse(nullptr,cam.GetViewMatrix());
    auto row=[&](int i){K2Vec v; XMStoreFloat3(&v,inv.r[i]);return v;};
    c.cEye=ks(row(3),center,scale);
    c.cRight=ks(row(0)); c.cUp=ks(row(1)); c.cFwd=ks(row(2));
    c.cWorldX={1,0,0}; c.cWorldY={0,0,1}; c.cWorldZ={0,1,0};
    c.cFocal=.5f*h*XMVectorGetY(cam.GetProjectionMatrix().r[1]);
    c.cWidth=w; c.cHeight=h;
    c.cM=gravity?1.f:0.f; c.cA=gravity?spin:0.f;
    c.cRplus=1+sqrtf(1-c.cA*c.cA);
    c.cFrame=frame; c.cSeed=seed; c.cSpp=c.cAccumulate=1;
    c.cNodeCount=unsigned(nodes.size()); c.cPrimCount=unsigned(prims.size());
    c.cMaxSteps=1024; c.cMaxBounce=126; c.cEscapeR=65536;
    c.cRtol=2e-6f; c.cAtol=2e-7f;
    c.cView=view; c.cTargetObj=pose==0?1001:pose==1?1002:1000;
    c.cExposure=1.5f; c.cFlags=(gravity?1:0)|4;
    c.cInspectX=w/2; c.cInspectY=h/2;
    return c;
}
void K2World::Key(FPSCamera& cam,unsigned k){
    switch(k){
    case 'G':gravity=!gravity;break;
    case 'V':view=(view+1)%4;break;
    case 'H':details=!details;return;
    case 'I':inspect=true;break;
    case VK_LEFT:spin=(std::max)(0.f,spin-.05f);break;
    case VK_RIGHT:spin=(std::min)(.99f,spin+.05f);break;
    case '0':spin=0;break;
    case '9':spin=.94f;break;
    case '1':case '2':case '3':Pose(cam,k-'1');break;
    case 'U':divisor=divisor==8?1:divisor*2;break;
    default:return;
    }
    frame=0;
}
std::wstring K2World::Title(){
    std::wostringstream s;
    s<<L"Kerr2 | "<<(gravity?L"ON":L"OFF")<<L" | "<<std::fixed<<std::setprecision(2)<<ms<<L" ms GPU | "<<frame<<L" spp | H help";
    if(details) s<<L" | a="<<spin<<L" rg="<<std::setprecision(4)<<scale<<L" ID "<<(pose==0?1001:pose==1?1002:1000)<<L" | J DXR K disk G gravity 1-3 poses V view I inspect arrows spin 0/9 U 1/"<<divisor;
    return s.str();
}
static void logPath(std::ostream& out,const std::vector<float>& e){
    out<<std::setprecision(9);
    for(size_t i=0;i+19<e.size();i+=20){
        unsigned u[7]; memcpy(u,&e[i+13],sizeof u);
        if(!u[2]) break;
        out<<u[0]<<' '<<char(u[1])<<" kind "<<u[2]<<" x,t,pin,n,pout,R,g";
        for(unsigned j=0;j<13;++j) out<<" "<<e[i+j];
        out<<" steps/rejects/candidates/unsafe "<<u[3]<<" "<<u[4]<<" "<<u[5]<<" "<<u[6]<<"\n";
    }
}
void K2World::Draw(FPSCamera& cam,ID3D12Resource* target){
    auto d=target->GetDesc();
    auto c=Camera(cam,unsigned(d.Width)/divisor,d.Height/divisor);
    if(details){
        std::wostringstream msg;
        const wchar_t* views[]={L"Light",L"IDs",L"Hits",L"Steps"};
        msg<<L"MAMAsRTRT    /    "<<(gravity?(spin?L"Kerr":L"Schwarzschild"):L"Flat")
           <<L"    /    a* "<<c.cA<<L"    /    rg "<<scale<<L"    /    ID "<<c.cTargetObj
           <<L"    /    "<<views[view]<<L"    /    "<<c.cWidth<<L"x"<<c.cHeight<<L"    /    Seed "<<seed
           <<L"\n1-3 Poses      G Gravity      Arrows Spin      0 / 9 Presets      V View      I Inspect      U Resolution      H Hide      J Original      K Disk";
        gpu.Help(msg.str());
    } else gpu.Help(L"");
    std::vector<float> e;
    ms=gpu.Render(c,target,nullptr,inspect?&e:nullptr);
    if(inspect){std::ofstream f("k2-inspect.txt");logPath(f,e);inspect=false;}
    if(!view) ++frame;
}
static void bmp(fs::path file,unsigned w,unsigned h,std::vector<unsigned> pixels){
    BITMAPFILEHEADER f={}; BITMAPINFOHEADER b={};
    f.bfType=0x4d42; f.bfOffBits=sizeof f+sizeof b; f.bfSize=f.bfOffBits+4*w*h;
    b.biSize=sizeof b; b.biWidth=w; b.biHeight=-int(h); b.biBitCount=32; b.biPlanes=1;
    for(auto& p:pixels) p=(p&0xff00ff00)|((p&255)<<16)|((p>>16)&255);
    std::ofstream out(file,std::ios::binary);
    out.write((char*)&f,sizeof f).write((char*)&b,sizeof b).write((char*)pixels.data(),4*w*h);
    if(!out) throw std::runtime_error("BMP write failed");
}
void K2World::Shots(FPSCamera& cam,const std::wstring& directory,int spp){
    if(spp<0 || spp>65536) throw std::runtime_error("Invalid sample count");
    fs::path dir(directory);
    fs::create_directories(dir);
    std::ofstream out(dir/"scene.txt");
    out<<seed<<" hash "<<std::hex<<fingerprint<<std::dec<<" prims "<<prims.size()<<" center "<<center.x<<" "<<center.y<<" "<<center.z<<" scale "<<scale<<std::endl;
    auto save=[&](std::string name,const auto* data,size_t n){
        std::ofstream(dir/(name+".bin"),std::ios::binary).write((const char*)data,sizeof(*data)*n);
    };
    save("prims",prims.data(),prims.size());save("nodes",nodes.data(),nodes.size());save("mats",mats.data(),mats.size());
    for(unsigned i=0;i<3;i++){
        Pose(cam,i);
        auto c=Camera(cam,640,360);
        save(std::string(1,'A'+i),&c,1);
    }
    for(unsigned i=0;i<(spp?6u:1u);++i){
        Pose(cam,i<3?i:0,i<3?0:(float(i)-4)*.35f);
        for(int mode=0;mode<3;++mode){
            gravity=mode!=0; spin=mode==1?0:.94f;
            for(int v=0;v<(spp?2:1);++v){
                view=spp?unsigned(v):2;
                std::string name=std::string(1,char('A'+i))+"-"+std::to_string(mode)+"-"+std::to_string(view);
                std::vector<unsigned> pixels; std::vector<float> e;
                unsigned n=view?1:spp;
                for(frame=0;frame<n;++frame){
                    auto c=Camera(cam,640,360);
                    ms=gpu.Render(c,nullptr,frame+1==n?&pixels:nullptr,frame==0?&e:nullptr);
                    out<<name<<" "<<frame<<" "<<ms<<" ms\n";
                    if(!frame)logPath(out,e);
                }
                bmp(dir/(name+".bmp"),640,360,pixels);
                auto it=std::find(pixels.begin(),pixels.end(),0xffff00ffu);
                if(it!=pixels.end()){
                    auto c=Camera(cam,640,360);
                    c.cFrame=n-1; c.cAccumulate=0;
                    c.cInspectX=unsigned(it-pixels.begin())%640;
                    c.cInspectY=unsigned(it-pixels.begin())/640;
                    gpu.Render(c,nullptr,nullptr,&e);
                    out<<"open "<<name<<" "<<std::count(pixels.begin(),pixels.end(),0xffff00ffu)<<" "<<c.cInspectX<<" "<<c.cInspectY<<std::endl;
                    logPath(out,e);
                }
                out.flush();
            }
        }
    }
}

