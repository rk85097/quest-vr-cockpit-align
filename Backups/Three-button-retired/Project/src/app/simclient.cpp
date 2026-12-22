// The exports in simclient.def resolve against the SDK static library. Keeping its
// dynamic CRT in this private client lets the distribution EXE start on bare Windows.
#include <windows.h>
BOOL WINAPI DllMain(HINSTANCE, DWORD, void*) {
    return TRUE;
}
