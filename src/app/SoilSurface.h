#pragma once
#include "SoilPatch.h"
#include <array>

namespace OASIS::Matter {

// A continuous surface derived from conserved columns. Grid vertices average
// the four adjacent cell means; the integral of a changed column over the
// resulting triangulation is exactly its changed volume. Zero displacement
// extends into the surrounding intact ground, including negative keys.
struct SoilSurfaceVertex { double x{}, y{}, heightM{}; };
using SoilSurfaceTriangle = std::array<SoilSurfaceVertex,3>;
using SoilBackgroundHeight=double(*)(const void*,Tangent2);
class SoilSurface {
    const SoilPatch& patch_;
    std::int64_t side_;
    const void* backgroundContext_{};
    SoilBackgroundHeight background_{};
    static std::int64_t FloorDiv(std::int64_t x,std::int64_t d) {
        return x/d - (x%d < 0 ? 1 : 0);
    }
    double VertexHeight(SoilCellKey v) const {
        if(patch_.MosaicField())return patch_.BaseVertexHeight(v)+.25*(patch_.SurfaceRelief(v)+patch_.SurfaceRelief({v.x-1,v.y})+
            patch_.SurfaceRelief({v.x,v.y-1})+patch_.SurfaceRelief({v.x-1,v.y-1}));
        return .25*(patch_.SurfaceDelta(v)+patch_.SurfaceDelta({v.x-1,v.y})
            +patch_.SurfaceDelta({v.x,v.y-1})+patch_.SurfaceDelta({v.x-1,v.y-1}));
    }
    SoilSurfaceVertex Vertex(SoilCellKey v) const {
        const double cell=patch_.CellSize();
        return {double(v.x)*cell,double(v.y)*cell,VertexHeight(v)};
    }
public:
    // A page size is a publication choice, not a material resolution or extent.
    SoilSurface(const SoilPatch& patch,std::int64_t cellsPerSide,
                const void* context=nullptr,SoilBackgroundHeight background=nullptr)
        :patch_(patch),side_(cellsPerSide),backgroundContext_(context),background_(background) {}
    void SetBackground(const void* context,SoilBackgroundHeight background){backgroundContext_=context;background_=background;}
    double BackgroundHeight(Tangent2 p)const{return background_?background_(backgroundContext_,p):0.;}
    double GridHeight(SoilCellKey vertex) const { return VertexHeight(vertex); }
    double Height(Tangent2 p) const {
        return SampleHeight(p,[this](SoilCellKey v){return VertexHeight(v);});
    }
    template<class VertexSample>
    double SampleHeight(Tangent2 p,VertexSample vertex) const {
        const auto k=patch_.Key(p);
        const double cell=patch_.CellSize();
        const double u=std::clamp(p.x/cell-double(k.x),0.,1.);
        const double v=std::clamp(p.y/cell-double(k.y),0.,1.);
        const double a=vertex(k),d=vertex({k.x+1,k.y+1});
        const double base=BackgroundHeight(p);
        if(u<=v)return base+(1.-v)*a+(v-u)*vertex({k.x,k.y+1})+u*d;
        return base+(1.-u)*a+(u-v)*vertex({k.x+1,k.y})+v*d;
    }
    std::set<SoilCellKey> AffectedPages(const std::set<SoilCellKey>& cells,int halo=1) const {
        std::set<SoilCellKey> pages;
        // Each column changes four vertices, which influence the surrounding
        // nine squares. Include neighbours across all publication seams.
        // The rectangular cell halo maps to a rectangular interval of
        // page keys. Enumerate each distinct page once per source cell.
        if(halo<0)return pages;
        for(const auto k:cells){
            const auto x0=FloorDiv(k.x-halo,side_),x1=FloorDiv(k.x+halo,side_);
            const auto y0=FloorDiv(k.y-halo,side_),y1=FloorDiv(k.y+halo,side_);
            for(auto y=y0;y<=y1;++y)for(auto x=x0;x<=x1;++x)
                pages.insert({x,y});
        }
        return pages;
    }
    std::vector<SoilSurfaceTriangle> Triangles(SoilCellKey page) const {
        std::vector<SoilSurfaceTriangle> triangles;
        triangles.reserve(std::size_t(side_)*std::size_t(side_)*2u);
        const auto x0=page.x*side_,y0=page.y*side_;
        for(auto y=y0;y<y0+side_;++y)for(auto x=x0;x<x0+side_;++x){
            const auto a=Vertex({x,y}),b=Vertex({x+1,y});
            const auto c=Vertex({x,y+1}),d=Vertex({x+1,y+1});
            // Same diagonal and interpolation as Height. With x,z as the
            // tangent axes these wind upwards in the native x,y,z scene.
            triangles.push_back({a,c,d});triangles.push_back({a,d,b});
        }
        return triangles;
    }
};

} // namespace OASIS::Matter
