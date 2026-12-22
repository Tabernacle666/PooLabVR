#pragma once
#include "TraceCadence.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <limits>
#include <stdexcept>

namespace OASIS::Hydraulic {
inline constexpr double Dt=1./TraceCadence::Rate;
struct Column {
    double floor{},water{},moisture{};
    double Level()const{return floor+water;}
};

// Positive means a -> b. A face can only transfer the donor's accessible
// depth above the higher bed. Both sides have the same plan area.
inline double Flux(const Column& a,const Column& b,double step,double seconds){
    if(a.water==0.&&b.water==0.)return 0.;
    const double dh=a.Level()-b.Level();
    const auto& src=dh>0.?a:b;
    const double head=std::abs(dh);
    const double depth=std::min(src.water,src.Level()-std::max(a.floor,b.floor));
    if(depth<=0.||head==0.)return 0.;
    const double move=std::min({depth,.47*head,depth*(seconds/step)*std::sqrt(19.62*head)});
    return dh>0.?move:-move;
}

// Identical internal faces for surveyed rivers and excavated basins.
// Only the caller can exchange water across the outer boundary.
inline double Step(Column* cells,int width,int height,double dx,double dy){
    double peak=0.;
    const auto exchange=[&](Column& a,Column& b,double step){
        const double move=Flux(a,b,step,Dt/4.);
        a.water-=move;b.water+=move;
        peak=std::max(peak,std::abs(move));
    };
    const int count=width*height;
    for(int pass=0;pass<4;++pass)for(int k=0;k<count;++k){
        const int i=(pass&1)?count-1-k:k;
        if(i%width+1<width)exchange(cells[i],cells[i+1],dx);
        if(i+width<count)exchange(cells[i],cells[i+width],dy);
    }
    return peak;
}

// A surveyed bed and an initial stage, with no implicit feed or outlet.
// Storage belongs to the cells, including when a fill separates two pools.
class ClosedBasin {
    std::vector<Column> cells_;
    int width_{},height_{};
    double pitch_{},pending_{},initial_{};
    bool awake_{},raised_{};
    std::vector<int> wet_;
    std::vector<unsigned char> seen_;
    // Moving solids displace water immediately. Resolve only the connected
    // wet component touched by a rising bed. A pre-existing dry ridge cannot
    // transfer water between two ponds. Ordinary waves still use Step().
    template<class Edge> void Displace(Edge edge){
        raised_=false;
        seen_.assign(cells_.size(),0);
        for(int start=0;start<int(cells_.size());++start){
            if(seen_[start]||cells_[start].water<=0.||oldBed_[start]>=cells_[start].floor)continue;
            wet_.clear();
            const auto visit=[&](int j){
                if(!seen_[j]&&cells_[j].water>0.){
                    seen_[j]=1;
                    wet_.push_back(j);
                }
            };
            visit(start);
            double volume=0.,level=-std::numeric_limits<double>::infinity();
            for(size_t k=0;k<wet_.size();++k){
                const int i=wet_[k],x=i%width_,y=i/width_;
                const auto& c=cells_[i];
                volume+=c.water;
                level=std::max(level,c.Level());
                if(x)visit(i-1);
                if(x+1<width_)visit(i+1);
                if(y)visit(i-width_);
                if(y+1<height_)visit(i+width_);
            }
            // Solve the volume constraint above the edited bed. Only
            // hydraulic contacts along the perimeter can receive overflow.
            for(size_t iter=0;iter<=wet_.size();++iter){
                double depth=0.;int n=0;
                for(int i:wet_)if(cells_[i].floor<level){depth+=level-cells_[i].floor;++n;}
                if(!n||std::abs(depth-volume)<1.e-8)break;
                const double next=level+(volume-depth)/n;
                if(std::abs(next-level)<1.e-13)break;
                level=next;
            }
            const auto perimeter=[&](auto visitEdge){
                for(int i:wet_){
                    const int x=i%width_,y=i/width_;
                    if(!x)visitEdge(i,-1,y);
                    if(x+1==width_)visitEdge(i,width_,y);
                    if(!y)visitEdge(i,x,-1);
                    if(y+1==height_)visitEdge(i,x,height_);
                }
            };
            double lip=level;
            perimeter([&](int i,int x,int y){
                lip=std::min(lip,std::max(cells_[i].floor,edge(x,y,0.)));
            });
            if(lip<level){
                double spare=volume,weight=0.;
                for(int i:wet_)spare-=std::max(0.,lip-cells_[i].floor);
                const auto head=[&](int i,int x,int y){
                    return std::max(0.,level-std::max(cells_[i].floor,edge(x,y,0.)));
                };
                perimeter([&](int i,int x,int y){weight+=head(i,x,y);});
                if(weight>0.&&spare>0.){
                    perimeter([&](int i,int x,int y){
                        const double h=head(i,x,y);
                        if(h>0.)edge(x,y,spare*h/weight);
                    });
                    level=lip;
                }
            }
            for(int i:wet_)cells_[i].water=std::max(0.,level-cells_[i].floor);
        }
        for(size_t i=0;i<cells_.size();++i)oldBed_[i]=cells_[i].floor;
    }
    std::vector<double> oldBed_;
public:
    template<class Bed> void Install(int width,int height,double pitch,double level,Bed bed){
        if(width<=0||height<=0||width>std::numeric_limits<int>::max()/height||!(pitch>0.))
            throw std::invalid_argument("Invalid basin dimensions");
        width_=width;height_=height;pitch_=pitch;pending_=0.;awake_=false;
        cells_.resize(width*height);oldBed_.resize(cells_.size());raised_=false;
        for(int y=0;y<height;++y)for(int x=0;x<width;++x){
            const double floor=bed(x,y);
            oldBed_[y*width+x]=floor;
            cells_[y*width+x]={floor,std::max(0.,level-floor),floor<level?1.:0.};
        }
        initial_=Volume();
    }
    double Volume()const{
        double sum=0.;
        for(const auto& c:cells_)sum+=c.water;
        return sum*pitch_*pitch_;
    }
    double Delta()const{return Volume()-initial_;}
    const Column& At(int i)const{return cells_.at(i);}
    bool Awake()const{return awake_;}
    void SetFloor(int i,double floor){
        auto& c=cells_.at(i);
        if(c.floor!=floor){
            if(floor>c.floor&&c.water>0.)raised_=true;
            else if(!raised_)oldBed_[i]=floor;
            c.floor=floor;awake_=true;
        }
    }
    // Signed depth, limited by the actual inventory of this cell.
    double Change(int i,double depth){
        auto& c=cells_.at(i);
        const double applied=std::max(-c.water,depth);
        if(applied!=0.){c.water+=applied;awake_=true;}
        return applied;
    }
    template<class Boundary> void Advance(double dt,Boundary edge){
        if(!awake_||!(dt>0.)||!std::isfinite(dt))return;
        if(raised_)Displace(edge);
        pending_+=dt;
        while(pending_+1.e-12>=Dt&&awake_){
            pending_-=Dt;
            awake_=Step(cells_.data(),width_,height_,pitch_,pitch_)>1.e-8;
            // A wall simply omits the edge exchange. At a lip the caller
            // moves the opposite amount into its adjacent soil column.
            const auto rim=[&](int i,int x,int y){
                const double level=edge(x,y,0.);
                if(!std::isfinite(level)||cells_[i].Level()<=level)return;
                const double out=Flux(cells_[i],{level,0.},pitch_,Dt);
                if(out>1.e-8)edge(x,y,-Change(i,-out));
            };
            for(int y=0;y<height_;++y){
                rim(y*width_, -1,y);
                rim(y*width_+width_-1,width_,y);
            }
            for(int x=0;x<width_;++x){
                rim(x,x,-1);
                rim((height_-1)*width_+x,x,height_);
            }
        }
        if(!awake_)pending_=0.;
    }
    void Advance(double dt){Advance(dt,[](int,int,double){return std::numeric_limits<double>::infinity();});}
};
}
