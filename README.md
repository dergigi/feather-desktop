# Feather Desktop

[Feather](https://github.com/dergigi/feather) for the keyboard. Read Nostr in a single column or widen the window to see more feeds side by side. [Open a thread](docs/columns.png) in one column and keep your place in the others.

[Download Feather](https://github.com/dergigi/feather-desktop/releases/latest) · [Install](docs/guide/install.md) · [Keyboard shortcuts](docs/guide/keys.md) · [User guide](docs/guide/README.md)

| Platform | Install |
| --- | --- |
| [Homebrew](https://github.com/dergigi/homebrew-tap) on Apple Silicon, macOS 15+ | `brew install --cask dergigi/tap/feather-desktop` |
| [AUR](https://aur.archlinux.org/packages/feather-desktop-bin) on Arch Linux or Omarchy, x86_64 | `yay -S feather-desktop-bin` |

For Windows, manual downloads and first-launch instructions, see the [installation guide](docs/guide/install.md).

![Search, notifications, posts, photos and videos side by side in Feather Desktop](docs/desktop-feeds.png)

<a href="docs/desktop-gallery.webp"><img src="docs/desktop-gallery.webp" width="49%" alt="The photo grid expanded to fill the window"></a>
<a href="docs/desktop-reading.png"><img src="docs/desktop-reading.png" width="49%" alt="Zaps, highlights, articles, replies and reposts in five columns"></a>

Scan the QR code with Amber or another NIP-46 signer to sign in. Your private key stays in the signer. For zaps, press `W` to connect a wallet via Nostr Wallet Connect.

The [blue border](docs/keyboard-focus.png) marks the selected note. Use `J` and `K` to move, `Enter` to open a thread and `Esc` to go back. Switch columns with `Ctrl+←` and `Ctrl+→`. Press `?` for shortcuts.

Press `N` to write or `R` to reply. **By default, Feather uploads media to public Blossom servers before you send the note.** Hold `Shift` while dropping files to attach them locally, or [turn off auto-upload](docs/guide/uploads.md#attach-files) in Settings (`Ctrl+,`).

[Changelog](CHANGELOG.md) · [MIT license](LICENSE) · [Credits](docs/guide/README.md#credits)
