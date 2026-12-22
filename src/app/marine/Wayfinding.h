#pragma once
#include "Anatomy.h"
#include <string_view>

namespace OASIS::Pelagic {
// Raised retroreflective lettering, readable from either direction of travel.
inline std::array<int,7> glyph(char c){
    switch(c){
    case 'A':return {14,17,17,31,17,17,17};
    case 'B':return {30,17,17,30,17,17,30};
    case 'L':return {16,16,16,16,16,16,31};
    case 'C':return {15,16,16,16,16,16,15};
    case 'E':return {31,16,16,30,16,16,31};
    case 'F':return {31,16,16,30,16,16,16};
    case 'I':return {31,4,4,4,4,4,31};
    case 'M':return {17,27,21,21,17,17,17};
    case 'N':return {17,25,25,21,19,19,17};
    case 'P':return {30,17,17,30,16,16,16};
    case 'R':return {30,17,17,30,20,18,17};
    case 'X':return {17,17,10,4,10,17,17};
    case '0':return {14,17,19,21,25,17,14};
    case '1':return {4,12,4,4,4,4,14};
    case '3':return {30,1,1,14,1,1,30};
    case '9':return {14,17,17,15,1,1,14};
    default:return {};
    }
}
inline void marker(Form& f,int stop,double depth){
    using M=Finish;
    const double k=stop==1?.55:1.;
    const auto line=[&](std::string_view word,double y,double step,M paint){
        double left=-(double(word.size())*6.-1.)*.5;
        for(char c:word){
            int row=3;
            for(auto bits:glyph(c)){
                for(int i=0;i<5;){
                    if(!(bits&(16>>i))){++i;continue;}
                    int a=i++;
                    while(i<5&&(bits&(16>>i)))++i;
                    for(double face:{-1.,1.})
                        f.plank(paint,{-face*k*step*(left+.5*(a+i)),k*(y+step*row),face*.092},
                                X*(k*step*(i-a)*.5),Y*(k*step*.51),Z*.02);
                }
                --row;
            }
            left+=6.;
        }
    };
    f.plank(M::Ink,Y*(3.1*k),X*(4.48*k),Y*(1.54*k),Z*.08);
    line("ICI EXPERIENCE",3.96,.094,M::Enamel);
    line(stop==1?"RECIF":stop==2?"300 M":stop==3?"10 900 M":"BALEINE",2.69,.165,M::Glow);
    for(double side:{-1.,1.}){
        f.plank(M::Gold,Y*((3.1+side*1.51)*k),X*(4.39*k),Y*(.04*k),Z*.091);
        auto p=X*(side*2.91*k);
        f.rod(M::Steel,p,p+Y*(1.86*k),.066);
        f.rod(M::Stripe,p-Z*.82,p+Z*.82,.23,.23,24);
        f.rim(M::Enamel,p+Z*.57,X*.23,Y*.23,.04);
    }
    f.rod(M::Steel,X*(-3.1*k),X*(3.1*k),.057);
    f.rod(M::Brass,{},Y*(-depth),.029);
    for(double d=.58;d<depth;d+=2.5){
        f.rod(M::Glow,Y*(-d),Y*(-d-.18),.065);
        f.rod(M::Stripe,Y*(-d-.18),Y*(-d-.35),.066);
    }
}
inline void diveLight(Form& f){
    using M=Finish;
    auto band=[&](M p,double a,double b,double r,double tip=-1.){
        f.rod(p,Z*a,Z*b,r,tip,48);
    };
    band(M::Rubber,-.108,.078,.031);
    for(int i=0;i<12;i++)f.rim(M::Rubber,Z*(-.088+.011*i),X*.031,Y*.031,.0025);
    band(M::Stripe,-.114,-.099,.035);
    band(M::Gold,.049,.075,.034);
    band(M::Rubber,.075,.119,.035,.057);
    band(M::Stripe,.118,.159,.058);
    band(M::Brass,.159,.166,.058);
    band(M::Glow,.166,.168,.048);
    f.rim(M::Steel,Z*.166,X*.051,Y*.051,.004);
    f.pod(M::Red,{0,.034,.063},{.011,.005,.01});
}
}
