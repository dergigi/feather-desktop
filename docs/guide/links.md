# Nostr links and relays

## Open a Nostr link

Choose Feather when your desktop asks which app should open a `nostr:` link. You can also drop the link on the reader or press `Ctrl+V` to paste it. In a draft, `Ctrl+V` inserts the link as text.

Links open directly in the same window, even from Search, Settings or the photo gallery. Press `Esc` to go back. If you’re writing a post or reply, Feather saves the draft. Press `Ctrl+Shift+N` to pick it up again.

If you open a note or profile during a draft upload, Feather cancels the upload and keeps the remaining files in the draft. Pictures and videos already on Blossom stay public. If you pressed **Send**, the link waits for publishing to finish.

If the draft contains a private key or is too long to save, the link waits until you resolve that or close the editor. While signed out, Feather keeps the latest link in memory until you connect your signer, discard it or quit.

Feather checks the link against your content filters. For a valid event or address with an unsupported kind, it opens the public pointer on [njump.to](https://njump.to/) in your browser. This also applies when you click a Nostr link in a note, bio or article.

## Share a thread or profile

Click the share button or press `Ctrl+Shift+S` to show a QR code and a link. Scan the code with your phone or press `Enter` to copy the link. You can also drag the share button into a chat or document.

On Linux, use `J` or `K` to pick an app and press `Enter`. Choose an email app for a draft with the link and a blank recipient. If you have LocalSend in `/usr/bin` or `/usr/local/bin`, you can pass it the link as text and pick a nearby device there.

Press `Alt+L` to copy a web link directly. Issues use GitWorkshop. Other posts and profiles use njump.to. Press `Ctrl+Shift+Y` for the Nostr reference or the profile’s npub. A post reference can include a public relay hint so another client knows where to look.

The toolbar follows the post that opened the conversation. If you’ve moved down to a reply, `Y` copies that reply’s link. Press `Alt+M` to see the actions for the opening post.

Choose **Rebroadcast** to send the original signed note to up to 12 of your write relays. The author, timestamp and signature stay intact. Feather gives the relays up to 15 seconds to respond. This doesn’t create a repost or ask your signer for a new signature.

Press `Alt+O` to open the thread or profile in another Nostr app. On Linux, Feather lists installed apps that handle `nostr:` links and leaves itself out. Pick one with `J` or `K` and press `Enter`, or press `Esc` to cancel.

## Where notes come from

For the home feed, Feather checks the signed relay lists of people you follow in groups of up to 500. It asks up to two of each person’s write relays for their posts. If neither is available, it asks the base relays.

When you open a thread, Feather checks the author’s read and write relays for replies. If there’s room, it checks up to three more relays from people in the conversation. Those extra requests cover replies and deletion notices for that thread.

The reader keeps up to twelve live relay connections. It gives priority to your own relays, then favors ones shared by several authors. It skips Damus and gives failed connections two minutes to recover. Opening a Nostr link can contact the relays named in that link.

When you open a profile, Feather checks all the usable write relays the author lists, four at a time. If the author lists none, Feather checks the base relays. Each temporary connection asks for that profile’s public activity and closes when the relay finishes or after ten seconds.

Feather asks for each post type separately so a busy timeline won’t bury a rare poll or video. Scrolling back checks for older posts even when Feather already has a page in the cache. Switching windows pauses unfinished requests. Press `Ctrl+R` to check the profile again.

[Guide](README.md) · [Feather Desktop](../../README.md)
