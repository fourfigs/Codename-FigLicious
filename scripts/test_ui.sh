#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p .pio/host-test docs/ui
c++ -std=c++17 -Wall -Wextra -Werror -Wno-unused-const-variable -fsanitize=address,undefined -g -Itests/host -Iinclude src/ui.cpp tests/host/ui_test.cpp -o .pio/host-test/ui_test
.pio/host-test/ui_test
c++ -std=c++17 -Wall -Wextra -Werror -Wno-unused-const-variable -fsanitize=address,undefined -g -DFIGLICIOUS_CYD28=1 -DFIGLICIOUS_CYD28_2USB=1 -Itests/host -Iinclude src/ui.cpp tests/host/ui_test.cpp -o .pio/host-test/cyd_ui_test
.pio/host-test/cyd_ui_test
c++ -std=c++17 -Wall -Wextra -Werror -Wno-unused-const-variable -fsanitize=address,undefined -g -DFIGLICIOUS_LITTLE_PIG=1 -Itests/host -Iinclude src/little_pig_ui.cpp tests/host/little_pig_test.cpp -o .pio/host-test/little_pig_test
.pio/host-test/little_pig_test
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -g -Iinclude tests/host/evidence_test.cpp -o .pio/host-test/evidence_test
.pio/host-test/evidence_test
python3 scripts/render_ui.py
