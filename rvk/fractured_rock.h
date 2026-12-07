#pragma once
#include "rock_clusters.h"
#include "rock_topology.h"
#include <array>
#include <queue>

namespace rvk::rocks::fractured {
using namespace clusters;
struct Colour {uint32_t source[3];float weight[3];};
struct Mesh {std::vector<Vertex> vertices;std::vector<uint16_t> indices;std::vector<Colour> colours;uint32_t blocks=0,sourceComponents=0,components=0;bool cliff=false;};
struct Source {const void* vertices;const uint16_t* indices;uint32_t verticesCount,indicesCount,stride,positionOffset;int normalOffset,uvOffset;uint32_t primitive,seed;float scale;P up;bool distant=false;float relief=.5f;uint32_t triangleBudget=6000;};

// Refine the original connected surface, without appended shells or outcrops.
struct Surface {
    std::vector<uint32_t> owner;
    std::vector<P> p,normal;
    std::vector<std::vector<uint32_t>> adjacent;
    std::vector<bool> border,walk;
};
inline Surface Topology(const Mesh& m,P up={0,1,0}){
    Surface t;std::unordered_map<rvk::rocks::Position,uint32_t,rvk::rocks::Hash> welded;
    for(const auto& v:m.vertices){
        const rvk::rocks::Position key{int64_t(std::llround(double(v.x)*100000)),int64_t(std::llround(double(v.y)*100000)),int64_t(std::llround(double(v.z)*100000))};
        const auto [it,created]=welded.emplace(key,uint32_t(welded.size()));t.owner.push_back(it->second);
        if(created){t.p.push_back({v.x,v.y,v.z});t.normal.push_back({});}
    }
    t.adjacent.resize(t.p.size());t.border.resize(t.p.size());t.walk.resize(t.p.size());
    std::unordered_map<uint64_t,unsigned> edges;
    for(size_t i=0;i<m.indices.size();i+=3){
        uint32_t ids[3];P supplied{};
        for(unsigned k=0;k<3;++k){const auto id=m.indices[i+k];ids[k]=t.owner[id];const auto& v=m.vertices[id];supplied=add(supplied,{v.nx,v.ny,v.nz});}
        P n=cross(sub(t.p[ids[1]],t.p[ids[0]]),sub(t.p[ids[2]],t.p[ids[0]]));if(dot(n,supplied)<0)n=mul(n,-1);
        if(dot(unit(n),up)>.65f)for(auto id:ids)t.walk[id]=true;
        for(unsigned k=0;k<3;++k){t.normal[ids[k]]=add(t.normal[ids[k]],n);const auto a=ids[k],b=ids[(k+1)%3];
            if(a!=b){++edges[rvk::rocks::Edge(a,b)];t.adjacent[a].push_back(b);t.adjacent[b].push_back(a);}}
    }
    for(const auto& [edge,count]:edges)if(count!=2){t.border[uint32_t(edge>>32)]=true;t.border[uint32_t(edge)]=true;}
    for(auto& neighbours:t.adjacent){std::sort(neighbours.begin(),neighbours.end());neighbours.erase(std::unique(neighbours.begin(),neighbours.end()),neighbours.end());}
    for(auto& n:t.normal)n=unit(n);
    for(size_t i=0;i<m.vertices.size();++i)if(dot(t.normal[t.owner[i]],t.normal[t.owner[i]])<.5f){const auto& v=m.vertices[i];t.normal[t.owner[i]]=unit({v.nx,v.ny,v.nz});}
    return t;
}
inline void Relax(Mesh& m,P up,float floor,float scale){
    auto t=Topology(m,up);auto next=t.p;
    for(size_t i=0;i<t.p.size();++i){
        if(t.border[i] || t.walk[i] || t.adjacent[i].empty())continue;
        const float foot=std::clamp((dot(t.p[i],up)-floor)*scale/.18f,0.f,1.f);
        P average{};for(auto j:t.adjacent[i])average=add(average,t.p[j]);average=mul(average,1.f/float(t.adjacent[i].size()));
        next[i]=add(t.p[i],mul(sub(average,t.p[i]),.32f*foot));
    }
    for(size_t i=0;i<m.vertices.size();++i){auto& v=m.vertices[i];const auto p=next[t.owner[i]];v.x=p.x;v.y=p.y;v.z=p.z;}
}
inline uint32_t Components(const Surface& t){
    std::vector<bool> seen(t.p.size());uint32_t count=0;
    for(uint32_t start=0;start<t.p.size();++start)if(!seen[start]){
        ++count;std::vector<uint32_t> stack{start};seen[start]=true;
        while(!stack.empty()){const auto i=stack.back();stack.pop_back();for(auto j:t.adjacent[i])if(!seen[j]){seen[j]=true;stack.push_back(j);}}
    }
    return count;
}
inline bool Split(Mesh& m){
    std::unordered_map<uint64_t,uint16_t> edges;std::vector<uint16_t> indices;indices.reserve(m.indices.size()*4);
    bool valid=true;
    auto midpoint=[&](uint16_t a,uint16_t b){
        const uint64_t key=rvk::rocks::Edge(a,b);auto found=edges.find(key);if(found!=edges.end())return found->second;
        if(m.vertices.size()>=65000){valid=false;return uint16_t(0);}
        const auto va=m.vertices[a],vb=m.vertices[b];const P normal=unit({va.nx+vb.nx,va.ny+vb.ny,va.nz+vb.nz});
        const uint16_t id=uint16_t(m.vertices.size());
        m.vertices.push_back({(va.x+vb.x)*.5f,(va.y+vb.y)*.5f,(va.z+vb.z)*.5f,normal.x,normal.y,normal.z,0xffffffffu,(va.u+vb.u)*.5f,(va.v+vb.v)*.5f});
        Colour colour{};unsigned count=0;
        for(const auto original:{m.colours[a],m.colours[b]})for(unsigned k=0;k<3;++k){
            if(original.weight[k]<=0)continue;unsigned j=0;for(;j<count;++j)if(colour.source[j]==original.source[k])break;
            if(j==count){if(count==3){valid=false;continue;}colour.source[count++]=original.source[k];}
            colour.weight[j]+=original.weight[k]*.5f;
        }
        m.colours.push_back(colour);edges.emplace(key,id);return id;
    };
    for(size_t i=0;i<m.indices.size();i+=3){const auto a=m.indices[i],b=m.indices[i+1],c=m.indices[i+2];
        const auto ab=midpoint(a,b),bc=midpoint(b,c),ca=midpoint(c,a);
        indices.insert(indices.end(),{a,ab,ca,ab,b,bc,ca,bc,c,ab,bc,ca});}
    m.indices=std::move(indices);return valid;
}
inline Mesh Build(const Source& s){
    Mesh out;
    if(!s.vertices || !s.verticesCount || s.verticesCount>65000 || s.stride<s.positionOffset+12 || s.uvOffset<0 ||
       uint32_t(s.uvOffset)+8>s.stride || !std::isfinite(s.scale) || s.scale<.01f || s.scale>1000.f ||
       !std::isfinite(dot(s.up,s.up)) || std::abs(dot(s.up,s.up)-1.f)>.01f || !std::isfinite(s.relief) || s.relief<=0 || s.relief>1)return out;
    std::vector<int32_t> remap(s.verticesCount,-1);
    P lo{1e30f,1e30f,1e30f},hi{-1e30f,-1e30f,-1e30f};float floor=1e30f;
    auto vertex=[&](uint32_t source)->uint32_t{
        if(source>=s.verticesCount)return 0xffffffffu;if(remap[source]>=0)return uint32_t(remap[source]);
        const auto* data=static_cast<const char*>(s.vertices)+size_t(source)*s.stride;
        Vertex v{};std::memcpy(&v.x,data+s.positionOffset,12);std::memcpy(&v.u,data+s.uvOffset,8);
        if(s.normalOffset>=0 && uint32_t(s.normalOffset)+12<=s.stride)std::memcpy(&v.nx,data+s.normalOffset,12);
        for(float f:{v.x,v.y,v.z,v.nx,v.ny,v.nz,v.u,v.v})if(!std::isfinite(f)||std::abs(f)>1e6f)return 0xffffffffu;
        v.diffuse=0xffffffffu;const auto id=uint32_t(out.vertices.size());remap[source]=int32_t(id);
        out.vertices.push_back(v);out.colours.push_back({{source,source,source},{1,0,0}});
        lo={std::min(lo.x,v.x),std::min(lo.y,v.y),std::min(lo.z,v.z)};hi={std::max(hi.x,v.x),std::max(hi.y,v.y),std::max(hi.z,v.z)};
        floor=std::min(floor,dot({v.x,v.y,v.z},s.up));return id;
    };
    const uint32_t count=s.indices?s.indicesCount:s.verticesCount;
    auto at=[&](uint32_t i){return s.indices?uint32_t(s.indices[i]):i;};
    auto triangle=[&](uint32_t a,uint32_t b,uint32_t c){
        const auto ia=vertex(a),ib=vertex(b),ic=vertex(c);if(ia==0xffffffffu||ib==0xffffffffu||ic==0xffffffffu)return false;
        if(ia!=ib&&ib!=ic&&ic!=ia)out.indices.insert(out.indices.end(),{uint16_t(ia),uint16_t(ib),uint16_t(ic)});return true;
    };
    if(s.primitive==4){for(uint32_t i=0;i+2<count;i+=3)if(!triangle(at(i),at(i+1),at(i+2)))return {};}
    else if(s.primitive==5){for(uint32_t i=0;i+2<count;++i)if(!triangle(at(i+(i&1)),at(i+1-(i&1)),at(i+2)))return {};}
    else if(s.primitive==6){for(uint32_t i=1;i+1<count;++i)if(!triangle(at(0),at(i),at(i+1)))return {};}
    else return {};
    const float span=std::max({hi.x-lo.x,hi.y-lo.y,hi.z-lo.z})*s.scale;
    const size_t maximum=s.distant?6000:18000;
    if(span<.3f || out.indices.empty() || out.indices.size()>maximum)return {};
    // Retain authored detail, but do not multiply every small rock or cliff
    // section up to the same high triangle count in a crowded playfield.
    const size_t limit=std::max(out.indices.size(),std::min(maximum,size_t(std::clamp(s.triangleBudget,128u,6000u))*3));
    out.sourceComponents=Components(Topology(out));
    out.cliff=span>7.5f || std::min({hi.x-lo.x,hi.y-lo.y,hi.z-lo.z})*s.scale<span*.12f;
    for(unsigned round=0;round<5 && out.indices.size()*4<=limit;++round){
        if(!Split(out))return {};
        if(round==0){Relax(out,s.up,floor,s.scale);Relax(out,s.up,floor,s.scale);}
    }
    auto t=Topology(out,s.up);
    // Pin authored joins, with a smooth transition into the surface relief.
    std::vector<float> distance(t.p.size(),1e30f);using Visit=std::pair<float,uint32_t>;
    std::priority_queue<Visit,std::vector<Visit>,std::greater<Visit>> queue;
    for(uint32_t i=0;i<t.p.size();++i)if(t.border[i] || t.walk[i]){distance[i]=0;queue.emplace(0,i);}
    const float join=std::clamp(span*.04f,.35f,1.5f)/s.scale;
    while(!queue.empty()){
        const auto [d,i]=queue.top();queue.pop();if(d!=distance[i] || d>=join)continue;
        for(auto j:t.adjacent[i]){const P e=sub(t.p[i],t.p[j]);const float next=d+std::sqrt(dot(e,e));
            if(next<distance[j]){distance[j]=next;queue.emplace(next,j);}}
    }
    const float phase=float(hash(s.seed)&65535u)/65535.f*6.2831853f;
    const float amplitude=std::clamp(span*.025f,.08f,out.cliff?.70f:.28f)/s.scale*(.5f+s.relief);
    for(size_t i=0;i<t.p.size();++i){
        const P p=mul(t.p[i],s.scale);float edge=std::clamp(distance[i]/join,0.f,1.f);edge=edge*edge*(3-2*edge);
        const float foot=std::clamp((dot(t.p[i],s.up)-floor)*s.scale/.18f,0.f,1.f);
        const float broad=.45f*std::sin(p.x*.61f+std::sin(p.y*.29f+phase)+p.z*.31f)+
            .25f*std::sin(p.y*.85f+p.x*.22f+.5f*std::sin(p.z*.48f+phase))+.15f*std::sin(p.z*1.13f-p.x*.44f+phase*.6f);
        const float wave=.5f+.5f*std::sin(p.y*1.7f+.7f*std::sin(p.x*.42f)+p.z*.3f+phase);
        const float crack=wave*wave*wave*wave;
        t.p[i]=add(t.p[i],mul(t.normal[i],amplitude*(broad-.22f*crack)*edge*foot));
    }
    for(size_t i=0;i<out.vertices.size();++i){auto& v=out.vertices[i];const auto p=t.p[t.owner[i]];v.x=p.x;v.y=p.y;v.z=p.z;}
    const auto final=Topology(out);
    out.components=Components(final);if(out.components!=out.sourceComponents)return {};
    for(size_t i=0;i<out.vertices.size();++i){auto& v=out.vertices[i];P n=final.normal[final.owner[i]];
        if(final.border[final.owner[i]] && v.nx*v.nx+v.ny*v.ny+v.nz*v.nz>.5f)n=unit({v.nx,v.ny,v.nz});
        if(dot(n,{v.nx,v.ny,v.nz})<0)n=mul(n,-1);v.nx=n.x;v.ny=n.y;v.nz=n.z;
        if(dot(n,n)<.5f)return {};}
    out.blocks=1;return out;
}
}
