#version 450
layout(location=0) in vec3 pos;
layout(location=1) in vec3 toEye;
layout(location=2) in vec4 parameters;
layout(location=3) in vec2 local;
layout(location=4) in vec3 surfaceNormal;
layout(location=0) out vec4 outColor;
layout(set=3,binding=0,std140) uniform Environment {
    vec4 horizon, sun, sunlight, ambient, cameraRight, cameraUp, screen;
} env;
layout(set=2,binding=0) uniform sampler2D background;

float lattice(ivec2 cell) {
    uint h = uint(cell.x)*0x8da6b343u ^ uint(cell.y)*0xd8163841u;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    return float(h >> 8)*(1.0/16777216.0);
}

float noise(vec2 p) {
    ivec2 i = ivec2(floor(p));
    vec2 f = fract(p);
    f = f*f*(3.0-2.0*f);
    return mix(mix(lattice(i),lattice(i+ivec2(1,0)),f.x),
               mix(lattice(i+ivec2(0,1)),lattice(i+ivec2(1,1)),f.x),f.y);
}

void main() {
    vec3 sky = env.horizon.rgb;
    vec3 foam = vec3(0.88,0.94,0.96)*(0.52+0.58*env.ambient.rgb);
    if (parameters.w > 0.5) {
        float rim = max(0.0,1.0-dot(local,local));
        float density = parameters.w > 1.5 ? 0.17*rim*rim : 0.57*rim;
        outColor = vec4(foam,density*parameters.z);
        return;
    }
    float side = parameters.z;
    float age = parameters.y;
    float travel = env.horizon.w-age;
    float lower = smoothstep(-0.5,3.8,age);
    // Larger packets of turbulent water carry finer bubbles with them.
    float roll = noise(vec2(side*0.19,travel*1.7));
    float ripples = noise(vec2(side*0.87+roll,travel*4.2));
    float bubbles = noise(vec2(side*2.6+2.2*ripples,travel*12.0));
    float edge = 1.0-abs(parameters.x);
    float coverage = smoothstep(0.0,0.045,edge-(0.015+lower*0.08)*(ripples-0.25));
    coverage *= 1.0-smoothstep(5.3+roll*0.27,5.86,age);
    float fine = noise(vec2(side*6.3+1.7*ripples,travel*46.0+2.0*roll));
    float footprint = max(fwidth(side)*6.3,fwidth(age)*46.0);
    fine = mix(fine,0.5,smoothstep(0.45,1.3,footprint));
    float whitewater = smoothstep(0.21,0.80,0.32*roll+0.32*ripples+0.22*bubbles+0.14*fine);
    float air = mix(0.14+0.48*whitewater,0.57+0.39*whitewater,lower);
    air += (1.0-smoothstep(0.0,0.16,edge))*0.10;
    vec3 v = normalize(toEye);
    vec3 n = normalize(surfaceNormal);
    n = faceforward(n,-v,n);
    n = normalize(n+vec3(0.8575,0,-0.5145)*(ripples-0.5)*0.30);
    float fresnel = 0.021+0.979*pow(1.0-clamp(dot(n,v),0.0,1.0),5.0);
    vec2 offset = vec2(dot(n,env.cameraRight.xyz),-dot(n,env.cameraUp.xyz));
    float scale = clamp(30.0/max(length(toEye)/32.0,1.0),0.04,1.0);
    vec2 uv = gl_FragCoord.xy*env.screen.xy;
    uv += offset*(0.015*scale*coverage)*(1.0-air);
    vec3 transmitted = env.screen.z > 0.5
        ? texture(background,clamp(uv,vec2(0.001),vec2(0.999))).rgb
        : vec3(0.20,0.31,0.32);
    transmitted *= vec3(0.88,0.96,0.97);
    vec3 surface = mix(transmitted,sky,fresnel);
    float glint = pow(max(dot(reflect(-v,n),env.sun.xyz),0.0),60.0);
    surface += env.sunlight.rgb*glint*0.42;
    vec3 daylight = env.sunlight.rgb * (0.10+0.13*max(dot(n,env.sun.xyz),0.0));
    vec3 froth = (foam+daylight)*(0.70+0.34*whitewater+0.12*(fine-0.5));
    outColor = vec4(mix(surface,froth,clamp(air,0.0,1.0)),coverage);
}
