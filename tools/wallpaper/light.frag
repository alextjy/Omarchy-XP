layout(location = 0) in vec2 uv;
layout(location = 1) in vec2 world;
layout(location = 2) in vec4 climate;
#ifdef OCEAN
layout(location = 3) in vec2 slope;
layout(location = 4) in vec3 hull;
#endif
#if defined(OCEAN) || defined(SKY)
layout(binding = 4) uniform sampler2D guide;
#endif
layout(location = 0) out vec4 colour;
layout(binding = 1) uniform sampler2D plate;
layout(binding = 2) uniform sampler2D weather;
layout(binding = 3) uniform sampler2D atlas;

float turbulence(vec2 p) {
    return texture(weather, periodicUV(p)).r - .5;
}

#ifdef SKY
vec3 atmosphere(vec3 clear) {
    vec2 direction = vec2(uv.x*8./9.,uv.y);
    float visible = 1.;
    if (params.w < 0.) {
        visible = 1.-smoothstep(.86,1.,uv.y);
    } else if (params.w == 0. && world.y > 1150.) {
        vec2 code = texture(guide,vec2(uv.x,.5)).rg;
        float ridge = dot(code,vec2(16320.,63.75));
        visible = smoothstep(0.,3.,ridge-world.y)*(1.-smoothstep(.975,1.,uv.y));
    }
    if (visible <= 0.) return clear;
    vec2 volume = direction - vec2(climate.x,0.);
    float haze = texture(atlas,cloudUV(direction-vec2(climate.y,0.))).g;
    vec3 airlight = mix(clear,params.rgb,haze * visible);
    vec2 cloud = texture(atlas,cloudUV(volume)).rb;
    float column = cloud.x;
    if (column == 0.) return airlight;

    // Condensation takes place at optically thin edges. Eddies are carried
    // along by the cloud, with a slower secondary flow through its body.
    vec2 air = volume*vec2(3.,1.6) - travel(vec2(.008,.003));
    float billow = turbulence(air);
    float wisp = turbulence(volume*vec2(17.,7.) + travel(vec2(.012,-.017)));
    float vapour = climate.z*.24 + billow*.64 + wisp*.18;
    float density = column + column*(1.-column)*strength*vapour;

    // Estimate optical depth along the incident and outgoing rays. The
    // bright, thin rim faces the sun and the underside absorbs warm light.
    float shadow = max(0.,cloud.y-.81*density);
    float rim = max(0.,density-cloud.y)*(1.-density);
    vec3 sun = params.rgb * (1. + .023*billow + .011*wisp + .17*rim + climate.w);
    sun -= vec3(.225,.184,.131)*shadow;
    return mix(airlight,sun,clamp(density,0.,1.)*visible);
}
#endif

#ifdef SPINDRIFT
vec3 driftingSand(vec3 ground) {
    vec2 height = texture(atlas,vec2(uv.x,.4)).rg;
    float crest = 440. + dot(height,vec2(16320.,63.75));
    float altitude = crest-world.y;
    float gust = climate.x;
    float lift = 14. + 98.*gust*gust;
    if (altitude < -209. || altitude > lift*1.45) return ground;

    // Wind strips a thin layer off the crest. Suspended fines rise above
    // the faster, heavier grains and fall out of the air exponentially.
    float h = altitude + 7.*climate.y*gust;
    vec2 p = vec2(world.x + .7*h,h);
    float downwind = turbulence(p/vec2(1035.,104.) - travel(vec2(.21,.091)));
    float eddy = turbulence(p/vec2(485.,67.) - travel(vec2(.48,.107)));
    float sheets = max(0., .29+1.14*downwind+.88*eddy);
    float cloud = sheets * smoothstep(-32.,-3.,h) * (1.-smoothstep(.0,lift,h));
    float grains = texture(atlas,world/camera).b;
    float trail = .15*grains*max(0.,.27+eddy)*smoothstep(-209.,-40.,altitude);
    float opticalDepth = gust * (.48*cloud + trail);
    vec3 sand = mix(vec3(.65,.24,.1),vec3(1.,.69,.44), smoothstep(790.,3050.,world.x));
    return mix(ground,sand,(1.-exp(-opticalDepth))*strength);
}
#endif

#ifdef OCEAN
vec3 lagoon(vec3 bottom) {
    float wet = texture(atlas,uv).r;
    if (wet < .001) return bottom;
    // The three travelling wave trains carry a short capillary spectrum.
    // Perspective and normal variance broaden highlights in the distance.
    vec2 p = climate.xy;
    vec2 chop = texture(weather,periodicUV(p-travel(vec2(.023,.036)))).gb-.5;
    vec2 crossSea = texture(weather,periodicUV(p*1.86+travel(vec2(.027,-.056)))).gb-.5;
    vec2 capillary = texture(weather,periodicUV(p*3.4-travel(vec2(.05,.078)))).gb-.5;
    float near = climate.z;
    vec2 gradient = .83*chop + .51*crossSea.yx + .21*capillary*near + 1.85*slope;
    vec3 normal = normalize(vec3(-gradient,1.));
    vec3 eye = normalize(vec3((1920.-world.x)*.00013,1.,.22+.41*near));
    float incidence = 1.-clamp(dot(normal,eye),.0,1.);
    float fresnel = .02 + .98*incidence*incidence*incidence*incidence*incidence;
    // A long glancing reflection narrows to a hairline near the camera.
    vec2 halfSlope = (gradient-vec2(.08,.31))*vec2(2.25,4.6+3.6*near);
    float focus = max(0.,1.-dot(halfSlope,halfSlope));
    float glitter = focus*focus*focus*focus;
    float shallows = smoothstep(1618.,1740.,world.y);
    vec3 transmitted = bottom * (1. + .22*gradient.y-.08*gradient.x);
    float caustic = max(0.,1. - abs(4.4*chop.x - 5.8*crossSea.y + .93*capillary.x));
    transmitted += vec3(.32,.78,.86) * (.17*gradient.y+.096*caustic*caustic) * shallows;
    vec3 reflected = vec3(.17,.51,.69) + .18*gradient.y;
    vec3 sea = mix(transmitted,reflected, .36*fresnel*shallows);
    sea += vec3(.82,.92,1.) * glitter * (.034+.93*near);

    // Short breakers slide onto the sand shelf. The island and palm bases
    // are protected by a shoreline matte independent of the moving mesh.
    float radius = world.x-2680.;
    float beach = world.y-1684.+.00007*radius*radius;
    float surge = 3.1*sin(phase(2.15)+radius*.016)+gradient.x*8.;
    float lace = max(0.,1.-abs(beach-surge)*.18);
    sea += vec3(.3,.29,.24)*lace*(1.-smoothstep(367.,619.,abs(radius)));

    if (abs(world.x-642.) < 278. && world.y < 1748.) {
        float x = world.x-642.-2.8*sin(phase(.73));
        float waterline = world.y-1620.-climate.w;
        float wake = 1.-smoothstep(0.,8.,abs(waterline-7.*gradient.y+.048*min(0.,x+78.)));
        float under = 1.-smoothstep(87.,135.,abs(x+14.*gradient.x));
        sea *= 1.-.37*under*smoothstep(-3.,3.,waterline)*(1.-smoothstep(3.,20.,waterline));
        sea += vec3(.74,.89,.93)*wake*max(0.,.44+gradient.x)*(1.-smoothstep(90.,220.,abs(x+48.)));

        // Mirror rays on the moving water intersect the pitching rig.
        float y = world.y - 1620. - hull.x;
        vec2 ray = rotate(-.75*hull.y)*vec2(x+gradient.x*(32.+y), -3.65*y+gradient.y*53.);
        vec2 sail = (vec2(152.,360.) + ray) / vec2(350.,400.);
        vec4 reflection = texture(guide,clamp(sail,0.,1.));
        float broken = smoothstep(-1.,6.,y)*(1.-smoothstep(15.,112.,y));
        sea = mix(sea,reflection.rgb,.19*reflection.a*broken);
    }
    return mix(bottom,sea,wet);
}
#endif

void main() {
    vec3 light = texture(plate,world/camera).rgb;
#ifdef SKY
    light = atmosphere(light);
#elif defined(PASTURE)
    float gain = params.x*climate.y + params.y*climate.x;
    light *= 1. + strength*smoothstep(0.,.15,uv.y)*gain;
#elif defined(CANOPY)
    float leaves = smoothstep(.19,.47,light.r-light.b);
    float shadow = climate.x-.041 + leaves*climate.y;
    light *= 1. + strength*shadow*vec3(1.,.92,.72);
#elif defined(SPINDRIFT)
    light = driftingSand(light);
#elif defined(SEABED)
    // Project the same refracted rays onto open water and every fish.
    float sun = texture(atlas,periodicUV(climate.xy)).r;
    float flux = .078*(sun-.28)*climate.z + .037*climate.w;
    light += vec3(.28,.84,1.)*flux*strength;
#elif defined(OCEAN)
    light = lagoon(light);
#elif defined(GLASS)
    float glass = smoothstep(.0,.078,min(uv.y,1.-uv.y));
    glass *= smoothstep(.0,.09,min(uv.x,1.-uv.x)) * smoothstep(.12,.37,light.b-light.r);
    float leaf = turbulence(world/238.-travel(vec2(.019,.0))+.04*climate.x);
    light += vec3(.126,.111,.083)*leaf*glass*strength;
#endif
    colour = qt_Opacity*vec4(light,1.);
}
