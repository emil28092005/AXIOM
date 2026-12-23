shader_type canvas_item;
render_mode unshaded;

// Cinematic markers. Positions are projected from the recorded trajectory.
// The thickness and light around a marker do not represent quantum density.
uniform vec3 x = vec3(300.,720.,1140.);
uniform vec3 rad = vec3(39.);
uniform vec3 weights = vec3(1.);
uniform vec3 trail = vec3(-120.,0.,120.);
uniform float y = 409.;
uniform float phase = 0.;
uniform float flare = 0.;
uniform float readiness = 1.;
uniform vec2 bonded = vec2(-1200.,-1000.);
uniform float glow = 0.;
uniform float show_axis = 0.;

float hash(vec2 p) {
    vec3 a = fract(p.xyx * vec3(.1031,.1030,.0973));
    a += dot(a,a.yzx+33.33);
    return fract((a.x+a.y)*a.z);
}
float mist(vec2 p) {
    vec2 i=floor(p);
    vec2 f=fract(p);
    f=f*f*(3.-2.*f);
    return mix(mix(hash(i),hash(i+vec2(1.,0.)),f.x),
               mix(hash(i+vec2(0.,1.)),hash(i+vec2(1.)),f.x),f.y);
}
vec3 particle_color(int i) {
    if(i==0) return vec3(.15,.50,1.);
    if(i==1) return vec3(.11,1.,.83);
    return vec3(1.,.40,.095);
}
float sparks(vec2 pos,float spacing,float seed) {
    vec2 p=pos/spacing+seed;
    vec2 cell=floor(p);
    float r=hash(cell);
    vec2 q=fract(p)-vec2(.13+.74*r,.13+.74*hash(cell+37.));
    float d=length(q)*spacing;
    return pow(r,9.)*(1.-smoothstep(.05,1.52,d)+.38*exp(-d*.68));
}
void fragment() {
    vec2 pos=UV*vec2(1440.,900.);
    vec2 p=pos-vec2(720.,y);
    float dy=p.y;
    float sky=smoothstep(15.,235.,pos.y)*(1.-smoothstep(546.,781.,pos.y));
    vec3 col=vec3(.017,.034,.073);
    vec3 hue=mix(vec3(.075,.30,.65),vec3(.39,.095,.47),smoothstep(.25,.84,UV.x));
    vec2 drift=vec2(pos.x*.0035+phase*.006,pos.y*.011+.0029*pos.x);
    float fog=mist(drift)*.6+mist(2.7*drift+17.)*.27+mist(6.8*drift-61.)*.13;
    float band=.23+.77*exp(-abs(dy+p.x*.23)*.0039);
    col+=hue*(.011+sky*band*fog*fog*.85);
    col+=vec3(.69,.87,1.)*sky*(.67*sparks(pos,20.,72.)+.25*sparks(pos,9.,94.));
    col+=vec3(.29,.37,.52)*.46*sky*show_axis*exp(-abs(dy)*1.23);
    float gap=max(1.,bonded.y-bonded.x);
    vec2 mid=vec2((pos.x-.5*(bonded.x+bonded.y))/(gap*.5+67.),dy/69.);
    float rr=length(mid);
    float core=exp(-dy*dy/(18.*18.));
    float envelope=exp(-rr*rr*1.8);
    col+=glow*envelope*(vec3(.06,.76,.84)*.78+vec3(.32,.56,.57)*core);
    col+=glow*vec3(.28,.91,.97)*(.28*exp(-abs(rr-1.)*42.)+.08*exp(-abs(rr-1.24)*28.));
    for(int j=0;j<3;j++) {
        vec2 d=vec2(pos.x-x[j],dy);
        float r=max(2.,rad[j]);
        float a=length(d);
        float t=a/r;
        float amount=weights[j];
        vec3 hue_j=particle_color(j);
        float k=clamp(d.x/(trail[j]+.0001),0.,1.);
        float distance_x=d.x-trail[j]*k;
        float side=length(vec2(distance_x,dy));
        float tail=exp(-side/(1.+r*.37*(1.-k)))*(1.-k);
        float stream=exp(-side*1.02)*(1.-k);
        col+=hue_j*amount*(.57*tail+.45*stream);
        col+=hue_j*amount*(.9/(1.+t*t*.75)+.74*exp(-abs(t-1.)*4.4));
        col+=hue_j*amount*(.28*exp(-abs(t-1.7)*r*.81)+.11*exp(-abs(t-2.1)*r*.72))*readiness;
        col+=hue_j*amount*exp(-abs(d.x)/(4.*r))*(.44*exp(-abs(d.y)/1.32)+.2*exp(-abs(d.y)/7.));
        // A sphere and a bright limb under a single oblique light.
        if(t<1.06) {
            vec3 n=vec3(d/r,sqrt(max(0.,1.-t*t)));
            float lambert=max(0.,dot(n,vec3(-.443,-.631,.633)));
            float limb=pow(1.-n.z,2.);
            float spec=pow(max(0.,dot(n,vec3(-.275,-.393,.878))),25.);
            float c=exp(-t*t*12.);
            vec3 body=hue_j*(.25+lambert*.98+.82*limb)+vec3(.99,1.,1.)*(.64*spec+.73*limb+.77*c);
            col=mix(col,body,amount*(1.-smoothstep(.97,1.03,t)));
        }
    }
    float flash=flare*(exp(-length(p)*.009)*.87+exp(-abs(p.y)*.22)*exp(-abs(p.x)*.0018));
    col+=flash*vec3(.94,.84,.75);
    col*=1.-.34*smoothstep(.48,.78,length(UV-.5));
    col+=vec3(hash(floor(pos))-.5)/255.;
    COLOR=vec4(col,1.);
}
