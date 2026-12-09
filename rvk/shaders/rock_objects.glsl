// Natural rock detail, with optional fractured preview geometry. Continuous
// world-space warping breaks tile rows without extra texture samples, seams
// between texture cells, or camera-dependent pattern changes.
bool gObjectRockReady=false;
float gObjectRockAmount=0.0;
float gObjectRockNormalAmount=0.0;
vec3 gObjectRockColour=vec3(1.0),gObjectRockSlope=vec3(0.0),gObjectRockOrm=vec3(1.0);
uint ObjectRockHash(uint v){v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;return v^(v>>16);}
vec2 ObjectRockTurn(vec2 p,uint turn){return mix(p,vec2(-p.y,p.x),float(turn&1u))*(1.-2.*float((turn>>1)&1u));}
void ObjectRockSample(vec2 uv,vec2 ux,vec2 uy,int key,out vec3 colour,out vec2 tilt)
{
    uint seed=ObjectRockHash(uint(key)),turn=seed&3u;
    float scale=mix(.82,1.18,float((seed>>2)&255u)/255.);
    vec2 offset=vec2(float((seed>>10)&1023u),float((seed>>20)&1023u))*.037;
    vec2 at=ObjectRockTurn(uv*scale,turn)+offset;
    vec2 dx=ObjectRockTurn(ux*scale,turn),dy=ObjectRockTurn(uy*scale,turn);
    colour=textureGrad(sampler2D(texImages[TerrainRockImage(0)],bindlessSamplers[D.sampIdx.w]),at,dx,dy).rgb;
    tilt=vec2(0.0);
    if(gObjectRockNormalAmount>.002){
        vec3 n=textureGrad(sampler2D(texImages[TerrainRockImage(1)],bindlessSamplers[D.sampIdx.w]),at,dx,dy).xyz*2.-1.;
        tilt=ObjectRockTurn(n.xy/max(n.z,.35),(4u-turn)&3u)*scale;
    }
}
void ObjectRockFace(vec2 uv,vec2 ux,vec2 uy,bool varied,out vec3 colour,out vec3 orm,out vec2 tilt)
{
    if(!varied){
        colour=textureGrad(sampler2D(texImages[TerrainRockImage(0)],bindlessSamplers[D.sampIdx.w]),uv,ux,uy).rgb;
        orm=textureGrad(sampler2D(texImages[TerrainRockImage(2)],bindlessSamplers[D.sampIdx.w]),uv,ux,uy).rgb;
        vec3 n=textureGrad(sampler2D(texImages[TerrainRockImage(1)],bindlessSamplers[D.sampIdx.w]),uv,ux,uy).xyz*2.-1.;
        tilt=n.xy/max(n.z,.35);return;
    }
    orm=vec3(1.0,.94,0.0);
    // Adjacent, curved regions share one of two projections at their boundary.
    // Their offsets, turns and scale vary, while all maps use the same transform.
    // No cell edges, object seeds or camera motion can expose a texture seam.
    float region=uv.x*.67+uv.y*.71+.8*sin(uv.x*.59-uv.y*.43);
    int key=int(floor(region));float blend=smoothstep(.18,.82,fract(region));
    vec3 a,b;vec2 na,nb;
    ObjectRockSample(uv,ux,uy,key,a,na);ObjectRockSample(uv,ux,uy,key+1,b,nb);
    colour=mix(a,b,blend);tilt=mix(na,nb,blend);
}
void InitObjectRock()
{
    if(gObjectRockReady)return;
    gObjectRockReady=true;
    if((D.mat.z&MAT_ENHANCED_ROCK)==0u || FL.rockObjects.x<=0.0 ||
       floatBitsToUint(FL.terrainRock.x)==0u || abs(FL.terrainRock.w)<.001)return;
    float fractured=float((D.mat.z&MAT_FRACTURED_ROCK)!=0u);
    vec3 p=vPosW*mix(1./6.,1./5.2,fractured);
    if(fractured>.5){
        p+=.34*sin(p.yzx*.73+sin(p.zxy*.39+vec3(1.7,4.1,2.3)))+.19*sin(p.zxy*.31+p.xyz*.53);
        p+=vec3(17.3,31.1,7.9);
    }
    vec3 dx=dFdx(p),dy=dFdy(p);
    float n2=dot(vNormalW.xyz,vNormalW.xyz);if(n2<1e-8)return;
    vec3 weights=pow(abs(vNormalW.xyz*inversesqrt(n2)),vec3(4.0));
    weights/=max(dot(weights,vec3(1.0)),1e-6);
    float footprint=max(length(dx),length(dy));
    float range=length(vPosW-C.eyePos.xyz);
    float distanceFade=1.0-smoothstep(mix(50.,140.,fractured),mix(140.,300.,fractured),range);
    float filterFade=1.0-smoothstep(.025,.10,footprint);
    vec3 base=Sample(0u).rgb;
    float moss=smoothstep(.06,.25,(base.g-max(base.r,base.b))/max(dot(base,vec3(.3,.59,.11)),.04));
    // Keep mip-filtered stone colour and roughness on distant preview rocks.
    // Fading the whole material exposed flat source colours like plain clay.
    // Only the fine normal detail needs to disappear below pixel size.
    float farTexture=fractured*smoothstep(100.,160.,range);
    gObjectRockAmount=clamp(FL.rockObjects.x,0.0,1.0)*mix(distanceFade*filterFade,1.0,farTexture)*(1.0-.9*moss);
    gObjectRockNormalAmount=gObjectRockAmount*mix(1.0,filterFade,farTexture);
    if(D.terrainAt.w<-.5){
        float snow=smoothstep(.32,.68,min(base.r,min(base.g,base.b)));
        gObjectRockAmount*=1.-snow;gObjectRockNormalAmount*=1.-snow;
    }
    if(gObjectRockAmount<=.001)return;
    vec3 colour=vec3(0.0),orm=vec3(0.0),slope=vec3(0.0);float total=0.0;
    for(int face=0;face<3;++face){
        float weight=weights[face];if(weight<.002)continue;
        vec2 uv=face==0 ? vec2(p.z,-p.y):face==1 ? p.xz:vec2(p.x,-p.y);
        vec2 ux=face==0 ? vec2(dx.z,-dx.y):face==1 ? dx.xz:vec2(dx.x,-dx.y);
        vec2 uy=face==0 ? vec2(dy.z,-dy.y):face==1 ? dy.xz:vec2(dy.x,-dy.y);
        vec3 faceColour,faceOrm;vec2 tilt;
        ObjectRockFace(uv,ux,uy,fractured>.5,faceColour,faceOrm,tilt);
        colour+=weight*faceColour;orm+=weight*faceOrm;
        slope+=weight*(face==0 ? vec3(0.0,-tilt.y,tilt.x):face==1 ? vec3(tilt.x,0.0,tilt.y):vec3(tilt.x,-tilt.y,0.0));
        total+=weight;
    }
    gObjectRockColour=colour/max(total,.001);
    gObjectRockOrm=orm/max(total,.001);
    gObjectRockSlope=slope/max(total,.001);
}
vec3 ObjectRockColour(vec3 colour)
{
    InitObjectRock();if(gObjectRockAmount<=.001)return colour;
    const vec3 luma=vec3(.3,.59,.11);
    float detail=clamp(dot(gObjectRockColour,luma)/max(dot(FL.terrainRock2.rgb,luma),.02),.40,1.90);
    vec3 original=colour*mix(1.0,detail,.75*gObjectRockAmount);
    vec3 tint=clamp(D.terrainAt.xyz,vec3(.12),vec3(.72));
    vec3 stone=gObjectRockColour/max(FL.terrainRock2.rgb,vec3(.06))*tint;
    if((D.mat.z&MAT_FRACTURED_ROCK)!=0u)
        stone*=1.+.065*sin(dot(vPosW,vec3(.021,.013,.017))+sin(dot(vPosW,vec3(.011,-.019,.023))));
    return mix(original,stone,gObjectRockAmount*float((D.mat.z&MAT_FRACTURED_ROCK)!=0u));
}
vec3 ObjectRockNormal(vec3 normal)
{
    InitObjectRock();float len=length(normal);
    if(gObjectRockAmount<=.001 || len<1e-6)return normal;
    vec3 unit=normal/len;
    vec3 tangent=gObjectRockSlope-unit*dot(gObjectRockSlope,unit);
    float strength=mix(.42,.68,float((D.mat.z&MAT_FRACTURED_ROCK)!=0u));
    return normalize(unit+tangent*(strength*gObjectRockNormalAmount*clamp(FL.terrainRock2.w,0.0,2.0)))*len;
}
