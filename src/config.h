// WaitYourTurn.ini, beside the .asi. It is optional: these are the defaults, and only a change in the menu writes one.
#pragma once
#include <windows.h>

#include <string>

#include "core/scene.h"

struct Config {
    bool enabled = true;
    bool debug = false;
    bool ignoreGreen = false;  // only counts while debug is on
    unsigned ignoreGreenKey = VK_F3;  // switches it, 0: no key
    bool noHonking = true;
    bool readLight = true;
    scene::Settings scene;

    static Config load(HMODULE module);
    void saveEnabled() const;
    void saveNoHonking() const;
    void saveDebug() const;
    void saveIgnoreGreen() const;

private:
    std::wstring path_;
};
