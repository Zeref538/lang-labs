#!/bin/sh
# Records three real programs at work. Only sizes and order are kept, never contents.
# Run it in a throwaway container: it leaves its working files in a temp folder.
set -eu
here=$(pwd)
t=$(mktemp -d)
gcc -O2 -shared -fPIC -o "$t/record.so" record.c
watch() { name=$1; shift; RECORD="$t/$name" LD_PRELOAD="$t/record.so" "$@" >/dev/null; }

gcc -E -O2 heap.c -o "$t/heap.i"
watch gcc "$(gcc -print-prog-name=cc1)" -quiet -O2 -fpreprocessed "$t/heap.i" -o /dev/null
PYTHONMALLOC=malloc watch python python3 -c "import json; json.dumps([{str(i): list(range(i % 30))} for i in range(1000)])"
cp -r /usr/include/linux "$t/repo"
cd "$t/repo"
git init -q
watch git git add -A 2>/dev/null
cd "$here"
for name in gcc python git; do
    set -- "$t/$name".*
    [ $# = 1 ] || { echo "$name started $# processes" >&2; exit 1; }
    python3 pack.py "$1" "traces/$name.gz"
done
