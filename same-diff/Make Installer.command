#!/bin/bash
# Double-click to wrap dist/Same Diff.app into an installer .pkg (output: installer/)
cd "$(dirname "$0")"
bash ./make_pkg.sh
status=$?
echo ""
read -n 1 -s -r -p "Press any key to close this window…"
exit $status
