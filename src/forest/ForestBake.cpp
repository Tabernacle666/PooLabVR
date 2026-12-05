// Actual continuous cluster LOD construction from the NVIDIA vk_lod_clusters sample.
// NVIDIA sample fork: 5da505b45074243de8656f8f05ae63b64cec2211, MIT header retained.
#include "ForestCanopy.h"
#define CGLTF_IMPLEMENTATION
#include "PropSurface.h"
#include <meshoptimizer.h>
#include <cassert>
#define CLUSTERLOD_IMPLEMENTATION
#include "meshopt_clusterlod.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <vector>

using namespace OASIS::Forest;
namespace {
struct Data {
    std::vector<Geometry> geometry;
    std::vector<Group> groups;
    std::vector<Cluster> clusters;
    std::vector<Node> nodes;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Instance> instances;
    std::vector<uint8_t> textures;
};
uint32_t U(size_t n){if(n>=Invalid)throw std::runtime_error("forest index overflow");return uint32_t(n);}
void Check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
template<class T> void Write(std::ofstream& f,const std::vector<T>& data){
    if(!data.empty())f.write(reinterpret_cast<const char*>(data.data()),std::streamsize(data.size()*sizeof(T)));
}
std::vector<char> Read(const std::filesystem::path& path){
    std::ifstream f(path,std::ios::binary|std::ios::ate);Check(bool(f),"tree GLB open");
    auto n=f.tellg();Check(n>0,"tree GLB empty");
    std::vector<char> bytes(static_cast<size_t>(n));f.seekg(0);
    Check(bool(f.read(bytes.data(),std::streamsize(bytes.size()))),"tree GLB read");return bytes;
}
struct Source {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    float color[4]{1,1,1,1};float alphaCutoff=.5f;
    uint32_t material{},foliage{},alphaMask{};
    std::vector<uint8_t> pixels;
};
constexpr uint32_t TextureSize=256,MipCount=9;
using Microsoft::WRL::ComPtr;
ComPtr<IWICImagingFactory> factory;
void Hr(HRESULT r,const char* text){Check(SUCCEEDED(r),text);}
std::vector<uint8_t> Texture(const cgltf_material* mat){
    std::vector<uint8_t> pixels(TextureSize*TextureSize*4,255);
    if(!mat||!mat->has_pbr_metallic_roughness)return pixels;
    const auto* texture=mat->pbr_metallic_roughness.base_color_texture.texture;
    if(!texture||!texture->image||!texture->image->buffer_view)return pixels;
    const auto* view=texture->image->buffer_view;
    Check(view->buffer&&view->buffer->data&&view->size<=UINT32_MAX,"tree embedded PNG");
    auto* bytes=static_cast<BYTE*>(view->buffer->data)+view->offset;
    ComPtr<IWICStream> stream;Hr(factory->CreateStream(&stream),"WIC stream");
    Hr(stream->InitializeFromMemory(bytes,DWORD(view->size)),"WIC PNG memory");
    ComPtr<IWICBitmapDecoder> decoder;Hr(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder),"WIC PNG decode");
    ComPtr<IWICBitmapFrameDecode> frame;Hr(decoder->GetFrame(0,&frame),"WIC PNG frame");
    ComPtr<IWICBitmapScaler> scaler;Hr(factory->CreateBitmapScaler(&scaler),"WIC scaler");
    Hr(scaler->Initialize(frame.Get(),TextureSize,TextureSize,WICBitmapInterpolationModeFant),"WIC texture size");
    ComPtr<IWICFormatConverter> converter;Hr(factory->CreateFormatConverter(&converter),"WIC converter");
    Hr(converter->Initialize(scaler.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom),"WIC RGBA");
    Hr(converter->CopyPixels(nullptr,TextureSize*4,UINT(pixels.size()),pixels.data()),"WIC RGBA read");
    return pixels;
}
void StoreTexture(Data& data,const Source& s){
    auto level=s.pixels;Check(level.size()==TextureSize*TextureSize*4,"tree texture missing");
    float coverage=0;
    if(s.alphaMask){
        for(size_t i=3;i<level.size();i+=4)coverage+=level[i]>=s.alphaCutoff*255.f?1.f:0.f;
        coverage/=float(TextureSize*TextureSize);
    }
    for(uint32_t dim=TextureSize;;dim/=2){
        // Store the actual PNG-derived RGBA for each mip. Alpha-mask mip
        // coverage compensation avoids systematic disappearance of small leaves.
        auto stored=level;
        if(s.alphaMask&&dim<TextureSize){
            float lo=0.f,hi=8.f;
            for(int iteration=0;iteration<14;++iteration){
                const float mid=(lo+hi)*.5f;uint32_t covered=0;
                for(size_t i=3;i<level.size();i+=4)covered+=std::min(255.f,level[i]*mid)>=s.alphaCutoff*255.f;
                if(float(covered)/float(dim*dim)<coverage)lo=mid;else hi=mid;
            }
            const float k=(lo+hi)*.5f;
            for(size_t i=3;i<stored.size();i+=4)stored[i]=uint8_t(std::clamp(level[i]*k,0.f,255.f));
        }
        data.textures.insert(data.textures.end(),stored.begin(),stored.end());
        if(dim==1)break;
        const auto next=dim/2;std::vector<uint8_t> mipPixels(next*next*4);
        for(uint32_t y=0;y<next;++y)for(uint32_t x=0;x<next;++x){
            float sum[4]{},weight=0.f;
            for(uint32_t dy=0;dy<2;++dy)for(uint32_t dx=0;dx<2;++dx){
                const auto i=((y*2+dy)*dim+x*2+dx)*4;
                const float a=s.alphaMask?level[i+3]/255.f:1.f;weight+=a;
                for(int k=0;k<3;++k)sum[k]+=std::pow(level[i+k]/255.f,2.2f)*a;
                sum[3]+=level[i+3];
            }
            const auto i=(y*next+x)*4;
            for(int k=0;k<3;++k)mipPixels[i+k]=uint8_t(std::clamp(std::pow(sum[k]/std::max(weight,1e-6f),1.f/2.2f)*255.f,0.f,255.f));
            mipPixels[i+3]=uint8_t(sum[3]*.25f+.5f);
        }
        level=std::move(mipPixels);
    }
}
Source LoadBark(const std::filesystem::path& file){
    const auto bytes=Read(file);
    cgltf_options opts{};
    cgltf_data* raw{};
    Check(cgltf_parse(&opts,bytes.data(),bytes.size(),&raw)==cgltf_result_success,"tree bark GLB parse");
    const std::unique_ptr<cgltf_data,decltype(&cgltf_free)> gltf(raw,cgltf_free);
    Check(cgltf_load_buffers(&opts,gltf.get(),nullptr)==cgltf_result_success,"tree bark GLB buffers");
    for(size_t i=0;i<gltf->materials_count;++i){
        const auto& material=gltf->materials[i];
        if(material.alpha_mode!=cgltf_alpha_mode_opaque||!material.has_pbr_metallic_roughness)continue;
        Source bark;
        bark.pixels=Texture(&material);
        std::memcpy(bark.color,material.pbr_metallic_roughness.base_color_factor,sizeof(bark.color));
        return bark;
    }
    throw std::runtime_error("tree bark material missing");
}
template<class T> void Bounds(T& out,const clodBounds& b){
    std::memcpy(out.center,b.center,sizeof(out.center));out.radius=b.radius;
}
void Build(Data& data,Source source,uint32_t species){
    Geometry geo;geo.species=species;geo.material=source.material;geo.foliage=source.foliage;
    std::memcpy(geo.baseColor,source.color,sizeof(geo.baseColor));geo.alphaMask=source.alphaMask;geo.alphaCutoff=source.alphaCutoff;
    geo.firstGroup=U(data.groups.size());geo.firstNode=U(data.nodes.size());
    std::vector<clodGroup> originalGroups;
    // Keep terminal multi-cluster groups. The sample fork can append a duplicate
    // synthetic one-cluster root for its far-only shortcut; it must not be drawn
    // in addition to the real terminal group in a general DAG cut.
    struct Terminal {int group,refined;std::vector<uint32_t> indices;};
    std::vector<Terminal> terminals;
    size_t levels=0;
    clodConfig config=clodDefaultConfigRT(128);
    config.partition_size=16;config.partition_sort=true;
    config.simplify_dilate_borders=source.foliage!=0;
    config.simplify_preserve_folds=true;
    clodMesh mesh{};mesh.indices=source.indices.data();mesh.index_count=source.indices.size();
    mesh.vertex_count=source.vertices.size();mesh.vertex_positions=source.vertices.front().position;mesh.vertex_positions_stride=sizeof(Vertex);
    mesh.vertex_attributes=source.vertices.front().normal;mesh.vertex_attributes_stride=sizeof(Vertex);
    // Attributes are normal (3) and UV (2), adjacent in Vertex.
    const float weights[]={.5f,.5f,.5f,1.f,1.f};
    mesh.attribute_weights=weights;mesh.attribute_count=5;mesh.attribute_protect_mask=(1u<<3)|(1u<<4);
    // Use a separate tightly packed attribute array: meshoptimizer checks the
    // complete stride for protected seams, and position dilation mutates only position.
    std::vector<std::array<float,5>> attributes(source.vertices.size());
    for(size_t i=0;i<source.vertices.size();++i){
        const auto& v=source.vertices[i];attributes[i]={v.normal[0],v.normal[1],v.normal[2],v.uv[0],v.uv[1]};
    }
    mesh.vertex_attributes=attributes.front().data();mesh.vertex_attributes_stride=sizeof(attributes.front());
    clodBuild(config,mesh,[&](clodGroup group,const clodCluster* clusters,size_t count)->int{
        Check(count!=0,"empty cluster group");
        if(group.simplified.error==std::numeric_limits<float>::max()&&count==1){
            const auto& c=clusters[0];
            for(const auto& t:terminals)if(t.refined==c.refined&&t.indices.size()==c.index_count&&
                std::equal(t.indices.begin(),t.indices.end(),c.indices))return t.group;
        }
        const int id=int(originalGroups.size());originalGroups.push_back(group);
        levels=std::max(levels,size_t(group.depth+1));
        Group g;Bounds(g,group.simplified);g.error=group.simplified.error;g.depth=uint32_t(group.depth);
        g.firstCluster=U(data.clusters.size());g.clusterCount=U(count);
        for(size_t i=0;i<count;++i){
            const auto& src=clusters[i];Cluster c;Bounds(c,src.bounds);
            c.group=geo.firstGroup+uint32_t(id);
            if(src.refined>=0){Check(src.refined<id,"cluster refinement order");c.refinedGroup=geo.firstGroup+uint32_t(src.refined);}
            c.firstVertex=U(data.vertices.size());c.firstIndex=U(data.indices.size());c.indexCount=U(src.index_count);
            std::vector<uint32_t> localVertices(src.index_count);
            std::vector<unsigned char> triangles(src.index_count);
            const auto unique=clodLocalIndices(localVertices.data(),triangles.data(),src.indices,src.index_count);
            Check(unique==src.vertex_count&&unique<=256,"cluster vertex limit");c.vertexCount=U(unique);
            for(size_t v=0;v<unique;++v)data.vertices.push_back(source.vertices.at(localVertices[v]));
            for(auto v:triangles){Check(v<unique,"cluster local index");data.indices.push_back(v);}
            data.clusters.push_back(c);
            if(group.simplified.error==std::numeric_limits<float>::max())
                terminals.push_back({id,src.refined,std::vector<uint32_t>(src.indices,src.indices+src.index_count)});
        }
        data.groups.push_back(g);return id;
    });
    Check(!originalGroups.empty()&&levels,"cluster DAG empty");
    geo.groupCount=U(originalGroups.size());
    // Roots are per DAG depth, as in meshoptimizer's hierarchy builder.
    std::vector<clodNode> nodes(clodBuildHierarchyBound(originalGroups.size(),8,levels));
    const auto nodeCount=clodBuildHierarchy(nodes.data(),originalGroups.data(),originalGroups.size(),8,levels);
    geo.rootCount=U(levels);
    std::function<void(uint32_t)> emit=[&](uint32_t index){
        Check(index<nodeCount,"hierarchy index");
        const auto& n=nodes[index];Node out;Bounds(out,n.bounds);out.error=n.bounds.error;
        if(n.group>=0)out.group=geo.firstGroup+uint32_t(n.group);
        const auto id=U(data.nodes.size());data.nodes.push_back(out);
        if(n.group<0){data.nodes[id].firstChild=id+1;for(uint32_t i=0;i<n.child_count;++i)emit(n.child_offset+i);}
        data.nodes[id].escape=U(data.nodes.size());
    };
    for(uint32_t root=0;root<levels;++root)emit(root);
    geo.nodeCount=U(data.nodes.size())-geo.firstNode;
    // Overall conservative bounds across all original positions and dilated groups.
    float lo[3]{1e30f,1e30f,1e30f},hi[3]{-1e30f,-1e30f,-1e30f};
    for(uint32_t i=geo.firstGroup;i<geo.firstGroup+geo.groupCount;++i){
        const auto& g=data.groups[i];for(int d=0;d<3;++d){lo[d]=std::min(lo[d],g.center[d]-g.radius);hi[d]=std::max(hi[d],g.center[d]+g.radius);}
    }
    float extent2=0;for(int d=0;d<3;++d){geo.center[d]=(lo[d]+hi[d])*.5f;const float e=(hi[d]-lo[d])*.5f;extent2+=e*e;}
    geo.radius=std::sqrt(extent2);StoreTexture(data,source);data.geometry.push_back(geo);
}
uint32_t BakeTargetTextures(Data& data,const std::filesystem::path& path){
    const auto bytes=Read(path);
    cgltf_options options{};
    cgltf_data* raw{};
    Check(cgltf_parse(&options,bytes.data(),bytes.size(),&raw)==cgltf_result_success,"target GLB parse");
    std::unique_ptr<cgltf_data,decltype(&cgltf_free)> model(raw,cgltf_free);
    Check(cgltf_load_buffers(&options,model.get(),nullptr)==cgltf_result_success,"target GLB buffers");
    uint32_t count=0;
    for(size_t m=0;m<model->materials_count;++m){
        const auto& material=model->materials[m];
        if(!OASIS::HasEmbeddedBaseColor(material))continue;
        Source source;
        source.pixels=Texture(&material);
        StoreTexture(data,source);
        ++count;
    }
    return count;
}
void Populate(Data& data){
    data.instances.reserve(size_t(CellsPerSide)*CellsPerSide);
    for(int z=0;z<CellsPerSide;++z)for(int x=0;x<CellsPerSide;++x)
        if(const auto tree=TreeAt({x,z}))data.instances.push_back(*tree);
}

}
int main(int argc,char** argv){
    try{
        Check(argc==7,"usage: ForestBake output.clod fir.glb spruce.glb maple.glb lamp.glb hydrant.glb");
        Hr(CoInitializeEx(nullptr,COINIT_MULTITHREADED),"COM initialize");
        Hr(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)),"WIC factory");
        Data data;
        const auto canopy=BuildCanopy();
        for(uint32_t i=0;i<SpeciesCount;++i){
            auto geometry=CookAssembly(canopy,canopy.assemblies[i]);
            auto bark=LoadBark(argv[2+std::min(i,2u)]);
            bark.vertices=std::move(geometry.bark.vertices);bark.indices=std::move(geometry.bark.indices);
            Build(data,std::move(bark),i);
            Source foliage;
            foliage.vertices=std::move(geometry.foliage.vertices);foliage.indices=std::move(geometry.foliage.indices);
            foliage.foliage=foliage.alphaMask=1;foliage.material=1;
            foliage.pixels=FoliageAtlas(i);
            Build(data,std::move(foliage),i);
        }
        Source ground;
        ground.pixels=GroundAtlas(TextureSize);
        StoreTexture(data,ground);
        uint32_t textureLayers=U(data.geometry.size())+1;
        for(int i=5;i<argc;++i)textureLayers+=BakeTargetTextures(data,argv[i]);
        Populate(data);
        Header header;header.geometryCount=U(data.geometry.size());header.groupCount=U(data.groups.size());
        header.clusterCount=U(data.clusters.size());header.nodeCount=U(data.nodes.size());
        header.vertexCount=U(data.vertices.size());header.indexCount=U(data.indices.size());header.instanceCount=U(data.instances.size());header.speciesCount=SpeciesCount;header.textureSize=TextureSize;header.mipCount=MipCount;header.textureLayers=textureLayers;
        Check(header.groupCount&&header.clusterCount&&header.instanceCount,"forest payload empty");
        const std::filesystem::path target(argv[1]);auto temp=target;temp+=".tmp";
        std::ofstream f(temp,std::ios::binary|std::ios::trunc);Check(bool(f),"forest cache open");
        f.write(reinterpret_cast<const char*>(&header),sizeof(header));
        Write(f,data.geometry);Write(f,data.groups);Write(f,data.clusters);Write(f,data.nodes);Write(f,data.vertices);Write(f,data.indices);Write(f,data.instances);Write(f,data.textures);
        f.close();Check(bool(f),"forest cache write");
        std::error_code ec;std::filesystem::remove(target,ec);std::filesystem::rename(temp,target);
        std::printf("Forest: %u instances, %u geometries, %u real cluster groups, %u clusters.\n",header.instanceCount,header.geometryCount,header.groupCount,header.clusterCount);
        factory.Reset();CoUninitialize();return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"ForestBake: %s\n",e.what());return 1;}
}
