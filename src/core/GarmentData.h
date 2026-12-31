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
    unsigned graph{},nodes{},arcs{},islands{},elements{},vertexNodes{},limits{},straps{},stripCount{};
    unsigned loopTable{},loopCount{};

    // The archive marks sewn elastic, including OPEN leg and back bindings.
    // Recover a closed ribbon only from an annulus of edge-adjacent tape
    // triangles. A corner touching another band is not a seam between them.
    // Store one list of material faces per loop. No avatar coordinates or
    // assumptions about row order, tile boundaries or the number of rails.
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
            std::map<unsigned,unsigned> vertices;
            std::map<unsigned,std::vector<unsigned>> rim;
            bool manifold=true;
            for(size_t j=0;j<piece.size();++j){
                auto t=faces[piece[j]];
                for(unsigned k=0;k<3;++k){
                    unsigned a=t[k],b=t[(k+1)%3];
                    ++vertices[a];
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
            for(auto f:piece){
                // XPD4 uses bits 2..15 and 16..29 for the working draws.
                // Bit 30 belongs only to the runtime copy of a closed tape.
                rows[rowId[f]].id[3]|=0x40000000u;
                batches.push_back(f);
            }
        }
        loopTable=unsigned(batches.size());
        loopCount=unsigned(headers.size());
        batches.push_back(loopCount);
        batches.push_back(elements);
        batches.insert(batches.end(),headers.begin(),headers.end());
    }

    // A constraint is |sum(g_i x_i)| <= reach. The Schur matrix of the
    // draw constraints is G M^-1 G'. For a simultaneous dual step use
    // H_j = sum_i |g_ji| sum_k |g_ki| / m_i. H-G M^-1 G' is PSD by
    // Cauchy-Schwarz. These are mobilities, not material spring constants.
    // Condense the gradients BEFORE taking absolute values. In particular,
    // a rigid cup has one mass, even at a seam with several corner ids.
    void drawGraph(const Outfit& o,const std::vector<Key>& faces,
                   const std::vector<unsigned>& rowId,const std::vector<unsigned>& node){
        std::vector<double> mass(nodes),weight(nodes);
        for(unsigned i=0;i<node.size();i++)mass[node[i]]+=1./o.vertices[i].inverseMass;
        auto coefficients=[&](unsigned f,unsigned axis){
            auto& r=rows[rowId[f]];
            auto g=axis?r.v:r.u;
            std::array<double,3> c={-double(g[1])-g[2],g[1],g[2]};
            for(unsigned k=1;k<3;k++)for(unsigned j=0;j<k;j++)
                if(node[faces[f][j]]==node[faces[f][k]]){
                    c[j]+=c[k];c[k]=0;break;
                }
            return c;
        };
        for(unsigned f=0;f<faces.size();f++)for(unsigned a=0;a<2;a++){
            auto c=coefficients(f,a);
            for(unsigned k=0;k<3;k++)weight[node[faces[f][k]]]+=std::abs(c[k]);
        }
        limits=unsigned(batches.size());
        for(unsigned f=0;f<faces.size();f++)for(unsigned a=0;a<2;a++){
            auto c=coefficients(f,a);
            double h=0;
            for(unsigned k=0;k<3;k++){
                auto id=node[faces[f][k]];
                h+=std::abs(c[k])*weight[id]/mass[id];
            }
            batches.push_back(std::bit_cast<unsigned>(float(h>0?1/h:0)));
        }

        // XPD4 upper cuts: patterns.upper and brume.upper write complete
        // circumferential rings first, then the two shoulder strips. Infer
        // their sections from the shared seams, independently of resolution.
        // Triangle pairs are (a,b,c),(a,c,d), with either winding of the
        // longitudinal direction. An unstructured cut keeps the full G solve.
        const unsigned quads=o.firstFaces/2;
        if(!quads||o.firstFaces%2)return;
        auto quad=[&](unsigned q){return &o.indices[6*q];};
        unsigned around=quad(0)[1],start=0;
        if(!around)return;
        while(start<quads&&quad(start)[0]==start&&quad(start)[1]==start+around)++start;
        if(start==0||start%around||start==quads)return;
        const unsigned ringEnd=start+around;
        std::vector<unsigned> strips;
        // One longitudinal constraint per section, integrated over its
        // width. Average the V derivatives in material coordinates, never
        // the straight distance from cup to back. The triangle inequality
        // makes this a necessary bound already implied by the yarn limits.
        struct Section {
            std::map<unsigned,double> corner,gradient;
            double diagonal{},lower{};
        };
        std::map<unsigned,unsigned> owner;
        unsigned sectionIndex=0;
        auto bits=[](double x){return std::bit_cast<unsigned>(float(x));};
        while(start<quads){
            unsigned width=0;
            while(start+width<quads&&quad(start+width)[0]<ringEnd)++width;
            if(!width)return;
            unsigned scratch=6*start; // three edge blocks per triangle
            std::vector<Section> sections;
            do{
                if(start+width>quads)return;
                Section s;
                double span=0;
                for(unsigned f=2*start;f<2*(start+width);f++){
                    const auto& r=rows[rowId[f]];
                    if(r.u[3]==0)return;
                    // Inverse ply area cancels when normalizing the mean.
                    double area=1./r.u[3];
                    span+=area*(1+double((r.id[3]>>16)&0x3fff)/10000.);
                    auto id=faces[f];
                    for(unsigned k=1;k<3;k++){
                        double g=area*r.v[k];
                        s.corner[id[k]]+=g;s.corner[id[0]]-=g;
                    }
                }
                for(auto& [i,g]:s.corner){g/=span;s.gradient[node[i]]+=g;}
                for(auto [i,g]:s.gradient){
                    s.diagonal+=g*g/mass[i];
                    if(!sections.empty()){
                        auto& prior=sections.back().gradient;
                        if(auto j=prior.find(i);j!=prior.end())s.lower+=g*j->second/mass[i];
                    }
                    // Two sections can share a cross-section, two independent
                    // dispatch groups must never write the same condensed node.
                    unsigned at=sectionIndex;
                    auto [it,fresh]=owner.emplace(i,at);
                    if(!fresh&&it->second+1!=at)return;
                    it->second=at;
                }
                if(!(s.diagonal>0))return;
                sections.push_back(std::move(s));
                ++sectionIndex;start+=width;
            }while(quad(start-1)[2]>=ringEnd);
            ++sectionIndex; // a separate strip cannot share the preceding row
            unsigned length=unsigned(sections.size());
            unsigned base=unsigned(batches.size());
            strips.push_back(base);
            batches.insert(batches.end(),{length,scratch});
            batches.resize(batches.size()+length*5);
            batches.push_back(2*width); // triangle count per interval for damage
            for(unsigned j=0;j<length;j++){
                auto& s=sections[j];
                unsigned h=base+2+5*j;
                batches[h]=bits(s.diagonal);batches[h+1]=bits(s.lower);
                batches[h+2]=unsigned(batches.size());
                for(auto [i,g]:s.corner)batches.insert(batches.end(),{i,bits(g)});
                batches[h+3]=unsigned(batches.size());
                for(auto [i,g]:s.gradient){
                    if(j&&sections[j-1].gradient.count(i))continue;
                    double next=0;
                    if(j+1<length){
                        auto& after=sections[j+1].gradient;
                        if(auto k=after.find(i);k!=after.end())next=k->second;
                    }
                    batches.insert(batches.end(),{i,bits(g/mass[i]),bits(next/mass[i])});
                }
                batches[h+4]=unsigned(batches.size());
            }
        }
        straps=unsigned(batches.size());
        stripCount=unsigned(strips.size());
        batches.insert(batches.end(),strips.begin(),strips.end());
    }
    // Build one sparse system per connected piece before any tile renumbering.
    // A zero-compliance shell has already had its shape/rotation solved in
    // XPBD. Give it one translation for this correction, never an anchor or
    // a finite substitute stiffness. Use material winding for all three blocks.
    void tensionGraph(const Outfit& o,const std::vector<Key>& faces,const std::vector<bool>& hard,
                      const std::vector<unsigned>& rowId){
        std::vector<unsigned> parent(o.vertices.size());
        for(unsigned i=0;i<parent.size();i++)parent[i]=i;
        auto root=[&](unsigned i){
            while(i!=parent[i])i=parent[i]=parent[parent[i]];
            return i;
        };
        for(unsigned i=0;i<faces.size();i++)if(hard[i]){
            auto f=faces[i];
            parent[root(f[1])]=root(f[0]);parent[root(f[2])]=root(f[0]);
        }
        std::vector<std::vector<unsigned>> members(parent.size());
        for(unsigned i=0;i<parent.size();i++)members[root(i)].push_back(i);
        std::vector<std::map<unsigned,std::vector<unsigned>>> links(parent.size());
        for(unsigned i=0;i<faces.size();i++)for(unsigned k=0;k<3;k++){
            unsigned a=root(faces[i][k]),b=root(faces[i][(k+1)%3]);
            if(a==b)continue;
            links[a][b].push_back(3*i+k);
            links[b][a].push_back((3*i+k)|0x80000000u); // transpose
        }
        // Pack each island contiguously. No iteration or readback on the CPU.
        std::vector<unsigned> id(parent.size(),~0u),order,starts;
        for(unsigned i=0;i<parent.size();i++)if(!members[i].empty()&&id[i]==~0u){
            starts.push_back(unsigned(order.size()));
            id[i]=unsigned(order.size());order.push_back(i);
            for(size_t n=starts.back();n<order.size();n++)
                for(auto& [j,blocks]:links[order[n]])if(id[j]==~0u){
                    id[j]=unsigned(order.size());order.push_back(j);
                }
        }
        nodes=unsigned(order.size());islands=unsigned(starts.size());starts.push_back(nodes);
        graph=unsigned(batches.size());
        batches.insert(batches.end(),starts.begin(),starts.end());
        auto table=batches.size();
        batches.resize(table+4*nodes);
        for(unsigned i:order){
            size_t h=table+4*id[i];
            batches[h]=unsigned(batches.size());
            batches.insert(batches.end(),members[i].begin(),members[i].end());
            batches[h+1]=unsigned(batches.size());
            batches[h+3]=arcs;
            for(auto& [j,blocks]:links[i]){
                batches.push_back(id[j]);batches.push_back(unsigned(blocks.size()));
                batches.insert(batches.end(),blocks.begin(),blocks.end());
                ++arcs;
            }
            batches[h+2]=unsigned(batches.size());
        }
        std::vector<unsigned> vertexNode(parent.size());
        for(unsigned i=0;i<parent.size();i++)vertexNode[i]=id[root(i)];
        vertexNodes=unsigned(batches.size());
        batches.insert(batches.end(),vertexNode.begin(),vertexNode.end());
        drawGraph(o,faces,rowId,vertexNode);
    }
    explicit FabricData(const Outfit& cut){
        auto o=cut;
        std::vector<Key> material(o.indices.size()/3);
        std::vector<bool> hard(material.size());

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
                    // Full caliper at the thicker end of this sewn edge, in metres.
                    r.u[2]=2*std::max(o.vertices[a].radius,o.vertices[b].radius);
                    // Spare hinge fields record both incident face IDs.
                    r.v[0]=float(face);
                    r.v[1]=float(lookup.at(key(a,b,offset+r.id[3])));
                    continue;
                }
                r.v[3]=float(face);
                material[face]={a,b,c};
                hard[face]=r.u[3]==0;
            }
        }
        tileRows(o);
        std::vector<unsigned> rowId(o.indices.size()/3);
        for(unsigned j=0;j<o.tiles+o.joins;j++){
            auto t=&o.batches[6*j];
            for(unsigned i=o.batches[t[0]];i<o.batches[t[1]];i++)
                rowId[unsigned(o.rows[i].v[3])]=i;
        }
        // Geometry is emitted in pattern order. Keep the first output
        // vertex and four flags with the face when it moves into BVH order.
        std::vector<uint32_t> surface(o.rim.size());
        unsigned cursor=0;
        for(size_t f=0;f<surface.size();f++){
            surface[f]=(cursor<<4)|(unsigned(o.rounded)<<3)|o.rim[f];
            cursor+=6;
            if(o.rounded)cursor+=2*Outfit::rimSections*std::popcount(unsigned(o.rim[f]));
        }
        for(auto t:sortedFaces(std::move(items))){
            unsigned row=rowId[t.part];
            indices.push_back({{t.a,t.b,t.c},t.part,surface[t.part],
                float(o.rows[row].id[3]&3u),unsigned(t.a>=o.split),row});
        }
        rows=std::move(o.rows);batches=std::move(o.batches);
        tiles=o.tiles;joins=o.joins;
        tensionGraph(o,material,hard,rowId);
        elements=unsigned(batches.size());
        for(unsigned i=0;i<material.size();i++){
            auto f=material[i];
            batches.insert(batches.end(),{f[0],f[1],f[2],rowId[i]});
        }
        closedTapes(material,rowId);
        const size_t border=2*(fan.size()+1);
        adjacent.resize(border+(o.rounded?2*fan.size():0));
        if(o.rounded){
            // The two incident boundary edges give the same tangent on
            // both sides of a seam, including the strap attachments.
            for(size_t f=0;f<o.rim.size();f++)for(unsigned k=0;k<3;k++)
                if(o.rim[f]&(1u<<k)){
                    unsigned a=o.indices[3*f+k],b=o.indices[3*f+(k+1)%3];
                    adjacent[border+2*a+1]=b;
                    adjacent[border+2*b]=a;
                }
        }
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
