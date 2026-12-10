#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p .pio/host-test docs/ui
c++ -std=c++17 -Wall -Wextra -Werror -Wno-unused-const-variable -fsanitize=address,undefined -g -Itests/host -Iinclude src/ui.cpp tests/host/ui_test.cpp -o .pio/host-test/ui_test
.pio/host-test/ui_test
python3 scripts/render_ui.py
