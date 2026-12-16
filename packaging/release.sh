#!/usr/bin/env bash
# Run from the repository root with the three artifacts for the checked-out tag.
set -euo pipefail
version=$(node -p "require('./bridge/package.json').version")
tag="v$version"
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ && "${GITHUB_REF:?}" == "refs/tags/$tag" ]]
[[ "$(git rev-parse HEAD)" == "$(git rev-parse "$tag^{commit}")" ]]
if existing=$(gh release view "$tag" --json isDraft --jq .isDraft); then
    if [[ "$existing" == false ]]; then
        echo "$tag is already published."
        exit 0
    fi
    echo "An unfinished draft exists for $tag. Review it before retrying." >&2
    exit 1
fi
notes=$(mktemp)
trap 'rm -f "$notes"' EXIT
awk -v v="[$version]" '/^## / { keep=($2==v); next } keep {print}' CHANGELOG.md |
  sed "s|](docs/|](https://github.com/dergigi/feather-desktop/blob/$tag/docs/|g" >"$notes"
grep -q '^### ' "$notes"
printf '\n[Installation instructions](https://github.com/dergigi/feather-desktop/blob/%s/docs/guide/install.md)\n' "$tag" >>"$notes"
cd dist
files=("feather-desktop-$version-1-x86_64.pkg.tar.zst" Feather-macos-arm64.zip Feather-windows-x86_64.zip)
for file in "${files[@]}"; do
    [[ -s "$file" ]]
done
sha256sum "${files[@]}" >SHA256SUMS
gh release create "$tag" --verify-tag --title "Feather Desktop $version" \
  --notes-file "$notes" "${files[@]}" SHA256SUMS
