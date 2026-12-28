// Just enough of windows.h to compile src/vicehook/game.cpp on the build machine for tests/game_test.cpp.
#pragma once
#include <cstdint>
#define __declspec(x)
#define APIENTRY
typedef void* HMODULE;
typedef uint32_t DWORD;
typedef uint16_t WORD;
typedef uint8_t BYTE;
typedef int16_t SHORT;
typedef uint64_t ULONGLONG;
typedef uint64_t SIZE_T;
typedef void* HANDLE;
struct MEMORY_BASIC_INFORMATION { SIZE_T RegionSize; };
SIZE_T VirtualQuery(const void* address, MEMORY_BASIC_INFORMATION* info, SIZE_T size);
HANDLE GetCurrentProcess();
int ReadProcessMemory(HANDLE process, const void* address, void* out, SIZE_T size, SIZE_T* done);
ULONGLONG GetTickCount64();
HMODULE GetModuleHandleW(const wchar_t* name);
typedef int (*FARPROC)();
FARPROC GetProcAddress(HMODULE module, const char* name);
