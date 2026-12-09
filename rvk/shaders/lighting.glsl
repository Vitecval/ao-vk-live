// Direct3D 7 lighting equation, shared by the per-vertex (ffp.vert) and per-pixel (ffp.frag) paths.
// Requires constants.glsl and a function float PointShadow(Light l, vec3 posW, vec3 normalW, float nl) (visibility of
// a frame light with a cube shadow map). Accumulates the light terms; the caller combines them with the material colours.

// PBR materials (ffp.frag, D.mat.z & MAT_PBR): set before AccumulateLights. The diffuse terms stay the game's
// (the caller weighs them by 1 - metallic); the specular term is GGX with the material's roughness and F0 instead of
// D3D's Blinn-Phong, lit by each light's diffuse colour (the game's specular colours are mostly black).
bool gPbr = false;
float gPbrAlpha = 0.25;          // GGX alpha (roughness squared, widened by the normal's variance)
vec3 gPbrF0 = vec3(0.04);        // reflectance facing the surface: 4% for non-metals, the albedo for metals
float gPbrSunVisibility = 1.0;   // how much of the sun reaches the pixel, fully (the sun's highlight, see below)

const float kPbrPi = 3.14159265;

// Lighting-space art direction, before the material and tone mapper. Never
// touch interface draws, the sky, or deliberately unlit/emissive labels.
float CyberpunkLighting()
{
    return (C.flags.x & F_HDR)!=0u && (D.mat.z & MAT_SKY)==0u ? FL.cyberpunk.x:0.;
}
vec3 CyberpunkAmbient(vec3 original,vec3 normal)
{
    float amount=CyberpunkLighting();
    if(amount<=0.)return original;
    float up=dot(normal,normal)>1e-8 ? normalize(normal).y:0.;
    float day=clamp(FL.cyberpunk.z,0.,1.);
    // Replace flat fill with cool sky and a small warm ground bounce. Scale
    // existing energy instead of imposing a minimum on dark indoor materials.
    vec3 sky=vec3(.75,.92,1.08)*mix(.38,.68,day)*(.70+.30*max(up,0.));
    // Broad urban roof/sky fill, centred overhead rather than following the
    // sun's azimuth. A diffuse lobe, not a second hard shadow or camera light.
    sky+=vec3(1.08,1.,.90)*(.12*day*(.45+.55*max(up,0.))*step(.99,FL.cyberpunk.w));
    vec3 bounce=vec3(1.,.77,.55)*(.045*(1.-max(up,0.))*day);
    return mix(original,original*(sky+bounce),amount);
}

// GGX / height-correlated Smith / Schlick, times nl, in the game's light units: its Lambert term is albedo x nl
// (no 1 / pi), so the specular BRDF is scaled by pi to match.
vec3 PbrSpecular(vec3 n, vec3 L, vec3 V)
{
    float nl = max(dot(n, L), 0.0);
    if (nl <= 0.0) return vec3(0.0);
    vec3 H = normalize(L + V);
    float nh = max(dot(n, H), 0.0), nv = max(dot(n, V), 1e-4), vh = max(dot(V, H), 0.0);
    float a2 = gPbrAlpha * gPbrAlpha;
    float d = nh * nh * (a2 - 1.0) + 1.0;
    float ndf = a2 / (kPbrPi * d * d);
    float vis = 0.5 / (nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2) + 1e-5);
    float f = pow(1.0 - vh, 5.0);
    vec3 F = gPbrF0 + (1.0 - gPbrF0) * f;
    return F * (ndf * vis * nl * kPbrPi) * FL.windowLife.w;
}

// The split-sum environment term without its lookup table (Karis, "Physically Based Shading on Mobile").
vec3 EnvBrdfApprox(vec3 f0, float roughness, float nv)
{
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022), c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}
void AccumulateLight(Light l, vec3 posW, vec3 normalW, vec3 toEye, float sunScale, float localScale, inout vec3 ambient,
                     inout vec3 diff, inout vec3 spec)
{
    uint type = uint(l.position.w);
    vec3 L;
    float att = 1.0;
    if (type == 3u) {
        L = -normalize(l.direction.xyz);
        att = sunScale;                          // shadowed sunlight (1 = unshadowed)
        // Only the actual outdoor sun: stronger warm-neutral daylight, still
        // Lambert-shaped by the surface and shadowed by the existing maps.
        // Effect directionals, studio lights and the sky dome are untouched.
        float sunny = FL.windowLife.z * (1.0 - FL.rainNear.y);
        if (sunny > 0.0 && (D.mat.z & MAT_SKY) == 0u &&
            dot(L, FL.sunTrue.xyz) > .99) {
            float energy = dot(l.diffuse.rgb, vec3(.3,.59,.11));
            vec3 daylight = vec3(1.025,1.0,.94) * min(max(energy,.95),energy*2.25);
            daylight=mix(daylight,FL.areaSun.rgb*min(max(energy,.95),energy*2.25),FL.areaSky.w);
            vec3 original = l.diffuse.rgb;
            l.diffuse.rgb = mix(original, daylight, sunny);
            l.specular.rgb *= mix(vec3(1.0), daylight / max(original,vec3(.04)), sunny);
        }
        // Inferno also supplies four orange directional fill lights. Keep
        // their direction and energy, but soften their pervasive tint; local
        // lava and lamps below retain their source colour and falloff.
        if(abs(FL.areaSun.w-8.)<.1 && (D.mat.z & MAT_SKY)==0u) {
            float amount=.85*clamp(FL.areaSky.w/.6,0.,1.);
            l.diffuse.rgb=mix(l.diffuse.rgb,vec3(dot(l.diffuse.rgb,vec3(.3,.59,.11))),amount);
            l.ambient.rgb=mix(l.ambient.rgb,vec3(dot(l.ambient.rgb,vec3(.3,.59,.11))),amount);
        }
    } else {
        vec3 d = l.position.xyz - posW;
        float dist = length(d);
        if (dist > l.direction.w) return;
        L = d / max(dist, 1e-6);
        float denom = l.atten.x + l.atten.y * dist + l.atten.z * dist * dist;
        att = (denom > 0.0 ? 1.0 / denom : 1.0) * localScale;
        // D3D cuts lights off at their range. Per vertex the cut-off is smeared over the triangles; per
        // pixel it would draw a hard circle, so fade the light out towards its range instead.
        if ((C.flags.x & F_PERPIXEL) != 0u) {
            float r = dist / max(l.direction.w, 1e-6);
            float w = clamp(1.0 - r * r * r * r, 0.0, 1.0);
            att *= w * w;
        }
        if (type == 2u) {
            float rho = dot(-L, normalize(l.direction.xyz));
            if (rho <= l.spot.y) att = 0.0;
            else if (rho < l.spot.x)
                att *= pow(clamp((rho - l.spot.y) / max(l.spot.x - l.spot.y, 1e-6), 0.0, 1.0), l.atten.w);
        }
    }
    float cyber=CyberpunkLighting();
    if(cyber>0.) {
        if(type==3u) {
            bool key=dot(L,FL.sunTrue.xyz)>.99;
            vec3 tint=key ? mix(vec3(.78,.90,1.12),vec3(1.20,1.075,.88),FL.cyberpunk.z)
                          : vec3(.72,.84,1.0);
            l.diffuse.rgb*=mix(vec3(1.),tint,cyber);
            l.specular.rgb*=mix(vec3(1.),tint,cyber);
            l.ambient.rgb=CyberpunkAmbient(l.ambient.rgb,normalW);
        }
    }
    ambient += att * l.ambient.rgb;
    float nl = max(dot(normalW, L), 0.0);
    // A sandstorm (FL.windFrame.z = k): the dust takes k of the sun's direct light - what is left keeps its direction,
    // shadows and highlights - and spreads most of it (0.85; the rest lost) as soft light from all round: on the land
    // as on level ground (its light per area: the sun's height), a little less on steep sides, in shadow alike. So a
    // low sun no longer lights the dunes' crests bright over dark lee slopes, and shadows fade in the thick of a
    // storm (the user). Level ground about as before.
    // (With the sand fog - FL.windFrame.w - k is what the storm's column lets by on the sun's way, as for the sun's
    // disc behind the fog, and what gets through is reddened as the disc is: the land lit by the same weak red sun
    // the sky shows - the user: the peaks bright under a dark storm sky.)
    vec3 spread = vec3(0.0), direct = vec3(1.0);
    if (type == 3u && FL.windFrame.z > 0.0) {
        float k = FL.windFrame.z;
        spread = (0.85 * k * max(L.y, 0.0) * (0.6 + 0.4 * max(normalW.y, 0.0))) * l.diffuse.rgb;
        direct = FL.windFrame.w > 0.5 ? pow(vec3(max(1.0 - k, 1e-4)), vec3(0.8, 1.0, 1.25)) : vec3(1.0 - k);
    }
    // A thunderstorm (FL.rainNear.y): its deck takes most of the sun's direct light, a little of it coming down soft
    // from all round - the land under a storm dark, no sharp shadows (the user). (That little a quarter of what it
    // takes, more on what faces up: with the ambient - the storm's sky, a quarter under a full storm, rvk draw.cpp - a
    // lit thing keeps about a quarter of its light, as the ground; at a half it stood out light - user, 2026-10-19.)
    if (type == 3u && FL.rainNear.y > 0.0) {
        float k = kStormSunTaken * FL.rainNear.y;
        spread += (0.25 * k * max(L.y, 0.0) * (0.5 + 0.5 * max(normalW.y, 0.0))) * l.diffuse.rgb;
        direct *= 1.0 - k;
    }
    if (l.spot.z > 0.0 && nl > 0.0 && att > 0.0)
        att *= PointShadow(l, posW, normalW, nl);   // shadows take the light's diffuse and specular, not its ambient
    diff += att * nl * l.diffuse.rgb * direct + spread;
    if (gPbr) {
        // The sun's highlight is shadowed fully (sunScale keeps part of the sunlight in full shadow - baked-looking
        // shade - but a highlight has none to keep) and fades as the sun nears the horizon: a low sun's highlight at
        // grazing angles is the brightest there is, on surfaces its long shadows (beyond the cascades) should cover.
        float a = type == 3u ? gPbrSunVisibility * smoothstep(0.03, 0.25, L.y) : att;
        if (nl > 0.0 && a > 0.0)
            spec += a * l.diffuse.rgb * direct * PbrSpecular(normalize(normalW), L, toEye);
    } else if ((C.flags.x & F_SPECULAR) != 0u && nl > 0.0) {
        float nh = max(dot(normalW, normalize(L + toEye)), 0.0);
        spec += att * pow(nh, C.misc.x) * l.specular.rgb * direct * FL.windowLife.w;
    }
}

// RVK_PbrDebug 11 (ffp_main.glsl): the frame lights the loop below tests at the pixel (after the draw's mask and the
// light grid's cell) and those whose range reaches it.
uint gLightsTested = 0u, gLightsReaching = 0u;

// The frame lights (light override) go to diffLocal / specLocal, so they can light beyond the game's clamp.
void AccumulateLights(vec3 posW, vec3 normalW, float sunScale, float localScale, inout vec3 ambient, inout vec3 diff,
                      inout vec3 spec, inout vec3 diffLocal, inout vec3 specLocal)
{
    vec3 toEye = (C.flags.x & F_LOCALVIEWER) != 0u || gPbr ? normalize(C.eyePos.xyz - posW) : -C.eyeDir.xyz;
    for(int i=0;i<int(FL.shipLightConfig.x);++i) {
        vec3 delta=FL.shipLightPos[i].xyz-posW;float distanceToLight=length(delta);
        float falloff=max(0.,1.-distanceToLight/FL.shipLightPos[i].w);
        float facing=max(0.,dot(normalW,delta/max(distanceToLight,.001)));
        diffLocal+=FL.shipLightColour[i].rgb*(falloff*falloff*facing*localScale);
    }
    // Outdoor sky irradiance: a blue hemisphere above, less on vertical faces
    // and undersides. Supply only what the game's ambient does not already
    // contain. It is material light, never a screen-space exposure/gamma lift.
    float daylight=clamp(FL.windowLife.z,0.0,1.0);
    if(daylight>0.0 && (D.mat.z & MAT_SKY)==0u) {
        float up=dot(normalW,normalW)>1e-8 ? normalize(normalW).y : 0.0;
        float ambientLuma=dot(C.ambient.rgb,vec3(.3,.59,.11));
        float irradiance=(.16+.14*max(up,0.0))*(1.0-.85*FL.rainNear.y);
        irradiance=mix(irradiance,dot(RegionalIrradiance(normalW),vec3(.3,.59,.11)),RegionalLighting());
        float missing=max(irradiance-ambientLuma,0.0);
        vec3 skyColour=vec3(.72,.86,1.0);
        if(FL.skyUp.w>.5) {
            vec3 sky=max(FL.skyUp.rgb,vec3(0.0));
            float luma=dot(sky,vec3(.3,.59,.11));
            if(luma>1e-4) skyColour=clamp(sky/luma,vec3(.55),vec3(1.45));
        }
        if(abs(FL.areaSun.w-8.)<.1)
            skyColour=mix(skyColour,vec3(.98,1.,1.02),clamp(FL.areaSky.w/.6,0.,1.));
        ambient+=skyColour*(daylight*missing)*(1.-CyberpunkLighting());
        skyColour=mix(skyColour,skyColour*FL.areaSky.rgb,FL.areaSky.w);
        // Retail ICC supplies ambient 0x7e, above the floor above: that floor
        // supplied no sky light at all to its vertical facades. Add a bounded
        // hemisphere/bounce lobe to sides, not more exposure on sunlit floors.
        // Both still multiply the material and its occlusion; black paint stays
        // black. Undersides get only the small, warm reflected-ground term.
        float side=1.0-clamp(up*up,0.0,1.0);
        vec3 groundColour=mix(vec3(.95,.89,.78),FL.areaGround.rgb,FL.areaSky.w);
        vec3 bounce=skyColour*(.10*side)+groundColour*(.035*(1.0-up)*.5);
        bounce+=skyColour*FL.areaGround.w*side;
        // Reflected energy follows the zone's ambient, rather than imposing a
        // second lighting floor on deliberately dim/near-black materials.
        ambient+=bounce*(daylight*clamp(2.0*ambientLuma,0.0,1.0)*(1.0-.85*FL.rainNear.y))*(1.-CyberpunkLighting());
    }
    for (uint i = 0u; i < C.lightInfo.x; ++i)
        AccumulateLight(C.lights[i], posW, normalW, toEye, sunScale, localScale, ambient, diff, spec);
    // Only the frame lights whose range reaches the draw's bounding box (the CPU's mask): most draws have none or a
    // few of the 64.
    // ... and of those, only the ones reaching the pixel's own cell of the frame's light grid (rvk LightGridLights): a
    // big draw's box takes in most of the lights.
    uvec2 cellMask = uvec2(0xFFFFFFFFu);
    const uint gridSlot = floatBitsToUint(FL.pick.y);
    if ((C.flags.x & F_LIGHTOVERRIDE) != 0u && (gridSlot & 0xFFFFFu) != 0u) {
        cellMask = uvec2(floatBitsToUint(FL.pick.z), floatBitsToUint(FL.pick.w));   // (too large for it: everywhere)
        const ivec2 cell = ivec2(floor((posW.xz - FL.lightGrid.xy) / 16.0));
        if (all(greaterThanEqual(cell, ivec2(0))) && all(lessThan(cell, ivec2(FL.lightGrid.zw)))) {
            const int i = cell.y * int(FL.lightGrid.z) + cell.x;
            const ivec2 at = ivec2((i % 256) * 2, i / 256);
            for (int w = 0; w < 2; ++w) {
                const uvec4 b = uvec4(texelFetch(sampler2D(texImages[(gridSlot & 0xFFFFFu) - 1u],
                                                           bindlessSamplers[(gridSlot >> 20) & 0xFFu]),
                                                 at + ivec2(w, 0), 0) * 255.0 + 0.5);
                cellMask[w] |= b.b | b.g << 8 | b.r << 16 | b.a << 24;
            }
        }
    }
    if ((C.flags.x & F_LIGHTOVERRIDE) != 0u)
        for (uint word = 0u; word < 2u; ++word) {
            uint mask = D.lightMask[word] & cellMask[word];
            while (mask != 0u) {
                uint i = word * 32u + uint(findLSB(mask));
                mask &= mask - 1u;
                if (i + 1u == C.lightInfo.z)     // a character's own light doesn't light the character
                    continue;
                // Characters aren't shadowed by the lights characters carry (ambient.w = 1): a crowd's lights sit at
                // head height a unit or less from the next body, the cube trails it by a frame, and that close the
                // body's own jaw, arms and wings threw sharp patches across it, jumping as everyone moved.
                Light l = FL.lights[i];
                if (FL.pbr2.x > 10.5) {
                    ++gLightsTested;
                    if (distance(l.position.xyz, posW) <= l.direction.w) ++gLightsReaching;
                }
                if ((C.flags.x & F_CHARACTER) != 0u && l.ambient.w > 0.5) l.spot.z = 0.0;
                AccumulateLight(l, posW, normalW, toEye, sunScale, localScale, ambient, diffLocal, specLocal);
            }
        }
}
