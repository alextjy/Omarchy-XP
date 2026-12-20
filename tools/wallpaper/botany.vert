layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec3 illumination;
#ifdef YACHT
layout(binding = 4) uniform sampler2D guide;
#endif

void main() {
    uv = qt_MultiTexCoord0;
    vec2 p = qt_Vertex.xy;
    vec2 world = bounds.xy+p;
    illumination = vec3(1.,0.,0.);
#ifdef FLOWER
    vec2 root = params.xy;
    vec2 joint = params.zw;
    vec2 arm = joint-root;
    float offset = root.x*.027;
    float row = floor(uv.y*40.+.5);
    // Flexural cantilever driven by a travelling gust plus the damped
    // response at the natural frequency of each differently sized stem.
    float height = length(arm);
    float gust = breeze(root,.0017*height);
    float sway = sin(phase(3.8-height*.005)+offset)*(.26+abs(gust));
    float angle = strength*(.106*gust+.017*sway);
    float arc = 1.-angle*angle/6.;
    vec2 head = root + rotate(angle)*arm*arc;
    if (row<=16.) {
        float s = row/16.;
        bool stalk = root.x < 1020. || abs(root.x-1200.)<4.;
        float width = mix(6.1,4.4,s)*(stalk ? 1.73 : 1.);
        vec2 axis = rotate(angle*s)*arm;
        // Bury the cut end inside the calyx even at maximum forward nod.
        p = root + (s*axis)*(1.-angle*angle*s*s/6.) + normalize(axis)*s*(stalk ? 3. : 10.);
        p += normalize(vec2(-axis.y,axis.x)) * width*(uv.x-.5);
        p.x += 4.6*sin(offset)*sin(s*3.14159);
        illumination.z = stalk ? .86 : .19;
        illumination.y = 1.;
        // A cylindrical stem turns into the light and passes into the
        // shadow of the flower head at the calyx.
        float rim = uv.x*2.-1.;
        vec2 normal = vec2(rim,sqrt(max(0.,1.-rim*rim)));
        float exposure = max(0.,dot(normal,rotate(angle*s)*vec2(-.43,.9)));
        illumination.x = (.49+.69*exposure)*(.87+.13*s)*(1.-.19*smoothstep(.88,1.,s));
    } else if (row == 17.) {
        illumination.y = -1.;
        p = head;
    } else {
        vec2 local = vec2(p.x,(row-18.)/22.*bounds.w);
        vec2 delta = bounds.xy + local - joint;
        vec2 radial = (local/bounds.zw-.5)*2.;
        float depth = sqrt(max(0.,1.-dot(radial,radial)));
        float nod = angle*1.6 + strength*.033*sin(phase(3.4)+offset);
        // Shorter stems inside the umbel shelter the central florets.
        float petals = sin(radial.x*10.+2.*sin(radial.y*8.))*sin(radial.y*12.);
        float rim = smoothstep(.36,1.,length(radial));
        float flutter = .029*strength*rim*sin(phase(5.2)+offset+3.*radial.x+2.*radial.y);
        vec3 bud = vec3(delta,depth*(.32+.045*petals)*bounds.w);
        bud.xz = rotate(flutter)*bud.xz;
        bud.yz = rotate(nod)*bud.yz;
        bud.xy = rotate(angle*1.45)*bud.xy;
        p = head + bud.xy;
        uv = (bounds.xy + local - vec2(890.,1200.)) / vec2(715.,372.);
        illumination.x += (nod*.39+flutter*1.38)*depth + .043*petals;
    }
    p -= bounds.xy;
#elif defined(HERB)
    // Each shoot turns about its own attachment. The narrower secondary
    // branch tips trail the parent shoot in a faster crosswind.
    vec2 root = params.xy;
    float offset = root.x*.023;
    float wind = breeze(root,.17);
    float tip = 1.-uv.y;
    float twig = .006*sin(phase(4.8) + offset)*tip;
    if (params.z>0.) {
        float bend = (.113*wind + .017*sin(phase(3.3)+offset))*strength;
        float curve = max(0.,1.-dot(uv-.5,uv-.5)*3.5);
        vec3 blade = vec3(world-root,curve*11.);
        blade.yz = rotate(bend*1.49)*blade.yz;
        p = root + rotate(bend)*blade.xy - bounds.xy;
        uv = (world-vec2(890.,1370.))/vec2(616.,286.);
        illumination.x += bend * (.38+.54*curve);
    } else {
        float lengthRatio = clamp((root.y-world.y)/480.,0.,1.);
        float bend = (.039*wind+twig)*lengthRatio*strength;
        vec3 sprout = vec3(world-root,24.*sin(offset)*lengthRatio);
        sprout.yz = rotate(bend*.67)*sprout.yz;
        sprout.xy = rotate(bend)*sprout.xy;
        p = root + sprout.xy - bounds.xy;
        uv = (world-vec2(0.,1400.))/vec2(2536.,760.);
        illumination.x += .071*wind*tip;
    }
#elif defined(PALM)
    // Each pinna is carried by the overturning frond and pitches about
    // the rachis. The trunk remains rooted at the shoreline.
    vec2 local = p;
    vec2 crown = vec2(194.,266.);
    if (local.x>381.) crown = vec2(550.,286.);
    if (local.x>693.-.19*local.y) crown = vec2(774.,208.);
    vec2 span = local-crown;
    float lengthRatio = min(1.,length(span)/175.)*(1.-smoothstep(276.,360.,local.y));
    float azimuth = atan(span.y,span.x);
    float gust = breeze(crown+bounds.xy,.31*lengthRatio);
    float roll = (.058*gust+.021*sin(phase(2.36)+3.*azimuth))*strength;
    vec3 branch = vec3(span,51.*sin(azimuth*4.)*lengthRatio);
    branch.yz = rotate(roll*lengthRatio)*branch.yz;
    branch.xy = rotate(roll*lengthRatio)*branch.xy;
    p = crown+branch.xy;
    illumination.x += roll*lengthRatio*1.32;
#elif defined(YACHT)
    vec2 keel = vec2(152.,360.);
    vec3 hull = hullPose();
    vec3 craft = vec3(p-keel,0.);
    float pressure = .69+.22*breeze(world,.18*uv.y);
    float sail = textureLod(guide,uv,0.).r;
    craft.z = sail*pressure*38.;
    craft.yz = rotate(hull.z)*craft.yz;
    craft.xz = rotate(.067*sin(phase(.57))+.037*pressure)*craft.xz;
    craft.xy = rotate(hull.y*.75)*craft.xy;
    p = mix(p,keel+craft.xy+vec2(2.8*sin(phase(.73)),hull.x),strength);
    illumination.x += strength*(.29*sail*(pressure-.69)-.42*hull.z);
    illumination.z = p.y-360.-swell(vec2(p.x-152.,0.),0.).x;
#endif
    gl_Position = qt_Matrix * vec4(p,0.,1.);
}
