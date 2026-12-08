#pragma once
namespace starta::shaders {
inline constexpr auto vertex=R"(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 color;
uniform vec3 offset, scale, axisX, axisY, axisZ, forward, right;
uniform vec3 lightX, lightY, lightZ, snap;
uniform float aspect, focal, depthScale, depthBias;
uniform int depthPass;
out vec3 p, surfaceNormal, albedo, shadowClip;
out float depth;
void main() {
    mat3 rotation=mat3(axisX,axisY,axisZ);
    p=rotation*(position*scale)+offset;
    shadowClip=vec3(dot(p,lightX),dot(p,lightY),dot(p,lightZ))+snap;
    if(depthPass!=0) {
        gl_Position=vec4(shadowClip,1);
        return;
    }
    surfaceNormal=rotation*(normal/max(abs(scale),vec3(.0001)));
    albedo=color;
    depth=dot(p,forward);
    gl_Position=vec4(dot(p,right)*focal/aspect,dot(p,cross(right,forward))*focal,
                     depthScale*depth+depthBias,depth);
})";
inline constexpr auto depthFragment=R"(#version 330 core
void main(){}
)";
inline constexpr auto fragment=R"(#version 330 core
in vec3 p, surfaceNormal, albedo, shadowClip;
in float depth;
uniform vec3 sunDirection, sunlight, ambient, groundFill, fogColor, tint;
uniform sampler2D sunDepth;
uniform float horizon, emission;
uniform int shadowEnabled, lightCount;
uniform vec3 lampPosition[8],lampColor[8];
uniform float lampRange[8];
out vec4 pixel;
vec3 srgbToLinear(vec3 c) {
    return mix(c/12.92,pow((c+.055)/1.055,vec3(2.4)),step(vec3(.04045),c));
}
vec3 toDisplay(vec3 c) {
    return mix(c*12.92,1.055*pow(max(c,vec3(0)),vec3(1./2.4))-.055,step(vec3(.0031308),c));
}
float visibility(vec3 dx, vec3 dy) {
    if(shadowEnabled==0 || any(greaterThanEqual(abs(shadowClip),vec3(1))))return 1.;
    vec3 coord=shadowClip*.5+.5;
    vec2 texel=1./vec2(textureSize(sunDepth,0));
    // Invert the screen-to-shadow UV Jacobian to get receiver depth per unit UV.
    float det=dx.x*dy.y-dx.y*dy.x;
    vec2 slope=abs(det)>1.e-14 ? vec2(dx.z*dy.y-dy.z*dx.y,
                                       dx.x*dy.z-dy.x*dx.z)/det : vec2(0);
    ivec2 size=textureSize(sunDepth,0);
    ivec2 center=ivec2(floor(coord.xy*vec2(size)));
    // Quadratic weights keep the penumbra continuous as the sample footprint moves.
    vec2 f=fract(coord.xy*vec2(size))-.5;
    vec2 weights[3]=vec2[3](.5*(.5-f)*(.5-f),.75-f*f,.5*(.5+f)*(.5+f));
    float lit=0.;
    for(int x=-1;x<=1;++x)for(int y=-1;y<=1;++y) {
        ivec2 tap=clamp(center+ivec2(x,y),ivec2(0),size-1);
        vec2 delta=(vec2(tap)+.5)*texel-coord.xy;
        float receiver=coord.z+dot(slope,delta);
        lit+=weights[x+1].x*weights[y+1].y*step(receiver-.000012,texelFetch(sunDepth,tap,0).r);
    }
    float edge=max(abs(shadowClip.x),abs(shadowClip.y));
    return mix(lit,1.,smoothstep(.90,1.,edge));
}
void main() {
    vec3 n=normalize(surfaceNormal);
    float incidence=max(dot(n,sunDirection),0.);
    vec3 dx=dFdx(shadowClip),dy=dFdy(shadowClip);
    vec3 fill=mix(groundFill,ambient,clamp(.5+.5*n.y,0.,1.));
    vec3 lighting=fill+sunlight*(incidence*visibility(dx,dy));
    for(int i=0;i<lightCount;++i) {
        vec3 delta=lampPosition[i]-p;
        float d=length(delta);
        float fade=max(1.-d/lampRange[i],0.);
        lighting+=lampColor[i]*max(dot(n,delta/max(d,.0001)),0.)*fade*fade;
    }
    vec3 lit=srgbToLinear(albedo)*srgbToLinear(tint)*(lighting+emission);
    pixel=vec4(toDisplay(mix(lit,fogColor,smoothstep(.13*horizon,horizon,max(depth,0.)))),1.);
})";
}
