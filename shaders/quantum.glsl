// Coordinates here are in Bohr radii, densities in electrons per cubic Bohr.
const float invPi = 0.31830988618;
float orbital(vec3 r, int state){
    float d=length(r);
    if(state==1)return sqrt(invPi)*exp(-d);
    if(state==2)return sqrt(invPi/32.)*(2.-d)*exp(-.5*d);
    if(state==3)return sqrt(invPi/32.)*r.x*exp(-.5*d);
    return sqrt(2.*invPi)/81.*r.x*r.y*exp(-d/3.);
}
float basisH(float r2){
    return dot(atoms[1].pos.xyz,exp(-r2*vec3(3.42525091,.62391373,.16885540)));
}
// Interpolated PySCF density in prolate coordinates. Data contains
// log(atomic density) at 0.005 bohr spacing followed by log(rho/rho0).
layout(binding=2,std430) readonly buffer CCQ { float ccq[]; };
// Four samples of the same cubic Lagrange interpolant as the measurement tool.
// At the boundary move the stencil inward and retain the original coordinate.
vec4 weights(float t){
    float a=t-1., b=t-2., c=t-3.;
    return vec4(-a*b*c, 3.*t*b*c, -3.*t*a*c, t*a*b)/6.;
}
float lookup4(int pos,vec4 w){
    return dot(w,vec4(ccq[pos],ccq[pos+1],ccq[pos+2],ccq[pos+3]));
}
float isolatedQZ(float r){
    float u=min(4095.,r*200.);
    int i=clamp(int(u)-1,0,4092);
    return exp(lookup4(i,weights(u-float(i))));
}
float densityQZ(vec3 r,vec3 d,bool difference){
    float a=length(r-d),b=length(r+d);
    float s=max(.5*(a+b)-d.x,0.);
    float q=clamp(abs(a-b)/max(2.*d.x,1.e-5),0.,1.);
    vec2 coord=vec2(128.*sqrt(min(s*.1,1.)),96.*(1.-sqrt(1.-q)));
    ivec2 ij=clamp(ivec2(coord)-1,ivec2(0),ivec2(125,93));
    int pos=4096+ij.y*129+ij.x;
    vec2 f=coord-vec2(ij);
    vec4 w=weights(f.x);
    float lr=dot(weights(f.y),vec4(lookup4(pos,w),lookup4(pos+129,w),
        lookup4(pos+258,w),lookup4(pos+387,w)));
    return (isolatedQZ(a)+isolatedQZ(b))*(exp(lr)-(difference?1.:0.));
}
float density(vec3 r,int state,out float signum){
    if(state==7){
        float r0=orbital(r,1),r1=orbital(r,3);
        float crossTerm=r0*r1*atoms[1].col.z;
        float rho=atoms[0].col.y>.5?crossTerm:max(0.,.5*(r0*r0+r1*r1)+crossTerm);
        signum=rho;
        return abs(rho);
    }
    if(state<=4){
        float psi=orbital(r,state);
        signum=psi;
        return psi*psi;
    }
    vec3 d=vec3(atoms[0].pos.x,0.,0.);
    if(atoms[1].col.y>.5){
        signum=densityQZ(r,d,state==6);
        return abs(signum);
    }
    float a=basisH(dot(r+d,r+d)), b=basisH(dot(r-d,r-d));
    float g=a+b, u=a-b;
    float rho=atoms[0].pos.y*g*g+atoms[0].pos.z*u*u;
    if(state==6)rho-=a*a+b*b;
    signum=rho;
    return abs(rho);
}
vec3 local(vec3 v){
    vec2 cs=vec2(cos(p.yaw),sin(p.yaw));
    vec3 r=vec3(v.x*cs.x+v.y*cs.y,v.y*cs.x-v.x*cs.y,v.z);
    cs=vec2(cos(p.tilt),sin(p.tilt));
    return vec3(r.x*cs.x+r.z*cs.y,r.y,r.z*cs.x-r.x*cs.y);
}
vec3 quantum(vec2 uv){
    int state=int(p.mode);
    bool sliced=atoms[0].col.x>.5;
    bool phase=atoms[0].col.y>.5;
    float gain=atoms[0].pos.w;
    vec2 f=uv*p.scale/float(p.size.y);
    float radius=length(f);
    vec3 bg=vec3(.023,.039,.07)+vec3(.021,.046,.085)*exp(-2.5*radius*radius);
    float mesh=grid(uv,atoms[0].col.z);
    bg+=vec3(.027,.054,.077)*mesh*(sliced?.95:.34);
    vec3 a=local(vec3(uv,sliced?atoms[0].col.w:0.));
    vec3 dir=local(vec3(0.,0.,1.));
    bool deltaMode=(state==6)||(state==7&&phase);
    float extent=state==7?13.:state==1?5.:state==4?24.:state<=3?14.:7.+atoms[0].pos.x;
    float h=extent/48.;
    float norm=state==7?(phase?.008:.025):state==1?.10:state==2?.0017:state==3?.004:state==4?.00074:state==6?.022:.12;
    float colNorm=state==7?(phase?.011:.024):state==1?.15:state==2?.008:state==3?.018:state==4?.006:state==6?.03:.2;
    vec2 projection=vec2(0.);
    float peak=0.;
    int steps=sliced?1:96;
    for(int i=0;i<steps;i++){
        float sg;
        float z=sliced?0.:(float(i)-47.5)*h;
        float rho=density(a+z*dir,state,sg);
        peak=max(peak,rho);
        if((phase || state==6)&&sg<0.)projection.y+=rho;
        else projection.x+=rho;
    }
    if(deltaMode){
        float delta=projection.x-projection.y;
        projection=vec2(max(delta,0.),max(-delta,0.));
    }
    float depth=(projection.x+projection.y)*(sliced?1./norm:h/colNorm)*gain;
    float negative=projection.y/max(1.e-22,projection.x+projection.y);
    vec3 cool=deltaMode?vec3(.19,1.,.80):vec3(.19,.93,1.);
    vec3 warm=deltaMode?vec3(1.,.37,.15):vec3(1.,.46,.18);
    vec3 hue=mix(cool,warm,negative);
    vec3 outer=mix(vec3(.105,.29,.77),vec3(.73,.15,.15),negative);
    vec3 c=bg + outer*(1.-exp(-depth*7.))*.72;
    c=mix(c,hue,1.-exp(-depth*1.3));
    c=mix(c,vec3(1.),.67*(1.-exp(-depth*.53)));
    // Iso-density contours, spaced geometrically. Projected and sliced views
    // have different units, so the inspector reports the actual local value.
    float levels=log2(max(.0000001,depth))*.66;
    float contour=1.-smoothstep(.006,.027,abs(fract(levels+.5)-.5));
    c+=hue*contour*smoothstep(.002,.065,depth)*(sliced?.38:.13);
    if(!sliced&&!deltaMode){
        float shell=log2(max(.0000001,peak*gain/norm));
        c+=hue*(.16*exp(-abs(shell+3.)*5.)+.11*exp(-abs(shell+.8)*6.));
    }
    if(atoms[1].pos.w>.5){
        for(int i=0;i<(state==5||state==6?2:1);i++){
            vec3 center=vec3((i==0?-1.:1.)*atoms[0].pos.x,0.,0.);
            vec3 d=a-center;
            float px=length(d-dir*dot(dir,d))*p.scale;
            if(sliced && abs(dot(dir,d))*p.scale>5.)continue;
            float r=atoms[1].col.x;
            c+=vec3(.62,.18,.04)*exp(-px/(r*1.65));
            vec3 core=mix(vec3(1.,.37,.12),vec3(1.,.98,.72),1.-smoothstep(.2*r,r,px));
            c=mix(core,c,smoothstep(r-1.,r+1.,px));
            c+=vec3(.94,.65,.3)*.6*(1.-smoothstep(.1,1.1,abs(px-r-3.)));
        }
    }
    return c;
}
