#include "material_cache.h"
#include "material_cache_legacy.h"
#include <iostream>
#include <stdexcept>
#include <chrono>
using namespace rvk::maps;
void Require(bool b,const char* why){if(!b)throw std::runtime_error(why);}
void Same(Decoded& a,Decoded& b){
    auto x=prepared::Chains(a),y=prepared::Chains(b);
    for(size_t i=0;i<x.size();++i)Require(x[i]->w==y[i]->w&&x[i]->h==y[i]->h&&x[i]->levels==y[i]->levels,"Prepared pixels differ");
    Require(a.height==b.height&&a.preserveAlbedoAlpha==b.preserveAlbedoAlpha,"Material flags differ");
}
int main(int argc,char** argv)try{
    if(argc==4 && std::string(argv[1])=="--probe-catalog"){
        const auto client=std::filesystem::absolute(argv[2]);const auto cache=client/"randy-vk/cache/materials";
        std::ifstream catalog(argv[3]);std::string line;Require(bool(std::getline(catalog,line))&&line=="RVK-RECIPES-1","Recipe header");unsigned count=0;
        while(std::getline(catalog,line)){
            std::istringstream row(line);std::string key;std::getline(row,key,'\t');MaterialFiles f;
            std::string* paths[]={&f.normal,&f.height,&f.packed,&f.parts[0],&f.parts[1],&f.parts[2],&f.albedo,&f.emissive,&f.leaves,&f.leavesNormal};
            for(auto* path:paths){Require(bool(std::getline(row,*path,'\t')) || row.eof(),"Recipe field");if(!path->empty())*path=(client/ *path).string();}
            prepared::Header h{};std::ifstream payload(cache/(key+".rvkm"),std::ios::binary);Require(bool(payload.read(reinterpret_cast<char*>(&h),sizeof(h))),"Recipe payload");
            for(bool alpha:{false,true})for(bool smaller:{false,true}){
                f.maxSize=smaller?256:h.maxSize;f.maxAlbedoSize=smaller?256:h.maxAlbedoSize;f.maxAlbedoPixels=smaller?256*256:h.maxAlbedoPixels;f.preserveAlbedoAlpha=alpha;
                Decoded loaded;Require(prepared::Load(cache.string()+"/",f,loaded),"Relocated portable cache miss");
                auto fresh=Decode(f);Require(!fresh.decodeFailed,"Recipe fresh decode failed");Same(fresh,loaded);
            }
            ++count;
        }
        Require(count>0,"Empty catalogue");std::cout<<"PASS: "<<count<<" relocated portable recipes match fresh pixels at both quality and alpha policies\n";return 0;
    }
    if(argc==4&&(std::string(argv[1])=="--probe"||std::string(argv[1])=="--probe-overlay")){
        const std::string prefix=argv[2];MaterialFiles f;
        auto path=[&](const char* suffix){auto p=prefix+suffix;return std::filesystem::exists(p)?p:std::string{};};
        f.normal=path("_n.png");f.height=path("_h.png");f.packed=path("_orm.png");f.albedo=path("_d.png");f.emissive=path("_e.png");
        f.parts[0]=path("_ao.png");f.parts[1]=path("_r.png");f.parts[2]=path("_m.png");f.leaves=path("_leaves.png");f.leavesNormal=path("_leaves_n.png");
        const std::string pack=std::filesystem::path(prefix).parent_path().filename().string();f.maxSize=512;
        f.preserveAlbedoAlpha=pack!="ao-modern-icc";
        if(pack!="ao-cyber-characters"&&pack!="ao-modern-icc"){f.maxAlbedoSize=2048;f.maxAlbedoPixels=1024*1024;}
        if(std::string(argv[1])=="--probe-overlay") {
            const auto source=std::filesystem::path(prefix);
            const auto overlay=source.parent_path().parent_path()/"ao-trees-083-preview"/source.filename();
            auto extra=[&](const char* suffix){const auto p=overlay.string()+suffix;return std::filesystem::exists(p)?p:std::string{};};
            if(auto leaves=extra("_leaves.png");!leaves.empty()){f.leaves=leaves;f.leavesNormal=extra("_leaves_n.png");f.maxSize=1024;}
            if(auto albedo=extra("_d.png");!albedo.empty()){f.albedo=albedo;f.preserveAlbedoAlpha=true;}
        }
        Decoded loaded;if(!prepared::Load(argv[3],f,loaded))return 2;
        Decoded trailing;
        Require(prepared::Load(std::string(argv[3])+"/",f,trailing),"Live worker trailing-separator cache lookup failed");
        Same(loaded,trailing);
        auto fresh=Decode(f);Require(!fresh.decodeFailed,"Probe source decode failed");Same(fresh,loaded);
        f.maxSize=f.maxAlbedoSize=256;f.maxAlbedoPixels=256*256;
        Require(prepared::Load(argv[3],f,loaded),"Probe 256-pixel reuse failed");fresh=Decode(f);Same(fresh,loaded);
        std::cout<<"PASS: cached native and 256-pixel mip data match "<<prefix<<"\n";return 0;
    }
    Require(argc==3||argc==4,"Usage: material_cache_check <source material prefix> <scratch folder> [legacy cache folder]");
    const std::filesystem::path scratch=std::filesystem::absolute(argv[2]);
    std::filesystem::create_directories(scratch);
    MaterialFiles f;const std::string source=argv[1];
    auto copy=[&](const char* suffix){
        auto path=scratch/(std::string("source")+suffix);
        std::filesystem::copy_file(source+suffix,path,std::filesystem::copy_options::overwrite_existing);
        return path.string();
    };
    f.normal=copy("_n.png");f.packed=copy("_orm.png");f.albedo=copy("_d.png");
    f.maxSize=512;f.maxAlbedoSize=2048;f.maxAlbedoPixels=1024*1024;f.preserveAlbedoAlpha=true;
    if(argc==4){auto original=f;original.normal=source+"_n.png";original.packed=source+"_orm.png";original.albedo=source+"_d.png";
        Decoded previous;bool found=legacy::Load(argv[3],original,previous);
        if(!found){original.maxAlbedoSize=original.maxAlbedoPixels=0;found=legacy::Load(argv[3],original,previous);}
        Require(found,"Existing v3 cache failed compatibility read");auto fresh=Decode(original);Same(fresh,previous);}
    auto d=Decode(f);Require(!d.decodeFailed&&d.Bytes()>0,"Source decode failed");
    const auto root=scratch/"cache";Decoded loaded;
    Require(prepared::Save(root,f,d),"Save failed");Require(prepared::Load(root,f,loaded),"Load failed");Same(d,loaded);
    const auto local=scratch/"local";
    const auto localKey=prepared::LocalKey(f);
    Require(localKey!=prepared::Key(f),"Locally generated data must use a separate key");
    Require(prepared::Save(local,f,d,localKey),"Local cache write failed");
    Require(prepared::Load(local,f,loaded,true),"Local cache read failed");Same(d,loaded);
    auto budget=f;budget.maxSize=256;
    Require(!prepared::Load(local,budget,loaded,true),"Local cache reused a different decode policy");
    Require(!prepared::Save(local,budget,d,localKey),"Source/policy change accepted an outdated cache write");
    double decodeMs=0,preparedMs=0;
    for(int i=0;i<5;++i){
        auto start=std::chrono::steady_clock::now();auto original=Decode(f);
        decodeMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        start=std::chrono::steady_clock::now();Decoded hit;Require(prepared::Load(root,f,hit),"Timed read failed");
        preparedMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();Same(original,hit);
    }
    std::cout<<"Same material: PNG preparation "<<decodeMs/5<<" ms; prepared read "<<preparedMs/5<<" ms (5 warm filesystem samples)\n";
    const auto key=prepared::Key(f); auto other=f;other.maxSize=256;other.maxAlbedoSize=256;other.maxAlbedoPixels=256*256;
    Require(prepared::Load(root,other,loaded),"Smaller quality failed to reuse mip chains");auto lower=Decode(other);Same(lower,loaded);
    other=f;other.preserveAlbedoAlpha=false;Require(prepared::Load(root,other,loaded),"Alpha policy failed to reuse pixels");auto alpha=Decode(other);Same(alpha,loaded);
    other=f;other.maxSize=1024;Require(!prepared::Load(root,other,loaded),"Insufficient prepared quality was accepted");
    {std::ifstream file(prepared::Path(root,key),std::ios::binary);prepared::Header h;file.read(reinterpret_cast<char*>(&h),sizeof(h));
     Require(h.storedBytes<h.decodedBytes,"Lossless compression did not reduce the representative material");
     std::cout<<"Prepared bytes "<<h.storedBytes<<"; decoded bytes "<<h.decodedBytes<<"\n";}
    auto path=prepared::Path(root,key);
    {std::fstream file(path,std::ios::in|std::ios::out|std::ios::binary);file.seekp(-1,std::ios::end);char bad='!';file.write(&bad,1);}
    Require(!prepared::Load(root,f,loaded),"Corrupt payload accepted");
    Require(prepared::Save(root,f,d),"Repair failed");Require(prepared::Load(root,f,loaded),"Repaired cache rejected");
    {std::fstream file(path,std::ios::in|std::ios::out|std::ios::binary);prepared::Header h;file.read(reinterpret_cast<char*>(&h),sizeof(h));h.chains[0].w=0xffffffffu;file.seekp(0);file.write(reinterpret_cast<char*>(&h),sizeof(h));}
    Require(!prepared::Load(root,f,loaded),"Oversized dimensions accepted");
    Require(prepared::Save(root,f,d),"Repair failed");
    std::filesystem::resize_file(path,sizeof(prepared::Header)+4);
    Require(!prepared::Load(root,f,loaded),"Truncated cache accepted");
    Require(prepared::Save(root,f,d),"Repair failed");
    {std::ofstream changed(f.albedo,std::ios::binary|std::ios::app);changed.put('x');}
    Require(prepared::Key(f)!=key&&!prepared::Load(root,f,loaded),"Changed source accepted stale cache");
    std::cout<<"PASS: exact material mip/alpha round trip; source/quality invalidation; corrupt, oversized and truncated cache fallback\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
