/* Clean-room minimal Win32 compatibility header for bat-bricks (Linux/Android). */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef _WIN32
#  ifndef __stdcall
#    define __stdcall
#  endif
#endif
#ifndef WINAPI
#  define WINAPI __stdcall
#endif
#ifndef APIENTRY
#  define APIENTRY __stdcall
#endif
#ifndef CALLBACK
#  define CALLBACK __stdcall
#endif
#ifndef STDMETHODCALLTYPE
#  define STDMETHODCALLTYPE __stdcall
#endif
#ifndef CONST
#  define CONST const
#endif
#ifndef TRUE
#  define TRUE 1
#endif
#ifndef FALSE
#  define FALSE 0
#endif
#ifndef MAX_PATH
#  define MAX_PATH 260
#endif

/* On 32-bit x86 (ILP32), long is 32 bits and matches MSVC's DWORD/LONG/ULONG types.
 * On 64-bit LP64 hosts, pin DWORD/LONG/ULONG to exact 32-bit integer widths. */
#if defined(__LP64__)
typedef int32_t LONG;
typedef uint32_t ULONG;
typedef uint32_t DWORD;
#else
typedef long LONG;
typedef unsigned long ULONG;
typedef unsigned long DWORD;
#endif

typedef int32_t BOOL;
typedef uint8_t BOOLEAN;
typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef uint32_t UINT;
typedef int32_t INT;
typedef int16_t SHORT;
typedef uint16_t USHORT;
typedef float FLOAT;
typedef char CHAR;
#ifdef __cplusplus
typedef wchar_t WCHAR;
#else
typedef uint16_t WCHAR;
#endif
typedef int64_t LONGLONG;
typedef uint64_t ULONGLONG;
typedef ULONGLONG DWORDLONG;
typedef LONG HRESULT;
typedef ULONG GEOCLASS;
typedef WORD LANGID;
typedef DWORD LCID;
typedef uintptr_t ULONG_PTR;
typedef intptr_t LONG_PTR;
typedef uintptr_t UINT_PTR;
typedef intptr_t INT_PTR;
typedef uintptr_t DWORD_PTR;
typedef size_t SIZE_T;
typedef UINT_PTR WPARAM;
typedef LONG_PTR LPARAM;
typedef LONG_PTR LRESULT;
typedef WORD ATOM;
typedef DWORD COLORREF;

typedef void *LPVOID;
typedef const void *LPCVOID;
typedef CHAR *LPSTR;
typedef const CHAR *LPCSTR;
typedef WCHAR *LPWSTR;
typedef const WCHAR *LPCWSTR;
typedef WCHAR *BSTR;
typedef WCHAR OLECHAR;
typedef const WCHAR *LPCOLESTR;
typedef BYTE *LPBYTE;
typedef DWORD *LPDWORD;
typedef LONG *LPLONG;
typedef BOOL *LPBOOL;
typedef void *HANDLE;
typedef void *HMODULE;
typedef void *HKEY;
typedef void *HKL;
typedef void *HDC;
typedef void *HICON;
typedef void *HCURSOR;
typedef void *HBRUSH;
typedef void *HGDIOBJ;
typedef void *HMONITOR;
typedef void *HMENU;

struct HWND__ { int unused; };
typedef struct HWND__ *HWND;
struct HINSTANCE__ { int unused; };
typedef struct HINSTANCE__ *HINSTANCE;

typedef intptr_t (WINAPI *FARPROC)(void);
typedef DWORD (WINAPI *LPTHREAD_START_ROUTINE)(LPVOID);
typedef LRESULT (CALLBACK *WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef void (CALLBACK *LPTIMECALLBACK)(UINT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR);

typedef struct _GUID {
  DWORD Data1;
  WORD Data2;
  WORD Data3;
  BYTE Data4[8];
} GUID;
typedef GUID IID;
typedef GUID CLSID;
#ifdef __cplusplus
typedef const GUID &REFGUID;
typedef const IID &REFIID;
typedef const CLSID &REFCLSID;
#else
typedef const GUID *REFGUID;
typedef const IID *REFIID;
typedef const CLSID *REFCLSID;
#endif

typedef union _LARGE_INTEGER {
  struct {
    DWORD LowPart;
    LONG HighPart;
  };
  LONGLONG QuadPart;
} LARGE_INTEGER, *PLARGE_INTEGER;

typedef union _ULARGE_INTEGER {
  struct {
    DWORD LowPart;
    DWORD HighPart;
  };
  ULONGLONG QuadPart;
} ULARGE_INTEGER, *PULARGE_INTEGER;

typedef struct _FILETIME {
  DWORD dwLowDateTime;
  DWORD dwHighDateTime;
} FILETIME, *LPFILETIME;

typedef struct _SYSTEMTIME {
  WORD wYear;
  WORD wMonth;
  WORD wDayOfWeek;
  WORD wDay;
  WORD wHour;
  WORD wMinute;
  WORD wSecond;
  WORD wMilliseconds;
} SYSTEMTIME, *LPSYSTEMTIME;

typedef struct tagPOINT {
  LONG x;
  LONG y;
} POINT, *LPPOINT;

typedef struct tagRECT {
  LONG left;
  LONG top;
  LONG right;
  LONG bottom;
} RECT, *LPRECT;
typedef const RECT *LPCRECT;

typedef struct tagMSG {
  HWND hwnd;
  UINT message;
  WPARAM wParam;
  LPARAM lParam;
  DWORD time;
  POINT pt;
} MSG, *LPMSG;

typedef struct _SECURITY_ATTRIBUTES {
  DWORD nLength;
  LPVOID lpSecurityDescriptor;
  BOOL bInheritHandle;
} SECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;

typedef struct _OVERLAPPED {
  ULONG_PTR Internal;
  ULONG_PTR InternalHigh;
  union {
    struct {
      DWORD Offset;
      DWORD OffsetHigh;
    };
    LPVOID Pointer;
  };
  HANDLE hEvent;
} OVERLAPPED, *LPOVERLAPPED;

typedef struct _CRITICAL_SECTION {
  void *DebugInfo;
  LONG LockCount;
  LONG RecursionCount;
  HANDLE OwningThread;
  HANDLE LockSemaphore;
  ULONG_PTR SpinCount;
} CRITICAL_SECTION, *LPCRITICAL_SECTION;

typedef struct _WIN32_FIND_DATAA {
  DWORD dwFileAttributes;
  FILETIME ftCreationTime;
  FILETIME ftLastAccessTime;
  FILETIME ftLastWriteTime;
  DWORD nFileSizeHigh;
  DWORD nFileSizeLow;
  DWORD dwReserved0;
  DWORD dwReserved1;
  CHAR cFileName[MAX_PATH];
  CHAR cAlternateFileName[14];
} WIN32_FIND_DATAA, *LPWIN32_FIND_DATAA;

typedef enum _GET_FILEEX_INFO_LEVELS {
  GetFileExInfoStandard = 0,
  GetFileExMaxInfoLevel = 1
} GET_FILEEX_INFO_LEVELS;

typedef struct _WIN32_FILE_ATTRIBUTE_DATA {
  DWORD dwFileAttributes;
  FILETIME ftCreationTime;
  FILETIME ftLastAccessTime;
  FILETIME ftLastWriteTime;
  DWORD nFileSizeHigh;
  DWORD nFileSizeLow;
} WIN32_FILE_ATTRIBUTE_DATA, *LPWIN32_FILE_ATTRIBUTE_DATA;

typedef struct _OSVERSIONINFOEXA {
  DWORD dwOSVersionInfoSize;
  DWORD dwMajorVersion;
  DWORD dwMinorVersion;
  DWORD dwBuildNumber;
  DWORD dwPlatformId;
  CHAR szCSDVersion[128];
  WORD wServicePackMajor;
  WORD wServicePackMinor;
  WORD wSuiteMask;
  BYTE wProductType;
  BYTE wReserved;
} OSVERSIONINFOEXA, *LPOSVERSIONINFOEXA;

typedef struct tWAVEFORMATEX {
  WORD wFormatTag;
  WORD nChannels;
  DWORD nSamplesPerSec;
  DWORD nAvgBytesPerSec;
  WORD nBlockAlign;
  WORD wBitsPerSample;
  WORD cbSize;
} WAVEFORMATEX, *PWAVEFORMATEX, *LPWAVEFORMATEX;

#pragma pack(push, 2)
typedef struct tagBITMAPFILEHEADER {
  WORD bfType;
  DWORD bfSize;
  WORD bfReserved1;
  WORD bfReserved2;
  DWORD bfOffBits;
} BITMAPFILEHEADER;
#pragma pack(pop)

typedef struct tagBITMAPINFOHEADER {
  DWORD biSize;
  LONG biWidth;
  LONG biHeight;
  WORD biPlanes;
  WORD biBitCount;
  DWORD biCompression;
  DWORD biSizeImage;
  LONG biXPelsPerMeter;
  LONG biYPelsPerMeter;
  DWORD biClrUsed;
  DWORD biClrImportant;
} BITMAPINFOHEADER;

typedef struct tagVARIANT {
  WORD vt;
  WORD wReserved1;
  WORD wReserved2;
  WORD wReserved3;
  union {
    LONG lVal;
    BSTR bstrVal;
    LPVOID byref;
    LONGLONG llVal;
  };
} VARIANT, *LPVARIANT;

typedef struct _RGNDATAHEADER {
  DWORD dwSize;
  DWORD iType;
  DWORD nCount;
  DWORD nRgnSize;
  RECT rcBound;
} RGNDATAHEADER;

typedef struct _RGNDATA {
  RGNDATAHEADER rdh;
  char Buffer[1];
} RGNDATA;

typedef struct _PALETTEENTRY {
  BYTE peRed;
  BYTE peGreen;
  BYTE peBlue;
  BYTE peFlags;
} PALETTEENTRY;

#define S_OK ((HRESULT)0x00000000)
#define S_FALSE ((HRESULT)0x00000001)
#define E_FAIL ((HRESULT)0x80004005)
#define E_POINTER ((HRESULT)0x80004003)
#define E_OUTOFMEMORY ((HRESULT)0x8007000E)
#define E_INVALIDARG ((HRESULT)0x80070057)
#define E_NOINTERFACE ((HRESULT)0x80004002)
#define SUCCEEDED(hr) (((HRESULT)(hr)) >= 0)
#define FAILED(hr) (((HRESULT)(hr)) < 0)

#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define INVALID_FILE_ATTRIBUTES ((DWORD)0xFFFFFFFFu)
#define INVALID_SET_FILE_POINTER ((DWORD)0xFFFFFFFFu)
#define INFINITE ((DWORD)0xFFFFFFFFu)
#define WAIT_OBJECT_0 ((DWORD)0x00000000u)
#define WAIT_TIMEOUT ((DWORD)0x00000102u)
#define WAIT_FAILED ((DWORD)0xFFFFFFFFu)

#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 0x00000001u
#define FILE_SHARE_WRITE 0x00000002u
#define CREATE_NEW 1u
#define CREATE_ALWAYS 2u
#define OPEN_EXISTING 3u
#define OPEN_ALWAYS 4u
#define TRUNCATE_EXISTING 5u
#define FILE_BEGIN 0u
#define FILE_CURRENT 1u
#define FILE_END 2u
#define FILE_ATTRIBUTE_READONLY 0x00000001u
#define FILE_ATTRIBUTE_HIDDEN 0x00000002u
#define FILE_ATTRIBUTE_DIRECTORY 0x00000010u
#define FILE_ATTRIBUTE_NORMAL 0x00000080u
#define FILE_ATTRIBUTE_ENCRYPTED 0x00004000u
#define FILE_FLAG_SEQUENTIAL_SCAN 0x08000000u

#define ERROR_SUCCESS 0u
#define ERROR_FILE_NOT_FOUND 2u
#define ERROR_PATH_NOT_FOUND 3u
#define ERROR_INVALID_PARAMETER 87u
#define ERROR_INSUFFICIENT_BUFFER 122u
#define ERROR_ALREADY_EXISTS 183u
#define ERROR_INVALID_FLAGS 1004u
#define ERROR_NO_UNICODE_TRANSLATION 1113u

#define CREATE_SUSPENDED 0x00000004u
#define THREAD_PRIORITY_LOWEST (-2)
#define THREAD_PRIORITY_BELOW_NORMAL (-1)
#define THREAD_PRIORITY_NORMAL 0
#define THREAD_PRIORITY_ABOVE_NORMAL 1
#define THREAD_PRIORITY_HIGHEST 2

#define HKEY_CURRENT_USER ((HKEY)(uintptr_t)0x80000001u)
#define HKEY_LOCAL_MACHINE ((HKEY)(uintptr_t)0x80000002u)
#define KEY_QUERY_VALUE 0x0001u

#define CP_ACP 0u
#define CP_UTF8 65001u
#define LOCALE_USER_DEFAULT ((LCID)0x0400u)

#define VER_MINORVERSION 0x0000001u
#define VER_MAJORVERSION 0x0000002u
#define VER_GREATER_EQUAL 3u

#define CLSCTX_INPROC_SERVER 0x1u
#define RPC_C_AUTHN_WINNT 10u
#define RPC_C_AUTHZ_NONE 0u
#define RPC_C_AUTHN_LEVEL_CALL 3u
#define RPC_C_IMP_LEVEL_IMPERSONATE 3u
#define EOAC_NONE 0u
#define VT_EMPTY 0u
#define VT_BSTR 8u

#define WM_DESTROY 0x0002u
#define WM_CLOSE 0x0010u
#define WM_QUIT 0x0012u
#define PM_NOREMOVE 0x0000u
#define PM_REMOVE 0x0001u
#define GWL_STYLE (-16)
#define SM_MEDIACENTER 87
#define SW_SHOWNORMAL 1
#define SW_RESTORE 9
#define MB_OK 0x00000000u
#define MB_ABORTRETRYIGNORE 0x00000002u
#define MB_ICONERROR 0x00000010u
#define MB_ICONWARNING 0x00000030u
#define IDOK 1
#define IDCANCEL 2
#define IDABORT 3
#define IDRETRY 4
#define IDIGNORE 5

#define MAKELONG(a, b) ((LONG)(((WORD)(((DWORD_PTR)(a)) & 0xffffu)) | (((DWORD)((WORD)(((DWORD_PTR)(b)) & 0xffffu))) << 16)))
#define MAKEFOURCC(c0, c1, c2, c3) \
  ((DWORD)(BYTE)(c0) | ((DWORD)(BYTE)(c1) << 8) | ((DWORD)(BYTE)(c2) << 16) | ((DWORD)(BYTE)(c3) << 24))

/* Core Win32 API declarations implemented in src/port/win32/ */
DWORD WINAPI GetLastError(void);
void WINAPI SetLastError(DWORD err);
void WINAPI DebugBreak(void);
HANDLE WINAPI CreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa,
                          DWORD creation, DWORD flags, HANDLE tmpl);
BOOL WINAPI ReadFile(HANDLE h, LPVOID buf, DWORD to_read, LPDWORD read, LPOVERLAPPED ov);
BOOL WINAPI WriteFile(HANDLE h, LPCVOID buf, DWORD to_write, LPDWORD written, LPOVERLAPPED ov);
DWORD WINAPI SetFilePointer(HANDLE h, LONG dist, LPLONG high, DWORD method);
BOOL WINAPI SetFilePointerEx(HANDLE h, LARGE_INTEGER dist, PLARGE_INTEGER new_pos, DWORD method);
DWORD WINAPI GetFileSize(HANDLE h, LPDWORD high);
BOOL WINAPI CloseHandle(HANDLE h);
BOOL WINAPI DeleteFileA(LPCSTR path);
BOOL WINAPI MoveFileA(LPCSTR src, LPCSTR dst);
BOOL WINAPI CopyFileA(LPCSTR src, LPCSTR dst, BOOL fail_if_exists);
BOOL WINAPI CreateDirectoryA(LPCSTR path, LPSECURITY_ATTRIBUTES sa);
DWORD WINAPI GetFileAttributesA(LPCSTR path);
BOOL WINAPI GetFileAttributesExA(LPCSTR path, GET_FILEEX_INFO_LEVELS level, LPVOID info);
BOOL WINAPI SetFileAttributesA(LPCSTR path, DWORD attrs);
HANDLE WINAPI FindFirstFileA(LPCSTR pattern, LPWIN32_FIND_DATAA data);
BOOL WINAPI FindNextFileA(HANDLE h, LPWIN32_FIND_DATAA data);
BOOL WINAPI FindClose(HANDLE h);
DWORD WINAPI GetCurrentDirectoryA(DWORD len, LPSTR buf);
BOOL WINAPI SetCurrentDirectoryA(LPCSTR path);
DWORD WINAPI ExpandEnvironmentStringsA(LPCSTR src, LPSTR dst, DWORD size);
DWORD WINAPI GetModuleFileNameA(HMODULE mod, LPSTR buf, DWORD size);
HMODULE WINAPI GetModuleHandleA(LPCSTR name);
HMODULE WINAPI LoadLibraryA(LPCSTR name);
HMODULE WINAPI LoadLibraryW(LPCWSTR name);
FARPROC WINAPI GetProcAddress(HMODULE mod, LPCSTR name);
BOOL WINAPI FreeLibrary(HMODULE mod);

void WINAPI InitializeCriticalSection(LPCRITICAL_SECTION cs);
void WINAPI EnterCriticalSection(LPCRITICAL_SECTION cs);
void WINAPI LeaveCriticalSection(LPCRITICAL_SECTION cs);
void WINAPI DeleteCriticalSection(LPCRITICAL_SECTION cs);
HANDLE WINAPI CreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL manual_reset, BOOL initial, LPCSTR name);
BOOL WINAPI SetEvent(HANDLE h);
BOOL WINAPI ResetEvent(HANDLE h);
HANDLE WINAPI CreateMutexA(LPSECURITY_ATTRIBUTES sa, BOOL initial_owner, LPCSTR name);
BOOL WINAPI ReleaseMutex(HANDLE h);
HANDLE WINAPI CreateSemaphoreA(LPSECURITY_ATTRIBUTES sa, LONG initial, LONG max_cnt, LPCSTR name);
BOOL WINAPI ReleaseSemaphore(HANDLE h, LONG rel_cnt, LPLONG prev_cnt);
HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack_size, LPTHREAD_START_ROUTINE fn,
                           LPVOID param, DWORD flags, LPDWORD tid);
DWORD WINAPI ResumeThread(HANDLE h);
DWORD WINAPI SuspendThread(HANDLE h);
BOOL WINAPI SetThreadPriority(HANDLE h, INT prio);
BOOL WINAPI GetExitCodeThread(HANDLE h, LPDWORD exit_code);
DWORD WINAPI WaitForSingleObject(HANDLE h, DWORD ms);
DWORD WINAPI WaitForMultipleObjects(DWORD count, const HANDLE *handles, BOOL wait_all, DWORD ms);
DWORD WINAPI WaitForMultipleObjectsEx(DWORD count, const HANDLE *handles, BOOL wait_all, DWORD ms, BOOL alertable);
typedef struct tagWNDCLASSEXA {
  UINT cbSize;
  UINT style;
  WNDPROC lpfnWndProc;
  INT cbClsExtra;
  INT cbWndExtra;
  HINSTANCE hInstance;
  HICON hIcon;
  HCURSOR hCursor;
  HBRUSH hbrBackground;
  LPCSTR lpszMenuName;
  LPCSTR lpszClassName;
  HICON hIconSm;
} WNDCLASSEXA, *PWNDCLASSEXA, *LPWNDCLASSEXA;

DWORD WINAPI GetCurrentThreadId(void);
HANDLE WINAPI GetCurrentThread(void);
HANDLE WINAPI GetCurrentProcess(void);
DWORD_PTR WINAPI SetThreadAffinityMask(HANDLE thread, DWORD_PTR affinity_mask);
void WINAPI Sleep(DWORD ms);

BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER *out);
BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER *out);
DWORD WINAPI GetTickCount(void);
DWORD WINAPI timeGetTime(void);
UINT WINAPI timeSetEvent(UINT delay, UINT resolution, LPTIMECALLBACK callback, DWORD_PTR user, UINT event_flags);
UINT WINAPI timeKillEvent(UINT timer_id);
void WINAPI GetLocalTime(LPSYSTEMTIME st);
void WINAPI GetSystemTime(LPSYSTEMTIME st);
BOOL WINAPI FileTimeToLocalFileTime(const FILETIME *ft, LPFILETIME local_ft);
BOOL WINAPI FileTimeToSystemTime(const FILETIME *ft, LPSYSTEMTIME st);
BOOL WINAPI SystemTimeToFileTime(const SYSTEMTIME *st, LPFILETIME ft);

int WINAPI MultiByteToWideChar(UINT cp, DWORD flags, LPCSTR src, int src_len, LPWSTR dst, int dst_len);
int WINAPI WideCharToMultiByte(UINT cp, DWORD flags, LPCWSTR src, int src_len, LPSTR dst, int dst_len,
                               LPCSTR def_ch, LPBOOL used_def);
void WINAPI OutputDebugStringA(LPCSTR msg);
int WINAPI MessageBoxA(HWND hwnd, LPCSTR text, LPCSTR caption, UINT type);
BOOL WINAPI PeekMessageA(LPMSG msg, HWND hwnd, UINT min_f, UINT max_f, UINT remove_f);
BOOL WINAPI TranslateMessage(const MSG *msg);
LRESULT WINAPI DispatchMessageA(const MSG *msg);
BOOL WINAPI PostMessageA(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
LRESULT WINAPI SendMessageA(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
void WINAPI PostQuitMessage(int code);
LRESULT WINAPI DefWindowProcA(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
BOOL WINAPI DestroyWindow(HWND hwnd);
BOOL WINAPI ShowWindow(HWND hwnd, int cmd);
BOOL WINAPI UpdateWindow(HWND hwnd);
BOOL WINAPI SetForegroundWindow(HWND hwnd);
BOOL WINAPI GetClientRect(HWND hwnd, LPRECT rc);
BOOL WINAPI GetWindowRect(HWND hwnd, LPRECT rc);
LONG WINAPI GetWindowLongA(HWND hwnd, int idx);
LONG WINAPI SetWindowLongA(HWND hwnd, int idx, LONG val);
BOOL WINAPI SetWindowPos(HWND hwnd, HWND after, int x, int y, int cx, int cy, UINT flags);
BOOL WINAPI AdjustWindowRect(LPRECT rc, DWORD style, BOOL menu);
BOOL WINAPI MoveWindow(HWND hwnd, int x, int y, int w, int h, BOOL repaint);
int WINAPI GetSystemMetrics(int idx);
BOOL WINAPI SystemParametersInfoA(UINT action, UINT param, LPVOID data, UINT flags);
DWORD WINAPI SetThreadExecutionState(DWORD flags);
HCURSOR WINAPI SetCursor(HCURSOR cur);
HCURSOR WINAPI LoadCursorA(HINSTANCE inst, LPCSTR name);
HICON WINAPI LoadIconA(HINSTANCE inst, LPCSTR name);
ATOM WINAPI RegisterClassExA(const void *wc);
HWND WINAPI CreateWindowExA(DWORD ex_style, LPCSTR cls, LPCSTR title, DWORD style,
                            int x, int y, int w, int h, HWND parent,
                            HMENU menu, HINSTANCE inst, LPVOID param);
BOOL WINAPI SetCursorPos(int x, int y);
int WINAPI ShowCursor(BOOL show);
BOOL WINAPI IsIconic(HWND hwnd);
HWND WINAPI GetForegroundWindow(void);
BOOL WINAPI DeleteObject(HGDIOBJ obj);
HKL WINAPI GetKeyboardLayout(DWORD tid);
HKL WINAPI LoadKeyboardLayoutA(LPCSTR name, UINT flags);
UINT WINAPI MapVirtualKeyExA(UINT code, UINT map_type, HKL hkl);
LANGID WINAPI GetUserDefaultLangID(void);
LONG WINAPI GetUserGeoID(GEOCLASS geo_class);
int WINAPI GetDateFormatA(LCID locale, DWORD flags, const SYSTEMTIME *date, LPCSTR fmt, LPSTR buf, int cch);
int WINAPI GetTimeFormatA(LCID locale, DWORD flags, const SYSTEMTIME *time, LPCSTR fmt, LPSTR buf, int cch);
BOOL WINAPI GetProcessAffinityMask(HANDLE proc, DWORD_PTR *proc_mask, DWORD_PTR *sys_mask);
BOOL WINAPI SetProcessAffinityMask(HANDLE proc, DWORD_PTR proc_mask);
DWORDLONG WINAPI VerSetConditionMask(DWORDLONG cond_mask, DWORD type_mask, BYTE cond);
BOOL WINAPI VerifyVersionInfoA(LPOSVERSIONINFOEXA ver_info, DWORD type_mask, DWORDLONG cond_mask);

LONG WINAPI RegOpenKeyExA(HKEY key, LPCSTR subkey, DWORD opts, DWORD sam, HKEY *out);
LONG WINAPI RegQueryValueExA(HKEY key, LPCSTR name, LPDWORD res, LPDWORD type, LPBYTE data, LPDWORD cb);
LONG WINAPI RegSetValueExA(HKEY key, LPCSTR name, DWORD res, DWORD type, const BYTE *data, DWORD cb);
LONG WINAPI RegCloseKey(HKEY key);

HRESULT WINAPI CoInitialize(LPVOID reserved);
HRESULT WINAPI CoInitializeEx(LPVOID reserved, DWORD coinit);
void WINAPI CoUninitialize(void);
HRESULT WINAPI CoCreateInstance(REFCLSID rclsid, void *outer, DWORD ctx, REFIID riid, LPVOID *ppv);
HRESULT WINAPI CoSetProxyBlanket(void *proxy, DWORD authn, DWORD authz, OLECHAR *princ,
                                 DWORD level, DWORD imp, void *auth_info, DWORD caps);
BSTR WINAPI SysAllocString(const OLECHAR *str);
void WINAPI SysFreeString(BSTR bstr);
void WINAPI VariantInit(LPVARIANT var);
HRESULT WINAPI VariantClear(LPVARIANT var);

#ifdef __cplusplus
}

struct IUnknown {
  virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) = 0;
  virtual ULONG STDMETHODCALLTYPE AddRef(void) = 0;
  virtual ULONG STDMETHODCALLTYPE Release(void) = 0;
};
#endif
