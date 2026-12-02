#pragma once

// Target Windows 7 / Windows Server 2008 R2 (0x0601)
#include <WinSDKVer.h>
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef WINVER
#define WINVER 0x0601
#endif
#include <SDKDDKVer.h>
