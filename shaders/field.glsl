// Real-space reconstruction of a valence wavefunction from tblite.
// AO coordinates and the returned values use atomic units. The 3D image
// remains in the molecular frame while the user turns the camera.
layout(binding=3,r32f) uniform writeonly image3D fieldVolume;
layout(binding=4) uniform sampler3D fieldSampler;
vec3 read3(int offset){
    return vec3(ccq[offset],ccq[offset+1],ccq[offset+2]);
}
float electronic(vec3 pos){
    float chi[128];
    int shells=int(ccq[19]);
    int m=int(ccq[23]);
    bool density=ccq[24]==0.;
    int matrix=int(ccq[25]);
    int cursor=0;
    for(int i=0;i<shells;i++){
        int offset=32+i*20;
        vec3 d=pos-read3(offset);
        float d2=dot(d,d);
        float radial=0.;
        int len=int(ccq[offset+18]);
        for(int j=0;j<len;j++){
            int k=offset+4+2*j;
            radial+=ccq[k+1]*exp(-ccq[k]*d2);
        }
        if(ccq[offset+3]==0.)chi[cursor++]=radial;
        else{
            // Spherical p functions in tblite are ordered y, z, x.
            chi[cursor++]=radial*d.y;
            chi[cursor++]=radial*d.z;
            chi[cursor++]=radial*d.x;
        }
    }
    float value=0.;
    for(int i=0;i<m;i++){
        if(density){
            float row=0.;
            int base=matrix+i*m;
            for(int j=0;j<i;j++)row+=chi[j]*ccq[base+j];
            value+=chi[i]*(chi[i]*ccq[base+i]+2.*row);
        }else value+=chi[i]*ccq[matrix+i];
    }
    return value;
}
void buildField(){
    ivec3 v=ivec3(gl_GlobalInvocationID);
    vec3 fp=(vec3(v)+.5)/vec3(imageSize(fieldVolume));
    vec3 pos=read3(16)+read3(20)*fp;
    imageStore(fieldVolume,v,vec4(electronic(pos)));
}
float sampleField(vec3 coord){
    return textureLod(fieldSampler,coord,0.).r;
}
vec3 palette(float value){
    if(ccq[24]==0.)return vec3(.19,.82,.95);
    return value>=0.?vec3(.17,.96,.78):vec3(1.,.39,.21);
}
vec3 sliceField(vec3 base,vec3 origin,vec3 stepZ){
    float s=sampleField(origin+ccq[3]*stepZ);
    float t=abs(s)/p.tilt;
    vec3 color=palette(s);
    float level=log2(max(t,.001));
    float ring=1.-smoothstep(.015,.075,abs(fract(level+.5)-.5));
    float opacity=smoothstep(-5.,-1.,level);
    float ramp=clamp((level+4.5)*.104,0.,1.);
    vec3 col;
    if(ccq[24]==0.){
        col=mix(vec3(.045,.08,.21),vec3(.12,.42,.74),smoothstep(.0,.45,ramp));
        col=mix(col,vec3(.11,.91,.83),smoothstep(.32,.64,ramp));
        col=mix(col,vec3(1.,.83,.39),smoothstep(.64,.83,ramp));
        col=mix(col,vec3(1.,.28,.19),smoothstep(.82,1.,ramp));
    }else col=color*(.27+smoothstep(.09,.86,ramp))+.29*smoothstep(.67,.92,ramp);
    return mix(base,col+ring*.135,opacity);
}
vec3 showField(vec3 base,vec2 uv,float atomDepth){
    vec3 tx=read3(4),ty=read3(8),tz=read3(12);
    vec3 origin=read3(0)+tx*uv.x+ty*uv.y;
    if(p.mode==-3.)return sliceField(base,origin,tz);
    vec3 invDir=1./mix(tz,vec3(1e-9),lessThan(abs(tz),vec3(1e-9)));
    vec3 a=-origin*invDir,b=(vec3(1.)-origin)*invDir;
    vec3 lo=min(a,b),hi=max(a,b);
    float far=max(max(max(lo.x,lo.y),lo.z),atomDepth);
    float near=min(min(hi.x,hi.y),hi.z);
    if(near<=far)return base;
    float h=.76/(float(textureSize(fieldSampler,0).x)*length(tz));
    float limit=p.tilt;
    float prev=0.,depth=near;
    float glow=0.,peak=0.,transmission=1.;
    vec3 sum=vec3(0.);
    for(int k=0;k<270&&depth>far;k++,depth-=h){
        vec3 t=origin+tz*depth;
        float v=sampleField(t);
        float amount=abs(v)/limit;
        float outside=clamp(amount,0.,1.);
        glow+=outside*outside*h;
        if(abs(v)>abs(peak))peak=v;
        if(abs(prev)<limit && abs(v)>=limit){
            float z=depth+h*(abs(v)-limit)/max(1.e-9,abs(v)-abs(prev));
            vec3 coord=origin+tz*z;
            vec3 d=1./vec3(textureSize(fieldSampler,0));
            vec3 g=vec3(sampleField(coord+vec3(d.x,0,0))-sampleField(coord-vec3(d.x,0,0)),
                        sampleField(coord+vec3(0,d.y,0))-sampleField(coord-vec3(0,d.y,0)),
                        sampleField(coord+vec3(0,0,d.z))-sampleField(coord-vec3(0,0,d.z)));
            vec3 normal=-sign(v)*normalize(vec3(dot(g,tx),dot(g,ty),dot(g,tz))+vec3(0.,0.,1.e-12));
            float rim=pow(1.-clamp(normal.z,0.,1.),2.);
            vec3 light=normalize(vec3(-.62,.89,.53));
            float nl=max(0.,dot(normal,light));
            float spec=pow(max(0.,dot(normal,normalize(light+vec3(0.,0.,1.)))),32.);
            vec3 diffuse=palette(v)*(.48+.51*nl+.41*rim);
            vec3 col=diffuse+(.46*spec+.14*rim);
            float alpha=(ccq[24]==0.?.35:.64)+.27*rim;
            sum+=transmission*alpha*col;
            transmission*=1.-alpha;
            if(transmission<.09)break;
        }
        prev=v;
    }
    return base*transmission+sum+palette(peak)*(.13*(1.-exp(-2.*glow)));
}
