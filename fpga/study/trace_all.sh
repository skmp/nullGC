#!/bin/sh
#trace_all.sh nullGC_headless gxt_stat out_dir [jobs] : traces every homebrew frame-crc program (programs.txt) w/
#--gx-trace , checks each trace (gxt_stat --check) . bins : hw-tests/homebrew/bins (submodule)
set -e
exe=$1
stat=$2
out=$3
jobs=${4:-4}
here=$(cd "$(dirname "$0")" && pwd)
hb=$here/../../hw-tests/homebrew/bins
mkdir -p "$out"
grep -v '^#' "$here/programs.txt" | while read -r n dol nf skip cnt xa; do
	[ -n "$n" ] || continue
	[ -f "$hb/$dol" ] || { echo "$n: no $hb/$dol , skipped"; continue; }
	echo "$n $dol $nf $skip $cnt $xa"
done | xargs -P "$jobs" -L 1 sh -c '
	n=$0 dol=$1 nf=$2 skip=$3 cnt=$4 xa=$5
	set --
	if [ "$xa" != "-" ]; then
		old=$IFS; IFS="|"; for a in $xa; do set -- "$@" "$(echo "$a" | tr "~" " ")"; done; IFS=$old
	fi
	"'"$exe"'" --gx-inline "$@" --halt-on-invalid --frame-crc --frames $nf --gx-trace "'"$out"'/$n.gxt" \
		--gx-trace-frames $skip:$cnt "'"$hb"'/$dol" > "'"$out"'/$n.log" 2>&1 || echo "$n: exit $?"
	"'"$stat"'" "'"$out"'/$n.gxt" --check > "'"$out"'/$n.stat" 2>&1 || echo "$n: gxt_stat check failed"
	echo "$n: $(tail -1 "'"$out"'/$n.stat")"
'
