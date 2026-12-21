// Build and run using Kerr2/audit/energy.ps1 from the repo root.
// Actual scatter + trace + termination shader. No branch forcing in mode 3.
#include "../K2GPU.h"
#include <cmath>
#include <cstdio>
#include <stdexcept>
#undef max
using Microsoft::WRL::ComPtr;
static K2GPU gpu;
static bool ok = true;

static K2Prim sphere(float x, float r, unsigned mat, unsigned id=1) {
    return {{x,0,0},0,{r,0,0},mat,{},id};
}
static K2Constants setup(std::vector<K2Prim> p) {
    std::vector<K2Node> nodes;
    K2Build(p,nodes);
    // 0 diffuse, 1 mirror, 2 glass, 3 absorber, 4 emitter, 5 glass n=1.2
    gpu.Upload(p,nodes,{{{.6f,.2f,.4f},0},{{},5},{{},2,{},1.5f},{{},4},{{},3,{1,1,1}},{{},2,{},1.2f},{{.7f,.6f,.5f},1,{},1,.09f}});
    K2Constants c{};
    c.cWidth=c.cHeight=128;
    c.cMode=3;
    c.cEye={-3,0,0};
    c.cFwd={1,0,0};
    // Parallel launch for independent samples at identical incidence.
    // Zero sky gradient (worldY=0) -> red channel 0.75.
    c.cFocal=1;
    c.cSkyRadius=32;
    c.cRplus=2;
    c.cMaxSteps=512;
    c.cMaxBounce=32;
    c.cRtol=1e-6f;
    c.cAtol=1e-7f;
    c.cNodeCount=unsigned(nodes.size());
    c.cPrimCount=unsigned(p.size());
    return c;
}
static void check(const char* name,K2Constants c,double expected) {
    for (unsigned seed : {2039u,40961u,7789001u}) {
        c.cSeed=seed;
        std::vector<unsigned> pixels;
        gpu.Render(c,nullptr,&pixels);
        double sum=0,sq=0;
        unsigned open=0;
        for (auto raw:pixels) {
            float v;
            memcpy(&v,&raw,4);
            if (!(v>=0 && std::isfinite(v))) ++open;
            else { sum+=v; sq+=double(v)*v; }
        }
        double n=double(pixels.size()), mean=sum/n;
        double se=sqrt(std::max(0.,(sq/n-mean*mean)/(n-1)));
        bool pass=open==0 && fabs(mean-expected)<5*se+1e-5;
        ok &= pass;
        printf("%s seed=%u N=%u mean=%.9g SE=%.6g expected=%.9g open=%u %s\n",
               name,seed,unsigned(n),mean,se,expected,open,pass?"ok":"FAIL");
    }
}
static unsigned bits(float f) { unsigned i; memcpy(&i,&f,4); return i; }

int main() try {
    ComPtr<ID3D12Device> d;
    ComPtr<ID3D12CommandQueue> q;
    D3D12_COMMAND_QUEUE_DESC desc{};
    if (FAILED(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_12_0,IID_PPV_ARGS(&d))) ||
        FAILED(d->CreateCommandQueue(&desc,IID_PPV_ARGS(&q)))) return 2;
    gpu.Init(d.Get(),q.Get());
    check("Lambert",setup({sphere(0,1,0)}),.75*.6);
    check("Mirror",setup({sphere(0,1,1)}),.75);
    // Flat DXR comparison at normal incidence. The legacy distribution
    // reflect(D,N) + fuzz * unitBall has sin(theta) <= .09. A black sphere
    // subtending sin(theta)=.1 blocks every old reflection, including fuzz.
    // GGX has a nonzero tail. Integrate the normal-incidence VNDF by midpoint
    // quadrature in its uniform CDF coordinate u, including Smith masking.
    double alpha=.09, tail=0;
    constexpr int bins=1000000;
    for(int k=0;k<bins;++k){
        double u=(k+.5)/bins;
        double cosH=sqrt((1-u)/(1-u+alpha*alpha*u));
        double cosL=2*cosH*cosH-1;
        if(cosL<=0 || cosL>=sqrt(.99)) continue;
        double F=.7+.3*pow(1-cosH,5);
        double G=2*cosL/(cosL+sqrt(cosL*cosL+alpha*alpha*(1-cosL*cosL)));
        tail+=.75*F*G/bins;
    }
    printf("DXR fuzz=.09 cone sin=.1 analytic red=0, GGX alpha=.09 red=%.9g\n",tail);
    check("MetalTail",setup({sphere(0,1,6),sphere(-6,.5f,3,2)}),tail);
    check("Glass",setup({sphere(0,1,2)}),.75);
    // At normal incidence the two antipodal interfaces are equivalent to a slab.
    check("Through",setup({sphere(0,1,2),sphere(-6,1,3,2),sphere(6,1,4,3)}),12./13.);
    auto c=setup({sphere(0,1,2)});
    c.cEye={0,0,0};
    check("Inside",c,.75*2.25);
    // Unit radiance emitter begins at r=8, static eye at r=20.
    c=setup({sphere(-7,1,4)});
    c.cEye={-20,0,0};
    c.cM=1;
    check("Redshift",c,pow(.75/.9,2));

    c.cMode=2; c.cWidth=c.cHeight=1;
    {
        std::vector<float> e;
        gpu.Render(c,nullptr,nullptr,&e);
        bool pass=fabs(e[12]-sqrt(.75/.9))<1e-6;
        printf("g=%.9g expected=%.9g %s\n",e[12],sqrt(.75/.9),pass?"ok":"FAIL");
        ok &= pass;
    }
    c=setup({sphere(0,1,2)});
    c.cMode=2; c.cWidth=c.cHeight=1;
    for(float y : {0.f,.99f,.99999f}) {
        c.cEye={-3,y,0};
        std::vector<float> e;
        gpu.Render(c,nullptr,nullptr,&e);
        bool pass=bits(e[14])=='T' && e[11]<1 && (y>0 ||
            (fabs(e[11]-.04)<1e-6 && bits(e[34])=='T' && fabs((1-e[11])*(1-e[31])-.9216)<1e-6));
        printf("Entry y=%.9g R=%.9g TT=%.9g %s\n",y,e[11],(1-e[11])*(1-e[31]),pass?"ok":"FAIL");
        ok &= pass;
    }
    c=setup({sphere(0,1,2)});
    c.cMode=2; c.cWidth=c.cHeight=1; c.cMaxBounce=2; c.cFocal=1.5f;
    for (float dy:{-1e-5f,1e-5f}) {
        c.cEye={0,2.f/3+dy,0};
        std::vector<float> e;
        gpu.Render(c,nullptr,nullptr,&e);
        bool pass=bits(e[14])==unsigned(dy>0?'I':'T');
        printf("Critical y=%.9g action=%c R=%.9g %s\n",c.cEye.y,bits(e[14]),e[11],pass?"ok":"FAIL");
        ok &= pass;
        if (dy<0) {
            // Trace back through the same contact from a point outside.
            c.cEye={e[0]+e[8]*.1f,e[1]+e[9]*.1f,e[2]+e[10]*.1f};
            c.cFwd={-e[8],-e[9],-e[10]}; c.cFocal=1;
            gpu.Render(c,nullptr,nullptr,&e);
            pass=bits(e[14])=='T' && fabs(e[8]+1.5)<1e-4 && fabs(e[9])<1e-4;
            printf("Reciprocal px=%.9g py=%.9g %s\n",e[8],e[9],pass?"ok":"FAIL");
            ok &= pass;
            c.cFwd={1,0,0}; c.cFocal=1.5f;
        }
    }
    c=setup({sphere(0,1,2,2),sphere(1,1,5,1)});
    c.cMode=2; c.cWidth=c.cHeight=1;
    std::vector<float> e;
    gpu.Render(c,nullptr,nullptr,&e);
    for (int i=0;i<4;i++) {
        const float indices[]={1.5f,1.2f,1.2f,1.f};
        bool pass=bits(e[20*i+14])=='T' && e[20*i+7]==indices[i];
        printf("Overlap x=%.8g n=%.8g %s\n",e[20*i],e[20*i+7],pass?"ok":"FAIL");
        ok &= pass;
    }
    return ok?0:1;
} catch(const std::exception& e) { printf("%s\n",e.what()); return 2; }

