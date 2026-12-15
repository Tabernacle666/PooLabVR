#pragma once
#include <algorithm>
#include <charconv>
#include <limits>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace OASIS::Paper {

// A printed face is a material reference, not a mesh or a rigid body.
// Face zero and the last face are the two pastedowns/endpaper surfaces.
// Interior leaves are [recto 2*i+1, verso 2*i+2].
inline std::vector<unsigned> FaceCatalog(const std::vector<std::string>& names){
    std::map<int,unsigned> catalog;
    for(unsigned material=0;material<names.size();++material){
        std::string_view name=names[material];
        if(!name.starts_with("Page "))continue;
        name.remove_prefix(5);
        int face=-1;
        const auto [end,error]=std::from_chars(name.data(),name.data()+name.size(),face);
        if(error!=std::errc{}||end!=name.data()+name.size()||face<0)
            throw std::invalid_argument("Invalid printed face name");
        // Import may append physical-material variants with the original
        // name. The first authored material is the canonical printed face.
        catalog.try_emplace(face,material);
    }
    if(catalog.size()<2||catalog.size()%2||catalog.size()>size_t(std::numeric_limits<int>::max()))
        throw std::invalid_argument("Printed faces must form complete spreads");
    std::vector<unsigned> result;result.reserve(catalog.size());
    for(const auto& [face,material]:catalog){
        if(face!=int(result.size()))throw std::invalid_argument("Missing printed face");
        result.push_back(material);
    }
    return result;
}

class Pagination {
    int faces_{2};
    std::set<int> detached_;
public:
    void Reset(int faces){
        if(faces<2||faces%2)throw std::invalid_argument("Complete spreads required");
        faces_=faces;detached_.clear();
    }
    int Faces()const noexcept{return faces_;}
    int Leaves()const noexcept{return faces_/2-1;}
    int Spreads()const noexcept{return faces_/2;}
    bool Valid(int leaf)const noexcept{return leaf>=0&&leaf<Leaves();}
    bool Detached(int leaf)const{return detached_.contains(leaf);}
    bool Detach(int leaf){return Valid(leaf)&&detached_.insert(leaf).second;}
    int RemovedBefore(int boundary)const{
        return int(std::distance(detached_.begin(),detached_.lower_bound(boundary)));
    }
    int Removed()const noexcept{return int(detached_.size());}
    int Attached(int boundary,int direction)const{
        if(direction>0){
            for(int i=std::max(0,boundary);i<Leaves();++i)if(!Detached(i))return i;
        }else{
            for(int i=std::min(boundary,Leaves())-1;i>=0;--i)if(!Detached(i))return i;
        }
        return -1;
    }
    int Visible(bool left,int boundary)const{
        const int i=Attached(boundary,left?-1:1);
        return i<0?(left?0:faces_-1):2*i+(left?2:1);
    }
    int Behind(bool left,int face)const{
        const int leaf=(face-1)/2;
        return Visible(left,left?leaf:leaf+1);
    }
    int Target(int boundary,int direction)const{
        const int i=Attached(boundary,direction);
        return i<0?-1:i+(direction>0?1:0);
    }
};
}
