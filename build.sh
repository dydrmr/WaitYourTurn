#!/bin/sh
# Tests on this machine, then the .asi with zig (pip install ziglang). On Windows with Visual Studio, use CMake.
set -e
cd "$(dirname "$0")"
mkdir -p build
F="-std=c++17 -Wall -Wextra -Werror -g -fsanitize=address,undefined"
g++ $F tests/scene_test.cpp src/core/scene.cpp -o build/scene_test && build/scene_test
g++ $F tests/panel_test.cpp src/core/panel.cpp src/core/scene.cpp -o build/panel_test && build/panel_test
g++ $F tests/guides_test.cpp src/core/guides.cpp -o build/guides_test && build/guides_test
g++ $F -isystem tests/host -isystem SDK/inc tests/game_test.cpp src/vicehook/game.cpp src/core/scene.cpp src/core/guides.cpp -o build/game_test && build/game_test
${ZIG:-python3 -m ziglang} c++ -target x86_64-windows-gnu -std=c++17 -O2 -s -shared -Wall -Wextra -Werror \
    -DNOMINMAX -DWIN32_LEAN_AND_MEAN -DUNICODE -D_UNICODE -isystem SDK/inc -Isrc \
    src/plugin.cpp src/config.cpp src/core/scene.cpp src/core/guides.cpp src/core/panel.cpp src/overlay.cpp src/vicehook/game.cpp SDK/lib/ViceHook.lib -o build/WaitYourTurn.dll
[ "$(head -c 2 build/WaitYourTurn.dll)" = MZ ] || { echo "not a Windows DLL"; exit 1; }
mv build/WaitYourTurn.dll build/WaitYourTurn.asi
