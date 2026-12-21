// For overlapping glass spheres the smallest object ID owns each point.
// Classify the crossing sphere by its destination side, not a coordinate
// epsilon. The other memberships are unchanged at a regular crossing.
float K2Medium(float3 x, uint crossing, bool entering)
{
    uint owner = K2_NO_PRIM;
    float n = 1;
    uint stack[32], sp = 0;
    if (cNodeCount) stack[sp++] = 0;
    [loop] while (sp) {
        K2Node node = gNodes[stack[--sp]];
        if (any(x < node.lo) || any(x > node.hi)) continue;
        if (!node.count) {
            if (sp >= 31) return -1;
            stack[sp++] = node.first;
            stack[sp++] = node.first+1;
        } else {
            [loop] for (uint j=0; j<node.count; ++j) {
                uint i = node.first+j;
                K2Prim p = gPrims[i];
                if (i == crossing || p.kind != K2_PRIM_SPHERE || p.obj >= owner) continue;
                float3 d = x-p.p0;
                if (dot(d,d) >= p.p1.x*p.p1.x) continue;
                K2Mat m = gMats[p.mat];
                if (m.type == K2_MAT_GLASS) { owner=p.obj; n=m.ior; }
            }
        }
    }
    if (entering) {
        K2Prim p = gPrims[crossing];
        if (p.obj < owner) n=gMats[p.mat].ior;
    }
    return n;
}

// Isotropic GGX visible normal via stretch and projected disc (Heitz 2018).
// V is the local direction towards the preceding vertex, N=(0,0,1).
float3 K2VisibleNormal(float3 V,float a,float2 u)
{
    float3 v = normalize(float3(a*V.xy,V.z));
    float3 t = dot(v.xy,v.xy)>0 ? normalize(float3(-v.y,v.x,0)) : float3(1,0,0);
    float phi = 6.28318530718*u.y;
    float2 r = sqrt(u.x)*float2(cos(phi),sin(phi));
    r.y = lerp(sqrt(saturate(1-r.x*r.x)),r.y,.5*(1+v.z));
    float3 m = t*r.x + cross(v,t)*r.y + v*sqrt(saturate(1-dot(r,r)));
    return normalize(float3(a*m.xy,max(0,m.z)));
}

// True continues the path. K2Interface supplies the exact local Fresnel R.
// Sampling R directly cancels the discrete PDF. Radiance transport has
// one eta^2 factor per transmission and one endpoint g^4 for the path.
bool K2Scatter(inout K2Ray ray,K2Hit h,K2Field f,K2Mat mat,uint key,
               inout uint branches,inout float3 beta,out float R,out uint act)
{
    R=0;
    uint previousSphere=ray.flatSphere;
    ray.flatSphere=0;
    ray.lastPrim=h.prim;
    float3 d = normalize(K2LocalFromCovector(h.p,ray.n,f));
    float3 N = normalize(K2LocalFromCoordGradient(h.grad,f));
    bool entering = dot(d,N) < 0;
    ray.lastSide = entering ? 1 : -1;
    if (mat.type == K2_MAT_GLASS || mat.type == K2_MAT_MIRROR) {
        bool mirror = mat.type == K2_MAT_MIRROR;
        float next = ray.n;
        if (!mirror) next = K2Medium(ray.x,h.prim,entering);
        float3 pr,pt;
        bool tir;
        K2Prim surface = gPrims[h.prim];
        float radius = surface.kind == K2_PRIM_SPHERE ? surface.p1.x : 0;
        bool sameChord = previousSphere == h.prim+1 && ray.flatOutside == next;
        R = K2Interface(h.p,h.grad,ray.n,next,f,radius,sameChord,ray.flatRad,pr,pt,tir);
        if (mirror) {
            R=1;
            act=77; // M
            ray.p=pr;
        } else {
            bool refl = (cMode==2 ? (branches & 1u)!=0 : K2Rand(key,2)<R);
            branches >>= 1;
            if (tir || refl) {
                act = tir ? 73 : 82; // I, R
                ray.p=pr;
                if (cM==0 && radius>0 && !entering) {
                    ray.flatSphere=h.prim+1;
                    ray.flatOutside=next;
                }
            } else {
                act=84; // T
                float eta=ray.n/next;
                beta *= eta*eta;
                ray.n=next;
                ray.p=pt;
                ray.lastSide = -ray.lastSide;
            }
        }
        return true;
    }

    N *= ray.lastSide;
    float3 T = normalize(cross(abs(N.z)<.9 ? float3(0,0,1) : float3(0,1,0),N));
    float3 B = cross(N,T);
    float2 u = float2(K2Rand(key,3),K2Rand(key,4));
    float3 outDir;
    if (mat.type == K2_MAT_LAMBERT) {
        act = 68; // D
        float phi = 6.28318530718*u.y;
        outDir = sqrt(u.x)*(cos(phi)*T+sin(phi)*B)+sqrt(1-u.x)*N;
        beta *= saturate(mat.albedo); // f cos / pdf
    } else {
        act = 77;
        float3 H = N;
        float a = saturate(mat.rough);
        if (a > 0) {
            float3 m = K2VisibleNormal(-float3(dot(d,T),dot(d,B),dot(d,N)),a,u);
            H = normalize(m.x*T+m.y*B+m.z*N);
        }
        outDir = reflect(d,H);
        float c = dot(N,outDir);
        if (c <= 0) return false;
        // Schlick conductor F0 from albedo, separable Smith masking.
        // VNDF sampling cancels D and G1(V) leaving F * G1(L).
        float3 F = lerp(saturate(mat.albedo),1.0.xxx,pow(saturate(1+dot(d,H)),5));
        beta *= F*(2*c/(c+sqrt(c*c+a*a*saturate(1-c*c))));
    }
    ray.p = K2CovectorFromLocal(normalize(outDir),ray.n,f);
    return true;
}

