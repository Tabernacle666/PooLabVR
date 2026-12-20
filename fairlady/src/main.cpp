#include <Windows.h>
#include "FairladyApp.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    fairlady::FairladyApp app;
    return app.Run(instance, showCommand);
}
