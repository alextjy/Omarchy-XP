layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;
layout(location = 0) out vec2 skin;
layout(location = 1) out vec2 ray;
layout(location = 2) out vec3 lighting;
layout(location = 3) out vec3 fin;
layout(binding = 4) uniform sampler2D guide;

void main() {
    float k = params.x;
    bool leader = params.y > .5;
    float row = floor(qt_MultiTexCoord0.y*48.+.5);
    float u = qt_MultiTexCoord0.x;
    float v = min(1.,row/36.);
    bool pectoral = row>=38.;
    // Rows 37 and 38 collapse on the fin joint to disconnect the two
    // surfaces. The fin is anchored behind the operculum and rows in depth.
    if (row==37.) u=.5;
    float finRadius = max(0.,(row-39.)/9.);
    float fan = (u-.5)*1.53;
    if (pectoral) {
        u = leader ? .57 : .751;
        v = .57;
    }
    vec3 section = textureLod(guide,vec2(u,.5),0.).rgb;
    // Loft the near half of the fish. Give the soft dorsal and anal fins
    // very little thickness. Add two texels for antialiasing at the contour.
    float height = mix(section.r-.043,section.g+.043,v);
    float centerline = leader ? .523 : mix(.474,.615,smoothstep(.17,.75,u));
    float latitude = (height-centerline)/(leader ? .275 : .303);
    float breadth = sqrt(max(0.,1.-latitude*latitude))*section.b;
    float gill = smoothstep(.63,.755,u)*(1.-smoothstep(.755,.85,u))*breadth;
    float respiration = phase(4.6)+k+.47*sin(phase(.8));
    float breath = .5+.5*sin(respiration);
    vec3 body = vec3((u-.57)*bounds.z,(height-.54)*bounds.w,
                     bounds.z*(.121*breadth+.013*breath*gill));
    // The school holds station against the current. Thrust comes in short
    // bursts, propagating aft. Project the flexing spine in 3D so the tail
    // foreshortens as it travels towards and away from the lens.
    float delay = .00062*(2850.-bounds.x);
    float push = phase(1.23) + k - .67*delay;
    float burst = smoothstep(-.53,.86,sin(push) + .41*sin(phase(2.03)+k*.38));
    float beat = (leader ? 5.37 : 7.21) + .52*sin(k);
    float pulse = .93*sin(phase(1.23)+k) + k;
    float stroke = phase(beat) + pulse;
    float back = 1.-smoothstep(.04,.62,u);
    float tail = 1.-smoothstep(.015,.223,u);
    float wave = sin(stroke-6.63*(1.-u)) * (.37+.63*burst);
    float bend = (.23*back+.57*tail)*wave*strength;
    float flex = (1.-breadth)*smoothstep(.25,.51,abs(height-.49));
    body.x += (1.-cos(bend))*bounds.z*(.26-u*.18);
    body.z += bounds.z*((.059*back+.114*tail)*wave + flex*.027*sin(stroke-10.*u))*strength;
    body.y += bounds.w*strength*(.012*back*wave + .009*flex*sin(stroke-5.*u));
    // The lower jaw opens slightly before water leaves the gills.
    float mouth = smoothstep(leader ? .802 : .89,1.,u);
    float jaw = smoothstep(leader ? .54 : .84,leader ? .57 : .91,height);
    body.y += (4.+3.8*sin(respiration+.9))*mouth*jaw*strength;
    fin = vec3(0.,0.,row == 37. ? -1. : 0.);
    if (pectoral) {
        // Quantize the two fin rates separately. Multiplying a wrapped
        // tail angle by a non-integer would snap the fin at every beat.
        float paddle = .78+.48*sin(phase(1.45*beat) + 1.45*pulse + k);
        float radius = finRadius*bounds.z*(leader ? .147 : .144);
        float direction = fan+.21*sin(phase(.85*beat) + .85*pulse)-.08;
        body += vec3(-cos(direction)*cos(paddle),sin(direction)+.21,
                     sin(paddle)*cos(direction))*radius;
        fin = vec3(fan,finRadius,1.);
    }
    // Neighbours follow the leading fish with a distance-dependent lag.
    // Integrate a short thrust pulse into forward motion, then let it glide.
    float drift = .17*sin(phase(.31)-.31*delay+.71) + .045*sin(phase(.54)-.54*delay+k)
                - .024*cos(push);
    float swim = phase(.65)-.65*delay+.51*k;
    float rise = .046*sin(swim) + .083*cos(phase(.37)-.37*delay+.29*sin(k));
    float pitch = (.041*cos(swim) + .011*wave - .052*sin(phase(.37)-.37*delay+.29*sin(k)))*strength;
    float yaw = (.23*sin(phase(.47)-.47*delay+k)+.095*wave*back+.053*sin(phase(.92)))*strength;
    body.xz = rotate(yaw)*body.xz;
    body.xy = rotate(pitch)*body.xy;
    float roll = .079*sin(phase(1.1)+k)*strength;
    body.yz = rotate(roll)*body.yz;
    float perspective = 1. + (.036*sin(phase(.53)+k)+.000145*body.z)*strength;
    vec2 pos = bounds.zw*(vec2(.57,.54)+vec2(drift,rise)*strength) + body.xy*perspective;
    vec2 scene = bounds.xy + pos;
    ray = sunRay(scene + body.z*vec2(.21,-.32));
    skin = vec2(u,height);
    // The flanks are curved reflectors. Track the normal through the same
    // orientation as the spine, so highlights move relative to the scales.
    vec3 normal = normalize(vec3((u-.55)*1.6,latitude*.88,.35+breadth));
    normal.xz = rotate(yaw)*normal.xz;
    normal.xy = rotate(pitch)*normal.xy;
    normal.yz = rotate(roll)*normal.yz;
    float glint = max(0.,dot(normal,vec3(-.27,-.33,.904)));
    glint *= glint;
    glint *= glint;
    glint *= glint;
    lighting.x = 1. + strength*(.092*glint*glint*breadth - .081*normal.y*breadth
                          + .084*wave*tail - .082*breath*gill);
    lighting.y = (.41+.59*breadth)*(.86-.00028*scene.y);
    lighting.z = (1.-perspective)*1.6 + strength*params.z;
    gl_Position = qt_Matrix * vec4(pos,0.,1.);
}
