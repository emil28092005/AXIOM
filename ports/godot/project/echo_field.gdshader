shader_type canvas_item;
render_mode unshaded;

uniform vec3 range_a = vec3(-1.0);
uniform vec3 range_b = vec3(-1.0);
uniform vec3 range_c = vec3(-1.0);
uniform float gain = 1.0;

// The grid stores Pa and a rigid-cell mask. The 16-cell outer absorber
// is outside the visible aperture. A circle is range from the trace.
vec3 mark(vec3 base, vec2 cell, vec3 locus, vec3 ink) {
    if (locus.z < 0.0) return base;
    float d = abs(length(cell-locus.xy) - locus.z);
    float broad = (1.0-smoothstep(0.0,2.1,d)) * .16;
    float edge = 1.0-smoothstep(.055,.36,d);
    return mix(base,ink,max(broad,.88*edge));
}

void fragment() {
    vec2 pos = UV * vec2(192.,128.) + 16.;
    vec2 field = texture(TEXTURE,pos/vec2(224.,160.)).rg;
    vec2 fine = abs(fract((pos-16.)*.1+.5)-.5);
    float hair = 1.0-smoothstep(.001,.024,min(fine.x,fine.y));
    float dot = 1.0-smoothstep(.01,.048,length(fine));
    vec3 base = vec3(.034,.091,.145) + hair*vec3(.017,.041,.045) + dot*vec3(.08,.14,.16);
    float p = field.x * gain;
    float f = 1.-exp(-abs(p)*.00385);
    vec3 color = p>0.0 ? vec3(.123,.895,.799) : vec3(.98,.47,.133);
    base = mix(base,color,sqrt(f)*.96);
    base = mix(base,vec3(.965,.997,.976),smoothstep(.72,1.0,f)*.92);
    base = mix(base,vec3(.245,.32,.467),smoothstep(.06,.97,field.g));
    base = mix(base,vec3(.74,.831,.96),1.0-smoothstep(.0,.32,abs(field.g-.5)));
    vec2 cell = pos-.5;
    base=mark(base,cell,range_a,vec3(.318,.902,.81));
    base=mark(base,cell,range_b,vec3(.996,.718,.337));
    base=mark(base,cell,range_c,vec3(.545,.672,1.0));
    COLOR = vec4(base,1.0);
}
