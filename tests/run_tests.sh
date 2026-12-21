#!/bin/sh
set -e
cd "$(dirname "$0")/.."
gcc -std=c99 -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined -g -o /tmp/od_test tests/od_test.c src/overdrive/od_data.c src/overdrive/od_util.c src/overdrive/od_run.c
/tmp/od_test
mkdir -p /tmp/od_stubinc && cp tests/stub/modding.h include/recompui.h include/recompui_event_structs.h /tmp/od_stubinc/
gcc -std=c99 -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined -g -I /tmp/od_stubinc -o /tmp/od_ui_smoke tests/ui_smoke.c tests/stub/recompui_stub.c src/overdrive/od_ui.c src/overdrive/od_data.c src/overdrive/od_util.c src/overdrive/od_run.c
/tmp/od_ui_smoke
