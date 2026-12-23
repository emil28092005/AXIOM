shader_type canvas_item;
render_mode unshaded;
uniform sampler2D values : filter_linear,repeat_disable;
// For an electronic density: signed atom positions in display pixels,
// transform from the view in angstroms to the stored cylindrical section.
uniform int count=3;
uniform vec3 nuclei=vec3(0.0);
uniform vec2 size=vec2(878.,302.);
uniform float start=0.0;
uniform float span=1.0;
uniform float half_height=1.0;
uniform float scale=1.0;
uniform float radius=7.0;
uniform bool cloud=false;
uniform bool wave=false;
uniform bool rings=false;
uniform vec4 crop=vec4(0.,0.,1.,1.);
uniform float exposure=0.0;

vec3 colors(float t) {
    vec3 rgb=mix(vec3(.026,.066,.132),vec3(.078,.173,.307),smoothstep(.0,.30,t));
    rgb=mix(rgb,vec3(.099,.412,.616),smoothstep(.23,.55,t));
    rgb=mix(rgb,vec3(.118,.798,.811),smoothstep(.50,.73,t));
    rgb=mix(rgb,vec3(.692,.978,.827),smoothstep(.68,.87,t));
    rgb=mix(rgb,vec3(1.,.809,.462),smoothstep(.85,1.,t));
    return mix(rgb,vec3(1.,.977,.820),smoothstep(1.,1.16,t));
}
vec3 atom(int i) {
    if(i==0)return vec3(.51,.68,1.);
    if(i==1)return vec3(.31,.922,.795);
    return vec3(1.,.62,.30);
}

void fragment() {
    vec2 pos=(UV-.5)*size;
    vec3 rgb=vec3(.026,.066,.132);
    if(wave) {
        vec2 st=crop.xy+vec2(UV.x,1.-UV.y)*crop.zw;
        float z=texture(values,st).r;
        float t=clamp((z-.175+exposure)*1.98,.0,1.2);
        rgb=colors(t);
    } else {
        if(cloud){
            // The samples include r=0 and the right endpoint along z.
            float u=start+UV.x*span;
            float v=abs(UV.y-.5)*half_height*2.;
            vec2 st=(vec2(u,v)*vec2(767.,127.)+.5)/vec2(768.,128.);
            float z=texture(values,st).r;
            float a=clamp((z-.275+exposure)*1.50,.0,1.1);
            if(u<0.||u>1.||v>1.)a=0.;
            rgb=colors(a);
            if(rings && a>.075) {
                float n=z*255./(14.*log(10.));
                float line=abs(fract(n-.5)-.5);
                rgb+=vec3(.10,.12,.12)*(1.-smoothstep(.0,max(.008,fwidth(n)),line));
            }
        } else {
            // Deliberately show only nucleus markers when no electronic
            // calculation exists for the current coordinates.
            float dist=999.;
            for(int j=0;j<count;j++){
                dist=min(dist,length(pos-vec2(nuclei[j],0.)));
            }
            rgb+=vec3(.033,.081,.128)*exp(-dist/65.);
            rgb+=vec3(.03,.068,.093)*(1.-smoothstep(.0,1.5,abs(pos.y)));
        }
        for(int j=0;j<count;j++){
            vec2 d=(pos-vec2(nuclei[j],0.))/radius;
            float z=length(d);
            float rim=1.-smoothstep(.0,1.6,(z-1.)*radius-1.6);
            rgb=mix(rgb,vec3(.012,.036,.089),.93*rim);
            if(z<1.){
                vec3 normal=vec3(d,sqrt(max(.0,1.-dot(d,d))));
                float luminance=max(.0,dot(normal,normalize(vec3(-.4,-.5,.9))));
                float shine=pow(max(.0,dot(normal,normalize(vec3(-.27,-.32,1.)))),27.);
                vec3 body=atom(j)*(.36+.77*luminance)+vec3(.8*shine+.15*(1.-normal.z));
                rgb=mix(rgb,body,clamp((1.-z)*radius,0.,1.));
            }
        }
    }
    COLOR=vec4(rgb,1.);
}
