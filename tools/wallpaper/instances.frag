layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 pigment;
layout(location = 2) in float tile;
layout(location = 0) out vec4 colour;
layout(binding = 4) uniform sampler2D guide;

void main() {
    vec2 p = uv*2.-1.;
    vec3 lit = pigment.rgb;
    float alpha = pigment.a*strength*qt_Opacity;
#if defined(TWIG) || defined(DRIFT)
    if (tile > -.5) {
        float leaf = texture(guide,vec2((tile+uv.x)*.25,1.-uv.y)).r;
        alpha *= smoothstep(.0,.72,leaf);
        lit *= .54+.58*leaf;
    } else {
        alpha *= max(0.,1.-dot(p,p));
    }
#elif defined(GRASS)
    float coverage = 1.-p.x*p.x;
    alpha *= coverage * (1.-.52*p.x*p.x) * smoothstep(0.,.17,uv.y);
    lit *= 1.-.11*p.x;
#elif defined(BLADE) || defined(SPRIG)
    alpha *= max(0.,1.-p.x*p.x) * min(1.,5.*(1.-abs(p.y)));
#else
    alpha *= max(0.,1.-dot(p,p));
#endif
    colour = vec4(lit*alpha,alpha);
}
