#pragma once
#include "CharacterRecipe.h"
#include <atomic>
#include <cstring>
#include <memory>
#include <string_view>

namespace OASIS::Hair02 {
// Source records stay immutable. One replacement stream for the same vertex
// IDs feeds both DeformMain and the .bin/.face writer.
struct CharacterMesh {
#pragma pack(push,1)
    struct Packed {
        int16_t position[3];
        int8_t normal[3];
        V point()const{return {position[0]/16.,position[1]/16.,position[2]/16.};}
        V direction()const{return {double(normal[0]),double(normal[1]),double(normal[2])};}
    };
#pragma pack(pop)
    struct VertexPN {float x,y,z,nx,ny,nz;};
    static_assert(sizeof(Packed)==9&&sizeof(VertexPN)==24);
    struct Move {unsigned id; V delta;};
    using Recipe=CharacterRecipe;
    struct Block {
        bool facial;
        std::streamoff fileOffset;
        unsigned mesh,first,count,samples;
        std::vector<uint16_t> indices;
        unsigned group; // skin 0..2, eye assemblies 3, oral inserts 4
        std::array<std::vector<Move>,2*Recipe::Count> shapes;
        std::map<unsigned,std::array<V,3>> torso;
        std::vector<float> upperEar;
    };
    struct Shape {
        CharacterRecipe recipe;
        std::vector<VertexPN> vertices;
        std::vector<Scalp::Plane> planes;
    };
    std::atomic<std::shared_ptr<const Shape>> live,ready;
    std::filesystem::path source;
    float metric=1;
    FaceIdentity identities;
    std::vector<Block> blocks;
    std::vector<Packed> original;
    std::vector<unsigned> headIds;
    std::array<V,4> frame;
    void head(const Scalp& scalp){
        // Retain the exact vertices used by the existing head collider.
        std::map<std::array<int16_t,3>,unsigned> lookup;
        for(auto& b:blocks)for(unsigned k=0;k<b.count;k++){
            auto p=original[b.first+k].position;
            lookup.try_emplace({p[0],p[1],p[2]},b.first+k);
        }
        auto packed=[&](double a){return int16_t(std::lround(a*16000/metric));};
        for(auto p:scalp.headPoints)headIds.push_back(lookup.at({packed(p.x),packed(p.y),packed(p.z)}));
        frame={scalp.headCenter,scalp.headX,scalp.headY,scalp.headZ};
    }
    void readTargets(){
        identities.load(source);
        auto path=source;path.replace_extension(".morph");
        std::ifstream in(path,std::ios::binary);
        auto check=[](bool ok){if(!ok)throw std::runtime_error("Missing or incompatible Lara17.morph");};
        auto read=[&](auto& value){check(bool(in.read(reinterpret_cast<char*>(&value),sizeof value)));};
        uint32_t magic,count;read(magic);read(count);
        check(magic==0x3230484du&&count==3+2*14);
        Block* skin[3]{};
        for(auto& b:blocks)if(b.group<3)skin[b.group]=&b;
        for(unsigned i=0;i<count;i++){
            char name[16];uint32_t records;read(name);read(records);
            check(!name[15]&&records<=original.size());
            auto torso=std::string_view("ADG").find(name[0]);
            int k=0;
            if(torso==std::string_view::npos){
                check(name[0]=='-'||name[0]=='+');
                while(k<Recipe::Count&&std::string_view(name+1)!=Recipe::fields[k].key)++k;
                check(k<Recipe::Count);
            }
            for(unsigned j=0;j<records;j++){
                uint8_t group;uint16_t id;int16_t v[3];read(group);read(id);read(v);
                check(group<3&&skin[group]&&id<skin[group]->count);
                V delta{v[0]/16.,v[1]/16.,v[2]/16.};
                if(torso!=std::string_view::npos)skin[group]->torso[id][torso]=delta;
                else skin[group]->shapes[2*k+(name[0]=='+')].push_back({id,delta});
            }
        }
    }
    template<class Skin>
    void begin(bool facial,std::streamoff fileOffset,unsigned mesh,unsigned samples,
               const std::vector<uint16_t>& idx,const std::vector<Skin>& skin,unsigned group){
        unsigned n=unsigned(skin.size());
        Block b{facial,fileOffset,mesh,unsigned(original.size()),n,samples,idx,group,{},{},{}};
        b.upperEar.reserve(n);
        for(auto& v:skin){
            auto ear=[](unsigned j,float weight){return j==43||j==44?weight:0.f;};
            auto j=v.joints;auto w=v.weights;
            b.upperEar.push_back(ear(j.x,w.x)+ear(j.y,w.y)+ear(j.z,w.z)+ear(j.w,w.w));
        }
        blocks.push_back(std::move(b));
        original.resize(original.size()+size_t(n)*samples);
    }
    void append(unsigned sample,const unsigned char* data){
        const auto& b=blocks.back();
        std::memcpy(original.data()+b.first+sample*b.count,data,b.count*sizeof(Packed));
    }
    bool offset(unsigned mesh,unsigned& first)const{
        for(auto& b:blocks)if(mesh>=b.mesh&&mesh-b.mesh<b.samples){
            first=b.first+(mesh-b.mesh)*b.count;return true;
        }
        return false;
    }
    static V unit(V v){double n=norm(v);return n>0?v*(1/n):V{};}
    static double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    // Rotate authored normals by the local change of surface orientation.
    // This preserves split edges, the smoothing of the original and untouched bytes.
    // Same neckline as VISAGE's neutral export, in packed units.
    static constexpr int neck=1565*16;
    static void normals(const Block& b,const Packed* src,Packed* dst,bool faceOnly){
        std::vector<V> before(b.count),after(b.count);
        for(size_t i=0;i<b.indices.size();i+=3){
            auto ids=b.indices.data()+i;
            if(faceOnly&&src[ids[0]].position[1]<neck&&src[ids[1]].position[1]<neck&&src[ids[2]].position[1]<neck)continue;
            auto area=[&](const Packed* p){
                auto a=p[ids[0]].point();
                return cross(p[ids[1]].point()-a,p[ids[2]].point()-a);
            };
            auto a=area(src),c=area(dst);
            for(unsigned j=0;j<3;j++){
                unsigned k=ids[j];before[k]=before[k]+a;after[k]=after[k]+c;
            }
        }
        for(unsigned i=0;i<b.count;i++){
            V a=before[i],c=after[i];
            if(!norm(a-c))continue;
            a=unit(a);c=unit(c);
            auto axis=cross(a,c);
            double den=1+dot(a,c);
            if(den<=0||!norm(axis))continue;
            V n=src[i].direction(),v=cross(axis,n);
            auto r=unit(n+v+cross(axis,v)*(1/den))*127;
            dst[i].normal[0]=int8_t(std::lround(r.x));dst[i].normal[1]=int8_t(std::lround(r.y));
            dst[i].normal[2]=int8_t(std::lround(r.z));
        }
    }
    // Only the preference worker calls bake(). Maintain one shared body
    // independent of the portrait slots. A face change never refits the chest.
    std::array<int,Recipe::Jaw> bodyKey{Recipe::reference};
    std::vector<Packed> editedBody;
    const std::vector<Packed>& body(const Recipe& r){
        if(std::equal(bodyKey.begin(),bodyKey.end(),r.values.begin()))
            return editedBody.empty()?original:editedBody;
        auto result=original;
        for(auto& b:blocks)if(!b.torso.empty()){
            for(auto& [id,target]:b.torso){
                V v=r.torso(original[b.first+id].point(),target[0],target[1],target[2]);
                for(unsigned j=0;j<b.samples;j++){
                    auto p=result[b.first+j*b.count+id].position;
                    p[0]+=int16_t(std::lround(v.x*16));
                    p[1]+=int16_t(std::lround(v.y*16));
                    p[2]+=int16_t(std::lround(v.z*16));
                }
            }
            for(unsigned j=0;j<b.samples;j++){
                auto base=b.first+j*b.count;
                normals(b,original.data()+base,result.data()+base,false);
            }
        }
        std::copy_n(r.values.begin(),bodyKey.size(),bodyKey.begin());
        editedBody.swap(result);
        return editedBody;
    }
    std::vector<Packed> bake(const CharacterRecipe& recipe){
        const auto& neutral=body(recipe);
        auto out=neutral;
        if(!recipe.look.id&&!recipe.look.elf&&
           std::all_of(recipe.values.begin()+Recipe::Jaw,recipe.values.end(),[](int v){return !v;}))return out;
        auto coeff=identities.coefficients(recipe.look.id);
        // Translate rigid oral inserts as a unit with the closed lip seam.
        V mouth=identities.displacement({0,1629,-150},coeff);
        for(auto& b:blocks){
            if(b.group==1)continue; // no authored feature on the leg variants
            bool changed=false;
            std::vector<V> shifts(b.count);
            for(int i=Recipe::Jaw;i<Recipe::Count;i++){
                int value=recipe.values[i];
                if(!value)continue;
                // A full native morph at ten detents; the extended range
                // deliberately lets the artist go past either authored endpoint.
                double factor=double(std::abs(value))/Recipe::steps;
                for(auto& m:b.shapes[2*i+(value>0)])shifts[m.id]=shifts[m.id]+m.delta*factor;
            }
            for(unsigned k=0;k<b.count;k++){
                if(original[b.first+k].position[1]<neck)continue;
                auto p=original[b.first+k].point();
                V v=shifts[k]+recipe.eyeDelta(p,b.group==3);
                if(b.group==4)v=mouth;
                else if(b.group!=3){
                    v=v+recipe.face(p)+identities.skin(p,coeff,Recipe::ramp);
                    v=v+FaceIdentity::ear(p,b.upperEar[k],recipe.look.elf,Recipe::ramp);
                }
                // Transport a single neutral displacement through every
                // phoneme. The expression deltas remain byte-exact.
                long d[]={std::lround(v.x*16),std::lround(v.y*16),std::lround(v.z*16)};
                if(!d[0]&&!d[1]&&!d[2])continue;
                changed=true;
                for(unsigned j=0;j<b.samples;j++){
                    auto& vertex=out[b.first+j*b.count+k];
                    for(int a=0;a<3;a++)vertex.position[a]=int16_t(vertex.position[a]+d[a]);
                }
            }
            if(changed)for(unsigned j=0;j<b.samples;j++){
                auto base=b.first+j*b.count;
                normals(b,neutral.data()+base,out.data()+base,true);
            }
        }
        return out;
    }
    std::shared_ptr<Shape> preview(const CharacterRecipe& recipe,const std::vector<Packed>& data)const{
        auto result=std::make_shared<Shape>();
        result->recipe=recipe;
        result->vertices.reserve(data.size());
        for(auto& v:data){
            const auto& p=v.position;const auto& n=v.normal;
            result->vertices.push_back({p[0]*metric/16000.f,p[1]*metric/16000.f,p[2]*metric/16000.f,
                                        n[0]/127.f,n[1]/127.f,n[2]/127.f});
        }
        auto last=live.load();
        if(last&&recipe.look.id==last->recipe.look.id&&recipe.look.elf==last->recipe.look.elf&&
           std::equal(recipe.values.begin()+CharacterRecipe::Jaw,recipe.values.end(),
                            last->recipe.values.begin()+CharacterRecipe::Jaw)){
            result->planes=last->planes;
        }else{
            Scalp scalp;
            scalp.headCenter=frame[0];scalp.headX=frame[1];scalp.headY=frame[2];scalp.headZ=frame[3];
            scalp.headPoints.reserve(headIds.size());
            for(auto id:headIds){
                const auto& p=result->vertices[id];
                scalp.headPoints.push_back({p.x,p.y,p.z});
            }
            scalp.buildHead();
            result->planes=std::move(scalp.headMap);
        }
        return result;
    }
};
}
