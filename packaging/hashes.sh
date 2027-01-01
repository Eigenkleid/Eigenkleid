#!/bin/bash
# packaging/hashes.sh [vX.Y.Z]: writes the version, the address and the checksums of a pushed tag into all recipes.
set -eu
cd "$(dirname "$0")"

TAG="${1:-v$(sed -n 's/^project(Eigenkleid.*VERSION \([0-9.]*\).*/\1/p' ../CMakeLists.txt)}"
case "$TAG" in v[0-9]*.[0-9]*.[0-9]*) ;; *) echo "The tag must have the form vX.Y.Z, not '$TAG'" >&2; exit 1 ;; esac
VERSION="${TAG#v}"
URL="https://github.com/Eigenkleid/Eigenkleid/archive/refs/tags/$TAG.tar.gz"

FILE="$(mktemp)"
trap 'rm -f "$FILE"' EXIT
curl -sSfL -o "$FILE" "$URL" || { echo "No file at $URL. Push the tag first." >&2; exit 1; }
sum() { if command -v shasum > /dev/null; then shasum -a "$1" "$FILE"; else "sha$1sum" "$FILE"; fi | cut -d' ' -f1; }
SHA1="$(sum 1)" SHA256="$(sum 256)" SHA512="$(sum 512)"
export VERSION URL SHA1 SHA256 SHA512

perl -pi -e 's/^  "[0-9.]+":/  "$ENV{VERSION}":/' conan-center-index/recipes/eigenkleid/config.yml
perl -pi -e 's/^  "[0-9.]+":/  "$ENV{VERSION}":/; s/url: ".*"/url: "$ENV{URL}"/; s/sha256: ".*"/sha256: "$ENV{SHA256}"/' \
  conan-center-index/recipes/eigenkleid/all/conandata.yml
perl -pi -e 's/"version": ".*"/"version": "$ENV{VERSION}"/; s/^  "port-version": .*\n//' vcpkg/ports/eigenkleid/vcpkg.json
perl -pi -e 's/^(\s*SHA512 )\w+/$1$ENV{SHA512}/' vcpkg/ports/eigenkleid/portfile.cmake

# Hunter keeps the earlier versions, so a new one is a block before the others.
RECIPE=hunter/cmake/projects/Eigenkleid/hunter.cmake
if ! grep -qxF "    $VERSION" "$RECIPE"; then
  perl -0pi -e 's/(?=hunter_add_version\(\n)/hunter_add_version(
    PACKAGE_NAME
    Eigenkleid
    VERSION
    $ENV{VERSION}
    URL
    "$ENV{URL}"
    SHA1
    $ENV{SHA1}
)

/' "$RECIPE"
fi
perl -pi -e 's/VERSION [0-9.]+\)/VERSION $ENV{VERSION})/' hunter/cmake/configs/Eigenkleid.cmake
echo "The recipes have version $VERSION. Look at: git diff packaging/"
