#include "../K2GPU.h"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <cmath>
#include <random>
#undef min
#undef max
using Microsoft::WRL::ComPtr;
namespace fs=std::filesystem;
template<class T> std::vector<T> load(fs::path p) {
    auto bytes=fs::file_size(p);
    if(!bytes||bytes%sizeof(T)) throw std::runtime_error(p.string());
    std::vector<T> v(bytes/sizeof(T));
    if(!std::ifstream(p,std::ios::binary).read(reinterpret_cast<char*>(v.data()),bytes)) throw std::runtime_error(p.string());
    return v;
}
struct Record {
    K2Vec x; float dt; K2Vec pin; float n; K2Vec pout; float R,g;
    unsigned obj,act,kind,steps,rejects,candidates,unsafe;
};
static_assert(sizeof(Record)==80);
std::ostream& operator<<(std::ostream&o,const K2Vec&v){return o<<v.x<<','<<v.y<<','<<v.z;}
int main(int argc,char**argv) try {
    ComPtr<ID3D12Device> device;
    if(FAILED(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_12_0,IID_PPV_ARGS(&device)))) return 2;
    ComPtr<ID3D12CommandQueue> queue;
    D3D12_COMMAND_QUEUE_DESC desc{};
    if(FAILED(device->CreateCommandQueue(&desc,IID_PPV_ARGS(&queue)))) return 3;
    K2GPU gpu;
    gpu.Init(device.Get(),queue.Get());
    std::cout<<std::setprecision(9)<<"name,flag,spin,x0,y0,z0,dx,dy,dz,b,x,y,z,t,px,py,pz,n,qx,qy,qz,R,g,id,act,kind,steps,rejects,candidates,unsafe,ms\n";
    auto trace=[&](std::string name,K2Constants c,unsigned flag){
        std::vector<float> raw;
        c.cFlags=flag;
        c.cWidth=c.cHeight=1;
        c.cInspectX=c.cInspectY=c.cFrame=c.cAccumulate=c.cView=0;
        c.cRplus=1+sqrtf(1-c.cA*c.cA);
        double ms=gpu.Render(c,nullptr,nullptr,&raw);
        for(unsigned b=0;b<128;b++){
            Record e;
            memcpy(&e,raw.data()+20*b,80);
            if(!e.kind)break;
            std::cout<<name<<','<<flag<<','<<c.cA<<','<<c.cEye<<','<<c.cFwd<<','<<b<<','<<e.x<<','<<e.dt
              <<','<<e.pin<<','<<e.n<<','<<e.pout<<','<<e.R<<','<<e.g<<','<<e.obj<<','<<char(e.act)
              <<','<<e.kind<<','<<e.steps<<','<<e.rejects<<','<<e.candidates<<','<<e.unsafe<<','<<ms<<'\n';
        }
    };
    if(argc==1){
        K2Constants c{}; c.cMaxSteps=4096;c.cMaxBounce=4;c.cRtol=2e-7f;c.cAtol=1e-7f;
        c.cMode=2;c.cFocal=1;c.cSkyRadius=32;
        auto fixture=[&](std::string name,K2Prim p,unsigned mat=4){
            std::vector<K2Prim> ps{p};std::vector<K2Node> ns; K2Build(ps,ns);
            c.cNodeCount=unsigned(ns.size()); c.cPrimCount=1;
            K2Mat m{}; m.type=mat;m.ior=name=="equal"?1.f:1.5f;
            gpu.Upload(ps,ns,{m});
            for(auto flag:{0u,8u,24u}) trace(name,c,flag);
        };
        c.cEye={20,0,0}; c.cFwd={-1,0,0};
        fixture("endpoint",{{18,0,0},0,{1,0,0}});
        fixture("equal",{{18,0,0},0,{1,0,0}},2);
        c.cFocal=1.5f;
        fixture("exit",{{20,0,0},0,{1.5f,0,0}},2);
        for(int i=-2;i<=2;++i){
            float angle=(41.810315f+i*0.0001f)*0.01745329252f;
            c.cEye={20,sinf(angle),0};
            c.cMaxBounce=1;
            fixture("tir"+std::to_string(i),{{20,0,0},0,{1,0,0}},2);
        }
        c.cMaxBounce=4;c.cFocal=1;c.cM=1;c.cEye={10,0,0};c.cFwd={0,1,0};
        // Plane through tangent-parallel chord, shifted 0.0005 outward.
        fixture("twoplane",{{9.998f,.3f,-1},1,{9.9955f,.6f,-1},0,{9.997f,.42f,1}});
        fixture("arc",{{9.998828f,.2795f,0},0,{.0003f,0,0}});
        fixture("chord",{{9.997657f,.2795f,0},0,{.0003f,0,0}});
        std::vector<K2Prim> empty;gpu.Upload(empty,{},{});
        c.cPrimCount=c.cNodeCount=0;
        std::mt19937 rng(67491);
        for(int i=0;i<60;i++){
            auto u=[&](){return float(rng())/4294967296.f*2-1;};
            c.cA=i%3==0?0:i%3==1?.94f:.99f;
            c.cEye={11*u(),11*u(),(i%2?1:-1)*(8+4*u())};
            if(i%5==0)c.cEye.x=c.cEye.y=0;
            c.cFwd={u(),u(),u()};
            trace("fresh"+std::to_string(i),c,0);
        }
        return 0;
    }
    fs::path dir=argv[1];
    auto p=load<K2Prim>(dir/"prims.bin"); auto n=load<K2Node>(dir/"nodes.bin");
    gpu.Upload(p,n,load<K2Mat>(dir/"mats.bin"));
    std::cerr<<p.size()<<" primitives, "<<n.size()<<" nodes\n";
    for(auto pose:{"A","B","C"}){
        auto src=load<K2Constants>(dir/(std::string(pose)+".bin")).at(0);
        for(int i=0;i<360;i++){
            auto c=src;
            c.cM=1;c.cA=(i+i/24)%3==0?0:(i+i/24)%3==1?.94f:.99f;
            float u=(i%24+.5f)*c.cWidth/24-c.cWidth*.5f,v=c.cHeight*.5f-(i/24+.5f)*c.cHeight/15;
            using namespace DirectX;
            XMStoreFloat3(&c.cFwd,XMLoadFloat3(&src.cFwd)*c.cFocal+XMLoadFloat3(&c.cRight)*u+XMLoadFloat3(&c.cUp)*v);
            c.cFocal=1;c.cMaxBounce=6;c.cSeed=67491+i;
            for(unsigned f:{0u,16u,64u}) trace(std::string(pose)+std::to_string(i),c,f);
            if(i%60==0){ std::cout.flush();std::cerr<<pose<<i<<"\n"; }
        }
    }
    return 0;
} catch(const std::exception&e){std::cerr<<e.what();return 5;}

