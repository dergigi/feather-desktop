# Installation and sign-in

[Download Feather from GitHub Releases](https://github.com/dergigi/feather-desktop/releases/latest). Choose the file for your computer. Each release includes SHA-256 checksums in `SHA256SUMS`.

## Omarchy and Arch Linux

On x86_64, install [feather-desktop-bin from the AUR](https://aur.archlinux.org/packages/feather-desktop-bin) with an AUR helper such as yay.

```sh
yay -S feather-desktop-bin
```

Run `yay -Syu` to update Feather along with your system. If you previously installed the release package with pacman, the AUR helper will ask to replace `feather-desktop`. Both packages install the same executable.

Without an AUR helper, install `git` and `base-devel`, then build the package as your regular user.

```sh
sudo pacman -S --needed git base-devel
git clone https://aur.archlinux.org/feather-desktop-bin.git
cd feather-desktop-bin
makepkg -si
```

To install directly from GitHub Releases, download the x86_64 package. In the folder where you saved it, run the following command with the version you downloaded.

```sh
sudo pacman -U ./feather-desktop-0.166.0-1-x86_64.pkg.tar.zst
```

Open **Feather** from the app launcher. If you also have a copy in `~/.local/bin`, run `/usr/bin/feather-desktop` to open the pacman version directly.

## macOS

On an Apple Silicon Mac running macOS 15 or later, install Feather with Homebrew.

```sh
brew install --cask dergigi/tap/feather-desktop
```

To update through the [Homebrew tap](https://github.com/dergigi/homebrew-tap), run `brew update` and then `brew upgrade --cask dergigi/tap/feather-desktop`.

For a manual install, unzip `Feather-macos-arm64.zip` and drag **Feather** to Applications. Both methods install the same ad hoc signed build. Apple hasn’t notarized it, so macOS may block it on first launch.

## Windows

On a 64-bit Intel or AMD PC, extract the entire `Feather-windows-x86_64.zip` archive. Open `bin/feather-desktop.exe`. Keep the `bin` and `share` folders together. Windows may warn you about the unsigned app.

Both zip files include Node.js and the media tools. On macOS and Windows, you’ll need to reconnect your signer and wallet when you restart Feather. Desktop keyring storage, the system media controls and the app chooser are Linux features.

## Build on Omarchy or Arch Linux

You’ll need Git and Node.js 24 or newer. Run these commands in a terminal.

```sh
sudo pacman -S --needed base-devel cmake openssl glib2 wayland wayland-protocols qt6-base qt6-declarative qt6-websockets qt6-svg qt6-multimedia qt6-multimedia-ffmpeg ffmpeg libavif libheif imagemagick zxing-cpp md4c qt6-imageformats libsecp256k1 nodejs npm libsecret
git clone https://github.com/dergigi/feather-desktop.git
cd feather-desktop
npm ci --prefix bridge --ignore-scripts
bin/build
./build/feather-desktop
```

To add Feather to the app launcher, run `cmake --install build --prefix ~/.local`. Run `update-desktop-database ~/.local/share/applications` to list Feather under **Open With**.

The reader uses C++ and Qt Quick. A local Node.js process handles signer and wallet requests.

## Sign in

Feather shows a QR code automatically when you open it without a saved connection. Scan it with a [NIP-46 signer](https://github.com/nostr-protocol/nips/blob/master/46.md) such as Amber. Your private key stays in the signer.

If your signer gives you a link, click the link icon or press `Ctrl+L` and paste it into the masked field. Press `Ctrl+Enter` to switch back to a fresh QR code.

The first time you sign in, use `[` and `]` to choose a feed. The feather changes color as you move between tabs. Press `Enter` to open the feed or `Esc` to skip the introduction. If you opened a link or shared a file, Feather skips the introduction for you.

After the introduction, you can switch between five [signed-out tabs](../signed-out.png). Each shows a sign-in prompt. Press `N` or click the feather on any tab to connect your signer.

Feather waits for the signer to confirm your identity before loading your follows or showing cached notes. For QR pairing, Feather asks six relays for signer events addressed to random keys. It puts the first three that answer in the code and keeps it valid for ten minutes. Once you sign in, Feather looks up your signed relay list. You have up to three minutes to approve a signing request.

## Remember this account

On Linux, **Remember in desktop keyring** stores the signer connection and wallet link using Secret Service. Uncheck it to keep both in memory for this session. Logging out removes the saved connection. Public notes, notifications, activity counts and their signed events, local bookmarks and images stay on disk in separate caches for each account.

[Guide](README.md) · [Feather Desktop](../../README.md)
