#include "app/app.hpp"
#include <windows.h>

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE, PWSTR,int showCommand) {
    ms::MaxSliceApp app;
    return app.run(instance,showCommand);
}
