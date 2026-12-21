#include "K2Scene.h"
#include <algorithm>
#include <stdexcept>
using namespace DirectX;
void K2Build(std::vector<K2Prim>& p, std::vector<K2Node>& nodes)
{
    nodes.clear();
    if(p.empty()) return;
    if(p.size()>0x3fffffff) throw std::length_error("BVH stack bound");
    nodes.resize(1);
    auto split = [&](auto& recurse, unsigned index, unsigned a, unsigned b)->void {
        XMVECTOR lo=XMVectorReplicate(FLT_MAX),hi=XMVectorReplicate(-FLT_MAX);
        for(unsigned i=a;i<b;++i){
            auto& v=p[i];
            auto x=XMLoadFloat3(&v.p0), y=XMLoadFloat3(&v.p1), z=XMLoadFloat3(&v.p2);
            auto r=XMVectorSplatX(y);
            lo=XMVectorMin(lo,v.kind?XMVectorMin(x,XMVectorMin(y,z)):XMVectorSubtract(x,r));
            hi=XMVectorMax(hi,v.kind?XMVectorMax(x,XMVectorMax(y,z)):XMVectorAdd(x,r));
        }
        auto& node=nodes[index];
        XMStoreFloat3(&node.lo,lo);
        XMStoreFloat3(&node.hi,hi);
        if(b-a<=4){ node.first=a; node.count=b-a; return; }
        K2Vec size;
        XMStoreFloat3(&size,XMVectorSubtract(hi,lo));
        int axis=size.x>=size.y && size.x>=size.z?0:size.y>=size.z?1:2;
        auto center=[axis](const K2Prim& v){
            auto proj=[axis](const K2Vec& x){return axis==0?x.x:axis==1?x.y:x.z;};
            return v.kind?(proj(v.p0)+proj(v.p1)+proj(v.p2))/3:proj(v.p0);
        };
        unsigned mid=(a+b)/2;
        std::nth_element(p.begin()+a,p.begin()+mid,p.begin()+b,
            [&](const K2Prim& l,const K2Prim& r){return center(l)<center(r);});
        unsigned child=unsigned(nodes.size());
        node.first=child; node.count=0;
        nodes.resize(child+2);
        recurse(recurse,child,a,mid);
        recurse(recurse,child+1,mid,b);
    };
    split(split,0,0,unsigned(p.size()));
}
