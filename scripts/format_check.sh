#!/bin/sh
#checks that all c/c++ sources are clang-format clean (pinned to 23.1.5)
#usage: format_check.sh [clang-format] [--fix]
cd "$(dirname "$0")/.."
CF=${1:-clang-format}
case "$($CF --version)" in
*" 23.1.5"*) ;;
*) echo "format_check: need clang-format 23.1.5 (pip install clang-format==23.1.5), got: $($CF --version)"; exit 1 ;;
esac
if [ "$2" = "--fix" ]; then
	git ls-files '*.cpp' '*.h' '*.c' | xargs $CF -i
else
	git ls-files '*.cpp' '*.h' '*.c' | xargs $CF --dry-run -Werror
fi
