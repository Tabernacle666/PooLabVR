#pragma once
#include "HairScalp.h"
#include <atomic>
#include <numbers>
#include <random>

namespace OASIS::Hair02 {
// The ID selects a point in the scan model, independent of a slot or body.
// Palette index zero preserves the original material, including texture.
enum class FaceStatus : uint8_t { Idle, Saving, Saved, Full, Error, Confirm, Removed, NoSlot, Already, Removing };
struct FaceLook {
    int id=0,iris=0,lips=0,skin=0,elf=0;
    static constexpr int slots=99;
    static constexpr const char* eyes[]={"LARA17","NOISETTE","AMBRE","VERT","BLEU","GRIS","BRUN FONCE"};
    static constexpr const char* mouths[]={"LARA17","ROSE","PECHE","CORAIL","FRAMBOISE","PRUNE","BRUN ROSE"};
    static constexpr const char* skins[]={"LARA17","IVOIRE","CLAIRE","DOREE","OLIVE","CUIVREE","BRUNE","EBENE"};
    static constexpr int lastEye=int(std::size(eyes))-1,lastLip=int(std::size(mouths))-1,lastSkin=int(std::size(skins))-1;
    bool valid()const{
        return id>=0&&iris>=0&&iris<=lastEye&&lips>=0&&lips<=lastLip&&skin>=0&&skin<=lastSkin&&elf>=0&&elf<=100;
    }
    bool operator==(const FaceLook&)const=default;
    unsigned colour()const{return unsigned(iris|(lips<<8)|(skin<<16));}
};
inline std::atomic_uint faceColour{0};

struct FaceIdentity {
    // Coefficients of the Lara17 registration, produced by bake_identities.py.
    // The affine tail of the spline follows the radial coefficients.
    static constexpr unsigned modes=100;
    std::vector<V> points;
    std::vector<std::array<V,modes>> basis;
    void load(std::filesystem::path path){
        static_assert(sizeof(V)==3*sizeof(double));
        path.replace_extension(".identity");
        std::ifstream f(path,std::ios::binary);
        uint32_t h[3]{};
        if(!f.read(reinterpret_cast<char*>(h),sizeof h)||h[0]!=0x31544349||!h[1]||h[2]!=modes||
           std::filesystem::file_size(path)!=sizeof(h)+sizeof(V)*uint64_t(h[1])+sizeof(basis[0])*(uint64_t(h[1])+4))
            throw std::runtime_error("Missing or incompatible Lara17.identity");
        points.resize(h[1]);basis.resize(points.size()+4);
        if(!f.read(reinterpret_cast<char*>(points.data()),sizeof(V)*points.size())||
           !f.read(reinterpret_cast<char*>(basis.data()),sizeof(basis[0])*basis.size()))
            throw std::runtime_error("Truncated Lara17.identity");
    }
    std::vector<V> coefficients(int id)const{
        if(!id)return {};
        // Box-Muller over the standard mt19937 stream. Reopening a saved
        // face must not depend on the implementation of normal_distribution.
        std::mt19937 source{unsigned(id)};
        auto uniform=[&]{return (double(source())+.5)/(double(source.max())+1.);};
        std::vector<V> result(basis.size());
        for(unsigned i=0;i<modes;i+=2){
            double r=std::sqrt(-2*std::log(uniform())),angle=2*std::numbers::pi*uniform();
            double u=r*std::cos(angle),v=r*std::sin(angle);
            for(size_t j=0;j<basis.size();j++)
                result[j]=result[j]+basis[j][i]*u+basis[j][i+1]*v;
        }
        return result;
    }
    V displacement(V p,const std::vector<V>& c)const{
        if(c.empty())return {};
        V q=(p-V{0,1693.85,-129})*(1./62);
        auto tail=c.data()+points.size();
        V d=tail[0]+tail[1]*q.x+tail[2]*q.y+tail[3]*q.z;
        for(size_t i=0;i<points.size();i++){
            V a=q-points[i];
            double t=a.x*a.x+a.y*a.y+a.z*a.z;
            d=d+c[i]*(t*std::sqrt(t));
        }
        return d;
    }
    // Smooth boundaries at the jaw/neck, temple/ear, forehead/hairline.
    // The rolling shells and the cornea keep their common spherical seat.
    template<class Ramp>
    V skin(V p,const std::vector<V>& c,Ramp ramp)const{
        if(c.empty()||p.y<1565||p.y>1780||p.z>-50)return {};
        double x=std::abs(p.x);
        double w=ramp(1565,1590,p.y)*ramp(1780,1749,p.y)*ramp(78,58,x)*ramp(50,110,-p.z);
        if(!w)return {};
        w*=ramp(16,31,norm(V{x-31,p.y-1693.85,p.z+129}));
        return w?displacement(p,c)*w:V{};
    }
    // The top of the pinna (rig channels 43/44) tapers to a point.
    // Travel is proportional to the original upper/lower ear span.
    static constexpr double earSpan=1698-1650;
    template<class Ramp>
    static V ear(V p,double upper,int percent,Ramp ramp){
        if(!upper||!percent)return {};
        double w=ramp(1650,1714,p.y)*ramp(62,76,std::abs(p.x))*ramp(-73,-44,p.z);
        // Once the upper joint owns the majority of the weight, taper
        // only by location so the tip projects past the middle of the helix.
        double reach=earSpan*w*w*ramp(0,.5,upper)*percent/100.;
        return V{p.x<0?-1.:1.,1,1}*(reach/std::sqrt(3.));
    }
};
}
