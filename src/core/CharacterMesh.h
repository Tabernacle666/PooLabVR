#pragma once
#include "CharacterRecipe.h"
#include <atomic>
#include <cstring>
#include <memory>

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
    struct Block {
        bool facial;
        std::streamoff fileOffset;
        unsigned mesh,first,count,samples;
        std::vector<uint16_t> indices;
        std::vector<float> spine;
    };
    struct Shape {
        CharacterRecipe recipe;
        std::vector<VertexPN> vertices;
        std::vector<Scalp::Plane> planes;
    };
    std::atomic<std::shared_ptr<const Shape>> live;
    std::filesystem::path source;
    float metric=1;
    std::vector<Block> blocks;
    std::vector<Packed> original;
    std::vector<V> headPoints;
    std::array<V,4> frame;
    void head(const Scalp& scalp){
        headPoints=scalp.headPoints;
        frame={scalp.headCenter,scalp.headX,scalp.headY,scalp.headZ};
    }
    template<class Skin>
    void begin(bool facial,std::streamoff fileOffset,unsigned mesh,unsigned samples,
               const std::vector<uint16_t>& idx,const std::vector<Skin>& skin){
        auto n=unsigned(skin.size());
        Block b{facial,fileOffset,mesh,unsigned(original.size()),n,samples,idx,{}};
        b.spine.reserve(n);
        for(const auto& v:skin){
            auto spine=[](unsigned j,float w){return (j==1||j==23)?w:0.f;};
            auto w=v.weights;auto j=v.joints;
            b.spine.push_back(spine(j.x,w.x)+spine(j.y,w.y)+spine(j.z,w.z)+spine(j.w,w.w));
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
    static void normals(const Block& b,const Packed* src,Packed* dst){
        std::vector<V> before(b.count),after(b.count);
        for(size_t i=0;i<b.indices.size();i+=3){
            auto ids=b.indices.data()+i;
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
    std::vector<Packed> bake(const CharacterRecipe& recipe)const{
        auto out=original;
        if(recipe==CharacterRecipe{})return out;
        for(auto& b:blocks){
            bool changed=false;
            for(unsigned k=0;k<b.count;k++){
                auto p=original[b.first+k].point();
                V v=recipe.face(p)+recipe.torso(p,b.spine[k]);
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
                normals(b,original.data()+base,out.data()+base);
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
        if(last&&std::equal(recipe.values.begin()+CharacterRecipe::Jaw,recipe.values.end(),
                            last->recipe.values.begin()+CharacterRecipe::Jaw)){
            result->planes=last->planes;
        }else{
            Scalp scalp;
            scalp.headCenter=frame[0];scalp.headX=frame[1];scalp.headY=frame[2];scalp.headZ=frame[3];
            scalp.headPoints=headPoints;
            for(auto& p:scalp.headPoints){
                V v=recipe.face(p*(1000./metric));
                p=p+V{std::round(v.x*16),std::round(v.y*16),std::round(v.z*16)}*(metric/16000.);
            }
            scalp.buildHead();
            result->planes=std::move(scalp.headMap);
        }
        return result;
    }
};
}
