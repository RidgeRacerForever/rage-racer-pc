#version 450
layout(set=1,binding=0,std140) uniform Camera {
    vec4 eye, right, up, back, projection;
} cam;
layout(set=1,binding=1,std140) uniform Emitter {
    vec4 flow; // seconds, particle pass, surveyed sea elevation, reserved
} emitter;
layout(location=0) out vec3 pos;
layout(location=1) out vec3 toEye;
layout(location=2) out vec4 parameters; // cross section, travel time, opacity, particle kind
layout(location=3) out vec2 local;
layout(location=4) out vec3 surfaceNormal;

float hash(float seed) { return fract(sin(seed*19.73+4.6)*4175.36); }
const vec2 across = vec2(0.8575,-0.5145);
const vec2 outward = vec2(0.5145,0.8575);
const vec2 lip = vec2(328.35,-877.8);
const vec2 corners[6] = vec2[6](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,0),vec2(1,1),vec2(0,1));

vec3 falling(float side, float depth, float age) {
    // A single accelerating descent spans the surveyed shelf and sea level.
    // Round the turn in plan over twelve vertical metres. Both the path
    // tangent and the shading normal vary continuously across the old lip.
    float drop = age*(18.64 + 2.07*age);
    float shelf = 0.5*(sqrt(drop*drop + 144.0) - drop);
    vec2 xz = lip + across*(side + 0.73*shelf)
                  + outward*(depth + 3.5*age + 0.05*shelf);
    return vec3(xz.x, -5.65-drop, xz.y);
}

vec3 sheet(float u,float age,float time) {
    float t = time-age;
    float fall = 0.5*(age + sqrt(age*age + 0.25));
    float spread = smoothstep(0.0,5.6,fall);
    float side = u*(15.8 + spread*3.4);
    float wave = side*0.59 + 0.65*sin(side*0.22-t*0.96) - t*1.7;
    float bend = 0.50*sin(side*0.21+t*0.63) + 0.28*sin(wave);
    float crest = sin(0.34*side+0.6);
    side += (0.12+0.18*fall)*sin(0.36*side+t*1.35);
    float depth = (0.92 + 0.56*crest)*fall + bend*(0.4+0.68*fall);
    return falling(side,depth,age);
}

void main() {
    float time = emitter.flow.x;
    float id = float(gl_InstanceIndex);
    vec2 corner = corners[gl_VertexIndex%6];
    surfaceNormal = vec3(outward.x,0,outward.y);
    local = corner*2.0-1.0;
    if (emitter.flow.y < 0.5) {
        // One connected curtain. Lateral folds propagate over the lip and
        // stretch under gravity. They share vertices across the whole fall.
        int cell = gl_VertexIndex/6;
        float age = (float(cell/32)+corner.y)/48.0 * 7.86 - 2.0;
        float u = 2.0*(float(cell%32)+corner.x)/32.0 - 1.0;
        pos = sheet(u,age,time);
        vec3 tangent = sheet(u+0.002,age,time)-pos;
        vec3 velocity = sheet(u,age+0.002,time)-pos;
        surfaceNormal = normalize(cross(tangent,velocity));
        parameters = vec4(u,age,u*15.8,0.0);
    } else {
        // Airborne droplets peel away from the sheet. A separate low cloud
        // expands outwards where the falling water meets the sea.
        bool mist = gl_InstanceIndex < 100;
        float seed = hash(id+3.0);
        float life = fract(time*(mist ? 0.36 : 0.68)+seed);
        float side = (hash(id+12.0)-0.5)*32.0;
        float radius;
        if (mist) {
            vec2 xz = lip + across*(side+life*(seed-0.5)*11.0)
                    + outward*(27.0+life*(4.0+seed*11.0));
            pos = vec3(xz.x,emitter.flow.z+life*(4.0+seed*7.0),xz.y);
            radius = (1.8+3.0*life)*(0.8+seed);
        } else if (gl_InstanceIndex < 300) {
            // Spray entrained along the fall drifts out beyond the broken edge.
            float edge = (seed > 0.5 ? 1.0 : -1.0)*(0.85+0.14*hash(id+56.0));
            float age = 0.15+hash(id+34.0)*4.5+life*0.8;
            pos = sheet(edge,age,time);
            pos.xz += (outward+across*edge*0.65)*life*(1.5+seed*2.6);
            radius = (0.42+0.55*age)*(0.6+life*1.4);
            mist = true;
        } else {
            float age = hash(id+73.0)*4.3 + life*1.46;
            pos = falling(side+life*(seed-0.5)*3.0,age*(1.1+seed)+life*2.8,age);
            radius = 0.07+0.13*seed;
        }
        pos += radius * (cam.right.xyz*local.x +
            (mist ? cam.up.xyz : vec3(0,2.8,0))*local.y);
        parameters = vec4(0,life,sin(3.14159*life),mist ? 2.0 : 1.0);
    }
    toEye = cam.eye.xyz - pos*32.0;
    float z = dot(cam.back.xyz,toEye);
    gl_Position = vec4(-dot(cam.right.xyz,toEye)*cam.projection.x,
                       -dot(cam.up.xyz,toEye)*cam.projection.y,
                       z*cam.projection.z+cam.projection.w,z);
}
