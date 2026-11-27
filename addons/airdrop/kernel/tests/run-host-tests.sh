#!/bin/sh
# Host test of the pure helpers in the AWDL driver patches. Nothing here
# touches a device or loads a module.
# usage: run-host-tests.sh <gen4m tree with patches 0001-0015 applied>
set -eu
tree=${1:?usage: run-host-tests.sh <patched gen4m dir>}
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
python3 -I "$here/extract.py" "$tree" "$work/extracted.h"
${CC:-cc} -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-unused-function \
	-fsanitize=address,undefined -fno-sanitize-recover=all \
	-I"$work" "$here/test_awdl_helpers.c" -o "$work/test"
"$work/test"
if test -e "$work/extracted.h.fsm"; then
    ${CC:-cc} -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-unused-function \
        -Wno-unused-parameter -fsanitize=address,undefined -fno-sanitize-recover=all \
        -I"$work" "$here/test_awdl_regrant.c" -o "$work/regrant"
    "$work/regrant"
fi
