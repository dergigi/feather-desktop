# Settings and translation

## Settings

Press `Ctrl+,` to open [Settings](../settings.png). Once signed in, press `A` for the same sheet. Click your avatar at the top right to open your profile. On the main feed, right-click it to open notifications or press `3`. A gold ring means your NWC wallet is connected.

Your signer can sync three preferences with Feather on Android. They cover sensitive content, proof of work and notification filters. Feather saves changes locally first. It asks your signer to encrypt them to your own key and sign the update. If sync fails, reopen Settings to retry.

Proof of work is on by default. Feather uses one CPU worker to find a 21-bit proof for posts and replies or a 12-bit proof for reactions. This can add a delay before the approval prompt.

Photo layout and cache size stay on this device. The media cache defaults to 5 GiB across accounts, with a quarter reserved for images. If you had the slider at its old maximum of 2 GiB, it stays at the new maximum of 10 GiB. The colored bar shows how much space you’re using. It turns from green to orange to red as you approach the limit. Drag the marker or use the arrow keys to change the limit. Click the storage icon to clear cached media. Clips in use stay available until playback releases them.

Feather keeps a 256×256 thumbnail for each profile picture in the image cache. It checks for a new picture each week as you browse. If the image server is slow or offline, Feather shows the last cached thumbnail. Opening the picture on a profile still loads the full image.

## Interface language

Feather follows Omarchy’s language setting. Switch to Japanese and the menus, keyboard help and post dates change while the app is open. If Omarchy hasn’t set a language, Feather uses your system locale. Missing translations fall back to English. Some signer and wallet errors still appear in English.

## Offline translation

Press `Ctrl+T` on a note, reply, article or issue. You can also translate the written text of a voice note. Feather translates the text into your desktop language. Press it again or click the [language icon beside the timestamp](../translation.png) to see the original. To translate just a passage, select it and press `Ctrl+T` or right-click and choose **Translate offline**. This also works on poll questions, attestation explanations and quoted notes, including quotes in expanded profile bios. The translation opens in a small panel over the original text.

The first time you use this, choose **Download** to install the local translator. You’ll need Python 3 and about 550 MiB of disk space for the translator. Feather uses `uv` if available. Otherwise it uses Python’s `venv` and `pip` to install the translator in its own folder. Leave the panel open and Feather resumes the translation after each download. If you close it, the download continues and Feather drops the request. Feather asks before downloading a missing model. Some language pairs need two models and translate through English.

To set up a pair from the source directory, run `bin/setup-translation es en` for Spanish to English. Run `bin/setup-translation --list` to see the direct pairs. The installer checks the SHA-256 digest of each [Argos model](https://github.com/argosopentech/argospm-index) before unpacking it.

Once the models are installed, translation works offline. Your signer never sees a translation request. Feather keeps up to 32 translated notes in memory, with a combined limit of 200,000 characters, and clears them when you sign out. Closing a passage discards its translation. For texts over 20,000 characters, select a shorter passage.

## Floating notices

Feather keeps up to three notices in the lower left of the active column. Click an icon to expand or collapse its message. Right-click the icon to dismiss it. Each ring gives you six seconds while Feather is in the foreground, or twenty seconds with accessibility support active. Click the text to pause or resume the countdown.

A warning triangle marks a problem. The copy button appears when there’s more detail, such as a note ID or the recipient of a failed zap. Check the copied text before sharing it.

[Guide](README.md) · [Feather Desktop](../../README.md)
