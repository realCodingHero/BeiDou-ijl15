#include <windows.h>
namespace { bool ready = false, login = true; }
extern "C" void __cdecl SilverMoonEnableLoginViewportV1() { ready = true; }
extern "C" BOOL __cdecl SilverMoonQueryLoginViewportV1(UINT width, UINT height, RECT* rect) {
    if (!ready || !login || width != 64 || height != 48 || !rect) return FALSE;
    *rect = {16,12,48,36}; return TRUE;
}
extern "C" void __cdecl SetFixtureLogin(BOOL value) { login = value != FALSE; }
#pragma comment(linker, "/EXPORT:SilverMoonEnableLoginViewportV1=_SilverMoonEnableLoginViewportV1")
#pragma comment(linker, "/EXPORT:SilverMoonQueryLoginViewportV1=_SilverMoonQueryLoginViewportV1")
#pragma comment(linker, "/EXPORT:SetFixtureLogin=_SetFixtureLogin")
