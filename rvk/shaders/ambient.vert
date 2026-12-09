#version 450
// World-anchored, terrain-classified emitters. No camera-space snow overlay.
#include "rain_common.glsl"
layout(set=0,binding=3) uniform AmbientOrigins { vec4 points[128]; } A;
layout(location=0) out vec2 vCorner;
layout(location=1) out vec3 vColour;
layout(location=2) out float vAlpha;
layout(location=3) out vec4 vClip;
layout(location=4) out vec4 vPrevClip;
layout(location=5) out float vGlow;
layout(location=6) flat out float vShape;
vec3 Position(vec3 origin,float t,float seed,float kind,float variant,float ceiling) {
    if(kind>13.5 && kind<14.5) {
        return origin+vec3(sin(t*1.7+seed)*(.22+.3*variant),sin(t*2.3+seed*2.)*.22,cos(t*1.3+seed)*(.25+.3*variant));
    }
    if(kind>14.5 && kind<15.5) {
        float age=mod(t+seed*13.,47.+variant*44.);
        return origin+vec3(cos(seed*3.)*age*2.,age*1.2-age*age*4.9,sin(seed*2.)*age*1.8);
    }
    if(kind>15.5 && kind<16.5) {
        float span=clamp(origin.y-ceiling,.2,8.);
        float age=fract(t*(.38+variant*.3)+seed);
        return origin+vec3(sin(seed)*.025,-span*age*age,cos(seed)*.025);
    }
    if(kind>16.5 && kind<17.5) {
        return origin+vec3(sin(t*.8+seed)*.65,.035+.015*sin(t*6.+seed),cos(t*.63+seed)*.65);
    }
    if(kind>12.5 && kind<13.5){
        float span=max(.5,min(8.,ceiling-.08-origin.y));
        float age=fract(t*(.035+.025*variant)+seed*.173);
        return origin+vec3(sin(t*.6+seed)*.24,age*span,cos(t*.47+seed*1.7)*.22);
    }
    // Different small paths rather than a synchronized sheet of sine waves.
    float speed=(.28+.55*fract(seed*2.731))*R.curtains.y, phase=t*speed;
    vec3 spread=vec3(sin(seed*7.17)*3.8,fract(seed*3.17)*1.5,cos(seed*5.37)*3.8);
    if(kind<.5 || kind>8.5) { // dust/pollen, with distinct drift and curl paths
        vec3 drift=vec3(sin(phase*.24+seed)*2.3,.8+.7*sin(phase*.31+seed)*R.curtains.z,cos(phase*.19+seed)*1.8);
        vec3 curl=vec3(sin(phase*.31+seed)*1.4+cos(phase*.11+seed)*.8,
                       1.1+.65*sin(phase*.21+seed*2.),cos(phase*.27+seed)*1.4);
        vec3 day=mix(drift,curl,step(.55,variant));
        vec3 insect=vec3(sin(phase*.83+seed)*1.1+.22*sin(phase*2.3+seed),
                         1.2+.8*sin(phase*.47+seed),cos(phase*.71+seed)*1.3);
        return origin+spread+(kind>8.5 ? mix(day,insect,R.time.z*.18):day);
    }
    if(kind>5.5 && kind<6.5) {
        // Flakes fall through world space and are carried by the same wind as
        // the vegetation. Each has its own age, fall speed and small curl.
        float age=fract(t*(.065+.025*variant)+seed*.173);
        vec2 wind=R.fall.xz;
        vec2 drift=wind*(age-.5)*(9.+4.*variant);
        drift+=vec2(sin(t*.8+seed),cos(t*.65+seed*2.))*.45;
        return origin+spread+vec3(drift.x,5.5-age*6.5,drift.y);
    }
    if(kind>6.5 && kind<8.5) { // ash settles, embers rise
        float rise=kind<7.5 && kind>6.5 ? 1.:-1.;
        return origin+spread+vec3(sin(phase*.4+seed)*1.5,2.+rise*1.7*sin(phase*.21+seed),cos(phase*.3+seed));
    }
    return origin+spread+vec3(sin(phase+seed)*(.5+variant),.5+1.2*(1.+sin(phase*.43+seed*2.)),cos(phase*.71+seed)*(.8+variant));
}
void main() {
    vShape=0.;
    uint id=uint(gl_VertexIndex)/6u, vertex=uint(gl_VertexIndex)%6u;
    uint perAnchor=max(uint(R.fall.w+.5),1u);
    vec4 anchor=A.points[id/perAnchor];
    uint random=RainHash((id%perAnchor)*7919u+floatBitsToUint(anchor.x)+floatBitsToUint(anchor.z));
    float seed=RainRand(random)*6.2831853;
    float variant=RainRand(random);
    // Reject inactive ordinary motes before evaluating both animated paths
    // for all six vertices. Keep the same random sequence and visible density.
    if(anchor.w<9.5) {
        uint visibilityRandom=random;
        float density=R.curtains.x*((anchor.w>3.5 && anchor.w<4.5)?.165:1.);
        // Dust alone: the usual 1.5 density should look like roughly 0.6.
        // Test the final classified kind, including mixed automatic habitats;
        // spores, pollen, snow, fireflies and their saved density stay unchanged.
        float visibleDensity=(density+.02)*(anchor.w<.5 ? .4:1.);
        if(RainRand(visibilityRandom)>=visibleDensity || distance(anchor.xyz,R.camera.xyz)>62.) {
            vCorner=vec2(0.);vColour=vec3(0.);vAlpha=0.;vGlow=0.;
            vClip=vPrevClip=vec4(0.,0.,0.,1.);gl_Position=vec4(2.,2.,2.,1.);return;
        }
    }
    float ceiling=(anchor.w>12.5 && anchor.w<13.5) || (anchor.w>15.5 && anchor.w<16.5) ? A.points[64u+id/perAnchor].x:R.fall.y;
    vec3 p=Position(anchor.xyz,R.time.x,seed,anchor.w,variant,ceiling),before=Position(anchor.xyz,R.time.y,seed,anchor.w,variant,ceiling);
    if(anchor.w>13.5 && anchor.w<17.5) {
        bool moth=anchor.w<14.5,spark=anchor.w>14.5 && anchor.w<15.5,drip=anchor.w>15.5 && anchor.w<16.5;
        vShape=moth?6.:spark?7.:drip?8.:9.;
        vGlow=spark?clamp(FL.terrainFar.z,0.,1.):0.;
        vColour=moth?vec3(.24,.23,.19):spark?vec3(3.8,1.8,.48):drip?vec3(.42,.53,.60):vec3(.055,.07,.065);
        vAlpha=R.colour.w*A.points[64u+id/perAnchor].y*(1.-smoothstep(24.,36.,distance(p,R.camera.xyz)))*smoothstep(.5,1.5,distance(p,R.camera.xyz));
        vAlpha*=moth?.50:spark?.85:drip?.28:.72;
        float radius=moth?.028:spark?.018:drip?.014:.055;
        if(moth) {
            vAlpha*=R.time.z*(1.-smoothstep(.1,.5,FL.rainNear.y));
            radius*=.55+.45*abs(sin(R.time.x*37.+seed));
        }
        if(spark) {
            float age=mod(R.time.x+seed*13.,47.+variant*44.);
            vAlpha*=smoothstep(0.,.035,age)*(1.-smoothstep(.20,.48,age));
        }
        if(drip) {
            float age=fract(R.time.x*(.38+variant*.3)+seed);
            vAlpha*=smoothstep(0.,.10,age)*(1.-smoothstep(.93,1.,age));
            if(before.y<p.y)before=p;
        }
        if(anchor.w>16.5) {
            float phase=mod(R.time.x+seed*17.,80.);
            vAlpha*=smoothstep(0.,2.,phase)*(1.-smoothstep(14.,18.,phase));
        }
        const vec2 corners[6]=vec2[](vec2(-1,-1),vec2(1,-1),vec2(1,1),vec2(-1,-1),vec2(1,1),vec2(-1,1));
        vCorner=corners[vertex];
        vec3 right=vec3(R.view[0][0],R.view[1][0],R.view[2][0]),up=vec3(R.view[0][1],R.view[1][1],R.view[2][1]);
        vec2 aspect=drip?vec2(.65,3.):spark?vec2(.7,2.2):vec2(1.);
        vec3 offset=(right*vCorner.x*aspect.x+up*vCorner.y*aspect.y)*radius;
        vClip=R.viewProj*vec4(p+offset,1.);vPrevClip=R.prevViewProj*vec4(before+offset,1.);
        gl_Position=vClip;if(R.camera.w>.5)gl_Position.xy+=FL.taa.xy*gl_Position.w;
        return;
    }
    if(anchor.w>12.5 && anchor.w<13.5){
        vShape=5.;vGlow=0.;vColour=vec3(.58,.76,.84);
        float age=fract(R.time.x*(.035+.025*variant)+seed*.173);
        float range=distance(p,R.camera.xyz);
        vAlpha=.18*R.colour.w*smoothstep(0.,.08,age)*(1.-smoothstep(.85,1.,age));
        vAlpha*=smoothstep(.6,1.5,range)*(1.-smoothstep(10.,16.,range));
        vAlpha*=smoothstep(.04,.3,ceiling-p.y);
        vAlpha*=1.-smoothstep(R.curtains.x-.02,R.curtains.x+.02,variant);
        if(before.y>p.y)before=p; // avoid a motion streak when the bounded lifetime wraps
        const vec2 corners[6]=vec2[](vec2(-1,-1),vec2(1,-1),vec2(1,1),vec2(-1,-1),vec2(1,1),vec2(-1,1));
        vCorner=corners[vertex];float radius=.022+.026*variant;
        vec3 right=vec3(R.view[0][0],R.view[1][0],R.view[2][0]);
        vec3 up=vec3(R.view[0][1],R.view[1][1],R.view[2][1]);
        vec3 offset=(right*vCorner.x+up*vCorner.y)*radius;
        vClip=R.viewProj*vec4(p+offset,1.);vPrevClip=R.prevViewProj*vec4(before+offset,1.);
        gl_Position=vClip;if(R.camera.w>.5)gl_Position.xy+=FL.taa.xy*gl_Position.w;
        return;
    }
    if(anchor.w>9.5 && anchor.w<12.5) {
        p=anchor.xyz;before=A.points[64u+id].xyz;
        float phase=mod(R.time.x,1.6);
        float flash=phase<.09 || (phase>.19 && phase<.28) ? 1.:.06;
        vColour=anchor.w<10.5 ? vec3(3.6,.04,.015):anchor.w<11.5 ? vec3(.03,3.,.12):vec3(3.,3.,2.8)*flash;
        vGlow=clamp(FL.terrainFar.z,0.,1.);vAlpha=.85;
        vCorner=vec2(0.);
        const vec2 corners[6]=vec2[](vec2(-1,-1),vec2(1,-1),vec2(1,1),vec2(-1,-1),vec2(1,1),vec2(-1,1));
        vCorner=corners[vertex];
        float distanceToEye=distance(p,R.camera.xyz);
        vAlpha*=1.-smoothstep(1800.,2400.,distanceToEye);
        float radius=max(.09,distanceToEye*R.viewport.w*1.3);
        vec3 right=vec3(R.view[0][0],R.view[1][0],R.view[2][0]);
        vec3 up=vec3(R.view[0][1],R.view[1][1],R.view[2][1]);
        vec3 offset=(right*vCorner.x+up*vCorner.y)*radius;
        vClip=R.viewProj*vec4(p+offset,1.);vPrevClip=R.prevViewProj*vec4(before+offset,1.);
        // Ships themselves use MAT_SKY far-plane clamping; their attachments must match.
        vClip.z=min(vClip.z,vClip.w*.999998);vPrevClip.z=min(vPrevClip.z,vPrevClip.w*.999998);gl_Position=vClip;
        if(R.camera.w>.5)gl_Position.xy+=FL.taa.xy*gl_Position.w;
        return;
    }
    bool spores=anchor.w>1.5 && anchor.w<2.5;
    bool spirit=anchor.w>4.5 && anchor.w<5.5;
    bool snow=anchor.w>5.5 && anchor.w<6.5;
    bool embers=anchor.w>6.5 && anchor.w<7.5;
    bool ash=anchor.w>7.5 && anchor.w<8.5;
    bool woodland=anchor.w>8.5 && anchor.w<9.5;
    // Reuse the same bounded emitters: rounded motes, drifting seeds, flakes
    // and occasional translucent wisps rather than one repeated round sprite.
    vShape=snow || ash ? 2.:woodland ? (variant<.58 ? 1.:0.):
           spores ? (variant<.35 ? 2.:variant>.86 ? 3.:0.):
           anchor.w<.5 ? (variant<.36 ? 1.:variant>.88 ? 3.:0.):0.;
    if(snow)vShape=4.;
    if(snow || ash) {
        // A slow settling flutter, bounded and world anchored.
        p.y-=.35*sin(R.time.x*.35+seed);
        before.y-=.35*sin(R.time.y*.35+seed);
    }
    if(embers){p.y+=.6*sin(R.time.x*.7+seed);before.y+=.6*sin(R.time.y*.7+seed);}
    bool fleck=spores && (id%2u)==1u;
    bool firefly=anchor.w>3.5 && anchor.w<4.5;
    float vegetation=woodland ? 1.:0.;
    float night=R.time.z;
    vGlow=fleck || snow || ash ? 0.:spores || spirit || embers || firefly ? 1.:0.;
    float pulse=.35+.65*pow(.5+.5*sin(R.time.x*(1.3+seed*.1)+seed),2.);
    float distanceToEye=distance(p,R.camera.xyz);
    float opacity=(1.-smoothstep(36.,52.,distanceToEye))*smoothstep(.7,2.,distanceToEye);
    if(snow){
        float age=fract(R.time.x*(.065+.025*variant)+seed*.173);
        opacity*=smoothstep(0.,.08,age)*(1.-smoothstep(.86,1.,age));
    }
    float density=R.curtains.x;
    if(firefly)density*=.165; // Density 2 has the former 1.5 firefly population.
    opacity*=1.-smoothstep(density-.02,density+.02,RainRand(random));
    // Automatic SL daylight is pollen, not luminous green confetti.
    if(woodland)vGlow=night*step(.925,variant);
    opacity*=mix(woodland ? .54:.43,pulse, vGlow)*R.colour.w;
    opacity*=.6+.4*pow(.5+.5*sin(R.time.x*.31+seed*3.),2.);
    if(anchor.w<.5 || snow || ash)opacity*=1.15;
    vec3 tint=mix(vec3(.56,.43,.27),vec3(.72,.78,.52),vegetation);
    if(fleck)tint=vec3(.1,.16,.08);
    if(snow)tint=vec3(.97,.985,1.);
    if(ash)tint=vec3(.42,.43,.47);
    if(woodland)tint=vec3(.78,.83,.66);
    // Sun/sky-lit particles need daylight contrast against dark foliage.
    // This is their own diffuse scattering, not a scene exposure adjustment.
    vec3 daylight=max(R.ambient.rgb,vec3(.70,.75,.80));
    vec3 lit=tint*mix(daylight,max(R.ambient.rgb,vec3(.16)),night);
    if(anchor.w<.5 || snow || ash)lit*=1.18;
    lit*=mix(.84,1.16,variant);
    vColour=mix(lit,(spores ? vec3(.7,1.,.75)*1.35:vec3(.65,.95,.28)*1.7),vGlow);
    if(spirit)vColour=vec3(.32,.65,1.)*1.35;
    if(embers)vColour=vec3(1.,.24,.035)*1.7;
    // Regional ambience only: no change to scene exposure or lighting.
    vColour*=R.colour.rgb;
    vAlpha=clamp(opacity,0.,.75);
    const vec2 corners[6]=vec2[](vec2(-1,-1),vec2(1,-1),vec2(1,1),vec2(-1,-1),vec2(1,1),vec2(-1,1));
    vCorner=corners[vertex];
    float radius=spores ? (fleck ? .025:.018):mix(.030,.045,vGlow);
    if(woodland)radius=mix(.038,.027,vGlow);
    if(ash)radius=.024;
    if(snow)radius=mix(.035,.065,variant);
    if(anchor.w<.5)radius=.036;
    if(spirit || embers)radius=.012;
    radius*=mix(.78,1.24,variant);
    // A small subpixel mote fades rather than turning into a large distant star.
    radius=max(radius,distanceToEye*R.viewport.w*.65);
    vec3 right=vec3(R.view[0][0],R.view[1][0],R.view[2][0]);
    vec3 up=vec3(R.view[0][1],R.view[1][1],R.view[2][1]);
    vec2 face=vCorner,previousFace=vCorner;
    if(vShape>0.5) {
        float angle=seed+R.time.x*(.15+.25*variant),s=sin(angle),c=cos(angle);
        face=mat2(c,-s,s,c)*face;
        angle=seed+R.time.y*(.15+.25*variant);s=sin(angle);c=cos(angle);
        previousFace=mat2(c,-s,s,c)*previousFace;
    }
    vec3 offset=(right*face.x+up*face.y)*radius;
    vec3 previousOffset=(right*previousFace.x+up*previousFace.y)*radius;
    vClip=R.viewProj*vec4(p+offset,1.);
    vPrevClip=R.prevViewProj*vec4(before+previousOffset,1.);
    gl_Position=vClip;
    if(R.camera.w>.5)gl_Position.xy+=FL.taa.xy*gl_Position.w;
}
