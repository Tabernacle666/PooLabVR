#include "AppSession.h"
#include <exception>
#include <string_view>
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR commandLine,int){
    const std::wstring_view mode(commandLine);
    try{return OASIS::Run(mode==L"night"||mode==L"beta night");}
    catch(const std::exception& e){MessageBoxA(nullptr,e.what(),"OASIS",MB_OK|MB_ICONERROR);return 1;}
    catch(...){MessageBoxW(nullptr,L"Erreur moteur",L"OASIS",MB_OK|MB_ICONERROR);return 1;}
}
