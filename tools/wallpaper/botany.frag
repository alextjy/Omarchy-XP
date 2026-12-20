layout(location = 0) in vec2 uv;
layout(location = 1) in vec3 illumination;
layout(binding = 3) uniform sampler2D atlas;
layout(location = 0) out vec4 colour;

void main() {
    vec4 lit = texture(atlas,uv);
#ifdef FLOWER
    if ((illumination.y>.001 && illumination.y<.999) || illumination.y<-.001) discard;
    if (illumination.y>.5) {
        float edge = 1.-smoothstep(.10,.49,abs(uv.x-.5));
        vec3 stem = mix(vec3(.18,.112,.095),vec3(.60,.52,.43),illumination.z);
        lit = vec4(stem*edge,edge);
    }
#elif defined(YACHT)
    lit *= 1.-smoothstep(-2.,2.,illumination.z);
#endif
    colour = vec4(lit.rgb*illumination.x,lit.a)*qt_Opacity;
}
