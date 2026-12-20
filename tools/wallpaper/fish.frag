layout(location = 0) in vec2 skin;
layout(location = 1) in vec2 ray;
layout(location = 2) in vec3 lighting;
layout(location = 3) in vec3 fin;
layout(binding = 2) uniform sampler2D weather;
layout(binding = 3) uniform sampler2D atlas;
layout(location = 0) out vec4 colour;

void main() {
    if (fin.z < -.001) discard;
    float flux = texture(weather,periodicUV(ray)).r;
    vec4 pigment = texture(atlas,skin);
    if (fin.z>.5) {
        float rib = .5+.5*cos(fin.x*49.);
        float alpha = smoothstep(.0,.26,fin.y)*(1.-smoothstep(.82,1.,fin.y))
                    * (1.-smoothstep(.51,.76,abs(fin.x))) * (.14+.17*rib);
        pigment = vec4(vec3(.99,.74,.39)*alpha,alpha)*strength;
    }
    vec3 light = pigment.rgb*lighting.x;
    // Refracted highlights are attenuated over the path through the water.
    light += (flux-.28)*vec3(.88,.95,1.)*lighting.y*.38*pigment.a*strength;
    light = mix(light,vec3(.012,.395,.67)*pigment.a,clamp(lighting.z,0.,.12));
    colour = vec4(light,pigment.a)*qt_Opacity;
}
