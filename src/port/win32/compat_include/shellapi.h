/* Clean-room minimal shellapi compatibility header for bat-bricks. */
#pragma once

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

HINSTANCE WINAPI ShellExecuteA(HWND hwnd, LPCSTR op, LPCSTR file, LPCSTR params, LPCSTR dir, INT show);

#ifdef __cplusplus
}
#endif
