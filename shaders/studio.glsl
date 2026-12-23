// Orthographic analytic spheres and cylinders. Camera coordinates are in Å.
// The first p.yaw entries describe nuclei. Subsequent entries specify a pair
// of atom indices, a signed screen-space offset in Å and a cylinder radius.
vec3 workshop(vec2 uv) {
    vec2 q=uv*p.scale/float(p.size.y);
    float glow=exp(-4.8*dot(q,q));
    vec3 bg=mix(vec3(.029,.045,.074),vec3(.091,.163,.223),glow);
    bg+=vec3(.013,.024,.036)*grid(uv,1.)*(.38+.62*glow);
    vec2 micro=abs(fract(uv+.5)-.5)*p.scale;
    bg+=vec3(.07,.102,.125)*(1.-smoothstep(.4,1.6,length(micro)));
    int n=int(p.yaw);
    vec3 pigment=vec3(0.),N=vec3(0.,0.,1.);
    int hit=-1;
    float z=-1e5,edge=0.,ring=1e5,ringZ=0.;
    for(int i=0;i<n;i++){
        vec4 b=atoms[i].pos;
        vec2 d=uv-b.xy;
        float h=b.w*b.w-dot(d,d);
        if(i==p.selected){
            ring=(length(d)-b.w)*p.scale;
            ringZ=b.z;
        }
        if(h<=0.)continue;
        float front=b.z+sqrt(h);
        if(front>z){
            hit=i;
            z=front;
            N=vec3(d,sqrt(h))/b.w;
            pigment=atoms[i].col.rgb;
            edge=h/(2.*b.w);
        }
    }
    for(int k=n;k<p.count;k++){
        vec4 pair=atoms[k].pos;
        int i=int(pair.x),j=int(pair.y);
        vec3 a=atoms[i].pos.xyz;
        vec3 axis=atoms[j].pos.xyz-a;
        float l=length(axis.xy);
        if(l<1e-5)continue;
        vec2 u=axis.xy/l,v=vec2(-u.y,u.x);
        float side=dot(uv-a.xy,v)-pair.z;
        float h=pair.w*pair.w-side*side;
        if(h<=0.)continue;
        float t=dot(uv-a.xy,u)/l;
        float front=a.z+axis.z*t+sqrt(h)*length(axis)/l;
        float b=dot(vec3(uv,front)-a,axis)/dot(axis,axis);
        if(front>z && b>0. && b<1.){
            z=front;
            N=normalize(vec3(uv,z)-a-axis*b-vec3(v*pair.z,0.));
            pigment=mix(atoms[i].col.rgb,atoms[j].col.rgb,smoothstep(.46,.54,b))*.73+.09;
            hit=k;
            edge=pair.w-abs(side);
        }
    }
    vec3 c=bg;
    if(hit>=0){
        vec3 pt=vec3(uv,z);
        vec3 key=normalize(vec3(-.54,.84,.83));
        vec3 eye=vec3(0.,0.,1.);
        float shadow=1.,ao=0.;
        for(int i=0;i<n;i++){
            if(i==hit)continue;
            vec4 b=atoms[i].pos;
            vec3 d=b.xyz-pt;
            float l=max(.0001,length(d));
            d/=l;
            float s=b.w/l;
            ao+=s*s*(.27+.91*max(0.,dot(d,N)));
            if(dot(d,key)>0.)shadow=min(shadow,smoothstep(s-.27,s+.27,length(cross(key,d))));
        }
        float rim=pow(max(0.,1.-N.z),2.5);
        float keyValue=max(0.,dot(N,key));
        float spec=max(0.,dot(N,normalize(key+eye)));
        float sky=max(0.,dot(N,normalize(vec3(.87,.24,-.39))));
        float fill=max(0.,dot(N,normalize(vec3(.14,-.83,.21))));
        vec3 reflection=reflect(-eye,N);
        float band=smoothstep(.74,.81,reflection.y)*(1.-smoothstep(.91,.98,reflection.y));
        c=pigment*(.24+.17*N.y+(.26+.59*shadow)*keyValue);
        c+=vec3(.103,.176,.245)*fill+vec3(.31,.47,.59)*pow(sky,3.);
        c+=shadow*(.21*pow(spec,14.)+.43*pow(spec,95.)+.14*band);
        c+=vec3(.24,.34,.43)*rim;
        c*=exp(-.74*ao);
        c=mix(c,bg,clamp(-.061*z,0.,.38));
        c=mix(bg,c,smoothstep(0.,1.25,p.scale*edge));
    }
    if(p.mode<=-2.)c=showField(c,uv,z);
    if(ring>-.15 && ring<28. && (hit<0 || z<=ringZ+.09 || hit>=n)){
        c+=vec3(.21,.96,.82)*(.29*exp(-.16*ring)+.83*(1.-smoothstep(.55,1.6,abs(ring-5.))));
    }
    return c;
}
