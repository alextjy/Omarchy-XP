#!/bin/bash
set -euo pipefail
scratch=$1
cp -R alextjy.luna/capture alextjy.luna/LunaScrollInput.qml "$scratch/"
mkdir -p "$scratch/k1/qt"
cp k1/qt/k1.h "$scratch/k1/qt/"
bash "$scratch/capture/build" --test
read -ra flags <<< "$(pkg-config --cflags --libs Qt6Quick)"
g++ -fPIC -std=c++20 alextjy.luna/tests/scroll.cpp "${flags[@]}" -o "$scratch/scroll"
"$scratch/scroll" "$scratch" local
export QT_PLUGIN_PATH="$scratch/capture/qt"
export QT_QPA_GENERIC_PLUGINS=luna-scroll
"$scratch/scroll" "$scratch"
"$scratch/scroll" "$scratch" local
