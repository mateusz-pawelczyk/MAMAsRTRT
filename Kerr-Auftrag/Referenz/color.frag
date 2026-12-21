#version 300 es
precision highp float;
precision highp int;
uniform highp sampler2D paths;
uniform int mode;
uniform float phase,a,rin;
uniform bool delay;
out vec4 result;
vec3 falseColor(float val,vec3 low,vec3 mid,vec3 high){
    return mix(mix(low,mid,clamp(val,0.,1.)),high,clamp(val-1.,0.,1.));
}
vec3 sky(vec2 ll){
    // 15 degree celestial grid. This is a direction label, not a light model.
    vec2 t=ll*3.8197186342;
    vec2 d=abs(fract(t+.5)-.5);
    vec2 lines=1.-smoothstep(vec2(.003),vec2(.024),d);
    vec3 base=mix(vec3(.045,.095,.15),vec3(.11,.24,.31),.5+.5*sin(ll.y));
    vec3 col=mix(base,vec3(.34,.65,.76),max(lines.x,lines.y)*.86);
    float eq=1.-smoothstep(.001,.009,abs(ll.y));
    return mix(col,vec3(1.,.73,.42),eq);
}
void main(){
    vec4 data=texelFetch(paths,ivec2(gl_FragCoord.xy),0);
    float r=data.x,g=data.z,dt=data.w;
    vec3 color=vec3(.007,.012,.02);
    if(r < -1.5) color=vec3(1.,0.,.85);
    else if(r<0.) color=(mode==3)?sky(data.yz):vec3(.028,.046,.069);
    else if(r>0.){
        if(mode==0){
            // A prescribed brightness pattern co-rotates at the circular orbit frequency at r=8.
            // phase measures its angular position relative to the camera at reception.
            float om=1./(22.627416998+a);
            float dif=data.y-phase+((delay)?dt*om:0.);
            float spot=exp(38.*(cos(dif)-1.)-1.6*(r-8.)*(r-8.));
            float em=pow(6./r,2.)*(.25+.75*sqrt(max(0.,1.-rin/r)))+5.*spot;
            // Narrow reference bands at integer radii, fixed in the emitting frame.
            float line=abs(fract(r+.5)-.5);
            float mark=exp(-line*line*520.);
            float lum=em*(.67+.88*mark)*g*g*g*g;
            color=pow(1.-exp(-lum*vec3(2.8,.93,.21)),vec3(.45455));
        }else if(mode==1){
            color=falseColor(1.+(g-1.)/.55,vec3(.78,.15,.07),vec3(1.,.95,.79),vec3(.08,.58,.98));
        }else{
            color=falseColor((dt-10.)/22.,vec3(.13,.16,.47),vec3(.08,.74,.72),vec3(1.,.86,.42));
        }
    }
    result=vec4(color,1.);
}
