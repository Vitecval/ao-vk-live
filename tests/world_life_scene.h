// Small real terrain/water API fixture. No fabricated habitat emitters.
int g_worldShoreTest=0;
void RunWorldShoreTest(Device& dev,int frames,const std::string& shot)
{
    dev.SetHdr(true);dev.SetSkyPlayfield(655);dev.SetKnob(Knob::AmbientMotes,0);
    dev.SetDarkness(0,0);Device::WaterParams wp;wp.waves=0;dev.SetWaterParams(wp);
    const uint32_t grey=0xFF64705A,light=0xFF707070;
    auto* ground=dev.CreateTexture(1,1,&grey);auto* map=dev.CreateTexture(1,1,&light);
    struct V{float x,y,z,nx,ny,nz,u,v,s,t;};std::vector<V> vertices;
    auto make=[](float x,float z){return V{x,-.32f+(x-1.3f)*.35f,z,-.33f,.944f,0,x*.1f,z*.1f,(x+16)/32.f,(z+12)/44.f};};
    for(int z=-12;z<32;z+=4)for(int x=-16;x<16;x+=4){
        const V q[]={make(float(x),float(z)),make(float(x+4),float(z)),make(float(x),float(z+4)),make(float(x+4),float(z+4))};
        for(int c:{0,2,1,1,2,3})vertices.push_back(q[c]);
    }
    const float shift=g_worldShoreTest==2?80.f:0.f;
    const Device::WaterVertex water[]={{{-12+shift,0,-4},0xFF345A68},{{3+shift,0,-4},0xFF345A68},{{-12+shift,0,26},0xFF345A68},{{3+shift,0,26},0xFF345A68}};
    const uint16_t ix[]={0,2,1,1,2,3};
    for(int frame=0;frame<frames;++frame){
        if(frame==frames-1){dev.RequestScreenshot(shot);dev.RequestFrameDump("world-shore.txt",1);}
        dev.BeginFrame();dev.SetViewport({0,0,g_width,g_height,0,1});dev.Clear(CLEAR_TARGET|CLEAR_ZBUFFER,0xFF3C4B58,1);
        dev.SetTransform(View,LookAtLH({0,2,-9},{1,0,8},{0,1,0}));
        dev.SetTransform(Projection,PerspectiveLH(kPi/3,float(g_width)/g_height,.1f,200));dev.SetTransform(World,Identity());
        dev.SetRenderState(RS_CULLMODE,CULL_NONE);dev.SetRenderState(RS_LIGHTING,0);dev.SetRenderState(RS_ZENABLE,1);dev.SetRenderState(RS_ZWRITEENABLE,1);dev.SetRenderState(RS_ZFUNC,CMP_LESSEQUAL);
        dev.SetRenderState(RS_ALPHABLENDENABLE,0);dev.SetRenderState(RS_ALPHATESTENABLE,0);dev.SetRenderState(RS_AMBIENT,0xFF808080);
        dev.SetTextureStageState(0,TSS_COLOROP,TOP_SELECTARG1);dev.SetTextureStageState(0,TSS_COLORARG1,TA_TEXTURE);dev.SetTextureStageState(0,TSS_TEXCOORDINDEX,1);
        dev.SetTextureStageState(1,TSS_COLOROP,TOP_MODULATE);dev.SetTextureStageState(1,TSS_COLORARG1,TA_TEXTURE);dev.SetTextureStageState(1,TSS_COLORARG2,TA_CURRENT);dev.SetTextureStageState(1,TSS_TEXCOORDINDEX,0);
        dev.SetTexture(0,map);dev.SetTexture(1,ground);dev.SetDrawVisual(uint32_t(VisualKind::Terrain),"AnarchyGround_t");
        dev.DrawPrimitive(TriangleList,FVF_XYZ|FVF_NORMAL|(2u<<8),vertices.data(),uint32_t(vertices.size()));dev.SetDrawVisual(0,nullptr);
        dev.SetTextureStageState(1,TSS_COLOROP,TOP_DISABLE);dev.SetTexture(1,nullptr);
        if(g_worldShoreTest!=3)dev.DrawWater(water,4,ix,6);
        dev.EndFrame();
    }
    dev.DestroyTexture(ground);dev.DestroyTexture(map);
}
