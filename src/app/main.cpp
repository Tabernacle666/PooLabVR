#include "AppSession.h"
#include <exception>
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
    try{return OASIS::Run();}
    catch(const std::exception& e){MessageBoxA(nullptr,e.what(),"OASIS",MB_OK|MB_ICONERROR);return 1;}
    catch(...){MessageBoxW(nullptr,L"Erreur moteur",L"OASIS",MB_OK|MB_ICONERROR);return 1;}
}
