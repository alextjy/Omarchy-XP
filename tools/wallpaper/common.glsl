#version 440
layout(std140, binding = 0) uniform View {
    mat4 qt_Matrix;
    float qt_Opacity;
    float cycle;
    float strength;
    float period;
    vec4 params;
    vec4 bounds;
};
const vec2 camera = vec2(3840., 2160.);
const float tau = 6.2831853;

// Fit the nearest whole number of oscillations (or texture widths) into
// a lap. Keep angles small even on fast fins and the longest cloud laps.
float phase(float radiansPerSecond) {
    return tau * fract(round(radiansPerSecond * (period / tau)) * cycle);
}

vec2 travel(vec2 tilesPerSecond) {
    return fract(round(tilesPerSecond * period) * cycle);
}

// Opposite edges are duplicated in the guard texels, so linear
// filtering can cross a tile edge on a clamp-to-edge Qt image sampler.
vec2 periodicUV(vec2 p) {
    return (fract(p) * 768. + 1.) / 770.;
}

float random01(float seed) {
    vec3 v = fract(vec3(seed, seed + 31.2, seed * .67) * vec3(.1031, .1030, .0973));
    v += dot(v, v.yzx + 33.33);
    return fract((v.x + v.y) * v.z);
}

mat2 rotate(float a) {
    float c = cos(a), s = sin(a);
    return mat2(c, s, -s, c);
}

// Gust fronts travelling in the camera plane. Long exposure to the wind
// produces a steady lean. Only the more flexible extremities follow the eddies.
float breeze(vec2 p, float lag) {
    float downwind = .00165*p.x - .00085*p.y + lag;
    float envelope = .48 + .25*sin(phase(.76)-downwind*.76)
                         + .21*sin(phase(.43)-.43*downwind + .003*p.y);
    float eddy = .65*sin(p.y*.008 + phase(.51) - .51*lag);
    return envelope * (.57 + .49*sin(phase(2.34)-2.34*downwind + eddy)
                             + .21*sin(phase(3.79)-3.79*lag - .013*p.x + .016*p.y));
}

// Intersect the camera ray with the meadow. Units are camera heights.
vec2 groundPlane(vec2 p) {
    return vec2(p.x-1920., 3200.) / (p.y-1490.);
}

float fieldWind(vec2 ground) {
    // The pressure wave travels across the field with the same speed
    // in world space. Its projected speed drops off towards the stones.
    float x = ground.x, z = ground.y;
    float front = phase(2.36) - 2.19*x + .96*z + .67*sin(1.8*z+.55*x-phase(.82));
    float gust = .68 + .19*sin(phase(.77)-.94*x+.71*z) + .13*sin(phase(1.27)-1.13*x-.41*z);
    return gust * (.44 + .62*sin(front) + .31*sin(phase(3.52)-3.47*x-1.72*z)
                          + .17*sin(phase(4.69)-5.13*x+3.41*z));
}

float sandWind(vec2 p) {
    float front = sin(.0048*p.x-phase(1.3) + .42*sin(phase(.56)));
    float eddy = sin(.014*p.x-phase(3.5) + .003*p.y);
    return .18 + .82*smoothstep(-.71, .94, .74*front+.41*eddy);
}

// The two banks have distinct wind speeds. Camera rays and the projections
// of shadows on the ground use the very same displacements.
vec2 cloudTravel(float altitude) {
    float jet = sin(phase(.15)) + .64*sin(phase(.29) + .4);
    float shear = (1.-2.*altitude)*17.*sin(phase(.087));
    return vec2(2.,1.)*cycle + vec2(jet+shear, .46*jet-.3*shear)/4320.;
}

vec2 cloudUV(vec2 position) {
    // 3072 columns of sky + 384 over the horizon + 2 guard columns.
    return vec2((fract(position.x)*3456.+1.)/3458.,position.y);
}

vec2 caustic(vec2 rays, vec2 refraction) {
    return rays + .047*refraction - travel(vec2(.019,.006));
}

vec2 sunRay(vec2 p) {
    vec2 at = p / camera;
    vec2 rays = (p + .19*vec2(p.y,0.)) / vec2(2470.,1510.);
    return caustic(rays, vec2(sin(at.y*9.3+phase(.83)+at.x*4.),
                               sin(at.x*14.+phase(.64)+at.y*5.)));
}

// Three crossing wave trains. Height and both slope components are
// evaluated on the same water surface for the hull, speculars and wake.
vec3 swell(vec2 at, float lag) {
    const vec3 kx = vec3(.010,.023,.037);
    const vec3 kz = vec3(.006,-.011,.017);
    const vec3 amplitude = vec3(3.6,1.36,.72);
    vec3 angles = kx*at.x + kz*at.y + vec3(0.,1.8,.7)
                - vec3(phase(1.51),phase(2.29),phase(2.91)) + vec3(1.51,2.29,2.91)*lag;
    vec3 slopes = amplitude*cos(angles);
    return vec3(dot(amplitude,sin(angles)),dot(kx,slopes),dot(kz,slopes));
}

// Integrate the difference in buoyancy at the two ends of the waterline.
// The hull responds a little later than a free patch of water.
vec3 hullPose() {
    float stern = swell(vec2(-83.,0.),.21).x;
    float bow = swell(vec2(83.,0.),.21).x;
    return vec3(.5*(stern+bow), (bow-stern)/166., 1.12*swell(vec2(0.),.29).z);
}
