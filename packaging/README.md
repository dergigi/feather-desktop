# Publishing package updates

The [Packages workflow](../.github/workflows/packages.yml) builds the release files. Run it on a version tag with all platforms selected, review the draft and publish the release before updating either package.

## Homebrew

The [shared tap](https://github.com/dergigi/homebrew-tap) checks for stable releases hourly. To update immediately, run `gh workflow run update.yml --repo dergigi/homebrew-tap`. Check the Feather job and verify the version and checksum in `Casks/feather-desktop.rb`. Review the macOS and architecture requirements if the build target changes.

## Arch User Repository

The [release recipe](PKGBUILD) packages the staged build. The [AUR recipe](aur/PKGBUILD) repackages that binary for [feather-desktop-bin](https://aur.archlinux.org/packages/feather-desktop-bin).

1. Download the new x86_64 package and `SHA256SUMS`. Verify the archive against the manifest and the digest on GitHub.
2. Update `pkgver` and `sha256sums` in `packaging/aur/PKGBUILD`. Reset `pkgrel` to 1 for a new upstream version. Check dependencies against the archive’s `.PKGINFO`.
3. Push the recipe and check the [AUR package workflow](https://github.com/dergigi/feather-desktop/actions/workflows/aur.yml). It builds the package, installs it with pacman and launches Feather offscreen.
4. Download the successful run’s `aur-package` artifact. Copy only `PKGBUILD` and `.SRCINFO` into a checkout of `ssh://aur@aur.archlinux.org/feather-desktop-bin.git`. Review the diff, commit both files and push to master using your AUR account.
5. Verify the version on the AUR package page. Publishing to the AUR is a manual step.
