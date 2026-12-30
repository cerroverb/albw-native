#!/usr/bin/env bash
# The licence texts every package ships (packaging/copy_licenses.sh): the port's own, what the overview
# (packaging/licenses/README.txt) names, nothing that it does not name, and albw-decomp-ai's MIT licence, whose notice has to go
# with every copy of its functions, exactly as upstream has it.
# The AppImage is packed in a container that gets a list of files of its own (tools/make_release_appimage.sh): the same again
# from a folder that holds only those.
set -euo pipefail
cd "$(dirname "$0")/../.."
UPSTREAM=f06b267168369c5be9038661dcdb7d401afce9787f641541d26b912fad564cff   # LICENSE of github.com/7akeem0/albw-decomp-ai (74ea4a6a)
TMP=$(mktemp -d "${TMPDIR:-/tmp}/licenses_test.XXXXXX")
trap 'rm -rf "$TMP"' EXIT
bad() { echo "licenses_test: $*" >&2; exit 1; }

check() {   # folder, what it is
    local f names
    for f in LICENSE LICENSE.MIT; do cmp -s "$f" "$1/$f" || bad "$2: no copy of $f"; done
    cmp -s decomp/LICENSE "$1/albw-decomp-ai-MIT.txt" || bad "$2: no copy of decomp/LICENSE (albw-decomp-ai-MIT.txt)"
    names=$(grep -oE '[A-Za-z0-9_.-]+\.txt' "$1/README.txt" | sort -u)
    for f in $names; do
        [[ -s $1/$f ]] || bad "$2: README.txt names $f, which is not there"
    done
    [[ $(wc -l <<< "$names") -ge 10 ]] || bad "$2: README.txt names only $(wc -l <<< "$names") texts"
    for f in "$1"/*.txt; do
        f=${f##*/}
        [[ $f == README.txt ]] || grep -qFx "$f" <<< "$names" || bad "$2: $f is not named in README.txt"
    done
}

[[ -f decomp/LICENSE ]] || bad "decomp/LICENSE, albw-decomp-ai's licence, is missing"
[[ $(sha256sum < decomp/LICENSE) == "$UPSTREAM "* ]] || bad "decomp/LICENSE is not upstream's text"
bash packaging/copy_licenses.sh "$TMP/out"
check "$TMP/out" copy_licenses.sh

# the container's copies: the marked block of the script itself, with /src and /work replaced
sed -n '/^# \[licence texts: /,/^# licence texts\]$/p' tools/make_release_appimage.sh > "$TMP/block"
[[ $(head -1 "$TMP/block") == '# [licence texts: '* && $(tail -1 "$TMP/block") == '# licence texts]' ]] \
    || bad "tools/make_release_appimage.sh: the block of the licence texts is not marked from [ to ]"
sed -e 's#/src/#"$1"/#g' -e 's#/work/#"$2"/#g' "$TMP/block" > "$TMP/copy.sh"
mkdir "$TMP/work"
bash -e "$TMP/copy.sh" "$PWD" "$TMP/work" || bad "the licence lines of tools/make_release_appimage.sh failed"
bash "$TMP/work/packaging/copy_licenses.sh" "$TMP/appimage" || bad "copy_licenses.sh fails with what the AppImage container is given"
check "$TMP/appimage" "the AppImage container"
