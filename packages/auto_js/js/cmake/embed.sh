#!/bin/sh
# ./embed.sh <source> <target> <variable>
set -eu
SIZE=$(($(wc -c < "$1") + 1))

cat <<EOF > "$2.h"
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
extern const char $3[$SIZE];
#ifdef __cplusplus
}
#endif
EOF

cat <<EOF > "$2.c"
#include "$2.h"
const char $3[$SIZE] = {
$(od -An -v -tx1 "$1" | sed 's/[0-9a-f][0-9a-f]/0x&,/g')
0x00
};
EOF
