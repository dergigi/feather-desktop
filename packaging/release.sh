#!/usr/bin/env bash
# Run from the repository root with the three artifacts for the checked-out tag.
set -euo pipefail
version=$(node -p "require('./bridge/package.json').version")
tag="v$version"
[[ "$(git describe --exact-match --tags HEAD)" == "$tag" ]]
notes=$(mktemp)
awk -v v="[$version]" '/^## / { keep=($2==v); next } keep {print}' CHANGELOG.md |
  sed "s|](docs/|](https://github.com/dergigi/feather-desktop/blob/$tag/docs/|g" >"$notes"
grep -q '^### ' "$notes"
printf '\n[Installation instructions](https://github.com/dergigi/feather-desktop/blob/%s/docs/guide/install.md)\n' "$tag" >>"$notes"
cd dist
files=("feather-desktop-$version-1-x86_64.pkg.tar.zst" Feather-macos-arm64.zip Feather-windows-x86_64.zip)
sha256sum "${files[@]}" >SHA256SUMS
gh release create "$tag" --verify-tag --draft --title "Feather Desktop $version" \
  --notes-file "$notes" "${files[@]}" SHA256SUMS
