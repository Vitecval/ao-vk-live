#version 450
#include "rain_common.glsl"
layout(location=0) in vec2 vCorner;
layout(location=1) in vec3 vColour;
layout(location=2) in float vAlpha;
layout(location=3) in vec4 vClip;
layout(location=4) in vec4 vPrevClip;
layout(location=5) in float vGlow;
layout(location=6) flat in float vShape;
layout(location=0) out vec4 outScene;
layout(location=1) out vec4 outGlow;
layout(location=2) out vec4 outLocal;
layout(location=3) out vec4 outMotion;
layout(location=4) out vec4 outAlbedo;
void main() {
    vec2 uv=vCorner;
    float mask=1.-dot(uv,uv);
    if(vShape>8.5)mask=1.-dot(uv*vec2(1.,2.8),uv*vec2(1.,2.8));
    else if(vShape>7.5)mask=1.-dot(uv*vec2(1.8,1.),uv*vec2(1.8,1.));
    else if(vShape>6.5)mask=1.-max(abs(uv.x)*2.,abs(uv.y));
    else if(vShape>5.5){
        vec2 wing=vec2(abs(uv.x)-.42,uv.y+.12);
        mask=max(1.-dot(wing*vec2(2.,2.8),wing*vec2(2.,2.8)),1.-dot(uv*vec2(6.,1.8),uv*vec2(6.,1.8)));
    }
    else if(vShape>4.5){
        float r=length(uv);
        float rim=smoothstep(.55,.76,r)*(1.-smoothstep(.87,1.,r));
        float highlight=.25+.75*smoothstep(-.3,.75,dot(uv,vec2(-.6,.8)));
        mask=rim*highlight+.025*max(0.,1.-r);
    }
    else if(vShape>.5 && vShape<1.5)mask=1.-dot(uv*vec2(2.8,1.0),uv*vec2(2.8,1.0));
    else if(vShape>1.5 && vShape<2.5)mask=1.-max(abs(uv.x)*1.6+abs(uv.y)*.45,abs(uv.y)*1.2);
    else if(vShape>3.5)mask=1.-max(abs(uv.y),abs(uv.x)*.866025+abs(uv.y)*.5);
    else if(vShape>2.5)mask=(1.-dot(uv,uv))*(.55+.45*cos(uv.x*4.+uv.y*2.));
    float coverage=pow(max(0.,mask),2.)*vAlpha;
    if(coverage<.001)discard;
    vec3 colour=vColour*RainFog(length(vClip.w));
    outScene=vec4(colour*coverage,coverage);
    vec3 glow=colour*coverage*vGlow;
    outGlow=vec4(glow,dot(glow,vec3(.3,.59,.11))*gl_FragCoord.w);
    // Tiny transparent motes neither replace world normals nor claim reflective
    // surfaces. Keep their local response and supply their own motion.
    outLocal=vec4(0.);
    vec2 now=vClip.xy/vClip.w,previous=vPrevClip.xy/max(vPrevClip.w,1e-6);
    vec2 motion=(now-previous)*.5*R.viewport.xy*vec2(1.,-1.);
    outMotion=vec4(motion*coverage,0.,coverage);
    outAlbedo=vec4(0.);
}
