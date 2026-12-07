#include "rvk/fractured_rock.h"
#include <cassert>
#include <map>
#include <tuple>
#include <cstdio>
#include <limits>
using namespace rvk::rocks::clusters;
using namespace rvk::rocks::fractured;
unsigned components(const Surface& t){
    std::vector<bool> seen(t.p.size());unsigned count=0;
    for(uint32_t start=0;start<t.p.size();++start)if(!seen[start]){
        ++count;std::vector<uint32_t> stack{start};seen[start]=true;
        while(!stack.empty()){const auto i=stack.back();stack.pop_back();for(auto j:t.adjacent[i])if(!seen[j]){seen[j]=true;stack.push_back(j);}}
    }
    return count;
}
void valid(const Mesh& m,bool closed,uint32_t sourceCount){
    assert(m.blocks==1 && m.vertices.size()<=65000 && m.indices.size()<=18000 && m.colours.size()==m.vertices.size());
    const auto t=Topology(m);assert(components(t)==1);
    std::map<uint64_t,int> edges;
    for(size_t i=0;i<m.indices.size();i+=3)for(unsigned k=0;k<3;++k){
        assert(m.indices[i+k]<m.vertices.size());
        const auto a=t.owner[m.indices[i+k]],b=t.owner[m.indices[i+(k+1)%3]];
        assert(a!=b);++edges[rvk::rocks::Edge(a,b)];
    }
    unsigned open=0;for(const auto& [edge,n]:edges){assert(n==1||n==2);open+=n==1;}
    assert(closed?open==0:open>0);
    for(size_t i=0;i<m.vertices.size();++i){
        const auto& v=m.vertices[i];for(float f:{v.x,v.y,v.z,v.nx,v.ny,v.nz,v.u,v.v})assert(std::isfinite(f));
        assert(v.nx*v.nx+v.ny*v.ny+v.nz*v.nz>.9f);
        float sum=0;for(unsigned k=0;k<3;++k){assert(m.colours[i].source[k]<sourceCount && m.colours[i].weight[k]>=0);sum+=m.colours[i].weight[k];}
        assert(std::abs(sum-1)<1e-5f);
    }
}
int main(){
    Part wall;face(wall,{{-15,0,0},{-15,30,0},{15,30,0},{15,0,0}},1,1);
    auto source=[](Part& p){return Source{p.v.data(),p.ix.data(),uint32_t(p.v.size()),uint32_t(p.ix.size()),sizeof(Vertex),0,12,28,4,1,1,{0,1,0}};};
    auto s=source(wall);auto first=Build(s),again=Build(s);valid(first,false,uint32_t(wall.v.size()));assert(first.cliff);
    assert(first.vertices.size()==again.vertices.size() && first.indices==again.indices);
    assert(std::memcmp(first.vertices.data(),again.vertices.data(),first.vertices.size()*sizeof(Vertex))==0);
    const auto topology=Topology(first);
    float depth=0;for(size_t i=0;i<topology.p.size();++i){
        auto p=topology.p[i];depth=std::max(depth,std::abs(p.z));
        if(topology.border[i])assert(p.z==0 && (std::abs(p.x)==15 || p.y==0 || p.y==30));
        assert(p.x>=-15 && p.x<=15 && p.y>=0 && p.y<=30);
    }
    assert(depth>.03f && depth<1.f);
    Model boulder;rock(boulder,{0,0,0},{1.5f,1.1f,1.3f},123,false,0,false);
    auto small=Build(source(boulder.stone));valid(small,true,uint32_t(boulder.stone.v.size()));assert(!small.cliff);
    Mesh original;original.vertices=boulder.stone.v;original.indices=boulder.stone.ix;const auto originalTopology=Topology(original);
    for(size_t i=0;i<original.vertices.size();++i)if(originalTopology.walk[originalTopology.owner[i]]){
        const auto& a=original.vertices[i];const auto& b=small.vertices[i];assert(a.x==b.x && a.y==b.y && a.z==b.z);
    }
    auto farSource=source(boulder.stone);farSource.distant=true;auto far=Build(farSource);valid(far,true,uint32_t(boulder.stone.v.size()));assert(far.indices.size()<=6000);
    auto crowdedSource=source(wall);crowdedSource.triangleBudget=2000;auto crowded=Build(crowdedSource);
    valid(crowded,false,uint32_t(wall.v.size()));assert(crowded.indices.size()<=6000 && crowded.indices.size()<first.indices.size());
    auto crowdedBoulder=source(boulder.stone);crowdedBoulder.triangleBudget=2000;valid(Build(crowdedBoulder),true,uint32_t(boulder.stone.v.size()));
    for(unsigned seed=0;seed<32;++seed){s.seed=seed;valid(Build(s),false,uint32_t(wall.v.size()));auto b=source(boulder.stone);b.seed=seed;valid(Build(b),true,uint32_t(boulder.stone.v.size()));}
    s.seed=71;auto different=Build(s);assert(std::memcmp(first.vertices.data(),different.vertices.data(),first.vertices.size()*sizeof(Vertex))!=0);
    auto invalid=source(wall);invalid.up={0,0,0};assert(Build(invalid).vertices.empty());invalid=source(wall);invalid.scale=0;assert(Build(invalid).vertices.empty());
    Part broken=wall;broken.v[0].x=std::numeric_limits<float>::infinity();assert(Build(source(broken)).vertices.empty());
    // Save an actual closed source and its continuous result for native render fixtures.
    FILE* f=std::fopen("solid-boulder.bin","wb");
    if(f){uint32_t counts[]={uint32_t(boulder.stone.v.size()),uint32_t(boulder.stone.ix.size())};std::fwrite(counts,4,2,f);std::fwrite(boulder.stone.v.data(),sizeof(Vertex),counts[0],f);std::fwrite(boulder.stone.ix.data(),2,counts[1],f);std::fclose(f);}
    std::puts("Solid rocks passed: one connected surface, closed boulders, exact wall joins, finite normals, preserved colour references and bounded geometry");
}
