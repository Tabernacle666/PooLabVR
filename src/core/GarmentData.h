#pragma once
#include "HairScene.h"
#include <map>
#include <set>

namespace OASIS::Hair02 {
struct ChestPoint {uint32_t vertex;float mass,left,right;};
static_assert(sizeof(ChestPoint)==16);
// Area-lumped tissue masses are used only by the animated carrier.
inline std::vector<ChestPoint> makeChest(const Layout& avatar){
    const auto& n=avatar.sizes;
    const unsigned base[]={0,n[0],n[0]+n[1]};
    std::vector<double> area(n[0]+n[1]+n[2]);
    double surface=0;
    for(auto& item:avatar.items){
        auto [a,b,c,part]=item.triangle;
        for(unsigned j:{a,b,c})area[base[part]+j]+=item.area/3;
        surface+=item.area;
    }
    double moment=0,total=0;
    for(unsigned part=0;part<avatar.chest.size();part++)
        for(auto s:avatar.chest[part]){
            double w=area[base[part]+s.vertex]*s.weight;
            total+=w;moment+=w*std::abs(s.x);
        }
    if(!(moment>0))return {};
    const double width=moment/total;
    std::vector<ChestPoint> sites;
    double left=0,right=0;
    for(unsigned part=0;part<avatar.chest.size();part++)
        for(auto s:avatar.chest[part]){
            unsigned i=base[part]+s.vertex;
            float mass=float(avatar.mass*area[i]/surface);
            float b=s.weight*float(std::clamp((s.x/width+1)*.5,0.,1.));
            float a=s.weight-b;
            left+=mass*a;right+=mass*b;
            sites.push_back({i,mass,a,b});
        }
    if(!(left>0&&right>0))return {};
    return sites;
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
        if(!shared)continue;
        // A seam can exceed thread-group storage while its independent
        // components fit. Never put the same point in concurrent groups.
        std::vector<unsigned> parent(n),used(n);
        for(unsigned i=0;i<n;i++)parent[i]=i;
        auto root=[&](unsigned i){
            while(i!=parent[i])i=parent[i]=parent[parent[i]];
            return i;
        };
        for(size_t c=0;c<join.rows.size();c++)for(auto& row:join.rows[c]){
            auto a=root(row.id[0]);
            for(unsigned k=1;k<(c<join.colors?3u:4u);k++)parent[root(row.id[k])]=a;
            for(unsigned k=0;k<(c<join.colors?3u:4u);k++)used[row.id[k]]=1;
        }
        std::vector<unsigned> count(n);
        for(unsigned i=0;i<n;i++)if(used[i])count[root(i)]++;
        unsigned free=0;
        std::vector<size_t> group(n);
        for(unsigned i=0;i<n;i++)if(count[i]){
            if(count[i]>capacity)throw std::runtime_error("Connected textile seam exceeds group storage");
            if(count[i]>free){joins.push_back(make());free=capacity;}
            group[i]=joins.size()-1;
            free-=count[i];
        }
        for(size_t c=0;c<join.rows.size();c++)for(auto& row:join.rows[c])
            joins[group[root(row.id[0])]].rows[c].push_back(row);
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
// Estimate a common internal rate from the shortest sampled material
// wavelength (two mean rest edges). Reconstruct the metric from the
// stored gradients, including zero-compliance shells. Units: m, kg, N/m.
inline double materialRate(const Outfit& o){
    double rate=0;
    for(unsigned part=0;part<2;part++){
        unsigned first=part?o.split:0,last=part?unsigned(o.vertices.size()):o.split;
        double mass=0,area=0,edges=0;
        for(unsigned i=first;i<last;i++)mass+=1./o.vertices[i].inverseMass;
        unsigned start=o.batches[o.batches[2*part]],end=o.batches[o.batches[2*part+1]];
        for(unsigned j=start;j<end;j++){
            const auto& r=o.rows[j];
            double a=r.u[1],b=r.u[2],c=r.v[1],d=r.v[2],det=std::abs(a*d-b*c);
            if(!(det>0))throw std::runtime_error("Singular fabric chart");
            area+=(r.id[3]&3u)/(2*det);
            edges+=(std::hypot(d,b)+std::hypot(c,a)+std::hypot(d+c,a+b))/det;
        }
        const auto& k=o.swatch[part].tensor;
        double speed=std::sqrt(std::max({k[0],k[2],k[3]})*area/mass);
        rate=std::max(rate,speed/(2*edges/(3*(end-start))));
    }
    return rate;
}

// The renderer uses its own corner order and rounded edge strips. A
// vertex is carried by one material triangle and its local rest offset.
// No avatar bindings are consumed by this pass.
struct DrapeData {
    std::vector<PatternVertex> vertices;
    std::vector<unsigned> topology;
    DrapeData(const Outfit& surface,const Outfit& grid,const std::vector<DrapeLink>& links){
        const unsigned n=unsigned(surface.vertices.size()),faces=unsigned(surface.rim.size());
        vertices.resize(n);
        auto pos=[](const PatternVertex& v){return V{v.start[0],v.start[1],v.start[2]};};
        auto dot=[](V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        for(unsigned i=0;i<n;i++){
            auto& dst=vertices[i];dst.radius=surface.vertices[i].radius;
            if(links.empty()){dst.bind[0]=i;continue;}
            const auto& link=links[i];
            auto t=&grid.indices[3*link.face];
            for(unsigned k=0;k<3;k++)dst.bind[k]=t[k];
            dst.bind[3]=1;
            V a=pos(grid.vertices[t[0]]),b=pos(grid.vertices[t[1]]),c=pos(grid.vertices[t[2]]);
            V x=b-a,z=cross(x,c-a);
            if(!(norm(z)>0))throw std::runtime_error("Degenerate textile binding");
            x=x*(1/norm(x));z=z*(1/norm(z));
            V delta=pos(surface.vertices[i])-(a+(b-a)*link.u+(c-a)*link.v);
            dst.offset[0]=float(dot(x,delta));dst.offset[1]=float(dot(cross(z,x),delta));
            dst.offset[2]=float(dot(z,delta));dst.start[0]=link.u;dst.start[1]=link.v;
        }
        // Four words per face, n+1 fan offsets, then two rim neighbours per vertex.
        const size_t edge=4ull*faces+n+1;
        topology.resize(edge+2*n);
        std::vector<std::vector<unsigned>> fans(n);
        unsigned cursor=0;
        for(unsigned f=0;f<faces;f++){
            const auto* t=&surface.indices[3*f];
            unsigned rim=surface.rim[f];
            topology[4*f+3]=(cursor<<3)|rim;
            cursor+=6+2*Outfit::rimSections*std::popcount(rim);
            for(unsigned k=0;k<3;k++){
                unsigned a=t[k],b=t[(k+1)%3],c=t[(k+2)%3];
                topology[4*f+k]=a;
                fans[a].insert(fans[a].end(),{b,c,f});
                if(rim&(1u<<k)){topology[edge+2*a+1]=b;topology[edge+2*b]=a;}
            }
        }
        for(unsigned i=0;i<n;i++){
            topology[4*faces+i]=unsigned(topology.size());
            topology.insert(topology.end(),fans[i].begin(),fans[i].end());
        }
        topology[4*faces+n]=unsigned(topology.size());
    }
};
struct FabricData {
    // BVH order, material row order and draw order differ.
    struct Face {uint32_t id[3],draw;uint32_t surface;float workWeight;uint32_t part,row;};
    static_assert(sizeof(Face)==32);
    std::vector<Face> indices;
    std::vector<unsigned> adjacent;
    std::vector<MaterialRow> rows;
    std::vector<unsigned> batches;
    unsigned tiles{},joins{};
    using Key=std::array<uint32_t,3>;
    unsigned elements{};
    unsigned loopTable{},loopCount{};

    // The archive marks sewn elastic, including OPEN leg and back bindings.
    // Recover a closed ribbon only from an annulus of edge-adjacent tape
    // triangles. A corner touching another band is not a seam between them.
    // Y reports mean tensile strain for each annulus. The simulation
    // always uses the individual material rows, even on a closed ribbon.
    void closedTapes(const std::vector<Key>& faces,const std::vector<unsigned>& rowId){
        using Edge=std::pair<unsigned,unsigned>;
        auto edge=[](unsigned a,unsigned b){return Edge{std::min(a,b),std::max(a,b)};};
        std::map<Edge,std::vector<unsigned>> incident;
        std::vector<unsigned> tape;
        for(unsigned f=0;f<faces.size();++f){
            const auto& r=rows[rowId[f]];
            if(!(r.id[3]&0x80000000u)||r.u[3]<=0)continue;
            tape.push_back(f);
            const auto& t=faces[f];
            for(unsigned k=0;k<3;++k)incident[edge(t[k],t[(k+1)%3])].push_back(f);
        }
        std::vector<unsigned char> seen(faces.size());
        std::vector<unsigned> headers;
        for(auto seed:tape){
            if(seen[seed])continue;
            std::vector<unsigned> piece{seed};
            seen[seed]=1;
            std::set<unsigned> vertices;
            std::map<unsigned,std::vector<unsigned>> rim;
            bool manifold=true;
            for(size_t j=0;j<piece.size();++j){
                auto t=faces[piece[j]];
                for(unsigned k=0;k<3;++k){
                    unsigned a=t[k],b=t[(k+1)%3];
                    vertices.insert(a);
                    const auto& fan=incident.at(edge(a,b));
                    if(fan.size()==1){rim[a].push_back(b);rim[b].push_back(a);}
                    if(fan.size()>2)manifold=false;
                    for(auto f:fan)if(!seen[f]){seen[f]=1;piece.push_back(f);}
                }
            }
            // For triangles with manifold boundary, 2*chi = 2V - F - B.
            if(!manifold||rim.empty()||2*vertices.size()!=piece.size()+rim.size())continue;
            for(const auto& entry:rim)if(entry.second.size()!=2)manifold=false;
            if(!manifold)continue;
            unsigned boundaries=0;
            while(!rim.empty()){
                ++boundaries;
                auto prev=rim.begin()->first,cur=prev;
                while(true){
                    auto it=rim.find(cur);
                    if(it==rim.end())break;
                    auto& next=it->second;
                    unsigned following=next[next[0]==prev?1:0];
                    rim.erase(it);
                    prev=cur;cur=following;
                }
            }
            if(boundaries!=2)continue;
            headers.push_back(unsigned(batches.size()));
            batches.push_back(unsigned(piece.size()));
            batches.insert(batches.end(),piece.begin(),piece.end());
        }
        loopTable=unsigned(batches.size());
        loopCount=unsigned(headers.size());
        batches.push_back(loopCount);
        batches.push_back(elements);
        batches.insert(batches.end(),headers.begin(),headers.end());
    }

    explicit FabricData(const Outfit& cut){
        auto o=cut;
        std::vector<Key> material(o.indices.size()/3);
        auto key=[](unsigned a,unsigned b,unsigned c){Key t{a,b,c};std::sort(t.begin(),t.end());return t;};
        std::map<Key,unsigned> lookup;
        std::vector<Item> items;
        std::vector<std::vector<unsigned>> fan(o.vertices.size()),corners(o.vertices.size());
        auto start=[&](uint32_t i){auto p=o.vertices[i].start;return V{p[0],p[1],p[2]};};
        for(size_t i=0;i<o.indices.size();i+=3){
            auto p=o.indices.data()+i;
            if(!lookup.emplace(key(p[0],p[1],p[2]),unsigned(i/3)).second)
                throw std::runtime_error("Duplicate textile triangle");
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
                    // Full caliper at the thicker end of this sewn edge, in metres.
                    r.u[2]=2*std::max(o.vertices[a].radius,o.vertices[b].radius);
                    // Spare hinge fields record both incident face IDs.
                    r.v[0]=float(face);
                    r.v[1]=float(lookup.at(key(a,b,offset+r.id[3])));
                    continue;
                }
                r.v[3]=float(face);
                material[face]={a,b,c};
            }
        }
        tileRows(o);
        std::vector<unsigned> rowId(o.indices.size()/3,~0u);
        for(unsigned j=0;j<o.tiles+o.joins;j++){
            auto t=&o.batches[6*j];
            for(unsigned i=o.batches[t[0]];i<o.batches[t[1]];i++)
                rowId[unsigned(o.rows[i].v[3])]=i;
        }
        if(std::find(rowId.begin(),rowId.end(),~0u)!=rowId.end())
            throw std::runtime_error("Missing textile material row");
        for(auto t:sortedFaces(std::move(items))){
            unsigned row=rowId[t.part];
            indices.push_back({{t.a,t.b,t.c},t.part,0,
                float(o.rows[row].id[3]&3u),unsigned(t.a>=o.split),row});
        }
        rows=std::move(o.rows);batches=std::move(o.batches);
        tiles=o.tiles;joins=o.joins;
        elements=unsigned(batches.size());
        for(unsigned i=0;i<material.size();i++){
            auto f=material[i];
            batches.insert(batches.end(),{f[0],f[1],f[2],rowId[i]});
        }
        closedTapes(material,rowId);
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
