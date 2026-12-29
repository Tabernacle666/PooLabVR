#pragma once
#include <cstddef>
#include <cstdint>
#include <exception>
#include <vector>

namespace OASIS {
// The owner submits only existing requests. No graphics/registry access in workers.
// Join even after a failure so the caller may safely retire the source snapshot.
template<class Product,class Pool,class Build>
std::vector<Product> BuildSurfacePages(Pool* pool,size_t count,Build&& build){
    std::vector<Product> products(count);
    if(!pool||count<2||count>UINT32_MAX){
        for(size_t i=0;i<count;++i)products[i]=build(i);
        return products;
    }
    std::vector<std::exception_ptr> errors(count);
    struct Work {
        Build& buildPage;
        Product* output;
        std::exception_ptr* errors;
    } work{build,products.data(),errors.data()};
    pool->ParallelFor(uint32_t(count),1,[](void* context,uint32_t first,uint32_t last){
        auto& w=*static_cast<Work*>(context);
        for(auto i=first;i<last;++i){
            try{w.output[i]=w.buildPage(i);}
            catch(...){w.errors[i]=std::current_exception();}
        }
    },&work);
    for(const auto& error:errors)if(error)std::rethrow_exception(error);
    return products;
}
}
