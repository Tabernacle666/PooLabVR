#pragma once
#include <vector>
#include <stdexcept>
#include <limits>
#include <cstddef>
namespace OASIS::Paper {
struct EditionRange {
    int first{},count{};
    int Face(int local)const{
        if(local<0||local>=count)throw std::out_of_range("Local printed face");
        return first+local;
    }
};
class EditionCatalog {
    std::vector<EditionRange> editions_;
    int total_{};
public:
    size_t Add(int count){
        if(count<2||count%2||count>std::numeric_limits<int>::max()-total_)
            throw std::invalid_argument("Edition face count");
        editions_.push_back({total_,count});total_+=count;
        return editions_.size()-1;
    }
    const EditionRange& At(size_t index)const{return editions_.at(index);}
    size_t Size()const{return editions_.size();}
    int Total()const{return total_;}
    int Face(size_t edition,int local)const{return At(edition).Face(local);}
};
}
