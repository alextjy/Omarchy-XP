layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec2 world;
layout(location = 2) out vec4 climate;
#if defined(PASTURE)
layout(binding = 3) uniform sampler2D atlas;
#elif defined(CANOPY) || defined(SEABED)
layout(binding = 2) uniform sampler2D weather;
#elif defined(OCEAN)
layout(location = 3) out vec2 slope;
layout(location = 4) out vec3 hull;
#endif

void main() {
    gl_Position = qt_Matrix * qt_Vertex;
    uv = qt_MultiTexCoord0;
    world = bounds.xy + bounds.zw * uv;
    climate = vec4(0.);
#ifdef SKY
    climate.xy = cloudTravel(uv.y);
    // Independent updraughts affect the condensation at the cloud boundary.
    float up = .005*world.x - phase(.18) + .67*sin(.008*world.y + phase(.11));
    climate.z = .63*sin(up) + .37*cos(.007*world.y - phase(.23) + .51*sin(up));
    climate.w = .022*sin(phase(.085) + .003*world.x);
#elif defined(PASTURE)
    bool stones = params.z > 0.;
    uv.y = max(0., (world.y-params.w)/(camera.y-params.w));
    if (uv.y == 0.) return;
    float distance = 1./(.55 + uv.y);
    vec2 sky = vec2(.51 + .82*(uv.x-.5)*distance, .71-.26*uv.y);
    sky.x -= cloudTravel(sky.y).x;
    // A finite sun disc softens each moving penumbra.
    float shade = textureLod(atlas,cloudUV(sky),0.).r * .4;
    shade += .2*textureLod(atlas,cloudUV(sky+vec2(.016,.028)),0.).r;
    shade += .2*textureLod(atlas,cloudUV(sky+vec2(-.016,.028)),0.).r;
    shade += .2*textureLod(atlas,cloudUV(sky-vec2(0.,.035)),0.).r;
    float bend = stones ? fieldWind(groundPlane(world)) : breeze(world,0.);
    climate.x = (bend-.29) * (.37 + .63*uv.y);
    climate.y = .28 - shade;
#elif defined(CANOPY)
    // Project light through gaps between two tiers of swaying branches.
    float height = smoothstep(.52,.92,uv.y);
    float wind = breeze(world,.23);
    vec2 canopy = (world + vec2(85.,37.)*wind) / vec2(887.,590.);
    canopy.y += height*.45;
    float gaps = textureLod(weather,periodicUV(canopy),0.).r;
    float near = textureLod(weather,periodicUV(.53*canopy.yx+wind*.026),0.).r;
    climate.x = (.12*height+.075)*smoothstep(.44,.82,gaps+.22*(near-.5));
    climate.y = .056*wind*(1.-height);
#elif defined(SPINDRIFT)
    climate.x = sandWind(world);
    climate.y = sin(.019*world.x-phase(4.7)) + .43*sin(.034*world.x-phase(7.4));
#elif defined(SEABED)
    climate.xy = sunRay(world);
    // Integrate low-frequency sun shafts here instead of ray marching per pixel.
    float depth = 1.-uv.y*.84;
    float direction = uv.x + .178*uv.y + .011*sin(phase(.34)+uv.x*5.);
    vec2 surface = vec2(direction*1.72,.23) - travel(vec2(.009,.004));
    float shaft = textureLod(weather,periodicUV(surface),0.).r;
    float veil = textureLod(weather,periodicUV(surface+vec2(.009,.003)),0.).r;
    climate.z = depth * depth;
    climate.w = (shaft+veil-.56)*depth;
#elif defined(OCEAN)
    // Intersect each camera ray with the sea. A common origin under the
    // keel makes the incident swell agree with the boat's displacement.
    float d = max(0.,world.y-1601.);
    float distance = 1./(1.+.0031*(d-19.));
    vec2 at = vec2((world.x-1920.)*distance+1278., 2400.*(1.-distance));
    vec3 wave = swell(at,0.);
    float shore = smoothstep(310.,785.,abs(world.x-2680.)) + smoothstep(94.,193.,d);
    float weight = min(1.,shore)*smoothstep(0.,25.,d)*(1.-smoothstep(530.,559.,d));
    float height = wave.x*weight*strength;
    slope = wave.yz*weight;
    climate.xy = at/vec2(1640.,1150.);
    climate.z = smoothstep(0.,210.,d);
    climate.w = swell(vec2(world.x-642.,0.),0.).x;
    hull = hullPose();
    gl_Position = qt_Matrix * (qt_Vertex + vec4(0.,height,0.,0.));
    world.y += height;
    uv.y += height/bounds.w;
#elif defined(GLASS)
    climate.x = breeze(world, .1);
#endif
}
