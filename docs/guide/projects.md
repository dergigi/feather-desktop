# Apps and projects

## Apps

Press `Ctrl+5` to browse apps, then `Enter` to open a [listing and its discussion](../app-listing.png). With the listing selected, press `Alt+Z` to open Zapstore, `Alt+W` for the app’s website or `Alt+G` for its source repository. The website and repository shortcuts work when the publisher includes those links.

Press `M` to see the screenshots. Use the arrow keys to browse. The reaction and zap controls in this viewer apply to the app listing.

Feather also asks `wss://relay.zapstore.dev` for app discussions and includes it when publishing public replies, reactions, reposts and their undos. The relay can receive public zap receipts. Your wallet connection still uses the relays in your NWC link.

## Projects and repository issues

Press `Ctrl+0` to browse projects. `Enter` opens the first web address listed by the maintainer. If there’s no usable web address, Feather opens the project’s Nostr address on njump.to. Press `I` to browse issues inside Feather.

Press `Ctrl+I` to open [Feather’s Nostr issue tracker](../issues.png). On an issue or project, press `I` for that repository. Use `Alt+0` for all issues, `Alt+1` for open issues and drafts, or `Alt+2` for closed and resolved issues. `Ctrl+Down` loads another 100, up to 600. Press `Enter` to read the full text or `Y` to copy a GitWorkshop link.

Use the bug or light bulb in the tracker to file an issue or suggest a feature. `Ctrl+Shift+I` starts a bug report for the current tracker, or for Feather if you’re elsewhere. Check the repository and posting account before you send. **Issues are public.** Press `Ctrl+Enter` to ask your signer for approval.

After you press Send, closing the form lets you keep reading while the request continues. Press `Ctrl+Shift+I` to see the pending issue again. If you change your mind before signing, decline the request in your signer.

Feather keeps up to 32 drafts and 16 signed issues per account on this device. If a relay doesn’t confirm delivery, reopen the same draft and send it again. Feather can reuse the signed event while it’s still on disk.

## Troubleshooting and crash reports

Press `Alt+D` to see why a feed is empty or a post is unavailable. The details show how many reader relays are connected. If Feather can refresh the view, press `Ctrl+R` to try again.

Press `Y` to copy the details. Review them before sharing. They can identify the profile, thread, repository or hashtag you’re reading. Feather leaves out search text, mute terms and relay addresses.

After a crash on Linux, Feather can show the signal number and the versions of Feather and Qt. Click the bug icon to draft a report. If you close the editor, click the bug again to resume the draft. The crash notice stays available until you dismiss it or a relay confirms your report. Nothing goes to a relay until you send it.

[Guide](README.md) · [Feather Desktop](../../README.md)
