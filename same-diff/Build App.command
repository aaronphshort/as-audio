#!/bin/bash
# Double-click to build "Same Diff.app" (output: dist/)
cd "$(dirname "$0")"
bash ./build.sh
status=$?
echo ""
read -n 1 -s -r -p "Press any key to close this window…"
exit $status
