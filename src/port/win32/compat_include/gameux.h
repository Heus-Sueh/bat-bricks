/* Minimal clean-room gameux.h compatibility header for Linux/Android builds. */
#pragma once

#include "windows.h"

#ifdef __cplusplus
#pragma push_macro("__declspec")
#undef __declspec
struct __declspec(uuid("9A5EA990-3034-4D6F-9128-01F3C61022BC")) GameExplorer;
struct __declspec(uuid("E7B2FB72-D728-49B3-A5F2-18EBF5F1349E")) IGameExplorer : IUnknown {};
#pragma pop_macro("__declspec")
#endif
