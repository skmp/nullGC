#!/bin/sh
#downloads freely redistributable gamecube homebrew DOLs into files/ (gitignored)
#sources and licenses: SOURCES.md. binaries are never committed.
set -e
cd "$(dirname "$0")"
mkdir -p files
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

fetch()
{
	#fetch url sha256 out
	if [ -f "$tmp/$3" ]; then return 0; fi
	echo "fetch: $1"
	curl -fsSL -o "$tmp/$3" "$1"
	echo "$2  $tmp/$3" | sha256sum -c --quiet - || { echo "fetch: checksum mismatch for $1"; exit 1; }
}

#240p test suite 1.10b, GPLv2
if [ ! -f files/240pSuite-1.10b.dol ]; then
	fetch https://downloads.sourceforge.net/project/testsuite240p/OldFiles/Gamecube/GameCube-240pSuite-1.10b.zip \
		ad308ddd7abb57d58d0ebe46b9ad229cae5c238aad858d79bab95b6136a1ddd9 240p.zip
	python3 -I -c 'import sys,zipfile; open(sys.argv[2],"wb").write(zipfile.ZipFile(sys.argv[1]).read("GameCube-240pSuite-1.10b.dol"))' \
		"$tmp/240p.zip" files/240pSuite-1.10b.dol
fi

#swiss r2174 (v0.7.0), GPL-2.0
if [ ! -f files/swiss_r2174.dol ]; then
	fetch https://github.com/emukidid/swiss-gc/releases/download/v0.7.0/swiss_r2174.tar.xz \
		834b72a3cd681d5a68e0363144872ff38b19c3ac9bbbdfddd96966b956eb0a63 swiss.tar.xz
	tar xJf "$tmp/swiss.tar.xz" -C "$tmp" swiss_r2174/DOL/swiss_r2174.dol
	cp "$tmp/swiss_r2174/DOL/swiss_r2174.dol" files/
fi

#devkitpro gamecube-examples have no license file, so they are only built locally, never fetched as binaries
if [ -n "$DEVKITPPC" ] && command -v git >/dev/null; then
	if [ ! -d files/gamecube-examples ]; then
		git clone --depth 1 https://github.com/devkitPro/gamecube-examples files/gamecube-examples
	fi
	make -C files/gamecube-examples || echo "fetch: gamecube-examples build failed, skipping"
else
	echo "fetch: DEVKITPPC not set, skipping devkitPro gamecube-examples"
fi

ls -l files/*.dol
