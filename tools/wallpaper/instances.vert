layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 pigment;
layout(location = 2) out float tile;
layout(binding = 1) uniform sampler2D plate;
layout(binding = 3) uniform sampler2D atlas;

vec2 anchor(vec3 code) {
    vec3 bytes = floor(code*255. + .5);
    return bytes.xy + 256.*vec2(mod(bytes.z,16.),floor(bytes.z/16.));
}

void main() {
    // The two end rows collapse to points, disconnecting successive strips.
#ifdef GRASS
    float row = floor(qt_MultiTexCoord0.y*(6.*params.x-1.) + .5);
    float id = floor(row/6.);
    float corner = mod(row,6.);
    float side = (corner==0. || corner==5.) ? .5 : qt_MultiTexCoord0.x;
    float along = clamp((corner-1.)/3.,0.,1.);
    uv = vec2(side,along);
    float column = (id+.5)/params.x;
    float first = 3.*params.y+.5;
    vec2 root = anchor(textureLod(atlas,vec2(column,first/params.z),0.).rgb);
    vec3 albedo = textureLod(atlas,vec2(column,(first+1.)/params.z),0.).rgb;
    vec3 traits = textureLod(atlas,vec2(column,(first+2.)/params.z),0.).rgb;

    vec2 ground = groundPlane(root);
    float wind = fieldWind(ground);
    float vibration = sin(phase(6.8-3.2*traits.x) + traits.z*tau + 1.7*wind);
    float force = strength * (wind*(.76+.58*traits.x) + (.043+.07*abs(wind))*vibration);
    float lean = (traits.y-.51)*1.09;
    float bend = clamp(1.32*force + .81*lean, -1.5, 1.9);

    // A constant-curvature blade of fixed arc length. The wind bends the
    // midrib, keeping both position and tangent fixed at the root.
    float halfAngle = .5*bend*along;
    float chord = traits.x*.17*along*(1.-halfAngle*halfAngle/6.);
    float azimuth = (traits.z-.5)*1.4 + .18*force;
    vec2 radial = vec2(cos(azimuth),sin(azimuth));
    vec3 stalk = vec3(ground.x,1.,ground.y);
    stalk.xz += radial * (chord*sin(lean+halfAngle));
    stalk.y -= chord*cos(lean+halfAngle);
    float edge = lean+2.*halfAngle;
    float spread = (.0047+.0032*traits.y)*(1.-.95*along*along);
    // Spread a subpixel tip over the sensor footprint and conserve its
    // projected opacity. Thin blades then survive subpixel motion.
    float footprint = .00047*stalk.z;
    float width = sqrt(spread*spread + footprint*footprint);
    stalk.xy += vec2(cos(edge),sin(edge))*width*(side-.5);
    vec2 p = vec2(1920.,1490.) + 3200.*stalk.xy/stalk.z;

    // Light passes through younger tips. Twisting the blade changes both
    // its foreshortening and exposure as the gust passes.
    float facing = sin(edge+.42*azimuth);
    float shade = .56+.38*traits.z+.41*along + .21*facing - .04*force;
    pigment.rgb = albedo*shade + vec3(.037,.035,.016)*along*traits.x;
    pigment.a = (.48+.46*smoothstep(1700.,1920.,root.y))*spread/width;
    tile = -1.;
#else
#ifdef DRIFT
    // A folded lamina with separate midrib, shoulders and tips.
    float row = floor(qt_MultiTexCoord0.y*(10.*params.x-1.) + .5);
    float id = floor(row/10.);
    float corner = mod(row,10.);
    float side = (corner==0. || corner==9.) ? .5 : qt_MultiTexCoord0.x;
    float along = clamp((corner-1.)/7.,0.,1.);
#else
    float row = floor(qt_MultiTexCoord0.y*(4.*params.x-1.) + .5);
    float id = floor(.25*row);
    float corner = mod(row,4.);
    float side = (corner==0. || corner==3.) ? .5 : qt_MultiTexCoord0.x;
    float along = step(1.5,corner);
#endif
    uv = vec2(side,along);
    vec2 q = uv-.5;
    float seed = id + params.y;
    float a = random01(seed+.17), b = random01(seed+53.74), c = random01(seed+145.6);
    vec2 p = vec2(0.);
    pigment = vec4(1.);
    tile = -1.;
#ifdef BLADE
    float depth = sqrt(b);
    vec2 root = vec2(a*3840., bounds.y + depth*bounds.w);
    float h = (4.+27.*c) * (.13+.87*depth) * params.z;
    float bend = breeze(root, 0.);
    float gust = .24*sin(phase(4.3+3.*c) + a*tau) * (.3+abs(bend));
    float lean = (random01(seed+22.5)-.47)*1.22 + strength*(.54*bend+gust);
    vec2 axis = normalize(vec2(lean,-1.));
    float width = (1.8+3.2*depth)*params.z;
    p = root + axis*h*along + vec2(-axis.y,axis.x)*width*q.x*(1.-.89*along);
    vec3 tint = textureLod(plate,root/camera,0.).rgb;
    pigment.rgb = tint*(.68+.66*random01(seed+34.8)+.21*along + bend*.084);
    pigment.rgb += vec3(.035,.053,.006)*along;
    pigment.a = .84 * depth;
#elif defined(SAND)
    // Flight time and height are coupled by gravity. A second population
    // travels in shorter hops on the sunlit ripples below the skyline.
    float hops = round(period / (.26 + .59*b*b));
    float duration = period / hops;
    float flight = cycle*hops+c;
    float age = fract(flight);
    float hop = mod(floor(flight), hops);
    float x = 3400.*fract(a+hop*.1349) + 464.;
    const vec2 unpackHeight = vec2(16320.,63.75);
    float crest = 440. + dot(textureLod(atlas,vec2(x/3840.,.4),0.).rg,unpackHeight);
    bool close = c>.42;
    float downSlope = close ? 32. + random01(seed+17.9)*(2110.-crest) : 0.;
    float y = crest+downSlope;
    float light = textureLod(atlas,vec2(x,y)/camera,0.).b;
    float gust = sandWind(vec2(x,y));
    float dt = age*duration;
    // Lift and accelerate downwind, landing at the height of the new
    // position on the ridge. Hide the grain when the foreground lip
    // rises above the ballistic arc. Extend it along the shutter path.
    float span = (136.+146.*c)*duration*(.66+.47*gust);
    float end = 440. + dot(textureLod(atlas,vec2((x+span)/3840.,.4),0.).rg,unpackHeight);
    float gravity = (close ? 172. : 482.)*(.35+.65*gust);
    float height = dt*(duration-dt)*gravity;
    p = vec2(x+span*age*(.79+.21*age),y+age*(end-crest)-height);
    float ground = 440. + dot(textureLod(atlas,vec2(p.x/3840.,.4),0.).rg,unpackHeight);
    float visibility = smoothstep(0.,4.,ground+downSlope-p.y);
    vec2 path = vec2(span*(.79+.42*age), end-crest+(2.*dt-duration)*duration*gravity);
    p += vec2(q.x*(close ? 2.3 : 1.6), q.y*2.) + q.x*path/(duration*95.);
    pigment.rgb = vec3(1.,.66+.16*a,.32);
    pigment.a = .56*visibility*gust*(.5-.5*cos(age*tau))*(close ? light : .85)*smoothstep(680.,1370.,x);
#elif defined(PLANKTON)
    float depth = .3+.7*b;
    // Recycle outside the camera, including each particle's eddy radius.
    p = (camera+48.)*fract(vec2(a,c) + travel(vec2(.0076,-.0083)*depth)) - 24.;
    p += vec2(17.*sin(phase(.7)+13.*c),12.*cos(phase(.86)+8.*a)) + q*(2.+6.*b*b);
    pigment = vec4(.56,.92,1.,.063+.12*random01(seed+113.));
#else
#ifdef TWIG
    float index = floor(id/3.);
    float count = params.x/3.;
#elif defined(SPRIG)
    float index = floor(id/2.);
    float count = params.x/2.;
#else
    float index = id;
    float count = params.x;
#endif
    float u = (index+.5)/count;
    vec2 root = anchor(textureLod(atlas,vec2(u,1./6.),0.).rgb);
    vec3 albedo = textureLod(atlas,vec2(u,.5),0.).rgb;
    vec3 dna = textureLod(atlas,vec2(u,5./6.),0.).rgb;
    float gust = breeze(root, dna.z*.28);
    float flick = sin(phase(4.4+dna.z*3.2) + dna.x*41. + gust);
    vec2 wind = vec2(gust, .23*gust + .15*flick);
#ifdef SPRIG
    float height = 12. + 57.*dna.z;
    float phi = (dna.x-.43)*1.14;
    vec2 stem = rotate(phi)*vec2(0.,-height);
    vec2 tip = root + strength*(13.*wind + vec2(1.6*flick,0.));
    vec2 foot = root-stem;
    if (mod(id,2.)==0.) {
        p = mix(foot,tip,along) + vec2(q.x*1.85,0.);
        pigment = vec4(albedo*.93,.51);
    } else {
        vec2 leaf = vec2(q.x*(2.+4.6*dna.y),-along*(7.+15.*dna.y));
        p = tip + rotate(phi + .5*flick + .24*gust)*leaf;
        pigment = vec4(albedo*(1.+.18*flick),.72);
    }
#elif defined(TWIG)
    float branch = mod(id,3.);
    float distance = .54+.65*abs(root.x-1860.)/1880.+.49*dna.z;
    float length = distance*(12. + 30.*dna.x);
    float angle = (dna.y-.50)*2.53;
    vec2 arm = rotate(angle)*vec2(0.,length);
    vec2 end = root + strength*distance*(wind*15. + vec2(flick*1.3,0.));
    if (branch==0.) {
        p = mix(root-arm,end,along) + vec2(1.9*q.x,0.);
        pigment = vec4(albedo*.42,.61);
    } else {
        tile = floor(3.999*a);
        float size = distance*(12.+19.*c);
        float roll = .47*sin(phase(3.2+b) + a*45.) + 1.05*gust;
        vec2 blade = vec2(q.x*cos(roll+b),along-.015);
        p = end + rotate(angle+(branch-1.5)*1.47+.19*flick)*blade*size;
        pigment = vec4(albedo*(.89+.19*cos(roll)) + vec3(.026,.012,0.),.82);
    }
#elif defined(DRIFT)
    // A free leaf accelerates towards terminal speed. The same leaf settles
    // at its projected ground contact after a small, damped bounce.
    float drops = round(period / (18.+16.*dna.y));
    float interval = period/drops;
    // During startup only, wait for each first release at its branch.
    float life = params.w < interval*b ? 0. : fract(cycle*drops-b)*interval;
    float fall = 4.9 + 4.6*dna.x;
    float age = min(life,fall);
    float f = (age - .33*(1.-exp(-age/.33)))/(fall-.33);
    float ground = 1460.+650.*dna.z;
    float size = 19.+46.*dna.z;
    float release = smoothstep(0.,.68,age);
    float swing = age*(2.1+1.8*dna.x)+dna.z*7.;
    float floatTime = max(0.,life-fall);
    float distance = .54+.65*abs(root.x-1860.)/1880.+.49*dna.z;
    vec2 branch = root + distance*(wind*15. + vec2(flick*1.3,0.));
    vec2 centre = mix(branch,root,release);
    centre.x += release*(age*(23.+27.*dna.y) + 33.*sin(swing) + 39.*sin(.97*age+seed));
    centre.y = mix(centre.y,ground,f) + 9.*sin(swing*2.)*sin(f*3.14159);
    centre.y -= 11.*abs(sin(8.*floatTime))*exp(-floatTime*3.6);
    float rest = smoothstep(fall-.16,fall+.48,life);
    float twist = 1.46*sin(swing*.73) + .34*sin(swing*1.46);
    float curl = (.36+.19*dna.x)*abs(q.x) + .38*q.y*q.y;
    vec3 leaf = vec3(q, curl*(1.-.82*rest));
    vec3 normal = normalize(vec3(-(.36+.19*dna.x)*sign(q.x),-.76*q.y,1.));
    mat2 bank = rotate((1.-rest)*twist);
    mat2 yaw = rotate(.86*sin(swing)+seed);
    mat2 settle = rotate(mix(.56*sin(swing*1.18),1.32,rest));
    leaf.xz = bank*leaf.xz;
    normal.xz = bank*normal.xz;
    leaf.xy = yaw*leaf.xy;
    normal.xy = yaw*normal.xy;
    leaf.yz = settle*leaf.yz;
    normal.yz = settle*normal.yz;
    float depth = 1.+.09*release*sin(swing*.76);
    p = centre + size*depth*leaf.xy;
    tile = floor(3.999*a);
    float diffuse = .69+.43*abs(dot(normal,vec3(-.37,-.82,.44)));
    pigment = vec4(mix(albedo,vec3(.95,.46,.075),.35)*diffuse,1.);
    pigment.a *= smoothstep(0.,.12,life)*(1.-smoothstep(interval-5.,interval,life));
    if (params.z>0.) {
        p = vec2(centre.x+6.,ground+4.) + size*vec2(1.18*q.x,.38*q.y);
        tile = -1.;
        pigment = vec4(.19,.061,.0,pigment.a*.48*smoothstep(ground-145.,ground,centre.y));
    }
#endif
#endif
#endif
    gl_Position = qt_Matrix * vec4(p-bounds.xy,0.,1.);
}
