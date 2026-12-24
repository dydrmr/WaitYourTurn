// Just enough of windows.h to compile src/vicehook/game.cpp on the build machine for tests/game_test.cpp.
#pragma once
#include <cstdint>
#define __declspec(x)
#define APIENTRY
#define MEM_COMMIT 0x1000
#define PAGE_NOACCESS 1
#define PAGE_GUARD 0x100
typedef void* HMODULE;
typedef uint32_t DWORD;
typedef uint16_t WORD;
typedef uint8_t BYTE;
typedef int16_t SHORT;
typedef uint64_t ULONGLONG;
struct MEMORY_BASIC_INFORMATION { void* BaseAddress; uint64_t RegionSize; DWORD State, Protect; };
uint64_t VirtualQuery(const void* address, MEMORY_BASIC_INFORMATION* info, uint64_t size);
HMODULE GetModuleHandleW(const wchar_t* name);
typedef int (*FARPROC)();
FARPROC GetProcAddress(HMODULE module, const char* name);
