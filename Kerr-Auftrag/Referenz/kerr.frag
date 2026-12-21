#version 300 es
precision highp float;
precision highp int;
uniform vec2 sizePx;
uniform float a,inc,rin,quality;
uniform bool skyOnly;
out vec4 outRay;

// x = (N.xyz, u), u=1/r. s is energy-rescaled Mino time increasing towards the past.
// N is a unit vector on the sphere using the azimuth with radial drift removed.
// v = dx/ds. No branch switching at simple turning points.
float aa=0.,xi=0.,eta=0.,j2=0.,kappa=0.;
vec4 accel(vec4 x){
    float u=x.w;
    vec3 n=vec3(0.,0.,aa*x.z)-(j2+2.*aa*x.z*x.z)*x.xyz;
    return vec4(n,u*((aa-j2)+u*(3.*kappa-2.*aa*eta*u)));
}
// (azimuthal drift, positive BL lookback time). Time is used only at disk hits.
// Guards below are inactive on all paths up to an observable disk hit.
// In particular, the infinite sky has no finite arrival-time observable.
vec2 rate(vec4 x){
    float u=x.w, d=max(1.e-7,1.+u*(aa*u-2.));
    float az=-a*u*(2.-a*xi*u)/d;
    float dt=(1.+aa*u*u)*(1.+a*(a-xi)*u*u)/(d*max(u*u,1.e-6))
               +a*(xi-a*(1.-x.z*x.z));
    return vec2(az,dt);
}
void step4(vec4 x,vec4 v,float h,out vec4 xn,out vec4 vn,out vec2 delta){
    vec4 k1=accel(x),v2=v+(.5*h)*k1, x2=x+(.5*h)*v;
    vec4 k2=accel(x2),v3=v+(.5*h)*k2,x3=x+(.5*h)*v2;
    vec4 k3=accel(x3),v4=v+h*k3,x4=x+h*v3;
    vec4 k4=accel(x4);
    xn=x+(h/6.)*(v+2.*(v2+v3)+v4);
    vn=v+(h/6.)*(k1+2.*(k2+k3)+k4);
    delta=(h/6.)*(rate(x)+2.*(rate(x2)+rate(x3))+rate(x4));
}
// Event inside the step: cubic Hermite interpolation and a bracketed solve.
float zeroOf(float a0,float a1,float d0,float d1){
    float lo=0.,hi=1.;
    for(int k=0;k<19;++k){
        float t=.5*(lo+hi);
        float val=a0+t*(d0+t*(3.*(a1-a0)-2.*d0-d1+t*(d0+d1+2.*(a0-a1))));
        if((val>0.)==(a0>0.))lo=t; else hi=t;
    }
    return .5*(lo+hi);
}
vec4 traceKerr(){
    const float R=20.;
    vec2 uv=(2.*gl_FragCoord.xy-sizePx)/sizePx.y*0.5773502691896258;
    vec3 dir=normalize(vec3(uv,1.));
    float S=sin(inc),C=cos(inc);
    aa=a*a;
    float sig=R*R+aa*C*C,del=R*R-2.*R+aa;
    float A=(R*R+aa)*(R*R+aa)-aa*del*S*S;
    float L=-S*sqrt(A/sig)*dir.x;
    float E=sqrt(sig*del/A)+2.*a*R*L/A;
    xi=L/E;
    float B=sqrt(sig)*dir.y/E;
    eta=B*B+C*C*(xi*xi/(S*S)-aa);
    j2=xi*xi+eta;
    kappa=(xi-a)*(xi-a)+eta;
    vec4 x=vec4(S,0.,C,1./R);
    vec4 v=vec4(-C*B,-xi/S,S*B,dir.z*sqrt(sig*del)/(R*R*E));
    vec2 times=vec2(0.);
    float uh=1./(1.+sqrt(1.-aa));
    float base=quality*inversesqrt(4.+j2);
    for(int it=0;it<1600;++it){
        float h=base;
        // Limit the relative u-change near the camera for the time integral.
        if(v.w>0.) h=min(h,1.65*quality*x.w/max(v.w,1.e-6));
        vec4 xn,vn; vec2 delta;
        step4(x,v,h,xn,vn,delta);
        if(!skyOnly && ((x.z>0.)!=(xn.z>0.))){
            float w=zeroOf(x.z,xn.z,h*v.z,h*vn.z);
            vec4 xe,ve;vec2 de;
            step4(x,v,w*h,xe,ve,de);
            if(xe.w>=1./12. && xe.w<=1./rin){
                float r=1./xe.w, r32=r*sqrt(r);
                float Omega=1./(r32+a);
                float ut=(r32+a)/sqrt(r*r*r-3.*r*r+2.*a*r32);
                float g=1./(E*ut*(1.-Omega*xi));
                vec2 integral=times+de;
                float phi=atan(xe.y,xe.x)+integral.x;
                return vec4(r,atan(sin(phi),cos(phi)),g,integral.y);
            }
        }
        if(xn.w>=uh) return vec4(0.);
        if(xn.w<=0.){
            float w=zeroOf(x.w,xn.w,h*v.w,h*vn.w);
            vec4 xe,ve;vec2 de;
            step4(x,v,w*h,xe,ve,de);
            float phi=atan(xe.y,xe.x)+times.x+de.x;
            return vec4(-1.,atan(sin(phi),cos(phi)),asin(clamp(xe.z,-1.,1.)),0.);
        }
        times+=delta;x=xn;v=vn;
    }
    return vec4(-2.);
}
void main(){
    vec4 r=traceKerr();
    outRay=(any(isnan(r))||any(isinf(r)))?vec4(-2.):r;
}
