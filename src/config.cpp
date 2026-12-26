#include "config.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <cwctype>

namespace {

constexpr wchar_t kSection[] = L"WaitYourTurn";

std::wstring iniPath(HMODULE module) {
    wchar_t buffer[1024] = {};
    GetModuleFileNameW(module, buffer, 1023);
    std::wstring path = buffer;
    path.resize(path.find_last_of(L"\\/") + 1);  // npos + 1 is 0
    return path + L"WaitYourTurn.ini";
}

std::wstring readText(const std::wstring& path, const wchar_t* key) {
    wchar_t buffer[64] = {};
    GetPrivateProfileStringW(kSection, key, L"", buffer, 64, path.c_str());
    return buffer;
}

float readNumber(const std::wstring& path, const wchar_t* key, float fallback, float low, float high) {
    const std::wstring text = readText(path, key);
    wchar_t* end = nullptr;
    const float value = std::wcstof(text.c_str(), &end);
    if (end == text.c_str() || !std::isfinite(value)) return fallback;
    return std::clamp(value, low, high);
}

bool readSwitch(const std::wstring& path, const wchar_t* key, bool fallback) {
    const std::wstring text = readText(path, key);
    if (text.empty()) return fallback;
    return text == L"1" || _wcsicmp(text.c_str(), L"true") == 0;
}

// F1 to F24, a letter or a digit. Anything else, such as "none", is no key.
unsigned readKey(const std::wstring& path, const wchar_t* key, unsigned fallback) {
    const std::wstring text = readText(path, key);
    if (text.empty()) return fallback;
    const wchar_t first = static_cast<wchar_t>(std::towupper(text[0]));
    if (text.size() == 1 && ((first >= L'A' && first <= L'Z') || (first >= L'0' && first <= L'9'))) return first;
    if (first != L'F') return 0;
    wchar_t* end = nullptr;
    const long number = std::wcstol(text.c_str() + 1, &end, 10);
    return *end == 0 && number >= 1 && number <= 24 ? VK_F1 + static_cast<unsigned>(number) - 1 : 0;
}

}  // namespace

Config Config::load(HMODULE module) {
    Config c;
    c.path_ = iniPath(module);
    c.enabled = readSwitch(c.path_, L"Enabled", c.enabled);
    c.debug = readSwitch(c.path_, L"debug", c.debug);
    c.ignoreGreen = readSwitch(c.path_, L"DebugIgnoreGreen", c.ignoreGreen);
    c.ignoreGreenKey = readKey(c.path_, L"DebugIgnoreGreenKey", c.ignoreGreenKey);
    c.noHonking = readSwitch(c.path_, L"SuppressHonking", c.noHonking);
    c.readLight = readSwitch(c.path_, L"ReadLight", c.readLight);
    scene::Settings& s = c.scene;
    s.stopSpeed = readNumber(c.path_, L"StopSpeed", s.stopSpeed, 0.1f, 10);
    s.goSpeed = std::max(s.stopSpeed, readNumber(c.path_, L"GoSpeed", s.goSpeed, 0.1f, 15));
    s.laneHalfWidth = readNumber(c.path_, L"LaneHalfWidth", s.laneHalfWidth, 0.5f, 5);
    s.aheadRange = readNumber(c.path_, L"AheadRange", s.aheadRange, 4, 30);
    s.honkRange = readNumber(c.path_, L"HonkRange", s.honkRange, 5, 75);
    s.honkGraceSeconds = readNumber(c.path_, L"HonkGraceSeconds", s.honkGraceSeconds, 0, 60);
    s.passGraceSeconds = readNumber(c.path_, L"PassGraceSeconds", s.passGraceSeconds, 0, 60);
    s.stopSignSeconds = readNumber(c.path_, L"StopSignSeconds", s.stopSignSeconds, 0, 600);
    return c;
}

void Config::saveEnabled() const {
    WritePrivateProfileStringW(kSection, L"Enabled", enabled ? L"1" : L"0", path_.c_str());
}

void Config::saveNoHonking() const {
    WritePrivateProfileStringW(kSection, L"SuppressHonking", noHonking ? L"1" : L"0", path_.c_str());
}

void Config::saveDebug() const {
    WritePrivateProfileStringW(kSection, L"debug", debug ? L"1" : L"0", path_.c_str());
}

void Config::saveIgnoreGreen() const {
    WritePrivateProfileStringW(kSection, L"DebugIgnoreGreen", ignoreGreen ? L"1" : L"0", path_.c_str());
}
