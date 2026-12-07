// Sky-only volume: deterministic samples, no temporal noise, shadows or exposure inputs.
float FairDensity(vec3 p) {
    float height=smoothstep(0.,.18,p.y)*(1.-smoothstep(.55,1.2,p.y));
    vec3 q=p*vec3(1.,1.2,1.);
    float mass=Noise3(q*.85)*.65+Noise3(q*1.9+7.1)*.35;
    float billow=.48*Noise3(q*5.4+13.7)+.30*Noise3(q*11.1+31.4)+.15*Noise3(q*23.3+8.6)+.07*Noise3(q*47.1+21.);
    float night=clamp(P.sky3.y,0.,1.)*(1.-P.moonLook.z);
    // Smaller, irregular banks with eroded edges instead of broad painted blobs.
    return max(mass-mix(.46,.43,P.auroraColour.w)-night*.105-(1.-height)*.25-(1.-billow)*.19,0.)*height*6.;
}

vec4 FairClouds(vec3 ray) {
    if(P.view.w<.5 || ray.y<=0.)return vec4(0.);
    float clock=P.night.y*6.2831853/7200.;
    vec3 drift=vec3(cos(clock),0.,sin(clock))*2.8+vec3(P.sky3.x*.013,0.,3.7);
    // Intersect a curved shell: clamping elevation repeats one cloud column down the horizon.
    const float radius=80.,base=1.4,top=2.6;
    float up=radius*ray.y;
    float start=-up+sqrt(up*up+2.*radius*base+base*base);
    float end=-up+sqrt(up*up+2.*radius*top+top*top),stepLength=(end-start)/48.;
    vec3 sun=normalize(P.sky2.xyz),lightDir=normalize(vec3(sun.x,max(sun.y,.18),sun.z));
    float day=max(1.-P.sky3.y,.82*P.auroraColour.w),sunset=(1.-smoothstep(.03,.32,abs(sun.y)))*day;
    vec3 ambient=mix(vec3(.012,.019,.031),vec3(.28,.33,.40),day);
    vec3 sunlight=mix(vec3(.055,.067,.09),mix(vec3(1.04,1.02,.98),vec3(1.18,.78,.53),sunset*.8),day);
    float silver=pow(max(dot(ray,sun),0.),12.);
    vec3 colour=vec3(0.);float through=1.;
    for(int i=0;i<48;++i) {
        float t=start+(float(i)+.5)*stepLength;
        vec3 at=ray*t;
        float height=length(at+vec3(0.,radius,0.))-radius-base;
        vec3 p=vec3(at.x,height,at.z)+vec3(drift.x,0.,drift.z);
        float density=FairDensity(p);
        if(density>.001) {
            float shadow=FairDensity(p+lightDir*.20)*.22+FairDensity(p+lightDir*.52)*.34+FairDensity(p+lightDir*1.05)*.44;
            float lit=exp(-shadow*3.1);
            float alpha=1.-exp(-density*stepLength*3.2);
            vec3 scattering=ambient+sunlight*(lit*.78+silver*.35*exp(-shadow));
            colour+=through*alpha*scattering;through*=1.-alpha;
            if(through<.015)break;
        }
    }
    float alpha=1.-through;
    if(alpha<.001)return vec4(0.);
    float haze=1.-exp(-start*.065);
    vec3 hazeColour=mix(vec3(.012,.020,.034),vec3(.57,.64,.73),day);
    colour=mix(colour/alpha,hazeColour,haze*.6);
    return vec4(colour,alpha*smoothstep(0.,.065,ray.y)*mix(.65,1.,smoothstep(.02,.20,ray.y))*mix(1.,.18,clamp(P.sky3.y,0.,1.)*(1.-P.moonLook.z)));
}

// Revision 39's smooth hull and engine pods, restored from the prior shader.
float CraftEllipsoid(vec3 origin,vec3 ray,vec3 centre,vec3 size,out vec3 normal) {
    vec3 o=(origin-centre)/size,d=ray/size;
    float a=dot(d,d),b=dot(o,d),disc=b*b-a*(dot(o,o)-1.);
    normal=vec3(0.,1.,0.);
    if(disc<0.)return 1e20;
    float t=(-b-sqrt(disc))/a;
    if(t<=0.)return 1e20;
    normal=normalize((o+d*t)/size);
    return t;
}
vec3 SkyTraffic(vec3 background,vec3 ray) {
    if(P.sky2.w<.5 || ray.y<.035)return background;
    int routes=P.sky2.w>1.5 ? 12:8;
    bool events=P.sky3.z>.5;
    int count=routes+(events?1:0);
    float day=1.-P.sky3.y,nearest=1e20;
    vec3 result=background;
    for(int i=0;i<count;++i) {
        float index=float(i),seed=index*1.618+P.sky3.x*.007;
        bool launch=i==routes;
        float period=720./float(1+i%4),phase=fract(P.night.y/period+fract(seed*.37));
        float presence=smoothstep(0.,.06,phase)*(1.-smoothstep(.68,.78,phase));
        float angle=index*6.2831853/float(routes)+P.sky3.x*.031+P.night.y*6.2831853/period*(i%2==0 ? 1.:-1.);
        float altitude=.12+.40*fract(seed*.731)+.035*sin(phase*6.2831853+seed);
        float launchTime=mod(P.night.y+mod(P.sky3.x*17.,900.),900.);
        if(launch){
            presence=smoothstep(0.,2.,launchTime)*(1.-smoothstep(22.,28.,launchTime));
            angle=P.sky3.x*.027+1.7;altitude=.045+launchTime*launchTime*.0014;
        }
        if(presence<.001)continue;
        vec3 centre=normalize(vec3(cos(angle),altitude,sin(angle)))*(1450.+index*87.+(launch?launchTime*35.:0.));
        float hullLength=i%4==0 ? 135.:i%3==0 ? 80.:50.;
        if(launch)hullLength=42.;
        if(dot(ray,normalize(centre))<.990)continue;
        vec3 forward=vec3(-sin(angle),0.,cos(angle)),side=vec3(cos(angle),0.,sin(angle));
        vec3 origin=vec3(dot(-centre,forward),-centre.y,dot(-centre,side));
        vec3 direction=vec3(dot(ray,forward),ray.y,dot(ray,side));
        vec3 normal,n;
        float t=CraftEllipsoid(origin,direction,vec3(0.),hullLength*vec3(1.,.12,.37),normal);
        float bridge=CraftEllipsoid(origin,direction,hullLength*vec3(.13,.11,0.),hullLength*vec3(.42,.14,.21),n);
        bool cabin=bridge<t;
        if(cabin){t=bridge;normal=n;}
        if(i%3!=2)for(int pod=0;pod<2;++pod) {
            float engine=CraftEllipsoid(origin,direction,hullLength*vec3(-.20,-.035,(pod==0 ? -1.:1.)*.35),hullLength*vec3(.65,.045,.17),n);
            if(engine<t){t=engine;normal=n;cabin=false;}
        }
        if(t<nearest) {
            nearest=t;
            vec3 at=origin+direction*t;
            vec3 sun=normalize(vec3(dot(P.sky2.xyz,forward),P.sky2.y,dot(P.sky2.xyz,side)));
            float windows=(1.-smoothstep(.5,1.8,abs(at.y-hullLength*.035)))*step(.35,fract(at.x*.37));
            if(cabin)windows=max(windows,(1.-smoothstep(.25,1.,abs(at.y-hullLength*.15)))*step(.4,fract(at.x*.41)));
            float panel=.86+.14*step(.18,fract(at.x*.13));
            vec3 hull=vec3(.12,.16,.21)*mix(.21,.65+.9*max(dot(normal,sun),0.),day)*panel;
            hull+=vec3(.025,.34,.62)*windows*mix(1.4,.55,day);
            result=mix(result,hull,presence);
        }
        for(int lamp=0;lamp<3;++lamp) {
            vec3 local=lamp<2 ? vec3(-hullLength*.72,0.,(lamp==0 ? -1.:1.)*hullLength*.35):vec3(hullLength*.21,hullLength*.24,0.);
            vec3 pos=centre+forward*local.x+vec3(0.,local.y,0.)+side*local.z;
            float angular=length(cross(ray,normalize(pos)));
            float radius=lamp<2 ? .00095:.00065;
            float pulse=lamp==2 ? mix(.08,1.,step(.88,fract(P.night.y*.65+index*.27))):1.;
            vec3 colour=lamp==0?vec3(1.,.035,.018):lamp==1?vec3(.025,.75,.10):vec3(.85,.92,1.);
            result+=colour*exp(-angular*angular/(radius*radius))*pulse*mix(1.1,.55,day)*presence;
        }
    }
    return result;
}

vec3 SkyBirds(vec3 background,vec3 ray) {
    if(P.sky3.z<.5 || ray.y<.04 || P.sky3.y>.72 || P.moonLook.z>.55)return background;
    float clock=P.night.y,zone=P.sky3.x;
    float shifted=clock+mod(zone*13.,240.),slot=mod(floor(shifted/240.),30.);
    float phase=mod(shifted,240.);
    float shown=smoothstep(0.,3.,phase)*(1.-smoothstep(20.,25.,phase));
    if(shown<.001)return background;
    float angle=zone*.019+slot*2.399+phase*.022;
    vec3 centre=normalize(vec3(cos(angle),.19+.13*fract(zone*.173+slot*.37),sin(angle)));
    if(dot(ray,centre)<.985)return background;
    vec3 right=normalize(cross(vec3(0,1,0),centre)),up=cross(centre,right);
    vec2 q=vec2(dot(ray,right),dot(ray,up));
    float coverage=0.,pixel=max(length(fwidth(q)),.0001);
    for(int i=0;i<9;++i) {
        float n=float(i),side=i%2==0?1.:-1.,rank=ceil(n*.5);
        vec2 at=vec2(side*rank*.009,-rank*.004+.001*sin(clock*2.1+n));
        vec2 p=(q-at)/(.0023+.00025*fract(n*.37));
        float flap=.18+.55*sin(clock*5.5+n*1.3);
        float wing=abs(p.y-flap*abs(p.x));
        float mask=(1.-smoothstep(.65,1.05,abs(p.x)))*(1.-smoothstep(.12,.12+pixel/.0023,wing));
        coverage=max(coverage,mask);
    }
    return mix(background,vec3(.025,.031,.036),coverage*shown*(1.-P.sky3.y));
}
