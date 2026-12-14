# Feather Desktop

Nostr with nothing in the way.

![Notifications, an open thread and Photos side by side in Feather Desktop](docs/columns.png)

[Feather](https://github.com/dergigi/feather) for the keyboard. The [blue border](docs/keyboard-focus.png) marks the selected note or photo. Press `J` to move down a note, `Enter` to read the conversation and `Esc` to pick up where you left off.

Widen the window to see more feeds side by side. Open a thread in one column and keep reading in another. Click a column or press `Ctrl+←` or `Ctrl+→` to move between them. The thin blue line at the top marks the active column.

## Build on Omarchy

```sh
sudo pacman -S --needed base-devel cmake openssl glib2 wayland wayland-protocols qt6-base qt6-declarative qt6-websockets qt6-svg qt6-multimedia qt6-multimedia-ffmpeg ffmpeg libavif libheif imagemagick zxing-cpp md4c qt6-imageformats libsecp256k1 nodejs npm libsecret
git clone https://github.com/dergigi/feather-desktop.git
cd feather-desktop
npm ci --prefix bridge --ignore-scripts
bin/build
./build/feather-desktop
```

To add Feather to the app launcher, run `cmake --install build --prefix ~/.local`. Run `update-desktop-database ~/.local/share/applications` to list Feather under **Open With**.

The reader uses C++ and Qt Quick. A local Node.js process (use Node 24 or newer) handles signer and wallet requests. The current build targets Omarchy and Arch Linux.

## Sign in

Feather shows a QR code automatically when you open it without a saved connection. Scan it with a [NIP-46 signer](https://github.com/nostr-protocol/nips/blob/master/46.md) such as Amber. Your private key stays in the signer.

If your signer gives you a link, click the link icon or press `Ctrl+L` and paste it into the masked field. Press `Ctrl+Enter` to switch back to a fresh QR code.

The first time you sign in, use `[` and `]` to choose a feed. The feather changes color as you move between tabs. Press `Enter` to open the feed or `Esc` to skip the introduction. If you opened a link or shared a file, Feather skips the introduction for you.

After the introduction, you can switch between five [signed-out tabs](docs/signed-out.png). Each shows a sign-in prompt. Press `N` or click the feather on any tab to connect your signer.

Feather waits for the signer to confirm your identity before loading your follows or showing cached notes. For QR pairing, Feather asks six relays for signer events addressed to random keys. It puts the first three that answer in the code and keeps it valid for ten minutes. Once you sign in, Feather looks up your signed relay list. You have up to three minutes to approve a signing request.

## Wallet and zaps

Press `W` and paste a Nostr Wallet Connect link, or use one of the two buttons below the field.

- Press `Ctrl+R` to scan a QR code with your camera. Press `C` to switch cameras or `Esc` to close the scanner. The camera pauses when you switch windows.
- Press `Ctrl+O` to open a PNG, JPEG or WebP image with a single QR code. The image can be up to 16 MiB and 16 megapixels.

Feather reads the code locally and fills the masked field. Press `Enter` or choose **Connect** to use the link. Treat the QR image like a password. Feather doesn’t save a copy or delete your original.

Press `W` to see your connected wallet. Feather asks the wallet for its name, then for the balance if the connection allows it. Closing the sheet or switching windows stops the lookup. It starts again when you return, once any zaps in progress have finished. You can also press `Ctrl+R` to refresh.

By default, `Z` opens the amount picker. Pick a recent amount with `Alt+1` through `Alt+7`, or type the number of sats. Use `Alt+M` to add a public message. Press `Ctrl+Enter` to review the Lightning addresses and each recipient’s share. Choose **Zap** to confirm.

For one-tap zaps, press `W` and turn on [Quick zaps for this session](docs/quick-zaps.png). **Pressing `Z` on a note with a blue bolt or clicking that bolt sends 21 sats to the author without a review screen.** This also works in the gallery. The option turns off when you quit, log out or disconnect the wallet.

Right-click the bolt or press `Ctrl+Shift+Z` to choose another amount or write a message. Feather opens the picker for your own notes, posts with zap splits and posts it knows you’ve already zapped.

If a post splits zaps, you’ll see each recipient’s avatar and percentage above the amounts. Click an avatar to open the profile, or press `Alt+S`, move with `←` and `→`, and press `Enter`. Press `↓` to return to the amount. Opening a profile closes the picker.

Feather checks the post’s signature and looks up missing profiles on your reading relays while the picker is open. Percentages are rounded to one decimal place. The review shows the exact number of whole sats for each recipient.

While the wallet answers, a glint travels across the lightning bolt in the feed and photo viewer. With reduced motion, an hourglass appears instead. When Feather confirms a zap, the bolt pulses once and turns gold. You can keep reading, react, repost or vote while you wait. Press `W` to see how many zaps are in progress. Wait for them to finish before signing out or disconnecting the wallet.

If the wallet doesn't answer, open `W` and choose **Check**. Feather asks for proof of payment and never retries a payment automatically. A wallet that can't provide proof can leave the zap unconfirmed and block another zap on that note. To finish a partial split, use the same total and message. Feather skips confirmed shares.

Feather keeps a payment record on this device for each account and wallet, even after logout. It includes note IDs, recipient keys, amounts, payment hashes and a hash of the message. It leaves out invoices, payment preimages and the message text. After 512 zaps, Feather drops the oldest completed payments to make room. It keeps unconfirmed payments and unfinished splits.

On Linux, **Remember in desktop keyring** stores the signer connection and wallet link using Secret Service. Uncheck it to keep both in memory for this session. Logging out removes the saved connection. Public notes, notifications, activity counts and their signed events, local bookmarks and images stay on disk in separate caches for each account.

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

## Return to Posts

Photos and Videos always sit next to Posts. Other tabs appear as Feather finds matching notes. Feather looks for hashtags from the past day and recipes from anyone, even if you follow nobody. It checks your reading relays and, for recipes, `pantry.zap.cooking` when a connection is free. Press `0` for Hashtags or `Ctrl+9` for Recipes.

From a main feed, press `Home` or right-click a feed icon to pick up where you left off in Posts. This also works if you left a thread open in the Posts column. Press `G` to jump to the top. Click the Posts icon at the top of the feed to refresh.

After sign-in, Feather checks the signatures and filters on recent cached posts first. You can start reading while it loads the rest of the cache and counts replies, reactions and zaps.

## Timestamps

Click a post’s timestamp or press `Shift+T` to cycle through relative age, local date and time, and Bitcoin block height. Feather remembers the format on this device. Right-click a timestamp to copy the Nostr reference.

In block mode, Feather sends visible timestamps to mempool.space. If that service is unavailable, it tries mempool.emzy.de. The date stays visible until a height arrives. Feather stores the results in a local SQLite database. The height is an estimate based on block timestamps. It doesn’t prove when the author published the note.

## Conversations

When someone replies to their own post, the Posts tab groups up to three notes in a [thread preview](docs/thread-preview.png). Feather uses replies it already has. Select the last note and press `.` at the three dots to open the conversation. You can also press `Enter` on any note to start there.

Press `Shift+Home` to bring the post you opened back to the top of the window. If you visit a profile or another conversation, press `Backspace` to pick up where you left off.

In [Replies](docs/reply-context.png), the line above a reply shows who wrote the original post and a few words from it. Click that line or press `Alt+Up` to open the post. If the reply is about a web page, Feather shows the URL and opens it in your browser only when you follow it.

Follow the [line between avatars](docs/conversation.png) to read one exchange. A break in the line marks another branch. Press `.` on three dots to see more replies or load earlier notes. Feather remembers the last eight conversations on this device so you can reopen them while the relays catch up. Some replies may still be missing.

A crossed-out person marks a muted account. A crossed-out speech bubble marks a muted phrase. Direct replies that match either filter appear at the end of the thread. If you see an eye, press `Enter` to read the cached text and `P` to open the author’s profile. Revealing one reply leaves your filters in place.

A gray octagon marks a suspected duplicate. Feather checks up to 320 cached posts in the conversation. It folds replies when one author posts the same text and tags at least five times. Your own replies, people you follow, replies under 60 characters and short Nostr links are exempt. Press `Enter` to read one copy as plain text or `.` to see replies beneath it. Feather leaves your mute list alone.

A gray trash icon means the author deleted a note. If you also see an eye, press `Enter` to read or hide the cached text. Feather won’t fetch a deleted note for this preview or load its media.

## Settings

Press `Ctrl+,` to open [Settings](docs/settings.png). Once signed in, press `A` for the same sheet. Click your avatar at the top right to open your profile. On the main feed, right-click it to open notifications or press `3`. A gold ring means your NWC wallet is connected.

Your signer can sync three preferences with Feather on Android. They cover sensitive content, proof of work and notification filters. Feather saves changes locally first. It asks your signer to encrypt them to your own key and sign the update. If sync fails, reopen Settings to retry.

Proof of work is on by default. Feather uses one CPU worker to find a 21-bit proof for posts and replies or a 12-bit proof for reactions. This can add a delay before the approval prompt.

Photo layout and cache size stay on this device. The default cache holds up to 1 GiB across accounts, with a quarter reserved for images. The colored bar shows how much space you’re using. It turns from green to orange to red as you approach the limit. Drag the marker or use the arrow keys to change the limit. Click the storage icon to clear cached media. Clips in use stay available until playback releases them.

Feather keeps a 256×256 thumbnail for each profile picture in the image cache. It checks for a new picture each week as you browse. If the image server is slow or offline, Feather shows the last cached thumbnail. Opening the picture on a profile still loads the full image.

## Reading and posting

In a narrow window, use the switcher at the bottom to choose [one feed](docs/feed.png). At 740 pixels wide, the switcher gives way to two columns. Each extra 370 pixels makes room for another feed. At 1480 pixels, you can see four feeds. Narrow the window again and the feed you’re reading stays in view.

The columns follow the same order as the switcher. New feeds appear after you finish scrolling sideways. Scroll sideways on a touchpad, hold `Shift` and turn the mouse wheel, or drag the scrollbar along the bottom. A swipe inside a photo carousel stays there, even at the last photo.

If you chose **Remember in desktop keyring**, quit with a thread open and Feather brings you back to it after your signer reconnects. Each column keeps its own history and reading position. If you use the photo carousel, the note opens on the same photo. The reading history stores the photo’s position in the note, without its URL. Feather remembers up to 64 expanded branches per thread and how far back you read, up to 255 earlier notes. Press `Esc` to return to the feed. If the post you were reading has dropped out of the cache, you may land at the top.

Feather saves this layout locally in `reading-session.json` when you quit. It includes public post and profile references, hashtags and scroll positions. Search fields reopen empty. Signing out clears the layout.

Press `Ctrl+Tab` or `Ctrl+Shift+Tab` to cycle through feeds. You can also use `[` and `]`. On a profile, these keys browse that person’s posts. New feeds appear as Feather finds articles, polls, voice notes and other posts from people you follow.

If an entire page contains no matching posts, Feather can check up to three older pages before showing an empty feed. For example, Photos can find a picture even when the latest posts are all text.

As you scroll past 600 posts, Feather drops the newest ones from view to make room for older posts. Open a thread and press `Esc` to return to the same post.

Press `Ctrl+R` or pull down from the top of a feed, profile or thread to refresh. Feeds jump to the newest notes. Threads keep your place and leave expanded replies open. You can pull down even when the feed is empty.

In a single column, drag the switcher to cross several feeds at once. If you’ve scrolled it out of sight, switching feeds brings it back for a moment. Click the selected tab or a column’s feed icon to scroll to the top.

Photos, clips and quotes appear below the text in the order the author mentioned them. Press `C` to group the photos at the first picture. Press it again to put each photo back in place. If several clips are visible in the selected post, playback shortcuts control the one closest to the middle of the feed.

Press `6` for articles or `Ctrl+9` for recipes. Open one with `Enter`. Click a picture in the article to see it full size, or press `M` to open the gallery. Feather loads up to 32 inline images through the media cache as you scroll. If you copy a passage that includes an image, you get its description or, if the author left that blank, its link.

The clock beside an article’s timestamp shows how long it takes to read. Feather estimates 200 words a minute using the full article. Hover over the clock for the estimate in minutes. Recipes show prep time, cooking time and servings when the author includes them.

A note can quote a post without a link in the text. Feather shows up to three quotes, with those extra posts last. If a post hasn’t arrived yet, click its short ID to open the thread. [Missing articles](docs/pending-quotes.png) show the author named in the link when available. After 12 seconds the spinner turns into an article icon. You can open the reference at any time.

In an open article, `J` and `K` or the down and up arrows scroll a few lines at a time. Use `Space` and `Shift+Space` or `Page Down` and `Page Up` for larger steps. At the end, `J` moves to the first reply.

Articles show [quoted posts](docs/article-quotes.png) where the author mentioned them. Press `O` to open the first quote, or `Shift+O` to choose one. Move with `J` and `K` or the arrow keys, then press `Enter`. The list follows the order of the text. Feather can show up to 16 quotes in an article and three in an issue or app description. Further references stay clickable.

Press `X` to expand a long note in place. Press it again to fold the note back to 12 lines. You can also click the little arrow at the end of the text. The arrow between the repost and heart buttons opens note details.

Press `Shift+X` on a profile to [expand the bio](docs/biography.png). Up to three quoted posts appear where the author linked them. Press `Ctrl+Shift+O` to choose one with `J` and `K`, then press `Enter`. This also works while the bio is folded.

A repost shares a card with the original note. Click the names above the card or press `Shift+P` to see who reposted it. The timestamp belongs to the original.

When the original hasn’t arrived yet, a [small card](docs/activity-references.png) shows its short ID or the author named in an article link. Click the card or press `O` to open it. This works in reposts, reactions, zap activity and attestations.

Press `2` to browse photos. The grid holds up to 600 photos at a time. As you scroll, whole posts move out of view to make room for older ones. Press `Shift+S` in the gallery to save the current set.

New photos appear in the grid without changing the order or zoom in an open gallery. Use the arrow keys to pick a photo, `Enter` to open the gallery or `L` to read the post. You can move between posts in the gallery with `←` and `→`. Press `Enter` there to open the current photo’s conversation or `P` to visit the author.

Press `F` on a note to open its visible video, photos or first link, in that order. Press `F` again to leave fullscreen video or close the gallery. If the note has both a video and photos, `M` takes you straight to the photos.

In carousel mode, use `Shift+←` and `Shift+→` to change photos in the feed. Press `M` to open the selected photo. The carousel keeps your place when you open the thread or go back.

Click a photo in a quoted post to browse the original author’s photos. If the selected note has no photos of its own, `M` opens the first quoted photo set. In that gallery, `Enter` opens the quoted post and `P` opens its author’s profile. Reactions and zaps go to the quoted post.

In the gallery, press `A` to read the author’s image description if they wrote one. Use `Page Up` and `Page Down` to scroll long descriptions. Press `A` again to hide it.

Press `Space` for gallery controls. With a screen reader, use Press on the photo to toggle controls, Increase to zoom in and Decrease to fit the picture again. Double-click to zoom in at the pointer, then drag or use `H J K L` to pan. Press `0` to fit the picture again. At normal size, drag sideways to change photos or vertically to dim the viewer. `D` cycles through black, white and gray backgrounds.

If a photo fails to load, Feather tries again after one second and once more four seconds later. Click the missing photo to open the gallery and press `R` to retry.

Feather downloads photos up to 50 MiB. It can display JPEGs up to 64 megapixels when the decoder can scale them as it reads. Other formats have a 24-megapixel limit.

Press `S` to save the original to **Pictures/Feather**. `Shift+S` asks before saving the whole gallery. In Photos, this includes pictures from other posts. Feather fetches missing files one at a time. Press `Shift+S` again or close the gallery to stop. Files already saved stay in Pictures.

On Linux, click the share icon or press `Ctrl+Shift+S` to [share the image file](docs/share-image.png). You can copy it, pass it to LocalSend or open it in another app.

Press `Alt+O` to [open the photo in another app](docs/open-file.png). Pick an app with `J` or `K` and press `Enter`. Press `Esc` to return to the gallery. Feather gives the app a temporary copy and leaves the clipboard alone. Save your changes elsewhere if you want to keep them.

Use `Ctrl+C` to paste the original file into another app. Feather keeps a private copy in its cache and removes copies older than a day the next time you copy a photo. The folder holds up to 128 MiB. Press `Y` to copy the original image link or `O` to open the image in your browser.

For a `blossom:` link, Feather opens the HTTPS address that supplied a verified copy. It remembers that address for up to five minutes. If it only has the photo on disk, Feather downloads a copy again to check the server’s response against the hash. Moving to another photo or closing the gallery cancels a pending browser launch.

Press `Ctrl+N` from any reader tab to open your regular note draft. This works while the search field has focus. Pressing it again leaves the draft and cursor where they are.

Press `N` to write a note. On someone else’s profile, Feather starts the note with their @mention. In Photos, `N` opens a separate photo draft. On another person’s Photos tab, their @mention goes in the caption. Use the plus tile or `Ctrl+O` to add pictures. The caption is optional.

Press `R` to reply. Above the editor, you’ll see the author and a line from the post. When you attach a file, the reply window grows to make room for it. In a short window, Feather shrinks the thumbnail instead.

Replies to short notes tag the author and up to 63 people already tagged in the note. Replies to comments keep the original discussion, including podcast episodes and web pages. When the original is unclear, Feather replies directly to the comment.

Select a passage and press `R` to [quote it in a reply](docs/reply.png). If you select words inside an embedded note, you’ll reply to the person who wrote them. Press `Shift+Q` to quote the whole post in a new note instead.

Tab to the attachment strip, move with `←` and `→`, then press `Enter` to preview the selected file. From the text field in a note or reply, `Shift+Tab` goes straight to the strip.

Press `Ctrl+M` to preview your attachments, even during an upload. Use `←` and `→` to move between them. On a picture, press `D` to switch backgrounds or `Shift+↑` and `Shift+↓` to adjust brightness. Local GIFs, animated PNGs and animated WebP files can play before you upload them.

Press `Space` to play or pause video, `U` to mute, or `Shift+←` and `Shift+→` to skip five seconds. Videos pause when you switch windows. Press `Esc` to return to the draft.

In notes and replies, the attachment strip follows the order of the links in your text. Move a link to move its preview. Files waiting to upload come last. When you paste an image link, Feather shows a thumbnail if the image is already cached. Opening a linked image or video in the preview contacts the host unless Feather already has the file cached. The host can see your IP address. Pasted links stay in the text and don’t get uploaded to Blossom. Press `Delete` in the preview to remove an attachment from the draft. If the same link appears more than once, this removes every copy. You can remove a queued file before its upload starts. For files in the current batch, wait for the upload to finish or cancel it first.

On Linux, linked videos can start playing while they download. The same [streaming limits](#video) apply as in the feed. Draft previews stay out of desktop media controls and don’t change where you left off in the feed.

Press `Ctrl+W` to close the editor and keep your draft on this computer. To reopen it, press `Ctrl+Shift+N` while the draft notice is on screen.

Drop pictures or videos on the reader or composer, paste a screenshot or copied image with `Ctrl+V`, or pick files with `Ctrl+O`. **Auto-upload is on by default. Files become public on Blossom before you send the post.** Feather asks your signer to approve the upload. You can keep writing while it runs. The post waits for **Send**.

If the file picker hides a picture or video, switch its filter to **All files**. Feather reads the file header to recognize supported media even when the name has no extension.

If you have a draft or reply open, Feather adds the files there. Otherwise it opens your note draft. You can paste or drag a picture directly from an app that offers PNG, JPEG, GIF, WebP, APNG, HEIC or AVIF data. If the app offers both an animation and a still PNG, Feather takes the animation. When you drag an image from a browser that also supplies a web address, Feather uses the image data and leaves the address out of your post.

Feather can prepare still HEIC and AVIF photos up to 50 MiB and 24 megapixels. It keeps the orientation you see in the preview and preserves transparency. If a file contains several photos, export the one you want to share first.

When a picture has no file path, Feather keeps a private copy alongside the draft. GIF, WebP and animated PNG keep their original frames. Feather stores other images as PNG and removes the copy when you send the post or close the draft after removing the picture.

To skip an upload, drop files on **Attach only**. You can also hold `Shift` and check that the overlay says **Attach only**. To keep all new attachments local until you press `Ctrl+U` or **Send**, turn off **Auto-upload media to Blossom (public)** in Settings. Feather remembers your choice for this account on this computer.

Pasting an image into Search or the notification filter opens the draft and keeps the image local. Like files copied in a file manager, shared through **Open With → Feather** or restored from a draft, it waits for `Ctrl+U` or **Send**. If you’re signed out, shared files wait in memory until you connect your signer, discard them or quit.

You can queue up to 256 local files in a note or reply. The links count toward the 8,000-character limit. If Feather runs out of room, it stops uploading and keeps the remaining files in the draft. Photo posts hold up to 32 pictures. If two uploads return the same Blossom URL, Feather keeps the last copy in the strip and frees up one spot.

If a file is already on Blossom and its link won’t fit, click the copy icon on the thumbnail. You can also press `Ctrl+M`, select the uploaded file and press `Y` to copy its link, even while viewing the local original.

Video uploads include every audio and video track, even if your player only plays one. Remove any private microphone or camera tracks before dropping a recording into Feather. Feather drops subtitle tracks, chapters and container tags such as location.

For screenshots and transparent pictures over 2 MiB, Feather tries lossless WebP at the original resolution. Higher bit depths stay in PNG when Feather re-encodes them. For large photos, including lossy WebP, Feather tries a JPEG up to 2,560 pixels on its longest side. If the original fits after metadata removal and is smaller, Feather uses that copy.

Feather saves local file paths with the draft. Keep each file in place until its upload finishes. You’ll need an HTTPS Blossom server in your Nostr profile’s server list.

If your profile lists two or more usable servers, open Settings with `Ctrl+,` and choose **Preferred upload server**. Feather tries that server first and mirrors the file to the others. Choose **Use profile order** to restore the default. The choice stays on this computer for this account.

Add more files during an upload and they go next. To upload just one file already in the draft, pick it again with `Ctrl+O` and choose **Upload publicly**.

The ring shows the current file’s upload percentage. In Photos, look for it in the plus tile. Click it or press `Esc` to stop uploading and keep writing. To stop uploading and close the draft, click × or press `Ctrl+W`. Pending files stay in the draft. Files already on Blossom remain public. Feather reuses their links when you send.

In notes and replies, Feather puts each uploaded link on its own line. Move the link to place the photo or video where you want it. Delete the link to drop the attachment. Photo posts keep the links out of the caption.

If one Blossom server accepts the file and others fail, Feather keeps the working link and names the servers that didn’t confirm a copy.

After an upload, press `B` in the preview to switch between the original and the [Blossom copy](docs/upload-preview.png). If you reopen a draft after moving or deleting the original, the preview starts on the Blossom copy. Opening it contacts the server that confirmed the upload unless Feather already has the file cached. Feather checks the size and SHA-256 hash before showing it.

While viewing a Blossom copy or a linked picture, press `S` to save it, `Y` to copy its link or `Ctrl+Shift+S` to share the file on Linux. Press `Shift+S` to save all linked and uploaded pictures in the draft. These actions skip local originals and videos.

If you move or replace a local file, Feather still sends the confirmed link. To use a replacement, remove the old attachment and add the new file. If you cancel while Feather is copying a file to other servers, the draft remembers which servers haven’t confirmed their copies.

**Uploaded files are public.** Closing the draft or removing a thumbnail leaves the file on Blossom.

Press `Ctrl+G` to add a GIF while you write or wait for an upload. Press `Esc` to close the GIF picker or attachment preview and leave the upload running. You can choose a local file with `Ctrl+O` at any time. To search online, register a client at [gifs.nostr.build](https://gifs.nostr.build/developers/) and set `GIFS_NOSTR_BUILD_API_KEY` in Feather’s launch environment. Quit and reopen Feather after setting the key.

With search enabled, opening the picker asks gifs.nostr.build for “gm”. Feather sends your search terms after a short pause. Press `↓` to enter the results, move with the arrow keys or `H J K L`, and press `Enter` to choose a GIF. Use `Ctrl+F` to search again.

Search results already have a public URL. Feather uses it directly and skips the Blossom upload. In a note or reply, delete the URL to remove the GIF. In a photo post, use the × on its thumbnail.

To [mention someone](docs/mentions.png), type `@` and at least two characters of their name. After a short pause, Feather sends the name to Vertex. Use the arrow keys and `Enter` or `Tab` to pick a profile. If the lookup fails, click the info icon or press `Alt+I` for details. The editor shows the name in blue and saves the full Nostr reference in your draft. Feather checks the first 32 profile mentions and 16 quoted notes for tags. Pointers inside web links stay part of the link.

Paste an `npub` or `nprofile` into the editor and Feather shows the name it has on this computer, or a short key for someone it hasn’t seen. Select the whole blue @name and press `Ctrl+C` to copy the original reference, including any relay hints. Select part of a name to copy just those letters.

After you approve a post, Feather saves the signed event on this computer before closing the editor. A [small hourglass](docs/delivery.png) turns while Feather sends it and stands still between attempts. It disappears when a relay accepts the event or sends a verified copy back.

Feather sends notes, photo posts and replies to the first 12 usable write relays in your signed NIP-65 list. If you have none, Feather uses up to four fallback relays. Replies can also go to two of the author’s read relays. The first confirmation clears the hourglass. Other relays still have the rest of the 15-second window to accept the post. Feather retries if none confirm.

Reactions, reposts and their undos use the same queue and write relays. When a relay accepts a repost, Feather also offers it the verified original. Replies and reactions in ngit issue threads also go to the two project relays. Feather retries the same signed event without asking you to sign again. You can switch windows while it works. The queue holds up to 128 events or 16 MiB per account. If it fills up, the editor stays open with your draft.

Press `Ctrl+,` and choose **Delivery after quit** for this account on this computer.

- **Off** pauses delivery when you quit. This is the default.
- **2 minutes** gives queued posts up to two more minutes.
- **Until sent** keeps a small background process running while signed posts are waiting. It waits for a connection and retries in two-minute windows with longer breaks between attempts, up to 15 minutes. A post that relays keep rejecting can keep the process running.

On Linux, choose **Until sent** and turn on **Resume delivery at desktop login** to keep trying after a restart. While signed posts are waiting, Feather adds a temporary entry to your desktop’s autostart folder. The next time you log in, it starts the delivery process without opening a window. This requires a desktop that runs XDG autostart entries. Feather removes the entry when the queue empties, you turn the setting off, or you sign out of Feather.

Quitting closes the signer and wallet connections. The background process can only retry posts and actions you already signed. It never retries a wallet payment. Reopen Feather with the same account to take over the queue. Signing out pauses delivery. With resume turned off, any posts left after a restart wait until you open Feather and reconnect your signer.

The feed and photo viewer show your reaction or undo while your signer responds. If your signer declines, the previous emoji returns. An hourglass marks pending reactions and reposts. Hover over the button to see whether Feather is waiting for approval or delivering the signed event. Amber gets one request at a time. Quitting discards requests that still need approval.

Right-click a post for its actions. You can also use the Menu key.

To request deletion of your own post, hold `Delete` for 800 ms. You can also right-click your name and hold the red trash icon. Release early to cancel. Feather asks your signer for approval and hides the post once a relay confirms the request. It keeps sending the request to your other write relays and to relays where it saw the post, up to 16 destinations in all. App and issue threads can also have their own relays. If delivery fails, hold again to resend the same signed request. Other people may still have copies.

Custom emoji come from the tags on each note. If an image fails to load, its shortcode stays in the text. GIFs play in the feed and gallery while you’re looking at them. Large GIFs or a busy screen can leave some images still.

## Interface language

Feather follows Omarchy’s language setting. Switch to Japanese and the menus, keyboard help and post dates change while the app is open. If Omarchy hasn’t set a language, Feather uses your system locale. Missing translations fall back to English. Some signer and wallet errors still appear in English.

## Offline translation

Press `Ctrl+T` on a note, reply, article or issue. You can also translate the written text of a voice note. Feather translates the text into your desktop language. Press it again or click the [language icon beside the timestamp](docs/translation.png) to see the original. To translate just a passage, select it and press `Ctrl+T` or right-click and choose **Translate offline**. This also works on poll questions, attestation explanations and quoted notes, including quotes in expanded profile bios. The translation opens in a small panel over the original text.

The first time you use this, choose **Download** to install the local translator. You’ll need Python 3 and about 550 MiB of disk space for the translator. Feather uses `uv` if available. Otherwise it uses Python’s `venv` and `pip` to install the translator in its own folder. Leave the panel open and Feather resumes the translation after each download. If you close it, the download continues and Feather drops the request. Feather asks before downloading a missing model. Some language pairs need two models and translate through English.

To set up a pair from the source directory, run `bin/setup-translation es en` for Spanish to English. Run `bin/setup-translation --list` to see the direct pairs. The installer checks the SHA-256 digest of each [Argos model](https://github.com/argosopentech/argospm-index) before unpacking it.

Once the models are installed, translation works offline. Your signer never sees a translation request. Feather keeps up to 32 translated notes in memory, with a combined limit of 200,000 characters, and clears them when you sign out. Closing a passage discards its translation. For texts over 20,000 characters, select a shorter passage.

## Highlights

Press `7` to browse [highlights](docs/highlights.png). The reader’s comment appears above the line. Feather marks every matching passage in gold, even when the spacing differs. If the supplied context doesn’t contain the passage, Feather shows the excerpt on its own.

Press `Enter` for the full context or `O` to open the source. When the highlight credits an author, `Alt+P` opens that profile. `P` opens the profile of the person who shared the highlight.

## Attestations

Press `Ctrl+8` to see attestations from the people you follow and your own account. On a profile, the same shortcut shows claims issued by that person. Press `O` to open the note a claim refers to.

The [card](docs/attestation.png) shows what the issuer said, including any dates they supplied. A “Valid” label reflects the issuer’s opinion. Feather checks the signature but can’t tell you whether the claim is true.

An `naddr` or Attestr link follows the latest version Feather can find. An exact event link opens that version even if the issuer later revoked it.

## Blossom media

Feather opens `blossom:` photos, audio and video in the feed. On Linux, audio and video can start playing before Feather finishes checking the SHA-256 hash if it knows the file size. If the check fails, playback stops. Feather checks the next copy in full before playing it.

Feather checks the hash and any size in the link before showing a photo, saving a file or confirming a draft upload. It checks cached copies again when you open them.

Feather tries servers named in the link first. If the link includes an author key, Feather can ask relays for that author’s signed server list. As a last resort it tries blossom.primal.net and cdn.satellite.earth. Each media server you contact can see your IP address and the file hash.

## Video

On Linux, ordinary HTTPS videos and audio can start playing while they download if the server gives Feather the file size. When you jump ahead, Feather can fetch that part immediately if the server supports byte ranges and provides a strong ETag to identify the file. Otherwise playback waits for the download to catch up. Some formats need the whole file.

For HTTPS and Blossom recordings over 512 MiB and up to 1 TiB, Feather needs all three features from the server. It checks the size and ETag of each response. It can’t verify the whole-file hash of a Blossom recording this large. It keeps a short opening section and up to four 1 MiB chunks while you watch. Skipping ahead or replaying a section can fetch it again. These recordings play online only. Saving, copying and opening the file in another app still require a complete download of 512 MiB or less.

[Portrait clips](docs/portrait-video.png) use the width of the feed. Feather reads the dimensions from the post when available and corrects them once playback starts.

Feather plays HLS recordings and [live streams](docs/live-video.png) in the feed. It favors a rendition near 720p. On Linux, if the sound comes from a separate playlist, Feather selects the default track and combines it with the video using FFmpeg. Feather fetches both tracks and passes the media bytes to FFmpeg through local pipes. The playlist can point to several hosts, each of which can see your IP address. Feather skips known playlists when it preloads videos ahead of you.

If the stream offers [alternate soundtracks](docs/audio-tracks.png), press `A` in fullscreen, choose a track with `J` or `K`, then press `Enter`. The current track keeps playing while Feather loads your choice. Press `Shift+S` to cancel.

On Linux, Feather can switch languages at an upcoming segment boundary while the recording downloads. If you pause, the picture stays put. If the new track falls too far behind, Feather waits for the full file and switches at your current position. Live streams rejoin near the live edge.

Switching languages can download the video again. Feather checks the playlists when you switch back and reuses a matching recording if it’s still in the cache.

For [WebVTT subtitles](docs/hls-captions.png) on HLS recordings and live streams, press `Shift+C` and choose a language. Press `C` to cycle through tracks. Feather requests a separate subtitle playlist only when you choose it. Its host can see your IP address. Choose **Subtitles off** to stop those requests.

Feather displays WebVTT as plain text. It ignores custom styling and positioning. Separate subtitles stay in memory and don’t appear in saved video files.

Feather can play [AES-128 HLS](https://www.rfc-editor.org/rfc/rfc8216.html#section-4.3.2.4) when the playlist links to a key over HTTPS. The key server can see your IP address. Feather keeps the keys in memory. It uses a temporary file for decrypted recordings and removes it when the last player releases the clip. Saving, copying or opening the file in another app creates an unencrypted copy.

On Linux, HLS recordings can keep playing past 512 MiB. Feather keeps up to 512 MiB of the opening segments in a temporary file. After that it fetches more as you watch and drops segments the player has read. Seeking can fetch a segment again. Recordings over 512 MiB require a connection and can’t be saved, copied or opened in another app.

On Linux, you can seek through an HLS recording as it downloads. Press `←` or `→` or drag the timeline. Feather starts at the time you pick, even in the middle of a segment. Long segments can take a moment to decode. If you seek while paused, the picture updates and stays paused.

The original download continues so you can save the whole recording. A jump can fetch some parts again, especially for encrypted recordings or separate audio tracks. If a jump fails, Feather waits for the full file and resumes there.

Live streams keep a rolling buffer in memory. In fullscreen, `Ctrl+C` copies the live stream URL.

<a id="bookmark-media"></a>

For images, Feather looks six posts ahead and two back. It loads up to two images in the background. Image hosts can see your IP address before you reach a post. This includes YouTube thumbnails when link previews are on. Feather remembers the shape of recent photos and poll images so the text below them moves less as you scroll.

For video, Feather looks twelve notes ahead and two behind, including clips in quoted posts. It queues up to three videos and reads up to 4 MiB from each, two at a time. Video hosts can see your IP address before you scroll to a post. These requests stop when another window takes focus, you open a dialog or you go fullscreen.

Videos play in every visible column, even while you work in another window. Scrolling a video out of view stops it. Press `Ctrl+Space` to pause or resume the video in the selected note. Feather remembers the position and volume of up to 64 clips until you quit or sign out.

Click a [video in the feed](docs/inline-video.png) to show or hide its timeline. Double-click the left or right side to skip ten seconds. Press `U` to toggle sound or `F` to go fullscreen, even when the timeline is hidden.

Press `F` for [fullscreen](docs/video.png). Click the picture or press `H` to hide or show the controls. Press `Space` to pause. Double-click the left or right side of the picture to skip back or ahead ten seconds. The arrow keys do the same.

Press `A` for the audio tracks in the file, `Shift+C` for [subtitles](docs/video-subtitles.png) or `Shift+X` for playback speed. Move with `J` and `K`, then press `Enter` to choose or `Esc` to go back. Switching audio tracks keeps a muted clip muted. Press `U` to hear it. You can still cycle subtitles with `C` and speed with `X`.

Drag horizontally to preview a new position, then release to seek. Drag up or down on the left to dim or brighten the picture, or on the right to adjust the clip’s volume. These controls leave your desktop settings alone.

While a fullscreen video is playing in the active window, Feather asks the desktop to keep the screen awake. This can delay automatic locking. Pausing, switching windows or leaving fullscreen releases the request. Inline video and audio leave the idle timer alone.

On Omarchy, Feather uses Wayland’s idle inhibition protocol. Rebuild Feather after upgrading Qt to keep native support. If the build lacks the matching Qt platform headers or the compositor lacks the protocol, Feather tries the desktop’s D-Bus screensaver service.

Fullscreen and unmuted videos stay available in Linux media controls when you switch windows. Other apps on the session bus can see the artist and a temporary copy of the artwork. Feather tries a cached thumbnail first, then a video frame, the author’s avatar and finally the Feather icon.

On Linux, press `Ctrl+Shift+S` in fullscreen to share the video file. Press `Alt+O` to open a temporary copy in another player or editor. Wait for the download to finish first. Live streams have no file to open.

Press `Ctrl+C` in fullscreen to copy a video file for pasting into another app. Feather keeps temporary copies for a day and removes expired files the next time you save, copy or open a video in another app. They can use up to 512 MiB or your media budget, whichever is smaller. Press `S` to keep a permanent copy in your Videos folder, even when temporary storage is full.

If the video is still downloading, Feather waits for it to finish before copying the file. The top of the player shows progress. Press `Shift+S` or click **Cancel** to stop the copy and keep watching. Leaving fullscreen also cancels a pending copy.

## Voice notes, links and podcasts

Feather shows [a preview](docs/previews.png) where a link sits on its own line or ends a paragraph. If the site doesn’t supply a preview, the link stays clickable.

Press `9` for [voice notes](docs/voice-note.png) or `Ctrl+2` for podcasts. Press `Ctrl+Space` to play or pause. You can play a quoted voice note right inside the post. When a recording ends, drag the slider to revisit a passage or press `Ctrl+Space` to play it again. When the author includes a waveform or duration, Feather shows it before you download the recording.

Click **1×** to pick a speed or press `Ctrl+Shift+Space` to cycle from 0.75× to 3×. You can choose a speed before you press play. Voice notes and podcasts share that speed until you quit or sign out.

Switch feeds and the player follows you. Click the title to return to the post. The arrows skip back 10 seconds or ahead 30. Linux media controls can also pause, resume and change speed. Other apps on the session bus can see the track title, artist and a temporary copy of the artwork.

Press `Ctrl+Shift+M` during audio or fullscreen video to open the [compact player](docs/mini-player.png). Press `Space` to pause or resume, `←` to go back 10 seconds, `→` to skip ahead 30 seconds in audio or 10 in video, and `X` to change speed. `Enter` takes you to the post. `Esc` closes the controls and leaves playback alone.

On Linux, run `feather-desktop --player` to bring up the controls from another workspace. Append `toggle`, `back`, `forward`, `speed` or `stop` to control playback directly. If several Feather windows are playing media, use the shortcut in the window you want.

Click the heart on the player or press `Alt+H` to ask your signer to send 🧡 to the post you’re listening to. This works even after you switch feeds. For a quoted voice note, the heart goes to the recording. The button fills in once you’ve signed a heart. Pressing it again leaves the reaction in place.

YouTube links show a play button over the thumbnail. Click it to open the video in your default web handler at the time the author linked. Right-click the card to copy the full link.

Automatic previews are on by default. Sites you scroll past can see your IP address. YouTube supplies video details. For podcasts, Feather can send public identifiers to Fountain and lookup.wherever.audio and read the show’s RSS feed. Turn off **Load link and podcast previews** in Settings to skip those requests. This setting stays on your device.

A link can point to a photo, video or recording even when its URL has no file extension. When a preview identifies the file, Feather can show it in other posts and replies too. Poll options can use the same picture. Feather won’t contact a site just to identify a poll option. Turning previews off clears these matches.

## Apps

Press `Ctrl+5` to browse apps, then `Enter` to open a [listing and its discussion](docs/app-listing.png). With the listing selected, press `Alt+Z` to open Zapstore, `Alt+W` for the app’s website or `Alt+G` for its source repository. The website and repository shortcuts work when the publisher includes those links.

Press `M` to see the screenshots. Use the arrow keys to browse. The reaction and zap controls in this viewer apply to the app listing.

Feather also asks `wss://relay.zapstore.dev` for app discussions and includes it when publishing public replies, reactions, reposts and their undos. The relay can receive public zap receipts. Your wallet connection still uses the relays in your NWC link.

## Note activity

Press `D` for [details under the note](docs/note-details.png). You can see the zap split, who reposted or reacted, and which relays accepted the note or sent Feather a copy. Click a relay to copy its address, or use `Alt+←` and `Alt+→` to move between relays and `Alt+Y` to copy the selected address.

If the author included a client name, it appears to the right of the relays. Click a recognized name or press `Alt+A` to open its Zapstore listing in Feather or its website in your browser. The author can put any name here. Feather uses [bundled names, icons and destinations](src/Clients.js) and leaves unfamiliar names unlinked.

Feather keeps up to 24 relay addresses per event in a local database for each account. It trims the history to the 16,384 most recent events in batches. The history can outlast the cached notes. If Feather has no record of a delivery, it leaves the relay list empty.

Copied note links, replies, quotes, reposts and reactions can include public relay hints. When Feather hasn’t seen the note arrive, those hints can come from the author’s relay list.

Press `E` or click a count to see the people behind it. Use `1` through `4` for replies, reposts, reactions and zaps. Move with `J` and `K`. Press `Enter` to read a reply or `P` to visit a profile.

Counts reflect the events Feather has found. Feather keeps a separate cache of replies, reposts, reactions and zap receipts so a busy feed won’t push them out. To check a public zap receipt, Feather contacts the recipient’s Lightning provider for its public key. The provider can see your IP address. Only verified receipts contribute to the sat total under a note. Your wallet remains the place to check a payment.

Press `V` or click the heart to send 🧡. If you’ve already reacted, the same action removes your latest reaction. Press `T` or click the repost icon to repost or undo a repost. Right-click the repost icon or press `Shift+Q` to quote the post instead.

**Quick actions go straight to your signer.** If it approves automatically, the action can be public immediately. For a review first, press `Ctrl+Shift+V` for reactions or `Ctrl+Shift+T` for reposts. In the reaction sheet, `Alt+1` through `Alt+6` select a suggestion. Press `Ctrl+Enter` to confirm.

Right-click the heart or press `;` in the feed or gallery to see six choices. Click one or press `1` through `6` to send it. Choosing a checked emoji removes it. Click the plus or press `Ctrl+F` for the full picker.

Press `Shift+V` to [browse all emoji](docs/emoji-picker.png) directly. Type an English name, keyword or custom shortcode. With the search field empty, `Ctrl+Tab` and `Ctrl+Shift+Tab` cycle through categories. Use the arrows and `Enter` to choose an emoji. Review your choice and press `Ctrl+Enter` to ask your signer.

Search runs on your computer using the [Unicode catalog](src/emoji/emoji-search.tsv) bundled with Feather for Android. Feather reads the public tags on your emoji list and up to 16 packs it names. Private entries stay encrypted. Custom images load through Feather’s media cache, so their hosts can see your IP address when Feather needs to download them.

## Notifications and public lists

Press `3` for notifications. These rows always show relative time, even if you use dates or Bitcoin blocks on posts. Toggle replies, reactions, zaps, reposts and mentions with `Alt+1` through `Alt+5`. Combine filters or press `Alt+0` to clear them.

Press `Ctrl+F` to [search up to 1,000 recent notifications](docs/notification-search.png) on this device. Try a name, NIP-05 address, public key or phrase from a note. Search also finds names and excerpts from quoted posts in the preview. `Esc` leaves the results in place so you can move through them with `J` and `K`. Press `Enter` to open the conversation or `P` to see who sent the notification. Switch feeds and press `3` to return to the same result.

Feather keeps up to three signed posts behind each notification’s quoted excerpts in the account’s activity cache. Search can still find those excerpts offline after the posts leave the timeline. Feather checks your current filters and any known deletions before showing them.

If a zap or nutzap points to an article by address, Feather keeps the latest signed revision it has seen in the notification cache. You can search the article text and open it offline with `Enter` while that copy is available.

For a zap without a post, `Enter` opens the sender’s profile if they’re identified. Anonymous profile zaps stay in Notifications. When the original post is missing, Feather can use the relay hint on a reaction or repost to look it up. Opening a reaction to an unsupported kind sends the public note ID to njump.to in your browser.

Press `Ctrl+3` for public bookmarks or `Ctrl+4` for [people lists](docs/people.png). Both shortcuts work from the feed and on a profile. Move with `J` and `K`. Press `Enter` to open the post or profile, or `Shift+Enter` to open the list it came from.

Inside a bookmark list you’ll see author pictures and article covers. Use `↑` and `↓` to move within the list. In the Bookmarks tab, Feather can load [images and video](#bookmark-media) before you scroll to them.

Feather reads up to 5,000 public entries per tab. As you scroll through bookmarks, Feather looks up missing posts and checks for newer versions of articles, even inside an open list. Your local saves are under `4`.

When a bookmark says **Open in browser**, pressing `Enter` sends its public Nostr address to [njump.to](https://njump.to/). The address can include a relay hint from the bookmark. If Feather finds the post while you’re browsing, the preview replaces the link and opens inside Feather. Zapstore apps always open inside Feather.

## Zap activity

Press `Ctrl+7` for [zap activity](docs/zap-activity.png). Photos and GIFs appear with the comment. If an image link has no file extension, Feather can show it once a link preview identifies the image. Notifications keep the original links. Press `C` to group them in a carousel or `M` to open the gallery.

When a zap references a post, Feather shows the post below the comment. Press `R` to reply, `T` to repost, `V` to react or `Z` to zap the post’s author. The author can be someone other than the person who received the original zap. Press `E` to see activity on the post. These actions become available once Feather finds the post and verifies its signature.

Zap activity shows the amount on a public invoice or the face value of a nutzap proof. Check your wallet for payment status. Feather can't redeem nutzaps.

## Floating notices

Feather keeps up to three notices in the lower left of the active column. Click an icon to expand or collapse its message. Right-click the icon to dismiss it. Each ring gives you six seconds while Feather is in the foreground, or twenty seconds with accessibility support active. Click the text to pause or resume the countdown.

A warning triangle marks a problem. The copy button appears when there’s more detail, such as a note ID or the recipient of a failed zap. Check the copied text before sharing it.

## Follows and mutes

Press `Shift+F` on a post, profile or hashtag to follow or unfollow it. When you follow someone, Feather shows their name while the request is pending and confirms when your list updates. Each unfollow gets its own undo arrow. Press `Ctrl+Z` to undo the most recent one still on screen. Feather checks your current list before adding them back.

Click a hashtag like `#⭕` or `#山⛰️` to open its feed. When you write a post, Feather keeps the emoji as part of the tag.

Home shows a badge next to the timestamp when a post matches a hashtag you follow. Click the badge or press `Shift+H` to open the tag or choose among matches.

Press `0` for the most common tags in a sample of up to 600 posts from the past day. On a profile, `0` shows tags from that person’s posts, including older ones. Pick one with `Enter` to see only that author’s posts with the tag. Click the title, such as **#madeira by Theo Marín**, to open the profile. In a [hashtag feed](docs/hashtag.png), `0` shows tags that appear alongside the one you opened.

Press `Ctrl+L` to manage lists. Cycle through them with `Ctrl+Tab`. In Muted words, type a phrase and press `Ctrl+Enter` to add it. Keep typing to add another while your signer handles the first. In Hashtags, the same shortcut opens a review sheet.

Select text in a post or quote and press `Shift+M`, or right-click the selection and choose **Mute**. The phrase must appear in the original post or title and fit within 256 characters. For a translated phrase or a generated link label, use Muted words to enter the text you want to filter.

Your signer encrypts new mutes. A blue dot on your avatar means a list has private entries. Press `A` to unlock them. Private mutes stay in memory until you sign out. If you remember your session, unlocking private hashtags saves up to 256 names and the list ID in your desktop keyring. Feather uses them only for the same signed list. Signing out clears the saved connection and its tags. Relays can see the hashtags Feather requests, including tags from an unlocked list.

Feather queues up to 16 profile changes and 16 muted-word changes at a time. Matching posts and quotes disappear as soon as you mute a phrase, even while your signer is waiting for approval. If a change fails, Feather rolls it back and keeps later edits. Unsent changes stay in memory and disappear when you quit or sign out.

Before changing a list, Feather checks the latest version on your relays. It checks again after signing. At least two relays must finish the refresh, and one must return the latest known list. Feather asks before creating your first public follow list. If another client changed the list, review the new version before trying again. Two simultaneous edits can still conflict.

## Projects and repository issues

Press `Ctrl+0` to browse projects. `Enter` opens the first web address listed by the maintainer. If there’s no usable web address, Feather opens the project’s Nostr address on njump.to. Press `I` to browse issues inside Feather.

Press `Ctrl+I` to open [Feather’s Nostr issue tracker](docs/issues.png). On an issue or project, press `I` for that repository. Use `Alt+0` for all issues, `Alt+1` for open issues and drafts, or `Alt+2` for closed and resolved issues. `Ctrl+Down` loads another 100, up to 600. Press `Enter` to read the full text or `Y` to copy a GitWorkshop link.

Use the bug or light bulb in the tracker to file an issue or suggest a feature. `Ctrl+Shift+I` starts a bug report for the current tracker, or for Feather if you’re elsewhere. Check the repository and posting account before you send. **Issues are public.** Press `Ctrl+Enter` to ask your signer for approval.

After you press Send, closing the form lets you keep reading while the request continues. Press `Ctrl+Shift+I` to see the pending issue again. If you change your mind before signing, decline the request in your signer.

Feather keeps up to 32 drafts and 16 signed issues per account on this device. If a relay doesn’t confirm delivery, reopen the same draft and send it again. Feather can reuse the signed event while it’s still on disk.

Press `Alt+D` to see why a feed is empty or a post is unavailable. The details show how many reader relays are connected. If Feather can refresh the view, press `Ctrl+R` to try again.

Press `Y` to copy the details. Review them before sharing. They can identify the profile, thread, repository or hashtag you’re reading. Feather leaves out search text, mute terms and relay addresses.

After a crash on Linux, Feather can show the signal number and the versions of Feather and Qt. Click the bug icon to draft a report. If you close the editor, click the bug again to resume the draft. The crash notice stays available until you dismiss it or a relay confirms your report. Nothing goes to a relay until you send it.

## Account actions

Press `Shift+A` or right-click an avatar to show account actions. On a post or quote you can follow or report the author. On a [notification](docs/notification-actions.png) or profile you can also mute the account.

While the controls are open, `Shift+F` follows or unfollows that person, `Shift+R` opens the report form and `Shift+M` toggles mute. Press `Esc` or click elsewhere in the feed to dismiss the controls.

A profile’s red mute icon shows that you’ve muted the account. Click it to reveal the controls, then click the mute button to unmute. In the Muted accounts list, select a row and hold `Space` or `Delete` for 800 ms. You can also hold the icon. If the signer or relays reject the change, Feather restores the previous state.

**Reports are public.** Press `Shift+R` to review the account and choose a reason. Add an explanation if you want to. Check which account will sign, then click Send or press `Ctrl+Enter`. **Mute after reporting** starts checked. Clear it to leave your mute list alone. Feather requests the mute only after a relay accepts the report.

You can close the form while you wait for approval. Press `Shift+R` on a post by another account to see the pending report again. The original account and reason stay fixed until the request finishes.

Feather keeps the last 32 signed reports per account on this device. If a relay doesn’t confirm delivery, send the same report again to reuse its signature. Changing the reason or explanation can create a new report.

## Profiles

Press `P` to open the author’s [profile](docs/profile.png). Press `Shift+W` to visit their website or `Shift+Z` to copy their Lightning address. The toolbar lets you copy their npub, open the profile in another Nostr app or copy a share link.

Click the avatar or banner to open it at full size. Press `Ctrl+M` on a profile to open the first picture, then use `←` and `→` to switch between the two.

Use `[` and `]` to switch profile tabs. The blue line marks the current tab. Once you scroll past the bio, switching tabs keeps the posts in view. Click the selected tab or press `G` to see the bio again.

A green check means the domain lists the profile’s public key for that name. Two checks mark a root identity such as `_@example.org`. Feather displays it as `example.org`. A warning means the claim failed verification. An info icon means Feather couldn’t check it. Click the indicator or press `Shift+I` to inspect and copy the record details.

Feather checks NIP-05 addresses on visible profile headers, search results, mention suggestions and people lists. The domain can see your IP address and the name you’re checking. Feather ignores relay suggestions in the response. It keeps up to 256 results in memory and clears them when you sign out.

## Search

[Search](docs/profile-search.png) is the first tab on the main feed. Press `/` to go straight there. From a thread or profile, the same key opens a search dialog. `Ctrl+F` also works, except in Notifications, where it searches your alerts.

Type or paste a name and pause for a moment. Feather sends the name to Vertex and checks the signature on each profile it gets back. The author supplies the display name and NIP-05 address. Use the arrow keys to choose a person and press `Enter` to open their profile. If you started on the Search tab, press `Esc` to return to the results with that person selected.

Press `Alt+I` to inspect the selected person’s NIP-05 address in Search, the People tab or an open list.

Press `Ctrl+Shift+F` to search notes stored on this computer. `Tab` switches between the two search fields and keeps their text separate. Either field opens a hashtag or Nostr link, including `naddr` links to articles. Paste a muted account’s `npub` or `nprofile` to open its profile. Its posts stay hidden until you unmute it.

## Keys

Press `?` to open the [shortcut guide](docs/shortcuts.png). Type an action or key to filter the list. Try `settings`, `gallery save` or `Z`. Press `Esc` to clear your search or close the guide. With the search empty, use `Ctrl+Tab` and `Ctrl+Shift+Tab` to move between topics.

| Key | Action |
| --- | --- |
| `J` / `K` or `↓` / `↑` | Next / previous note |
| `Space` / `Shift+Space` or `PgDn` / `PgUp` | Page down / up |
| `Home` | Return to your place in Posts from another main tab |
| `Alt+Up` | Open the post or web page shown above a reply |
| `Shift+Home` | Return to the post that opened the thread |
| `Alt+M` | Show thread or profile actions |
| `Ctrl+Shift+S` | Share the opening post, profile, gallery image or fullscreen video |
| `Alt+L` | Copy the web link for the opening post or profile |
| `Ctrl+Shift+Y` | Copy the opening post’s Nostr reference or the profile’s npub |
| `Alt+O` on a thread or profile | Choose another Nostr app |
| `Alt+O` in the gallery or fullscreen video | Open the file in another app on Linux |
| `G` / `Shift+G` | First / last loaded note |
| `Enter`, `L` or `→` | Open conversation |
| `.` | Expand a branch or load earlier notes at the dots |
| `Enter` on the eye | Show or hide cached text |
| `Esc`, `H`, `←` or `Backspace` | Go back |
| `Ctrl+L` | Manage follows, hashtags, mutes and sensitive content |
| `Shift+A` / `Shift+R` | Show account actions / review a public report |
| `Ctrl+Z` | Undo a recent unfollow while reading |
| `Ctrl+Shift+N` | Reopen the most recently closed draft while its notice is visible |
| `Alt+N` | Cycle through notices, then collapse them |
| `Alt+Shift+N` | Pause or resume the expanded notice |
| `Alt+C` | Copy details from the expanded notice when available |
| `Shift+F` / `Shift+M` | Follow or unfollow / mute selected text or an author |
| `0` | Recent, profile or related hashtags |
| `Shift+H` / `Shift+P` | Matching followed tags / people who reposted |
| `Ctrl+Tab` / `Ctrl+Shift+Tab` | Cycle tabs in either direction |
| `←` / `→`, `Enter`, `L` | In Photos, select an image, open the gallery or read the post |
| `1` / `2` / `3` / `4` | Posts / photos / notifications / saved locally |
| `5` / `6` / `7` / `8` / `9` | Videos / articles / highlights / polls / voice |
| `O` / `Alt+P` on a highlight | Open the source / original author |
| `Ctrl+0` | Projects |
| `Ctrl+1` / `Ctrl+2` | Reactions / podcasts |
| `Ctrl+3` / `Ctrl+4` | Public bookmarks / people |
| `Alt+Z` / `Alt+W` / `Alt+G` | On a listing, open Zapstore / website / source |
| `Ctrl+5` / `Ctrl+6` / `Ctrl+7` | Apps / emoji packs / zap activity |
| `Ctrl+8` / `Ctrl+9` | Attestations / recipes |
| `C` | Switch between stacked photos and a carousel |
| `←` / `→`, `+` / `-`, `0` | In the gallery, change photo, zoom or reset |
| `H J K L`, `Shift+↑` / `Shift+↓` | Pan the photo or adjust gallery brightness |
| `Space`, `Alt+M`, `R` | Show gallery controls, open the menu or retry a failed image |
| `S`, `Shift+S` | Save the original or start and stop a gallery export |
| `Ctrl+C`, `Y`, `O` | Copy the photo file, copy its link or open it in a browser |
| `Ctrl+Shift+Space` | Cycle audio speed |
| `Ctrl+Shift+M` | Open or close the compact player |
| `Alt+H` | Send 🧡 to the playing audio post |
| `F` | Open video, photos or the first link. Close fullscreen video or the gallery |
| `Ctrl+Space` / `U` | Play or pause / sound |
| `←` / `→` in fullscreen | Skip back or ahead 10 seconds |
| `↑` / `↓` in fullscreen | Adjust volume. Hold `Shift` for brightness |
| `C` / `X` in fullscreen | Cycle subtitles or playback speed |
| `A` / `Shift+C` / `Shift+X` in fullscreen | Choose audio track / subtitles / speed |
| `H` in fullscreen | Show or hide controls |
| `S` / `Ctrl+C` / `Y` in fullscreen | Save video / copy video file / copy URL |
| `Shift+S` in fullscreen video | Cancel the pending save or copy |
| `Alt+1…9` / `Alt+Enter` / `Alt+V` | Pick options / vote / see voters |
| `P` / `M` | Open the author's profile / photo |
| `Shift+I` | Inspect the profile’s NIP-05 address |
| `Alt+I` | Inspect an identity in Search, People, a list or mention suggestions |
| `Shift+W` / `Shift+Z` | Open profile website / copy Lightning address |
| `O` | Open the attested note or the first quote |
| `Shift+O` | Choose a quoted post |
| `Ctrl+Shift+O` | Choose a post quoted in the profile bio |
| `Ctrl+F` / `Ctrl+Shift+F` | Search people / search local notes |
| `B` | Save or unsave a note locally |
| `Y` / `Shift+Y` | Copy the note / author link |
| `Ctrl+I` / `I` | Feather’s tracker / current repository |
| `Ctrl+Shift+I` | Draft a bug report |
| `Alt+0` / `Alt+1` / `Alt+2` | In a tracker, show all / open / closed issues |
| `Ctrl+Down` | Load 100 more issues |
| `Alt+D` | Show reader status. Press `Y` to copy or `Esc` to close |
| `Ctrl+R` | Refresh the feed or check for replies without losing your place in a thread |
| `N` / `R` | Write a note / reply |
| `Ctrl+N` | Open the regular note draft, even from Photos or Search |
| `Shift+Q` | Quote a post in a new note |
| `Shift+T` | Cycle timestamp format |
| `Ctrl+T` | Translate a note or selection offline / show the original |
| `↑` / `↓`, then `Enter` or `Tab` | Choose an @mention |
| `Ctrl+O` / `Ctrl+V` | Choose photos or videos / paste a screenshot, files or a Nostr link |
| `B` in an uploaded attachment’s preview | Switch between the local file and its verified Blossom copy |
| `Ctrl+W` in the composer | Stop uploading and keep the draft |
| `Ctrl+U` in the composer | Upload attached files while you write |
| `Ctrl+G` | Open the GIF picker while writing |
| `Ctrl+M` on a profile | Open the avatar and banner in the gallery |
| `Ctrl+M`, `←` / `→`, `Delete` | Preview draft attachments, switch files or remove one from the draft |
| `Space`, `U`, `Shift+←` / `Shift+→` | Play or pause a video preview, mute or skip five seconds |
| `Ctrl+Enter` | Ask the signer to sign the draft for delivery |
| `X` / `Shift+X` | Expand or collapse the note / profile bio |
| `D` / `E` | Expand note details / browse activity |
| `Alt+A` | Open the client shown in note details |
| `Alt+←` / `Alt+→` / `Alt+Y` | In details, select the previous or next relay / copy its address |
| `V` / `Shift+V` | React or undo / search emoji |
| `Z` | Open the amount picker or send 21 sats if quick zaps are on and the bolt is blue |
| `Ctrl+Shift+Z` | Always open the amount picker |
| `Alt+S` in the zap picker | Select a split recipient, then press `Enter` to open the profile |
| `;` | Choose a reaction with `1`–`6` |
| `Ctrl+Shift+V` / `Ctrl+Shift+T` | Review a reaction / repost |
| `T` / `Delete` | Repost or undo / hold to request deletion |
| `W` | Connect or disconnect a wallet, refresh the balance or check a payment |
| `Ctrl+R` in a connected wallet | Refresh wallet details |
| `Ctrl+R` / `Ctrl+O` in wallet setup | Scan a QR code / open a QR image |
| `A` | Sign in or open your account |
| `Ctrl+,` | Open settings |
| `?` / `Q` | Show shortcuts / quit |

## What still needs work

Whole-file downloads are limited to 512 MiB each. On Linux, compatible HTTPS and Blossom recordings can stream up to 1 TiB. HLS playback supports MPEG-TS and fragmented MP4 with up to 2,048 parts per playlist and segments up to 32 MiB. Separate soundtracks can use MPEG-TS, fragmented MP4 or packed AAC. SAMPLE-AES and DRM streams are unsupported. Note search covers the local cache. The bookmark key saves locally. Some podcast shares lack a public audio file or enough information to identify the episode. The screenshots use fictional accounts.

[Changelog](CHANGELOG.md) · [MIT license](LICENSE)

The Soft Plume icon comes from Feather for Android. The [Material Icons](share/NOTICE) are available under the [Apache License 2.0](share/Apache-2.0.txt). The desktop app started with the Omarchy Qt Quick templates.
