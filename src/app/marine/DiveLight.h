#pragma once
#include "Anatomy.h"
namespace OASIS::Pelagic {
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
