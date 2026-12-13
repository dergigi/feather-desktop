# Feather Desktop

Nostr with nothing in the way.

![Feather on a dark desktop, with a photograph selected in the home feed](docs/feed.png)

[Feather](https://github.com/dergigi/feather) for the keyboard. Press `J` to move down a note, `Enter` to read the conversation and `Esc` to pick up where you left off.

## Build on Omarchy

```sh
sudo pacman -S --needed base-devel cmake qt6-base qt6-declarative qt6-websockets qt6-svg qt6-multimedia qt6-multimedia-ffmpeg ffmpeg imagemagick md4c qt6-imageformats libsecp256k1 nodejs npm libsecret
git clone https://github.com/dergigi/feather-desktop.git
cd feather-desktop
npm ci --prefix bridge --ignore-scripts
bin/build
./build/feather-desktop
```

To add Feather to the app launcher, run `cmake --install build --prefix ~/.local`.

The reader uses C++ and Qt Quick. A local Node.js process handles signer and wallet requests. The current build targets Omarchy and Arch Linux.

## Sign in

Press `Enter`, then `Ctrl+Enter` to show a QR code. Scan it with a [NIP-46 signer](https://github.com/nostr-protocol/nips/blob/master/46.md) such as Amber. You can also paste a `bunker://` link into the sign-in sheet. Your private key stays in the signer.

Feather waits for the signer to confirm your identity before loading your follows or showing cached notes. It finds your relays from your signed relay list.

Press `A` and choose **Wallet** to paste a Nostr Wallet Connect link. Press `Z` on a note to review the recipient and confirm a 21-sat zap. If the result is unclear, check your wallet before trying again. Feather never retries a payment automatically.

On Linux, **Remember in desktop keyring** stores the signer connection and wallet link using Secret Service. Uncheck it to keep both in memory for this session. Logging out removes the saved connection. Public notes, local bookmarks and images stay on disk in separate caches for each account.

## Keys

| Key | Action |
| --- | --- |
| `J` / `K` or `↓` / `↑` | Next / previous note |
| `Space` / `Shift+Space` or `PgDn` / `PgUp` | Page down / up |
| `G` / `Shift+G` | First / last loaded note |
| `Enter`, `L` or `→` | Open conversation |
| `Esc`, `H`, `←` or `Backspace` | Go back |
| `1` / `2` / `3` / `4` | Home / photos / mentions / saved |
| `P` / `M` | Open the author's profile / photo |
| `O` | Open the first quoted note |
| `/` or `Ctrl+F` | Search cached notes, open a hashtag or paste a Nostr reference |
| `B` | Save or unsave a note locally |
| `Y` / `Shift+Y` | Copy the note / author link |
| `Ctrl+R` | Refresh |
| `N` / `R` | Write a note / reply |
| `Ctrl+Enter` | Ask the signer to sign and publish the draft |
| `V` / `Z` | React with 🧡 / zap |
| `A` | Sign in, open your profile, manage your wallet or log out |
| `?` / `Q` | Show shortcuts / quit |

## What still needs work

The Android app has more feed types, video playback, media uploads, custom reactions and wallet controls. Desktop currently sends text posts and replies, shows one image per note and uses a fixed zap amount. The screenshot uses fictional accounts.

[Changelog](CHANGELOG.md) · [MIT license](LICENSE)

The Soft Plume icon comes from Feather for Android. The desktop app started with the Omarchy Qt Quick templates.
