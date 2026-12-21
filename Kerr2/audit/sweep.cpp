// Independent FP64 RK4 integration with finite-difference momentum derivative.
// Sweep every primitive each step, using individual extent checks only.
// Secondary segments start with the actual GPU outgoing state.
#include "../K2Scene.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>
using namespace std;
struct V {
    double x,y,z;
    V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator*(double k)const{return {x*k,y*k,z*k};}
    double dot(V b)const{return x*b.x+y*b.y+z*b.z;}
    V cross(V b)const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    double norm()const{return sqrt(dot(*this));}
};
V cast(K2Vec v){return {v.x,v.y,v.z};}
struct State {
    V x,p;
    State operator+(State b)const{return {x+b.x,p+b.p};}
    State operator*(double k)const{return {x*k,p*k};}
};
struct Field {
    double r,Q; V l;
    Field(V x,double a){
        double b=x.dot(x)-a*a;
        r=sqrt((b+sqrt(b*b+4*a*a*x.z*x.z))*.5);
        Q=2*r*r*r/(r*r*r*r+a*a*x.z*x.z);
        double t=r*r+a*a;
        l={(-r*x.x+a*x.y)/t,(-r*x.y-a*x.x)/t,-x.z/r};
    }
};
struct Obj { V c,b,d;double R;unsigned id; };
vector<Obj> world;
vector<pair<double,double>> bounds;
struct Test {State init;double n,a;unsigned last,want;string name;};
struct Result {unsigned got;long long steps;};
Result run(Test test,double scale){
    auto [s,n,a,last,want,name]=test;
    auto rhs=[&](State u){
        Field f(u.x,a);
        auto potential=[&](V x){
            Field k(x,a);
            double w=k.l.dot(u.p)-1;
            return k.Q*w*w+(n==1?0:(n*n-1)/(1-k.Q));
        };
        double e=1e-5*f.r;
        auto deriv=[&](V v){return (potential(u.x+v)-potential(u.x-v))/(4*e);};
        return State{u.p-f.l*(f.Q*(f.l.dot(u.p)-1)),{deriv({e,0,0}),deriv({0,e,0}),deriv({0,0,e})}};
    };
    double horizon=1+sqrt(1-a*a);
    for(int step=1;step<=8000;step++){
        double h=scale*s.x.norm()/n;
        auto k1=rhs(s)*h,k2=rhs(s+k1*.5)*h,k3=rhs(s+k2*.5)*h,k4=rhs(s+k3)*h;
        State end=s+(k1+k2*2+k3*2+k4)*(1./6);
        V delta=end.x-s.x;
        V v1=rhs(end).x*h;
        auto curve=[&](double t){return s.x+delta*t+((k1.x-delta)*(1-t)+(delta-v1)*t)*(t*(1-t));};
        // Every coordinate of a cubic Bezier is inside the convex hull of its controls.
        double lo=min({s.x.x,end.x.x,s.x.x+k1.x.x/3,end.x.x-v1.x/3});
        double hi=max({s.x.x,end.x.x,s.x.x+k1.x.x/3,end.x.x-v1.x/3});
        double best=2;
        unsigned hit=~0u;
        for(size_t j=0;j<bounds.size();++j){
            if(bounds[j].second<lo||bounds[j].first>hi)continue;
            const auto&o=world[j];
            bool sphere=o.R>0;
            V m=sphere?V{}:o.b.cross(o.d);
            auto F=[&](double t){V q=curve(t)-o.c; return sphere?q.dot(q)-o.R*o.R:q.dot(m);};
            double l=(step==1&&last==o.id)?min(.1,2e-4/h):0;
            double fl=F(l),r=1,fr=F(1);
            if(fl*fr>0){
                if(!sphere||fl<0)continue;
                double t=clamp((o.c-s.x).dot(delta)/delta.dot(delta),l,1.);
                double pad=((k1.x-delta).norm()+(v1-delta).norm())*.25;
                if((s.x+delta*t-o.c).norm()>o.R+pad)continue;
                double ll=l,rr=1;
                for(int i=0;i<32;i++){
                    double a=(2*ll+rr)/3,b=(ll+2*rr)/3;
                    if(F(a)<F(b))rr=b;else ll=a;
                }
                r=(ll+rr)/2;
                if(F(r)>0)continue;
            }
            for(int i=0;i<32;i++){double t=(l+r)/2;if(F(t)*fl>0)l=t;else r=t;}
            if(r>=best)continue;
            if(!sphere){
                V q=curve(r)-o.c;
                double u=q.cross(o.d).dot(m),v=o.b.cross(q).dot(m);
                if(u<0||v<0||u+v>m.dot(m))continue;
            }
            best=r;hit=o.id;
        }
        if(best<=1)return {hit,step};
        s=end;
        if(Field(s.x,a).r<=horizon)return {0xfffffffe,step};
        if(s.x.norm()>2500&&s.x.dot(delta)>0)return {0xfffffffd,step};
    }
    return {~0u,8000};
}
int main(int argc,char**argv){
    if(argc<3)return 1;
    ifstream in(argv[1],ios::binary);
    K2Prim p;
    while(in.read((char*)&p,sizeof(p))){
        V c=cast(p.p0),b=cast(p.p1),d=cast(p.p2);
        world.push_back({c,b-c,d-c,p.kind?0:b.x,p.obj});
        if(p.kind)bounds.push_back({min({c.x,b.x,d.x}),max({c.x,b.x,d.x})});
        else bounds.push_back({c.x-b.x,c.x+b.x});
    }
    ifstream records(argv[2]);
    string row;
    getline(records,row);
    vector<Test> tests;
    V x,q;
    double n=1;
    unsigned last=~0u;
    while(getline(records,row)){
        stringstream stream(row);string item;vector<string> items;
        while(getline(stream,item,',')) items.push_back(item);
        if(items.at(1)!="0")continue;
        auto vec=[&](int i){return V{stod(items[i]),stod(items[i+1]),stod(items[i+2])};};
        double a=stod(items[2]);
        if(items[9]=="0"){
            x=vec(3);V d=vec(6);d=d*(1/d.norm());Field f(x,a);
            double u=1/sqrt(1-f.Q);
            q=d*u+f.l*((u-1)*u*f.l.dot(d)-f.Q*u*u);
            n=1;last=~0u;
        }
        unsigned want=stoul(items[23]);
        tests.push_back({{x,q},n,a,last,want,items[0]+"/"+items[9]});
        last=want;x=vec(10);q=vec(18);n=stod(items[17]);
    }
    if(world.empty()||tests.empty())return 2;
    vector<Result> results(tests.size());
    double scale=argc>3?stod(argv[3]):.021;
    #pragma omp parallel for schedule(dynamic,8) num_threads(6)
    for(int i=0;i<int(tests.size());++i)results[i]=run(tests[i],scale);
    int failures=0;long long steps=0;
    for(size_t i=0;i<tests.size();i++){
        auto t=tests[i];auto r=results[i];steps+=r.steps;
        if(t.want!=r.got){cout<<t.name<<" GPU "<<t.want<<" CPU "<<r.got<<" steps "<<r.steps<<"\n";failures++;}
    }
    cout<<"scale "<<scale<<" paths "<<tests.size()<<" steps "<<steps<<" primitive sweeps "<<steps*world.size()<<" failures "<<failures<<"\n";
    return failures?3:0;
}
