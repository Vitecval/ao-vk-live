#ifdef NDEBUG
#undef NDEBUG
#endif
#include "grass_coverage.h"
#include <array>
#include <cassert>
#include <cstdio>
int main() {
    // A clamped terrain atlas: green on the left, a broad tan path through the
    // right edge. The former wrapping/nearest lookup grew grass over that path.
    std::array<uint8_t,512> bits{};
    for (int y=0;y<64;++y) for (int x=0;x<24;++x) {
        int bit=y*64+x;bits[bit>>3]|=uint8_t(1u<<(bit&7));
    }
    using rvk::grass::Coverage;
    for (int i=0;i<100;++i) {
        float v=float(i)/99;
        assert(Coverage(bits.data(),.2f,v,true)==1);
        assert(Coverage(bits.data(),.8f,v,true)==0);
        assert(Coverage(bits.data(),1,v,true)==0);
        assert(Coverage(bits.data(),1.1f,v,true)==0);
    }
    assert(Coverage(bits.data(),1,.5f,false)==.5f);
    // Compare every interpolation boundary and negative/wrapped atlas UVs
    // against the former modulo sampler, using a nonuniform mask.
    for(int i=0;i<512;++i)bits[i]=uint8_t((i*139u)^(i>>2));
    auto reference=[&](float u,float v,bool clamp) {
        const int n=64;float x=u*n-.5f,y=v*n-.5f;
        if(clamp){x=std::clamp(x,0.f,float(n-1));y=std::clamp(y,0.f,float(n-1));}
        else{x-=std::floor((x+.5f)/n)*n;y-=std::floor((y+.5f)/n)*n;}
        int ix=int(std::floor(x)),iy=int(std::floor(y));float fx=x-ix,fy=y-iy;
        auto at=[&](int a,int b){if(clamp){a=std::clamp(a,0,n-1);b=std::clamp(b,0,n-1);}else{a=(a%n+n)%n;b=(b%n+n)%n;}int k=b*n+a;return float((bits[k>>3]>>(k&7))&1);};
        return (at(ix,iy)*(1-fx)+at(ix+1,iy)*fx)*(1-fy)+(at(ix,iy+1)*(1-fx)+at(ix+1,iy+1)*fx)*fy;
    };
    for(bool clamp:{false,true})for(int i=-1024;i<=1024;++i) {
        const float u=i/128.f,v=(i*17%1999)/127.f;
        assert(Coverage(bits.data(),u,v,clamp)==reference(u,v,clamp));
    }
    bits.fill(0);
    for(int y=0;y<64;++y)for(int x=0;x<24;++x){int k=y*64+x;bits[k>>3]|=uint8_t(1u<<(k&7));}
    // A narrow path in a large baked atlas must still be resolved: the RGB
    // thumbnail's 16x16 samples could miss this strip altogether.
    std::array<uint8_t,2048> large;
    large.fill(255);
    for (int y=0;y<128;++y) for (int x=63;x<=64;++x) {
        int bit=y*128+x;large[bit>>3]&=uint8_t(~(1u<<(bit&7)));
    }
    assert(Coverage(large.data(),.5f,.5f,true,128)==0);
    assert(Coverage(large.data(),.4f,.5f,true,128)==1);
    float before=1;
    for (int i=0;i<=100;++i) {
        float c=Coverage(bits.data(),(23.0f+i*.02f)/64,.5f,true);
        assert(c<=before+.00001f);before=c;
    }
    uint8_t green[]={60,106,42},tan[]={150,120,90},black[]={0,0,0},grey[]={100,100,100};
    assert(rvk::grass::Green(green));
    assert(!rvk::grass::Green(tan)&&!rvk::grass::Green(black)&&!rvk::grass::Green(grey));
    uint8_t olive[]={76,79,39};
    assert(!rvk::grass::Green(olive));
    for(uint32_t type:{1010004u,1010016u,1010017u})assert(rvk::grass::SurfaceTexel(olive,type,207100));
    assert(!rvk::grass::SurfaceTexel(olive,1010006,207100));
    assert(!rvk::grass::SurfaceTexel(olive,1010004,207101));
    assert(!rvk::grass::SurfaceTexel(tan,1010004,207100));
    std::puts("Grass coverage: paths stay bare; edges taper; clamp/wrap and dark/grey rejection passed");
}
