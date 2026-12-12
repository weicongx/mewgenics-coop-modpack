/* Loads after every other mod and tells CoopCompat.dll that the mods have loaded. */
#include <windows.h>
BOOL WINAPI DllMain(HINSTANCE h,DWORD r,LPVOID x){ (void)x; if(r==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(h);
    HMODULE m=GetModuleHandleA("CoopCompat.dll"); void (*f)(void)=m?(void(*)(void))GetProcAddress(m,"compat_mods_loaded"):0; if(f) f(); } return TRUE; }
