# Writing a post

## Notes and replies

Press `Ctrl+N` from any reader tab to open your regular note draft. This works while the search field has focus. Pressing it again leaves the draft and cursor where they are.

Press `N` to write a note. On someone else’s profile, Feather starts the note with their @mention. In Photos, `N` opens a separate photo draft. On another person’s Photos tab, their @mention goes in the caption. Use the plus tile or `Ctrl+O` to add pictures. The caption is optional.

Press `R` to reply. Above the editor, you’ll see the author and a line from the post. When you attach a file, the reply window grows to make room for it. In a short window, Feather shrinks the thumbnail instead.

Replies to short notes tag the author and up to 63 people already tagged in the note. Replies to comments keep the original discussion, including podcast episodes and web pages. When the original is unclear, Feather replies directly to the comment.

Select a passage and press `R` to [quote it in a reply](../reply.png). If you select words inside an embedded note, you’ll reply to the person who wrote them. Press `Shift+Q` to quote the whole post in a new note instead.

Press `Ctrl+W` to close the editor and keep your draft on this computer. To reopen it, press `Ctrl+Shift+N` while the draft notice is on screen.

## Mentions

To [mention someone](../mentions.png), type `@` and at least two characters of their name. After a short pause, Feather sends the name to Vertex. Use the arrow keys and `Enter` or `Tab` to pick a profile. If the lookup fails, click the info icon or press `Alt+I` for details. The editor shows the name in blue and saves the full Nostr reference in your draft. Feather checks the first 32 profile mentions and 16 quoted notes for tags. Pointers inside web links stay part of the link.

Paste an `npub` or `nprofile` into the editor and Feather shows the name it has on this computer, or a short key for someone it hasn’t seen. Select the whole blue @name and press `Ctrl+C` to copy the original reference, including any relay hints. Select part of a name to copy just those letters.

## Attachments

Drop pictures or videos on the reader or composer, paste a screenshot or copied image with `Ctrl+V`, or pick files with `Ctrl+O`. **Auto-upload is on by default. Files become public on Blossom before you send the post.** Feather asks your signer to approve the upload. You can keep writing while it runs. The post waits for **Send**.

[Upload settings and file limits](uploads.md) · [GIFs](uploads.md#gifs)

## Preview attachments

Tab to the attachment strip, move with `←` and `→`, then press `Enter` to preview the selected file. From the text field in a note or reply, `Shift+Tab` goes straight to the strip.

Press `Ctrl+M` to preview your attachments, even during an upload. Use `←` and `→` to move between them. On a picture, press `D` to switch backgrounds or `Shift+↑` and `Shift+↓` to adjust brightness. Local GIFs, animated PNGs and animated WebP files can play before you upload them.

Press `Space` to play or pause video, `U` to mute, or `Shift+←` and `Shift+→` to skip five seconds. Videos pause when you switch windows. Press `Esc` to return to the draft.

In notes and replies, the attachment strip follows the order of the links in your text. Move a link to move its preview. Files waiting to upload come last. When you paste an image link, Feather shows a thumbnail if the image is already cached. Opening a linked image or video in the preview contacts the host unless Feather already has the file cached. The host can see your IP address. Pasted links stay in the text and don’t get uploaded to Blossom. Press `Delete` in the preview to remove an attachment from the draft. If the same link appears more than once, this removes every copy. You can remove a queued file before its upload starts. For files in the current batch, wait for the upload to finish or cancel it first.

On Linux, linked videos can start playing while they download. The same [streaming limits](video.md#streaming-limits) apply as in the feed. Draft previews stay out of desktop media controls and don’t change where you left off in the feed.

## Delivery and retries

With proof of work enabled, the editor closes when mining starts. You can keep reading while Feather prepares the post and asks your signer for approval. If signing fails, Feather reopens your draft.

After you approve a post, Feather saves the signed event on this computer before clearing the draft. A [small hourglass](../delivery.png) turns while Feather sends it and stands still between attempts. It disappears when a relay accepts the event or sends a verified copy back.

Feather sends notes, photo posts and replies to the first 12 usable write relays in your signed NIP-65 list. If you have none, Feather uses up to four fallback relays. Replies can also go to two of the author’s read relays. The first confirmation clears the hourglass. Other relays still have the rest of the 15-second window to accept the post. Feather retries if none confirm.

Reactions, reposts and their undos use the same queue and write relays. When a relay accepts a repost, Feather also offers it the verified original. Replies and reactions in ngit issue threads also go to the two project relays. Feather retries the same signed event without asking you to sign again. You can switch windows while it works. The queue holds up to 128 events or 16 MiB per account. If it fills up, Feather shows your draft again.

Press `Ctrl+,` and choose **Delivery after quit** for this account on this computer.

- **Off** pauses delivery when you quit. This is the default.
- **2 minutes** gives queued posts up to two more minutes.
- **Until sent** keeps a small background process running while signed posts are waiting. It waits for a connection and retries in two-minute windows with longer breaks between attempts, up to 15 minutes. A post that relays keep rejecting can keep the process running.

On Linux, choose **Until sent** and turn on **Resume delivery at desktop login** to keep trying after a restart. While signed posts are waiting, Feather adds a temporary entry to your desktop’s autostart folder. The next time you log in, it starts the delivery process without opening a window. This requires a desktop that runs XDG autostart entries. Feather removes the entry when the queue empties, you turn the setting off, or you sign out of Feather.

Quitting closes the signer and wallet connections. The background process can only retry posts and actions you already signed. It never retries a wallet payment. Reopen Feather with the same account to take over the queue. Signing out pauses delivery. With resume turned off, any posts left after a restart wait until you open Feather and reconnect your signer.

## Delete a post

To request deletion of your own post, hold `Delete` for 800 ms. You can also right-click your name and hold the red trash icon. Release early to cancel. Feather asks your signer for approval and hides the post once a relay confirms the request. It keeps sending the request to your other write relays and to relays where it saw the post, up to 16 destinations in all. App and issue threads can also have their own relays. If delivery fails, hold again to resend the same signed request. Other people may still have copies.

[Guide](README.md) · [Feather Desktop](../../README.md)
