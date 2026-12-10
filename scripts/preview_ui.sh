#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p .pio/ui-preview docs/ui
# Host rendering only; no firmware build, tests, or radio code is executed.
c++ -std=c++17 -DNDEBUG -Itests/host -Iinclude src/ui.cpp scripts/preview_ui.cpp -o .pio/ui-preview/preview
.pio/ui-preview/preview
python3 scripts/render_ui.py
