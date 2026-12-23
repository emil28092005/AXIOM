shader_type spatial;
render_mode unshaded, cull_back;
varying float depth;
void vertex(){
    depth = clamp(.57 + (MODEL_MATRIX * vec4(VERTEX,1.)).z * .042, .22, 1.);
}
void fragment(){
    vec3 n = normalize(NORMAL);
    vec3 key = normalize(vec3(-.57,.79,.64));
    vec3 eye = vec3(0.,0.,1.);
    vec3 r = reflect(-eye,n);
    float diffuse = max(0.,dot(n,key));
    float spec = pow(max(0.,dot(n,normalize(key+eye))),60.);
    float edge = pow(1.-clamp(n.z,0.,1.),2.);
    float strip = pow(max(0.,dot(r,normalize(vec3(.82,.43,-.23)))),14.);
    vec3 tint = COLOR.rgb;
    vec3 color = tint*(.24+.85*diffuse+.12*n.y);
    color += mix(tint,vec3(1.),.72)*(.65*spec+.27*strip+.34*edge);
    color += vec3(.24,.28,.3)*pow(max(0.,dot(r,normalize(vec3(-.1,-.75,-.53)))),12.);
    ALBEDO = color * (.46 + .54*depth);
}
