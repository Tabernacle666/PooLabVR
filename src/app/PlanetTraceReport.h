#pragma once
#include "EarthSoilAdmission.h"
#include <ostream>
#include <iomanip>

namespace OASIS {
// Point-in-time census on the simulation owner. Never drain pending changes
// or retain snapshots (holding a leaf would itself change the memory test).
struct PlanetTraceReport {
    size_t regions{},columns{},active{},leaves{},pages{},marks{},rear{},trikes{},pending{};
    size_t settled{},loose{},unchangedHeight{},packedPrintBytes{};
    double cut{},fill{},rut{},mound{},plastic{},mobile{};
    void Read(const EarthSoilAdmission& soil){
        soil.VisitRegions([&](const EarthSoilAdmission::Region& r){
            ++regions;
            trikes+=bool(r.trike);
            active+=r.mobility.ActiveCells();
            mobile+=r.mobility.MobileVolume();
            pending+=r.patch.PendingSurface();
            for(const auto& [k,c]:r.patch.Edits()){
                ++columns;
                const double h=r.patch.SurfaceRelief(k);
                constexpr double area=EarthSoilAdmission::Cell*EarthSoilAdmission::Cell;
                cut+=std::max(0.,-h)*area;fill+=std::max(0.,h)*area;
                rut=std::max(rut,-h);mound=std::max(mound,h);
                unchangedHeight+=h==0.;
                settled+=c.bearingSetM!=0.;loose+=c.looseM!=0.;
                plastic+=c.history.plasticTravelM+c.looseHistory.plasticTravelM;
            }
            for(const auto& [k,l]:r.Leaves()){
                ++leaves;
                if(!l->print)continue;
                ++pages;
                size_t used=0;
                for(const auto& m:*l->print)if(m.code){++used;rear+=bool(m.code&64);}
                marks+=used;
                // Compare dense pages with occupancy bitmap + live records.
                // Keep all fields, omit only the struct padding byte.
                packedPrintBytes+=std::min(sizeof(FourTraxPrint::Page),
                    (l->print->size()+7)/8+used*(2*sizeof(int16_t)+2*sizeof(int8_t)+sizeof(uint8_t)));
            }
        });
    }
    size_t Payload()const{
        return regions*sizeof(EarthSoilAdmission::Region)+trikes*sizeof(VehicleLab::AtcSoilDrive)
            +columns*(sizeof(Matter::SoilCellKey)+sizeof(Matter::SoilColumn))
            +leaves*sizeof(EarthSoilAdmission::Leaf)+pages*sizeof(FourTraxPrint::Page);
    }
    void Write(std::ostream& out)const{
        out<<std::setprecision(15)<<"regions="<<regions<<" trike_drives="<<trikes<<" columns="<<columns
           <<" active_cells="<<active<<" pending_surface_regions="<<pending<<" unchanged_height="<<unchangedHeight
           <<" settled="<<settled<<" loose="<<loose<<" plastic_travel_sum_m="<<plastic
           <<" cut_m3="<<cut<<" fill_m3="<<fill<<" mobile_m3="<<mobile<<" max_rut_m="<<rut<<" max_mound_m="<<mound
           <<" leaves="<<leaves<<" print_pages="<<pages<<" front_marks="<<marks-rear<<" rear_marks="<<rear
           <<" print_bytes="<<pages*sizeof(FourTraxPrint::Page)<<" bitmap_print_estimate_bytes="<<packedPrintBytes
           <<" column_bytes="<<columns*sizeof(Matter::SoilColumn)<<" leaf_bytes="<<leaves*sizeof(EarthSoilAdmission::Leaf)
           <<" counted_payload_bytes="<<Payload()<<"\n";
    }
};
}
