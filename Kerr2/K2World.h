#pragma once
#include "K2GPU.h"
#include "../FPSCamera.h"
class K2World {
public:
    K2GPU gpu;
    bool active=false, ready=false, initialized=false, held[256]={};
    unsigned seed=0, frame=0, view=0, pose=0, divisor=4;
    float spin=.94f, scale=.085f;
    K2Vec center={46,.9555f,46};
    bool gravity=true, details=true, inspect=false;
    std::vector<K2Prim> prims, mesh;
    std::vector<K2Mat> mats;
    std::vector<K2Node> nodes;
    unsigned long long fingerprint=0;
    void Setup();
    void Pose(FPSCamera&,unsigned,float offset=0);
    void Key(FPSCamera&,unsigned);
    K2Constants Camera(FPSCamera&,unsigned,unsigned);
    void Draw(FPSCamera&,ID3D12Resource*);
    void Shots(FPSCamera&,const std::wstring&,int);
    std::wstring Title();
    double ms=0;
};
