// Complementary screen-door intervals retain depth and avoid ghost trunks.
bool TreeFadeHidden(vec4 blend)
{
    if(blend.w<0.5)return false;
    float noise=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(0.06711056,0.00583715))+blend.z*.017));
    return noise<blend.x || noise>=blend.y;
}
