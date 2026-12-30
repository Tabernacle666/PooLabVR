#pragma once
#include "HairScene.h"
#include <numbers>
#include <map>

namespace OASIS::Hair02 {
struct Patch {float mass,k,damping;uint32_t part;float sharedWeight=0,sharedInverse=0;};
struct ChestPoint {uint32_t vertex;float mass,left,right;};
static_assert(sizeof(Patch)==24 && sizeof(ChestPoint)==16);
// Lump the existing surface masses onto two translations. The average
// lateral distance supplies the blend width across the sternum.
inline std::vector<ChestPoint> makeChest(const Layout& avatar,std::vector<Patch>& skin){
    const auto& n=avatar.sizes;
    const unsigned base[]={0,n[0],n[0]+n[1]};
    std::vector<ChestPoint> sites;
    double moment=0,total=0;
    for(unsigned part=0;part<avatar.chest.size();part++){
        for(auto s:avatar.chest[part]){
            unsigned i=base[part]+s.vertex;
            double mass=skin[i].mass*s.weight;
            total+=mass;moment+=mass*std::abs(s.x);
        }
    }
    if(!(moment>0))return {};
    const double width=moment/total;
    double left=0,right=0;
    auto add=[&](Layout::Site s,unsigned vertex,float mass){
        float b=s.weight*float(std::clamp((s.x/width+1)*.5,0.,1.));
        float a=s.weight-b;
        left+=mass*a;right+=mass*b;
        sites.push_back({vertex,mass,a,b});
    };
    for(unsigned part=0;part<avatar.chest.size();part++){
        for(auto s:avatar.chest[part]){
            unsigned i=base[part]+s.vertex;
            add(s,i,skin[i].mass);
        }
    }
    if(!(left>0&&right>0))return {};
    for(auto s:sites){
        Patch& p=skin[s.vertex];
        p.sharedWeight=s.left+s.right;
        p.sharedInverse=float(s.left*s.left/left+s.right*s.right/right);
    }
    return sites;
}
inline std::vector<Patch> makePatches(const Layout& avatar){
    // Lump the unaccessorized body mass over rest surface area. An effective
    // circular punch has stiffness 2 E* r. Boyer et al. 2007, PMID 18003026:
    // midpoint effective modulus and ratio of midpoint damping to stiffness.
    constexpr double modulus=(13.2e3+33.4e3)/2,relaxation=(.08+.121)/(47.3+128.3);
    const auto& n=avatar.sizes;
    const unsigned base[]={0,n[0],n[0]+n[1]};
    std::vector<double> areas(n[0]+n[1]+n[2]);
    double total=0;
    for(auto& item:avatar.items){
        auto [a,b,c,part]=item.triangle;
        unsigned first=base[part];
        for(unsigned j:{a,b,c})areas[first+j]+=item.area/3;
        total+=item.area;
    }
    std::vector<Patch> patches;
    for(unsigned i=0;i<areas.size();i++){
        double k=2*modulus*std::sqrt(areas[i]/std::numbers::pi);
        unsigned part=unsigned(i>=base[1])+unsigned(i>=base[2]);
        patches.push_back({float(avatar.mass*areas[i]/total),float(k),float(k*relaxation),part});
    }
    return patches;
}
inline std::vector<std::array<unsigned,4>> populations(const Scalp& scalp){
    std::vector<std::array<unsigned,4>> counts(scalp.guides.size());
    for(auto& r:scalp.roots)for(unsigned i=0;i<3;i++)
        counts[r.guide&0x1fffffff][i]+=(r.guide>>(29+i))&1;
    unsigned start=0;
    for(auto& c:counts){c[3]=start;start+=c[2];}
    // The first n entries are headers. Store a permutation of the immutable
    // root IDs after them. Each density is a prefix of its guide's list.
    auto cursor=counts;
    counts.resize(counts.size()+scalp.roots.size());
    for(unsigned mask:{7u,6u,4u})for(unsigned i=0;i<scalp.roots.size();i++){
        unsigned tag=scalp.roots[i].guide;
        if((tag>>29)==mask)counts[cursor.size()+cursor[tag&0x1fffffff][3]++][0]=i;
    }
    for(unsigned i=0;i<cursor.size();i++)
        if(cursor[i][3]!=counts[i][3]+counts[i][2])throw std::runtime_error("Non-nested hair density");
    // After the density permutation, one (first,degree) pair per guide.
    size_t base=counts.size();
    counts.resize(base+scalp.adjacent.size());
    for(size_t i=0;i<scalp.adjacent.size();i++){
        counts[base+i]={unsigned(counts.size()),unsigned(scalp.adjacent[i].size()),0,0};
        for(auto other:scalp.adjacent[i])counts.push_back({other,0,0,0});
    }
    return counts;
}
inline std::vector<Triangle> sortedFaces(std::vector<Item> items){
    partition(items,0,items.size());
    std::vector<Triangle> ids;
    for(auto& i:items)ids.push_back(i.triangle);
    return ids;
}
// Partition the coloured rows once on load. Interior tiles have no shared
// vertices. A second dispatch solves all cross-tile rows on the SAME particles.
inline void tileRows(Outfit& o){
    constexpr unsigned capacity=32768/sizeof(float[4]);
    struct Tile {
        unsigned part,colors;
        std::vector<std::vector<MaterialRow>> rows;
    };
    std::vector<Tile> tiles,joins;
    for(unsigned part=0;part<2;part++){
        unsigned begin=o.batches[2*part],middle=o.batches[2*part+1];
        unsigned end=part?o.batches.back():o.batches[2]-1;
        auto make=[&](){return Tile{part,middle-begin,std::vector<std::vector<MaterialRow>>(end-begin)};};
        unsigned n=part?unsigned(o.vertices.size())-o.split:o.split;
        auto first=tiles.size();
        for(unsigned j=0;j<n;j+=capacity)tiles.push_back(make());
        auto join=make();
        bool shared=false;
        for(unsigned c=begin;c<end;c++){
            for(unsigned i=o.batches[c];i<o.batches[c+1];i++){
                auto row=o.rows[i];
                unsigned block=row.id[0]/capacity;
                bool local=true;
                for(unsigned j=0;j<(c<middle?3u:4u);j++)local&=row.id[j]/capacity==block;
                (local?tiles[first+block]:join).rows[c-begin].push_back(row);
                shared|=!local;
            }
        }
        if(shared)joins.push_back(std::move(join));
    }
    o.tiles=unsigned(tiles.size());o.joins=unsigned(joins.size());
    for(auto& join:joins)tiles.push_back(std::move(join));
    auto& table=o.batches;
    constexpr unsigned fields=6;
    table.assign(tiles.size()*fields,0);
    o.rows.clear();
    unsigned cursor=0;
    for(auto& tile:tiles){
        std::map<unsigned,unsigned> local;
        unsigned header=cursor;cursor+=fields;
        table[header]=unsigned(table.size());
        for(unsigned c=0;c<tile.rows.size();c++){
            if(c==tile.colors)table[header+1]=unsigned(table.size());
            if(tile.rows[c].empty())continue;
            table.push_back(unsigned(o.rows.size()));
            for(auto row:tile.rows[c]){
                for(unsigned j=0;j<(c<tile.colors?3u:4u);j++){
                    auto id=row.id[j]+(tile.part?o.split:0u);
                    row.id[j]=local.emplace(id,unsigned(local.size())).first->second;
                }
                o.rows.push_back(row);
            }
        }
        table[header+2]=unsigned(table.size());
        table.push_back(unsigned(o.rows.size()));
        if(local.size()>capacity)throw std::runtime_error("Textile seam exceeds group storage");
        auto first=unsigned(table.size());
        table[header+3]=first;table[header+4]=unsigned(local.size());table[header+5]=tile.part;
        table.resize(first+local.size());
        for(auto [id,index]:local)table[first+index]=id;
    }
}
struct FabricData {
    // BVH order, material row order and draw order differ.
    struct Face {uint32_t id[3],draw;uint32_t rim;float workWeight;uint32_t part,row;};
    static_assert(sizeof(Face)==32);
    std::vector<Face> indices;
    std::vector<unsigned> adjacent;
    std::vector<MaterialRow> rows;
    std::vector<unsigned> batches;
    unsigned tiles{},joins{};
    explicit FabricData(const Outfit& cut){
        auto o=cut;
        using Key=std::array<uint32_t,3>;

        auto key=[](unsigned a,unsigned b,unsigned c){Key t{a,b,c};std::sort(t.begin(),t.end());return t;};

        std::map<Key,unsigned> lookup;


        std::vector<Item> items;
        std::vector<std::vector<unsigned>> fan(o.vertices.size()),corners(o.vertices.size());
        auto start=[&](uint32_t i){auto p=o.vertices[i].start;return V{p[0],p[1],p[2]};};
        for(size_t i=0;i<o.indices.size();i+=3){
            auto p=o.indices.data()+i;
            lookup.emplace(key(p[0],p[1],p[2]),unsigned(i/3));
            // The first corner owns the body candidates of this face. Its
            // other corners bound the patch, independently of BVH/draw order.
            auto& patch=corners[p[0]];
            for(unsigned j:{p[1],p[2]})
                if(std::find(patch.begin(),patch.end(),j)==patch.end())patch.push_back(j);
            items.push_back({{p[0],p[1],p[2],unsigned(i/3)},(start(p[0])+start(p[1])+start(p[2]))*(1./3)});
            for(unsigned k=0;k<3;k++){
                fan[p[k]].push_back(p[(k+1)%3]);
                fan[p[k]].push_back(p[(k+2)%3]);
                fan[p[k]].push_back(unsigned(i/3));
            }
        }
        for(unsigned part=0;part<2;part++){
            auto offset=part?o.split:0u;
            auto begin=o.batches[2*part],middle=o.batches[2*part+1];
            auto end=part?o.batches.back():o.batches[2]-1;
            for(unsigned i=o.batches[begin];i<o.batches[end];i++){
                auto& r=o.rows[i];
                unsigned a=offset+r.id[0],b=offset+r.id[1],c=offset+r.id[2];
                auto face=lookup.at(key(a,b,c));
                if(i>=o.batches[middle]){
                    // Spare hinge fields record both incident face IDs.
                    r.v[0]=float(face);
                    r.v[1]=float(lookup.at(key(a,b,offset+r.id[3])));
                    continue;
                }
                r.v[3]=float(face);
            }
        }
        tileRows(o);
        std::vector<unsigned> rowId(o.indices.size()/3);
        for(unsigned j=0;j<o.tiles+o.joins;j++){
            auto t=&o.batches[6*j];
            for(unsigned i=o.batches[t[0]];i<o.batches[t[1]];i++)
                rowId[unsigned(o.rows[i].v[3])]=i;
        }
        for(auto t:sortedFaces(std::move(items))){
            unsigned row=rowId[t.part];
            indices.push_back({{t.a,t.b,t.c},t.part,o.rim[t.part],
                float(o.rows[row].id[3]&0x7fffffffu),unsigned(t.a>=o.split),row});
        }
        rows=std::move(o.rows);batches=std::move(o.batches);
        tiles=o.tiles;joins=o.joins;
        adjacent.resize(2*(fan.size()+1));
        for(size_t i=0;i<fan.size();i++){
            adjacent[i]=unsigned(adjacent.size());
            adjacent.insert(adjacent.end(),fan[i].begin(),fan[i].end());
        }
        adjacent[fan.size()]=unsigned(adjacent.size());
        size_t base=fan.size()+1;
        for(size_t i=0;i<corners.size();i++){
            adjacent[base+i]=unsigned(adjacent.size());
            adjacent.insert(adjacent.end(),corners[i].begin(),corners[i].end());
        }
        adjacent[base+corners.size()]=unsigned(adjacent.size());
    }
};
}
