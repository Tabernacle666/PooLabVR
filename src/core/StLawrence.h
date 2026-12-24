#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace OASIS {
// Baked NHN segments, not an image. An address identifies a minute tile,
// then a bin with a centre parity and all edges within 42 m of that bin.
class StLawrence {
    static constexpr int W=600,H=360,S=24;
    static constexpr unsigned End=0x7fffffffu;
    struct Node {int16_t height,bank,level; uint8_t blend,sea;};
    struct Edge {int32_t lon,lat,toLon,toLat;};
    struct Patch {int16_t z[17][13];};
    static_assert(sizeof(Node)==8&&sizeof(Edge)==16&&sizeof(Patch)==442);
    std::vector<uint16_t> directory;
    std::vector<Node> nodes;
    std::vector<uint32_t> ends,refs,patchKeys;
    std::vector<Edge> edges;
    std::vector<Patch> patches;
public:
    struct Column {double bank,ground,level,weight;bool sea;};
    void Load(const std::filesystem::path& path,uint64_t& hash){
        std::ifstream file(path,std::ios::binary);
        const auto read=[&](auto* data,size_t n){
            const auto size=n*sizeof(*data);
            if(!file.read(reinterpret_cast<char*>(data),std::streamsize(size)))
                throw std::runtime_error("Missing or incomplete St Lawrence survey");
            const auto* bytes=reinterpret_cast<const uint8_t*>(data);
            for(size_t i=0;i<size;++i){hash^=bytes[i];hash*=1099511628211ull;}
        };
        char magic[8];uint32_t n[4];
        read(magic,8);read(n,4);
        if(std::string_view(magic,8)!="OASRIV01"||!n[0]||n[0]>20000||n[1]>3000000||n[2]>16000000||n[3]>400000)
            throw std::runtime_error("Invalid St Lawrence survey");
        directory.assign(W*H,0);
        for(uint32_t i=1;i<=n[0];++i){
            uint32_t key;read(&key,1);
            if(key>=directory.size()||directory[key])throw std::runtime_error("Invalid shore tile");
            directory[key]=uint16_t(i);
        }
        auto block=[&](auto& v,size_t count){v.resize(count);if(count)read(v.data(),count);};
        block(nodes,n[0]*(S+1)*(S+1));block(ends,n[0]*S*S);
        block(edges,n[1]);block(refs,n[2]);block(patchKeys,n[3]);block(patches,n[3]);
        unsigned cursor=0;
        for(auto v:ends){
            if((v&End)<cursor)throw std::runtime_error("Invalid shore bin");
            cursor=v&End;
        }
        if(cursor!=refs.size()||std::any_of(refs.begin(),refs.end(),[&](auto v){return v>=edges.size();})||
           !std::is_sorted(patchKeys.begin(),patchKeys.end())||(!patchKeys.empty()&&patchKeys.back()>=ends.size())||
           file.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Invalid shore references");
    }
    bool Near(double lat,double lon,double radius)const{
        const double x=(lon+75.)*60.,y=(lat-45.)*60.;
        const double a=radius/1100.+1.,b=radius/1800.+1.;
        if(x< -a||x>=W+a||y< -b||y>=H+b||directory.empty())return false;
        for(int j=std::max(0,int(y-b));j<=std::min(H-1,int(y+b));++j)
            for(int i=std::max(0,int(x-a));i<=std::min(W-1,int(x+a));++i)
                if(directory[j*W+i])return true;
        return false;
    }
    // Short triangles can only be cut where the baked index contains
    // segments. Cumulative row offsets make the empty test independent
    // of the number of edges on the shore.
    bool HasEdges(double lat,double lon,double radius)const{
        const double u=(lon+75.)*60.*S,v=(lat-45.)*60.*S;
        const int x0=std::max(0,int(std::floor(u-radius/48.)));
        const int x1=std::min(W*S-1,int(std::floor(u+radius/48.)));
        const int y0=std::max(0,int(std::floor(v-radius/77.)));
        const int y1=std::min(H*S-1,int(std::floor(v+radius/77.)));
        if(x0>x1||y0>y1||directory.empty())return false;
        for(int j=y0/S;j<=y1/S;++j)for(int i=x0/S;i<=x1/S;++i){
            const int page=int(directory[j*W+i])-1;
            if(page<0)continue;
            for(int y=std::max(y0-j*S,0);y<=std::min(y1-j*S,S-1);++y){
                const int row=(page*S+y)*S;
                const int left=row+std::max(x0-i*S,0),right=row+std::min(x1-i*S,S-1);
                if((left?(ends[left-1]&End):0u)!=(ends[right]&End))return true;
            }
        }
        return false;
    }
    bool Query(double lat,double lon,Column& col,bool relief=true)const{
        if(lat<45.||lat>=51.||lon< -75.||lon>=-65.||directory.empty())return false;
        const double x=(lon+75.)*60.,y=(lat-45.)*60.;
        const int page=int(directory[int(y)*W+int(x)])-1;
        if(page<0)return false;
        const double u=(x-int(x))*S,v=(y-int(y))*S,tx=u-int(u),ty=v-int(v);
        const unsigned bin=(page*S+int(v))*S+int(u);
        const auto* p=nodes.data()+page*(S+1)*(S+1)+int(v)*(S+1)+int(u);
        const auto field=[&](auto key){
            return std::lerp(std::lerp(double(p[0].*key),double(p[1].*key),tx),
                             std::lerp(double(p[S+1].*key),double(p[S+2].*key),tx),ty);
        };
        const double weight=field(&Node::blend)/255.;
        if(weight<=0.)return false;
        double height=relief?field(&Node::height)*.1:0.;
        const auto begin=bin?(ends[bin-1]&End):0u,stop=ends[bin]&End;
        bool wet=bool(ends[bin]>>31);
        const double outer=std::abs(field(&Node::bank));
        double distance=42.+outer;
        if(begin!=stop){
            const double sx=111194.927*std::cos(lat*.017453292519943295),sy=111194.927;
            const double cx=(.5-tx)*sx/(60*S),cy=(.5-ty)*sy/(60*S);
            double best=42.*42.;
            for(auto j=begin;j<stop;++j){
                const auto& e=edges[refs[j]];
                const double ax=(e.lon*1.e-7-lon)*sx,ay=(e.lat*1.e-7-lat)*sy;
                const double dx=(e.toLon-e.lon)*1.e-7*sx,dy=(e.toLat-e.lat)*1.e-7*sy;
                const double den=dx*dx+dy*dy;
                if(den==0.)continue;
                // Half-open crossing from the bin centre, including holes.
                if(((ax*cy-ay*cx)>0.)!=(((ax+dx)*cy-(ay+dy)*cx)>0.) &&
                   ((ax*dy-ay*dx)>0.)!=(((ax-cx)*dy-(ay-cy)*dx)>0.))wet=!wet;
                const double t=std::clamp(-(ax*dx+ay*dy)/den,0.,1.);
                const double rx=ax+t*dx,ry=ay+t*dy;
                best=std::min(best,rx*rx+ry*ry);
            }
            distance=std::sqrt(best);
            distance+=outer*std::clamp((distance-30.)/12.,0.,1.);
            if(relief&&distance<40.){
                const auto key=std::lower_bound(patchKeys.begin(),patchKeys.end(),bin);
                if(key!=patchKeys.end()&&*key==bin){
                    const auto& z=patches[key-patchKeys.begin()].z;
                    const int i=int(tx*12),j=int(ty*16);
                    const auto sample=[&](int a,int b){return z[b][a]==-32768?height:z[b][a]*.1;};
                    const auto row=[&](int b){return std::lerp(sample(i,b),sample(i+1,b),tx*12-i);};
                    height=std::lerp(height,std::lerp(row(j),row(j+1),ty*16-j),std::min(1.,(40.-distance)/12.));
                }
            }
        }
        col={wet?distance:-distance,height,relief?.1*field(&Node::level):0.,weight,relief&&field(&Node::sea)>.5};
        return true;
    }
};
}
