#!/bin/bash
# Adds the built files to a tag's draft release and only then publishes it, so
# nobody (and no copy of Phosphor looking for updates) sees a release without
# its downloads. Used by .github/workflows/release.yml; needs gh, signed in.
#
#   scripts/publish-release.sh vX.Y.Z <folder with the files>
#
# Without a draft for the tag it makes one with generated notes and leaves
# publishing to you. PUBLISH=no also stops before publishing (for testing).
set -euo pipefail
tag=$1
dir=$2

if ! gh release view "$tag" > /dev/null 2>&1; then
    gh release create "$tag" --draft --title "Phosphor ${tag#v}" --generate-notes
    echo "::warning::There was no draft release for $tag: made one. Check its notes and publish it yourself."
    PUBLISH=no
fi

gh release upload "$tag" "$dir"/* --clobber

# Every file must be there, complete, before anyone sees the release.
want=$(cd "$dir" && for f in *; do echo "$f $(($(wc -c < "$f")))"; done | LC_ALL=C sort)
have=$(gh release view "$tag" --json assets -q '.assets[] | select(.state == "uploaded") | "\(.name) \(.size)"' | LC_ALL=C sort)
if [ "$want" != "$have" ]; then
    echo "::error::The files on the release aren't the ones that were built; not publishing it."
    diff <(echo "$want") <(echo "$have") || true
    exit 1
fi
echo "$have"

[ "${PUBLISH:-yes}" = yes ] || { echo "Not published."; exit 0; }
gh release edit "$tag" --draft=false
