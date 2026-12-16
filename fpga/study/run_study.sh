#!/bin/sh
#run_study.sh gx_study trace_dir out_dir [jobs] : every config preset and the cache sweep on every trace
#(trace_all.sh makes the traces) , one csv a trace , then all.csv ; study_report.py turns it into tables
set -e
exe=$1
tr=$2
out=$3
jobs=${4:-4}
mkdir -p "$out"
ls "$tr"/*.gxt | xargs -P "$jobs" -I {} sh -c '
	n=$(basename "{}" .gxt)
	"'"$exe"'" --preset all --cache --check "{}" > "'"$out"'/$n.csv" 2> "'"$out"'/$n.err" || echo "$n: gx_study failed ($(tail -1 "'"$out"'/$n.csv"))"
	echo "$n: $(tail -1 "'"$out"'/$n.csv")"
'
ls "$out"/*.csv | grep -v "/all.csv$" | xargs cat | grep -v "^prog," | grep -v "^gx_study:" > "$out/all.csv.new"
mv "$out/all.csv.new" "$out/all.csv"
