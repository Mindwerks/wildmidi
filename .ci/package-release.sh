#!/bin/bash
#
# package-release.sh -- turn CI build artifacts into release downloads.
#
# Usage: package-release.sh <tag> <artifacts-dir> <out-dir>
#
# <artifacts-dir> holds one directory per artifact uploaded by main.yml,
# bsd.yml, cross.yml and watcom.yml. Writes the source tarball, the binary
# packages, SHA256SUMS and notes.md (taken from the README changelog) to
# <out-dir>.
#
# This file is part of WildMIDI and shares its license.

set -euo pipefail

TAG=${1:?usage: package-release.sh <tag> <artifacts-dir> <out-dir>}
ARTIFACTS=$(realpath "${2:?}")
mkdir -p "${3:?}"
OUT=$(realpath "$3")
VERSION=${TAG#wildmidi-}
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

cd "$(dirname "$0")/.."

grep -q "^PROJECT(wildmidi .*VERSION $VERSION)" CMakeLists.txt || {
    echo "tag $TAG does not match the version in CMakeLists.txt" >&2
    exit 1
}

third_party_notices() {
    local source

    cat NOTICE
    printf '\n==== src/tsf/tsf.h ====\n\n'
    sed -n '/^   LICENSE (MIT)/,/OTHER DEALINGS IN THE SOFTWARE/p' src/tsf/tsf.h
    for source in include/synth_bank.h src/getopt_long.c src/player/out_sndio.c; do
        printf '\n==== %s ====\n\n' "$source"
        sed '/^#/Q' "$source"
    done
}

copy_licenses() {
    cp -r docs/license "$1/"
    third_party_notices >"$1/license/THIRD-PARTY.txt"
}

package() {
    local artifact=$1 platform=$2 format=$3
    local name=wildmidi-$VERSION-$platform
    local dir=$WORK/$name real soname link

    cp -r "$ARTIFACTS/$artifact" "$dir"
    cp README.md COPYING cfg/wildmidi.cfg "$dir/"
    mkdir "$dir/docs"
    copy_licenses "$dir/docs"

    # CI installs into its own work directory; make the .pc file relocatable
    sed -i -e 's|^prefix=.*|prefix=${pcfiledir}/../..|' \
        -e 's|^libdir=.*|libdir=${prefix}/lib|' \
        -e 's|^includedir=.*|includedir=${prefix}/include|' "$dir/lib/pkgconfig/wildmidi.pc"

    if [ "$format" = zip ]; then
        (cd "$WORK" && zip -qr "$OUT/$name.zip" "$name")
        return
    fi

    # the shared-library player only runs once the library is installed
    mv "$dir/bin/wildmidi-static" "$dir/bin/wildmidi"
    chmod +x "$dir/bin/wildmidi"

    # upload-artifact replaces symlinks with copies of their target
    real=$(cd "$dir/lib" && ls | grep -E '^libWildMidi\.(so\.[0-9]+\.[0-9]+\.[0-9]+|[0-9]+\.[0-9]+\.[0-9]+\.dylib)$')
    soname=$(sed -E 's/([0-9]+)\.[0-9]+\.[0-9]+/\1/' <<<"$real")
    link=$(sed -E 's/\.[0-9]+//' <<<"$soname")
    ln -sf "$real" "$dir/lib/$soname"
    ln -sf "$soname" "$dir/lib/$link"

    tar -C "$WORK" --owner=0 --group=0 -czf "$OUT/$name.tar.gz" "$name"
}

add_dos_text() {
    local dir=$1

    mkdir "$dir/docs"
    cp README.md "$dir/README.txt"
    cp COPYING "$dir/COPYING.txt"
    cp cfg/wildmidi.cfg "$dir/"
    cp docs/*.md "$dir/docs/"
    cp -r docs/formats docs/man "$dir/docs/"
    copy_licenses "$dir/docs"
    find "$dir" \( -name '*.txt' -o -name '*.cfg' -o -name '*.md' \) -exec sed -i 's/\r*$/\r/' {} +
}

package_dos() {
    local name=wildmidi-$VERSION-dos
    local dir=$WORK/$name

    cp -r "$ARTIFACTS/wildmidi-dos" "$dir"
    cp include/wildmidi_lib.h "$dir/"
    sed -n '/^The player/,$p' djgpp/README | sed 's/\r*$/\r/' >"$dir/README.dos"
    add_dos_text "$dir"

    # DJGPP programs need this DPMI host on plain DOS. Its license asks for
    # an unmodified binary and a pointer to the source, which is in the .doc
    curl -fsSL --retry 3 -o "$WORK/csdpmi7b.zip" \
        https://www.delorie.com/pub/djgpp/current/v2misc/csdpmi7b.zip
    echo "deacda0488e1cdd7c4a9f32fab45662b34c0ed6b2d7d4d13bc07041b62004a8c  $WORK/csdpmi7b.zip" |
        sha256sum -c --quiet -
    unzip -qjCLL "$WORK/csdpmi7b.zip" bin/cwsdpmi.exe bin/cwsdpmi.doc -d "$dir"

    (cd "$WORK" && zip -qr "$OUT/$name.zip" "$name")
}

package_os2() {
    local name=wildmidi-$VERSION-os2
    local dir=$WORK/$name

    mkdir -p "$dir/include"
    cp -r "$ARTIFACTS/wildmidi-os2-emx" "$dir/emx-klibc"
    cp -r "$ARTIFACTS/wildmidi-os2-watcom" "$dir/watcom"
    cp include/wildmidi_lib.h "$dir/include/"
    printf 'Cross-compiled on Linux with https://github.com/komh/cross-os2emx\r\n' >"$dir/emx-klibc/README"
    printf 'Built with Open Watcom 2.0: https://github.com/open-watcom/open-watcom-v2\r\n' >"$dir/watcom/README"
    add_dos_text "$dir"

    (cd "$WORK" && zip -qr "$OUT/$name.zip" "$name")
}

git archive --format=tar --prefix="wildmidi-$VERSION/" "$TAG" -- . \
    ':(exclude).ci' ':(exclude).github' ':(exclude).gitignore' \
    ':(exclude)ci-local.sh' ':(exclude)release-checklist.txt' |
    gzip -9n >"$OUT/wildmidi-$VERSION.tar.gz"

package wildmidi-ubuntu-latest-gcc  linux-x86_64   tar.gz
package wildmidi-macos-latest-clang macos-arm64    tar.gz
package wildmidi-windows-latest-cl  windows-x64    zip
package wildmidi-freebsd            freebsd-x86_64 tar.gz
package wildmidi-openbsd            openbsd-x86_64 tar.gz
package wildmidi-netbsd             netbsd-x86_64  tar.gz
package_dos
package_os2

(cd "$OUT" && sha256sum wildmidi-"$VERSION"*.tar.gz wildmidi-"$VERSION"*.zip >SHA256SUMS)

awk -v v="$VERSION" '$1 == v && /\(/ { on = 1; next } on && /^[0-9]+\.[0-9]+\.[0-9]+ \(/ { exit } on' README.md >"$OUT/notes.md"
