# Changelog

Feather Desktop follows [Semantic Versioning](https://semver.org/spec/v2.0.0.html) and [Keep a Changelog](https://keepachangelog.com/en/2.0.0/).

## [Unreleased]

## [0.172.0] - 2026-12-28

### Added

- Threads and notifications group suspected spam separately. Click the eye or press `Enter` to read one reply. Feather checks cached replies on your device and skips you and people you follow.
- Lightning invoices in notes show the amount and local expiry time. Open an unexpired invoice in your wallet, even in a narrow column.
- Pay a fixed amount through Nostr Wallet Connect with **Pay**, then **Confirm** within 10 seconds. If the result is unclear, **Check status** looks up the payment without sending it again.

## [0.171.6] - 2026-12-21

### Changed

- The editor closes as soon as proof of work starts on a post or reply. If signing fails or Feather can’t queue the post, your draft reopens.

## [0.171.5] - 2026-12-19

### Fixed

- Thread lines now start at the reply icon on full-width posts. They no longer run through highlighted text.

## [0.171.4] - 2026-12-19

### Fixed

- The expanded photo grid keeps albums in place as new posts arrive. Press `Ctrl+R` to see the newest photos first.
- Feather saves small previews as you browse. Cached photos can appear while other downloads are still waiting.

## [0.171.3] - 2026-12-16

### Fixed

- Drop pictures or videos anywhere on a draft or reply, including the toolbar and margins.

## [0.171.2] - 2026-12-16

### Fixed

- Note details show the full **Feather Desktop** name in narrow columns.

## [0.171.1] - 2026-12-16

### Changed

- The orange heart is now called **Quick like**. Search for `quick` in the command palette to find it alongside **Quick zap**.

## [0.171.0] - 2026-12-16

### Added

- Press `Ctrl+K` or `?` in the reader or gallery to open the command palette. Type an action, choose it with `↑` or `↓` and press `Enter`. You can also click a result.

## [0.170.1] - 2026-12-16

### Changed

- Choose an emoji in the feed or gallery to send it straight to your signer. Choose a checked emoji to remove that reaction.

## [0.170.0] - 2026-12-16

### Changed

- Use `H J K L` in the photo grid and gallery. Zoom in to pan with the same keys. `N` and `Shift+N` change photos at any zoom. Open a post from the grid with `Shift+L`.
- Press `Shift+Z` or right-click the bolt for seven quick amounts. **Choosing one sends it immediately.** Use **+** for a custom amount or the speech bubble for a message.
- Quick zaps now follow the split on the signed post. The amount you choose covers all recipients together.
- The media cache defaults to 5 GiB. If you had it set to the old maximum of 2 GiB, it now holds up to 10 GiB.

### Fixed

- Invoice errors tell you which check failed. Copy the report for the callback host, hash prefixes when available and a sanitized stack trace.

## [0.169.0] - 2026-12-16

### Changed

- `Space` plays or pauses the selected video, opens the selected image or scrolls down one page, in that order. `PgDn` always scrolls.
- **With a wallet connected, `Z` or a left-click on the blue bolt sends 21 sats without confirmation.** This works in the feed and gallery, including after a restart.
- Press `Shift+Z` or right-click the bolt to choose an amount or add a message. Use this dialog for split zaps, repeat payments and your own posts. `Ctrl+Shift+Z` still works.
- On a profile, `Ctrl+Alt+Z` copies the Lightning address.

## [0.168.2] - 2026-12-16

### Changed

- Each stable version tag now publishes Arch Linux, macOS and Windows downloads with SHA-256 checksums after all three builds pass.

If you’re upgrading from 0.166.0, click a note to open it beside its feed. Press `Alt+F` to expand a column inside your window. [See the changes since 0.166.0](https://github.com/dergigi/feather-desktop/blob/v0.168.2/CHANGELOG.md#01681---2026-12-16).

The Windows build is unsigned. The macOS app has an ad hoc signature and hasn’t been notarized.

## [0.168.1] - 2026-12-16

### Fixed

- `Alt+F` expands the column inside the current window and leaves your desktop layout alone.

## [0.168.0] - 2026-12-16

### Added

- Press `Alt+F` to take any column fullscreen. The photo grid fits more thumbnails per row, and articles stay centered. Press `Alt+F` again or `Esc` to return.

## [0.167.2] - 2026-12-16

### Fixed

- Click the author’s avatar in the gallery or press `P` to open their profile beside the photo grid in a wide window.

## [0.167.1] - 2026-12-16

### Fixed

- Full-screen photos open with the controls visible. Click the photo or press `Space` to hide them.

## [0.167.0] - 2026-12-16

### Added

- In a wide window, click a note or press `Enter` to open it beside its feed. Click × to close the thread, or press `Esc` at the original note.

## [0.166.1] - 2026-12-14

### Fixed

- New posts arrive above the note or video you’re reading. Press `Ctrl+R` to jump to the latest posts.
- Feather keeps a page of each visible feed in the cache. Columns share profile requests, and seeing the same note on another relay no longer redraws the feeds.
- Feather opens on Posts each time you launch it. Back still takes you to your place during the session.

## [0.166.0] - 2026-12-14

### Added

- Download Feather for Omarchy and Arch Linux (x86_64), macOS (Apple Silicon) or Windows (x86_64). Each release includes SHA-256 checksums.
- macOS and Windows use the system file picker for attachments. Signer and wallet connections last until you quit.

The Windows build is unsigned. The macOS build has an ad hoc signature and hasn’t been notarized.

### Changed

- The README now covers the basics. The [user guide](docs/guide/README.md) has the setup instructions and a [shortcut reference](docs/guide/keys.md) grouped by task.

## [0.165.1] - 2026-12-14

### Fixed

- Search opens with a single field in threads and profiles, just as it does on the main feed. Press `Ctrl+Shift+F` to search local notes.

## [0.165.0] - 2026-12-14

### Added

- Press `O` in the gallery to open a Blossom image in your browser. Feather finds a verified HTTPS copy. Press `Y` to copy the original `blossom:` link.

## [0.164.0] - 2026-12-14

### Changed

- YouTube previews now show a widescreen thumbnail, play button and channel name. The card still opens if the title or thumbnail fails to load.

### Fixed

- Opening a YouTube card keeps the start time, including timestamps after a `#`.
- Link previews follow the scroll position of their own column.

## [0.163.0] - 2026-12-14

### Added

- Drag an image from a browser into Feather even when the browser includes the page link. Hold `Shift` to attach the image without uploading it.

### Fixed

- Files shared while an upload is being cancelled now wait for the composer to accept them.

## [0.162.1] - 2026-12-14

### Fixed

- Profile search results stay visible when you move to another column. When you return, the same person is selected and the list stays where you left it.

## [0.162.0] - 2026-12-14

### Added

- Press `F` to open the selected note’s video, photos or first link. Press it again to close fullscreen video or the gallery.

### Changed

- The lightning bolt turns gold when a zap goes through. Feather no longer shows a second confirmation over the feed.
- Search opens with an empty field. The desktop search tabs now say **People** and **Notes**.

### Fixed

- Threads check more authors’ relays for missing replies and deletions. Replies deep in an ngit issue also check the project relays.

## [0.161.1] - 2026-12-14

### Fixed

- Reactions, reposts, undos and post deletion requests now continue to the remaining write relays after the first confirmation.
- Feather sends the verified original to each relay that accepts a repost.
- Replies and reactions inside ngit issue threads now reach the project relays, even several replies deep.

## [0.161.0] - 2026-12-13

### Fixed

- A fast relay could stop Feather from sending a post to slower relays. Notes, photo posts, replies and rebroadcasts now go to as many as 12 write relays. The first confirmation clears the delivery indicator while the others finish.
- Press `D` to see later confirmations alongside relays that sent you a copy. Feather keeps up to 24 addresses per event.

### Changed

- Profile and @mention searches use a spinner. Click the warning icon to retry a profile search or the info icon to inspect a mention lookup error.

## [0.160.0] - 2026-12-13

### Added

- Open HEIC photos in the feed, paste or drop them into a draft and upload them to Blossom. Feather uses libheif for previews and uploads.

## [0.159.2] - 2026-12-13

### Fixed

- AVIF photos that opened in a draft but failed to upload now work without ImageMagick’s optional HEIC decoder.

## [0.159.1] - 2026-12-13

### Fixed

- Clicking another window no longer stops muted videos in a tiled Feather window. Minimizing Feather still stops them.

## [0.159.0] - 2026-12-13

### Changed

- Every visible video now plays, even when another column has keyboard focus. Scrolling a video out of view stops it.

## [0.158.0] - 2026-12-13

### Fixed

- Replies to short notes now tag the author and up to 63 other participants, as on Android.
- You can reply to comments on podcast episodes and web pages. When an older comment lacks thread details, Feather uses a cached copy of the original post or replies directly to the comment.
- Feather now checks up to 32 profile mentions and 16 quoted notes per post. A profile link inside a web address no longer tags that person.

## [0.157.3] - 2026-12-13

### Fixed

- Opening a Nostr link from another app during a draft upload now cancels the upload and opens the note or profile. Feather saves the draft, including queued files and any upload links that arrive during cancellation. Sending a post still takes priority.

## [0.157.2] - 2026-12-13

### Fixed

- When two pictures upload to the same Blossom URL, only the last copy counts toward the 32-picture limit. The draft, preview and published photo post now agree on the order.

## [0.157.1] - 2026-12-13

### Fixed

- Video uploads keep additional audio and camera tracks. If you recorded a separate microphone track, it goes public with the video.
- Feather shows how much of a large attachment it has read. If the file changes size during the read, Feather stops before asking your signer to approve it.

## [0.157.0] - 2026-12-13

### Added

- With **Remember in desktop keyring** on, the photo carousel in an open thread returns to the same picture after a restart.

### Fixed

- Changing photos in one column no longer moves the carousel in another column.
- Open the same thread twice and each visit keeps its own expanded replies. Press `Esc` to return to the branches you had open before.

## [0.156.0] - 2026-12-13

### Added

- With **Remember in desktop keyring** on, Feather reopens the reply branches you expanded and the earlier notes you loaded. You can pick up where you left off after restarting.

### Fixed

- Long threads now keep the three dots at the top when you reach the limit of 255 earlier notes. Select them to see why the conversation stops there.

## [0.155.0] - 2026-12-13

### Added

- The attachment strip is one Tab stop. Use the arrow keys to select a thumbnail and press `Enter` to preview it. A blue outline shows which thumbnail or composer button has focus.

### Changed

- The reply sheet fills narrow windows from edge to edge. Drafts use Android’s colors, spacing and filled send icon.

### Fixed

- Pending attachments keep their original order, even when the draft also contains links.

## [0.154.0] - 2026-12-13

### Added

- Choose **All files** in the picker to find media your file manager doesn’t recognize.

### Fixed

- Feather checks the file header when you attach a picture or video. A missing or incorrect extension no longer hides a valid photo or puts a video into a photo post.

## [0.153.0] - 2026-12-13

### Added

- Paste or drag GIF, WebP, APNG and AVIF images straight from another app. GIF, WebP and APNG keep their animation through upload, even when the app also offers a still PNG.

## [0.152.2] - 2026-12-13

### Fixed

- Photos and other filtered feeds could look empty when the latest posts didn’t match. Feather now checks up to three older pages in the selected column.
- Scrolling can pick up where the last page ended even if none of its posts appeared in the feed.

## [0.152.1] - 2026-12-13

### Fixed

- The photo grid could stop at 600 pictures, sometimes halfway through a post. It now keeps each post’s photos together and loads older posts as you scroll.
- Moving through an open gallery no longer loads another page behind it and drops earlier photos.

## [0.152.0] - 2026-12-13

### Changed

- You can scroll past the old 400-post limit in feeds and profiles. Feather keeps up to 600 posts in view and makes room for older ones as you scroll. Press `Ctrl+R` to jump back to the newest posts.

## [0.151.0] - 2026-12-13

### Changed

- Notices open beside the active column’s compose button and leave the other feeds clear. Long messages scroll inside the notice, even in a short window.
- Right-click a notice icon to dismiss it. Expanding and collapsing notices follows Android’s timing and respects reduced motion.

## [0.150.0] - 2026-12-13

### Added

- If an uploaded link won’t fit in your draft, you can copy it from the thumbnail or press `Y` in the attachment preview. The link stays available after you reopen the draft.

### Fixed

- Feather can use trailing spaces and blank lines to fit an uploaded link into a nearly full draft.
- If you paste a recovered link into a note or reply and then delete it, Feather removes the attachment from the draft.

## [0.149.0] - 2026-12-13

### Changed

- Like Android, Feather tries lossless WebP for large screenshots and transparent images. It can also shrink large, opaque WebP photos before upload. Animated PNGs and WebP files keep their frames.

## [0.148.0] - 2026-12-13

### Changed

- Press `?` to find shortcuts by action or key. Each row shows one action and its keys. Use the sidebar or `Ctrl+Tab` to jump between topics.

### Added

- Feather recognizes `.apng` files shared from other apps and linked in notes. Animated PNGs play in drafts, feeds and the gallery within the same limits as GIFs.

## [0.147.0] - 2026-12-13

### Added

- Screen reader users can show or hide controls, zoom in and reset zoom on gallery photos and draft attachments.

## [0.146.0] - 2026-12-13

### Added

- The gallery follows reactions and zaps for the post behind each photo as you move through the album.

### Fixed

- New posts no longer shift photos around or reset your zoom in an open gallery. Hidden and deleted photos drop out of the album. If you’re looking at one when it disappears, Feather returns to the grid.

## [0.145.0] - 2026-12-13

### Added

- Feather retries missing feed images twice while you’re reading. Retries pause when you switch away or the system reports that you’re offline.

### Fixed

- Clicking a missing photo opens Feather’s gallery, where you can press `R` to try again. The browser stays closed.

## [0.144.0] - 2026-12-13

### Changed

- You can open and save photos up to 50 MiB, up from 8 MiB. Larger downloads use temporary files while they arrive.
- Feather can now display JPEGs up to 64 megapixels on systems that support scaled decoding. Saving keeps the full original.

## [0.143.0] - 2026-12-13

### Added

- Feather now opens AVIF photos even when Qt has no AVIF plugin. You can preview them in a draft and save the original file from the gallery.

### Fixed

- A busy feed could leave photos and avatars blank once 48 images were waiting to load. Feather keeps requests for visible images and clears canceled ones as you scroll.
- Loading photos ahead of you no longer takes up slots reserved for images on screen.

## [0.142.1] - 2026-12-13

### Fixed

- A run of short notes could push photo and video posts out of a profile’s results. Feather now asks for each kind separately, including when you scroll back.
- Discovery checks voice notes, replies, bookmarks and other kinds separately. Lightning receipts and Cashu zaps also get separate results.

## [0.142.0] - 2026-12-13

### Added

- Hashtags and Recipes can now appear even when nobody you follow has posted either. All columns share the lookup. Your Posts feed stays the same.

## [0.141.2] - 2026-12-13

### Fixed

- Photos and avatars now load when sites like nostr.media redirect the image request to a CDN.

## [0.141.1] - 2026-12-13

### Fixed

- Holding down the left mouse button no longer opens secondary menus, copies links or jumps to another feed. Use right-click for those actions.
- A long press on the heart, repost or zap button cancels the click. Releasing over a different note also cancels it.

## [0.141.0] - 2026-12-13

### Added

- Save, copy or share a picture from a draft with the same controls as the gallery. The controls appear on image links and Blossom copies. Press `B` after an upload to switch from the local original to the verified copy.
- Press `Shift+S` in that view to save all linked and uploaded pictures to Pictures/Feather. Local originals and videos stay out of the export.

## [0.140.0] - 2026-12-13

### Added

- Press `Ctrl+M` in a draft to watch local GIFs and animated WebP files before uploading. The preview uses the same animation limits and reduced-motion setting as the gallery.
- Draft pictures now have the gallery’s navigation arrows and counter at the bottom. Press `D` to change the background or `Shift+↑` and `Shift+↓` to adjust brightness.

## [0.139.0] - 2026-12-13

### Added

- Choose which Blossom server gets your uploads first. The setting appears when your profile lists at least two usable servers.
- Open a note, press `Alt+M` and choose **Rebroadcast** to send the original signed note to your write relays.
- When you follow someone, Feather shows “Following…” with their name, then “Followed” once your list updates.

## [0.138.1] - 2026-12-13

### Fixed

- Pasting a picture into Search or the notification filter no longer starts a public upload. The picture stays in your draft until you upload it or send the post.
- Feather now accepts pictures from apps that put only JPEG data on the clipboard. It captures the picture when you press `Ctrl+V`, before opening the draft.

## [0.138.0] - 2026-12-13

### Changed

- You can set up offline translation with Python 3, `venv` and `pip`. Feather no longer requires `uv` or `curl`. When a language is missing, Feather asks before downloading the models and leaves the translator itself alone.

## [0.137.1] - 2026-12-13

### Fixed

- When several columns show conversations, refreshing replies no longer shuffles your recent threads or repeatedly saves an unchanged timeline. Opening different branches of the same thread keeps them together. An article opened by its address keeps its place when the author updates it.

## [0.137.0] - 2026-12-13

### Added

- Settings shows media usage and the cache limit on one slider, like Feather for Android. The bar changes color as the cache fills. Use the arrow keys to move one step at a time between 128 MB and 2 GB.

## [0.136.0] - 2026-12-13

### Added

- Drag a picture straight from another app that offers PNG or JPEG data. Feather can upload it to Blossom even if you haven’t saved it as a file. Hold `Shift` or drop it on **Attach only** to keep it local.

## [0.135.1] - 2026-12-13

### Fixed

- When you mention someone twice in a draft, their `npub` and `nprofile` links now show the same name. Reopening it picks up names Feather has learned since you saved it. The original links and relay hints stay intact.

## [0.135.0] - 2026-12-13

### Added

- Reopen a draft after moving an uploaded photo or video and its preview opens the verified Blossom copy.
- Pasted image links and missing originals get thumbnails from the local cache. Feather waits until you open a preview to fetch a missing copy.

## [0.134.2] - 2026-12-13

### Changed

- Draft thumbnails fill the same rounded squares as on Android. The remove button sits on the corner. Scroll the row with your mouse wheel or click a thumbnail to see the full image.

## [0.134.1] - 2026-12-13

### Fixed

- If a file can’t be prepared or all Blossom servers reject it, Feather still uploads files you added while you waited. The failed batch stays in your draft. Cancelling or declining the signer request stops the queue, including screenshots still being saved.

## [0.134.0] - 2026-12-13

### Added

- On Linux, Blossom audio and video can start playing while Feather checks the file. If the hash fails, Feather stops playback and checks the next copy before playing it.
- Blossom recordings over 512 MiB can stream online up to 1 TiB on servers that support byte ranges and strong ETags. Feather checks the size and server version for these recordings. It can’t verify the whole-file hash or save a copy.

## [0.133.0] - 2026-12-13

### Added

- On Linux, HLS recordings keep playing past 512 MiB. Feather fetches the rest as you watch. Saving or copying the whole recording still requires a file of 512 MiB or less.

### Changed

- Jumping ahead in an HLS recording no longer writes a second copy of the rest of the video to disk.

## [0.132.2] - 2026-12-13

### Changed

- Reply, repost, reaction and zap counts sit closer to their icons. When you repost a note, the count turns blue with the icon.

## [0.132.1] - 2026-12-13

### Fixed

- When a Blossom server rejects a file, Feather shows the server and the reason, such as a size limit or an expired request. If another server accepted the upload, its link stays in your draft.
- Feather now tells you when the server’s receipt doesn’t match the file.

## [0.132.0] - 2026-12-13

### Added

- Paste a screenshot with `Ctrl+V` in the reader, a note, a reply or a photo post. Feather saves a private PNG with the draft.

### Changed

- Dropping files or pasting a screenshot now starts a **public Blossom upload** by default. You still choose when to send the post.
- Drop files on **Attach only** to keep them local. Turn off **Auto-upload media to Blossom (public)** in Settings to wait for `Ctrl+U` or **Send** every time.

## [0.131.1] - 2026-12-13

### Fixed

- A ten-second jump in an HLS recording could take you back to the start of the same segment. Feather now seeks within segments while the recording downloads.
- Paused videos keep the selected frame when the download finishes.

## [0.131.0] - 2026-12-13

### Changed

- Queue up to 256 files in a note or reply. When the draft runs out of room for links, Feather stops the upload and keeps the remaining files local. Photo posts still hold up to 32 pictures.

## [0.130.0] - 2026-12-13

### Added

- Press `Ctrl+M` on a profile to open the avatar and banner in the gallery. Use the arrow keys to switch pictures.

### Changed

- Profile banners span the column and fade behind the avatar, as they do on Android.

### Fixed

- The Follow button in a profile or hashtag header acts on the person or tag shown there, even when another account’s controls are open.

## [0.129.0] - 2026-12-13

### Changed

- Profile and hashtag tabs now span the column. A blue line marks the selected tab.
- When you open a hashtag from someone’s profile, the title shows whose posts you’re reading. Click it to return to their profile.

### Fixed

- Switching to a short or empty profile tab keeps the bio out of the way once you’ve scrolled past it. Returning to a tab restores your reading position below the toolbar.
- Press `G` to bring back the profile header even when the selected tab is empty.

## [0.128.1] - 2026-12-13

### Fixed

- From another feed, `Home` now returns to your place in Posts even if you left a thread or profile open there. Right-clicking a column’s feed icon does the same.
- Click the Posts column icon to scroll to the top. Click it again to refresh.
- New feeds wait until you finish scrolling sideways. The column you’re reading keeps its place when a feed appears to its left.

## [0.128.0] - 2026-12-13

### Added

- Open the GIF picker or preview attachments while files upload. Press `Esc` to return to the draft without interrupting the upload.
- Remove a queued file before Feather starts uploading it. Files in the current batch stay in place until the upload finishes or you cancel it.
- In Photos, the plus tile shows upload progress and file size. In notes and replies, the upload stage appears beside the progress ring.

## [0.127.0] - 2026-12-13

### Added

- Click × or press `Ctrl+W` to close a note or reply during an upload. Feather stops the upload and keeps your draft, including pending files and links that Blossom already confirmed. Press `Ctrl+Shift+N` while the draft notice is visible to pick up where you left off.

## [0.126.0] - 2026-12-13

### Added

- Drag pictures or videos onto **Upload publicly** in the reader, a note or a reply to start uploading them to Blossom. Other files in the draft stay put. Drop anywhere else to attach files without uploading them.

## [0.125.0] - 2026-12-13

### Changed

- Files you choose with `Ctrl+O` now upload to Blossom by default. **They become public before you send the post.** If you turned auto-upload off in Settings, it stays off. Dropped, pasted, shared and restored files still wait for `Ctrl+U` or **Send**.
- Screen readers can open author profiles from notes, quotes and articles. Replies announce whether the original post is an image, video, voice note, article or highlight.

### Fixed

- Choosing a pending file again with **Upload publicly** starts its upload without adding a duplicate or uploading the rest of the draft.

## [0.124.3] - 2026-12-13

### Fixed

- When new posts arrive at the top of a feed, `Enter` opens the first visible post. If you’ve selected a note or photo with the keyboard, it stays selected.
- If the first visible post disappears while you’re reading, Feather keeps your place using the next visible post.

## [0.124.2] - 2026-12-13

### Fixed

- Incoming posts no longer rebuild the whole column. Feather keeps the selected note in place and lets you keep scrolling as updates arrive.
- Fixed a loop that repeatedly loaded and discarded a note just outside the window.
- Opening a reply’s parent now carries its relay hint into the thread lookup. This also works for articles.

## [0.124.1] - 2026-12-13

### Fixed

- In notes and replies, previews now follow the order of the links in your draft. Removing a GIF from the preview clears every copy of its link.
- The editor uses the same text size as the feed.

## [0.124.0] - 2026-12-13

### Changed

- Two feeds fit in a 740-pixel window and four fit at 1480 pixels. Notes use the desktop font size with less space between them. The toolbar and compose button are smaller too.
- Open a file with Feather while you’re in Search, Settings or the gallery and the composer opens straight away. If you’re writing a reply, the file joins that draft.

### Fixed

- Widening the window to reveal Search keeps keyboard focus on the feed you’re reading.

## [0.123.0] - 2026-12-13

### Changed

- Press `Ctrl+M` in a draft to preview a linked video while it downloads. On Linux, you can also preview videos over 512 MiB when the server supports byte ranges and provides a file size and strong ETag.

## [0.122.0] - 2026-12-13

### Changed

- On Linux, you can switch audio tracks while an HLS recording downloads. Press `A` in fullscreen to choose a language. The current track keeps playing until the new one is ready.
- Feather reuses recent audio and video segments when you skip around in recordings with separate soundtracks.

## [0.121.0] - 2026-12-13

### Added

- On Linux, Feather can resume sending queued posts when you log back in after a restart. Choose **Until sent** in settings and turn on **Resume delivery at desktop login**. It only retries events you already signed.

## [0.120.0] - 2026-12-13

### Changed

- Each feed now has its own column. Scroll sideways through them in the same order as the feed switcher. Use a touchpad, `Shift` and the mouse wheel, or the scrollbar at the bottom.
- Open a thread and it stays in that column. Narrow the window below 920 pixels and the switcher returns when you’re browsing a feed.

## [0.119.0] - 2026-12-13

### Added

- On Linux, you can jump ahead or rewind in HLS recordings while they download. Use the arrow keys or drag the timeline. Jumps land at the start of a segment until the full file arrives.

## [0.118.0] - 2026-12-13

### Added

- On Linux, you can play and seek through recordings larger than 512 MiB when the HTTPS server supports byte ranges and provides a file size and strong ETag. Feather fetches sections as you watch. The 512 MiB limit still applies to saved and shared files.

## [0.117.0] - 2026-12-13

### Added

- On Linux, press `Ctrl+Shift+S` in the gallery or fullscreen player to share a photo or video. `Ctrl+C` still copies the file directly.
- LocalSend appears in the share menu when installed in a standard system location. Pick a recipient there to send a file or a link to a post or profile.

## [0.116.1] - 2026-12-13

### Fixed

- Opening a profile now shows the right person while their posts load. Switching feeds or threads also clears the previous column contents immediately.

## [0.116.0] - 2026-12-13

### Added

- You can now have Feather upload files to Blossom as soon as you pick them. Turn it on in Settings for each account. The setting is off by default because uploads are public.

## [0.115.0] - 2026-12-13

### Added

- On Linux, you can skip ahead in a video or audio clip while it downloads from a compatible HTTPS server. MP4 videos with the index at the end can start playing sooner, too.

## [0.114.0] - 2026-12-13

### Added

- Choose **Until sent** under **Delivery after quit** to keep retrying signed posts when your connection returns. If you previously chose two minutes, that limit stays in place. Background delivery remains off by default.

## [0.113.0] - 2026-12-13

### Added

- When your remembered signer reconnects, Feather reopens your columns and restores each one’s reading position and Back history. If the window is narrower, the active column stays visible.
- Opening a Nostr link at startup takes you to the post in your last active column. Press `Esc` to return to what you were reading.

## [0.112.4] - 2026-12-13

### Fixed

- Changing your follows, mutes or content settings leaves the tabs you’ve discovered in place. Filtered posts still disappear from every column.
- A project with a missing or blank repository identifier no longer adds a Projects tab.

## [0.112.3] - 2026-12-13

### Fixed

- Switching to Saved in one column no longer makes an offline notifications feed in another column look empty.
- Loading and status icons sit below the profile tabs or notification search field, clear of the text.

## [0.112.2] - 2026-12-13

### Fixed

- When you scroll through older notifications, Feather looks up the people and posts on screen first. Each column keeps its own place.
- `Space` and `Page Down` load older posts as you reach the end of a feed.
- If the same post or notification appears twice, right-clicking its avatar shows account actions only in the column you clicked.

## [0.112.1] - 2026-12-13

### Fixed

- Notifications show a filled orange heart for a plain like and an outline for an unrecognized reaction. Emoji keep their own appearance.
- A broken custom emoji link no longer hides a valid link for the same shortcode.
- Zap icons stay inside the feed as you scroll.

## [0.112.0] - 2026-12-13

### Added

- Wide windows show up to six feeds side by side. Each column scrolls independently. Notes and profiles open in the column you’re reading, and `Esc` takes you back to your place.
- Click a column or press `Ctrl+←` or `Ctrl+→` to switch columns. If you narrow the window, Feather keeps the active column visible.

## [0.111.12] - 2026-12-13

### Changed

- After you press Send on an issue or account report, you can close the form or open a Nostr link while the request continues. To cancel before signing, decline the request in your signer.

## [0.111.11] - 2026-12-13

### Fixed

- On Linux, closing a crash report brings you back to the crash details. Click the bug icon to resume editing. A later crash starts a fresh draft.
- Opening a Nostr link takes you straight to the post or profile and keeps the crash notice for your next launch.

## [0.111.10] - 2026-12-13

### Fixed

- If you open two links to the same article, note or profile, press `Esc` once to go back. Feather uses the second link’s relay hints to look for missing content.

## [0.111.9] - 2026-12-13

### Fixed

- Opening a `nostr:` link from another app takes you straight to the note, article or profile. You can leave Search, Settings or the gallery open when you click the link.
- Feather saves your post or reply before opening the link. Press `Ctrl+Shift+N` to reopen the draft.

## [0.111.8] - 2026-12-13

### Changed

- When you submit an issue or report an account, the send button shows a spinner. The issue author or your mute choice stays visible while you wait for approval.

## [0.111.7] - 2026-12-13

### Changed

- Right-click the heart to pick an emoji in the feed or gallery. Right-click the bolt to choose a zap amount or the repost icon to quote a post.
- Right-click a timestamp to copy its link. On the main feed, right-click your avatar to open notifications or any tab to return to Posts.

## [0.111.6] - 2026-12-13

### Fixed

- Polls look up voter profiles as you scroll through the voter list. Names can now load beyond the first 24 votes without moving your selection.
- A single spinner shows when a vote is pending.

## [0.111.5] - 2026-12-13

### Fixed

- Feed icons now match Feather for Android. The Posts tab uses a birdhouse on Home and three horizontal lines on profiles.

## [0.111.4] - 2026-12-13

### Fixed

- The Issues tab and empty issue list use Android’s bug icon. The repository shortcut in Settings uses the same code brackets as Projects.

## [0.111.3] - 2026-12-13

### Changed

- The send button spins orange during proof of work. Uploads show file sizes and percentages. Screen readers still announce each step.
- Reposts show the repost icon and names. Search, settings and the wallet use shorter labels.

### Fixed

- New posts, photo posts, replies and reposts identify the client as `Feather Desktop`. The client icon opens the desktop repository.

## [0.111.2] - 2026-12-13

### Changed

- Feather opens directly to a QR code when you’re signed out. If a saved connection fails, Feather prepares a new code. The link field stays hidden until you click the link icon or press `Ctrl+L`.
- You can change **Remember in desktop keyring** while the QR code is on screen. Choose before scanning.

### Fixed

- `J`, `K` and the up and down arrows scroll through an open article before moving to replies.

## [0.111.1] - 2026-12-13

### Changed

- The feather floats while your saved signer reconnects, then falls away to reveal the feed. Press `Esc` to cancel. If you prefer reduced motion, the feather stays still.

## [0.111.0] - 2026-12-13

### Added

- Add more files to a note, reply or photo post while the first batch uploads. The new files stay on your device until you choose **Upload now** again or **Send**.

## [0.110.0] - 2026-12-13

### Added

- Notification search remembers quoted posts after they leave the timeline cache. Open the conversation offline to read the saved quotes.

### Fixed

- A muted or deleted article revision can no longer bring an older quote back when you open the thread from Notifications.

## [0.109.0] - 2026-12-13

### Added

- Zap and nutzap notifications can reopen an article offline after it leaves the timeline cache. Search also finds words in the saved article body.

### Fixed

- When a muted word hides a newer article revision, Notifications no longer shows an older preview in its place.

## [0.108.0] - 2026-12-13

### Added

- Zap and nutzap comments can show images without a file extension when Feather has already identified them in a link preview.

### Fixed

- Notifications keep the sender’s image links. An image-only comment used to show the text of the post that received the zap.

## [0.107.0] - 2026-12-13

### Changed

- Articles now show a clock and estimated reading time beside the timestamp in the feed, in quotes and in the reader. Hover over the clock to see the total minutes.
- On narrow screens, both times move below the author when the account controls need more room.

## [0.106.0] - 2026-12-13

### Added

- Open a bookmark list with `Shift+Enter` to see author pictures and article covers.

### Changed

- The Bookmarks tab loads nearby images and clips in advance, including attachments after the first photo. Media hosts can see your IP address before you scroll to the post.

## [0.105.0] - 2026-12-13

### Changed

- The selected post inside a bookmark list has the same square blue border as a selected photo.
- Feather checks for edits to bookmarked articles while they’re on screen.

### Fixed

- Short windows show fewer rows so the selected bookmark stays in view.
- Open a bookmark list with `Shift+Enter` and scroll past the first 48 posts. Feather now looks up missing posts and articles as you go, using relay hints from the list.

## [0.104.0] - 2026-12-13

### Changed

- Press `3` after switching feeds to return to the selected notification. Back also remembers which row you clicked.
- When a reaction or repost points to a missing post, Feather uses its relay hint on opening. For a reaction to an unsupported kind, the browser opens the public note ID on njump.to.

### Fixed

- A zap to your profile opens the sender’s profile. If the sender is anonymous, you stay in Notifications.
- Search accepts a muted account’s `npub` or `nprofile` and keeps its posts hidden.

## [0.103.0] - 2026-12-13

### Added

- Press `Alt+I` in the People tab to inspect a NIP-05 address. Search results and public people lists now show the same profile row.
- Choose **Retry** if Vertex can’t complete a profile search.

### Fixed

- Pasting a name into an empty search field starts a search after a short pause. Previously, you sometimes had to press Enter.
- Search checks the whole hashtag before opening it. Emoji such as `#👩🏽‍💻` work, and a reference like `#[0]` stays in the field.
- In narrow windows, the account button no longer covers the first person’s follow indicator.

## [0.102.0] - 2026-12-13

### Added

- Follow or unfollow someone directly from a notification. Right-click the row or press `Shift+A` to show Follow, Report and Mute beside the avatar.

### Fixed

- When you open account actions on a quoted note, the keyboard shortcuts act on the quoted author. Clicking elsewhere in the feed dismisses the controls without opening the post or photo underneath.

## [0.101.0] - 2026-12-13

### Changed

- The attachment button shows upload progress in a ring. Click it or press `Esc` to cancel. After **Upload now** finishes, you can see how much smaller the last file got.
- In photo drafts, progress appears on the plus tile. The first thumbnail fits beside it even in a narrow window. The bottom row now has just one button, **Send**. You can still add a GIF with `Ctrl+G`.

## [0.100.0] - 2026-12-13

### Changed

- Keep the translation panel open during setup and Feather picks up where you left off. You can translate a passage without selecting it again.
- If a translation model is unavailable, Feather names both languages.

## [0.99.0] - 2026-12-13

### Added

- Paste an `npub` or `nprofile` into a draft to see a blue @name. Feather looks up the name locally. Copy or cut the whole name to keep the original reference and relay hints.

### Changed

- `Ctrl+N` opens your regular note draft from any reader tab. In Photos, `N` still opens your photo draft. On another person’s profile, `N` still adds their @mention.
- `Ctrl+Tab` and `Ctrl+Shift+Tab` now switch tabs while you’re searching notifications.

## [0.98.0] - 2026-12-13

### Added

- Press `B` in an attachment preview to see the uploaded photo or video, even if you moved the local file. Feather verifies the copy against the draft’s saved hash and size.

### Changed

- The composer shows the file size as it prepares and uploads each attachment. An orange spinner marks the proof-of-work step.

### Fixed

- A saved draft remembers which Blossom servers haven’t confirmed their copies, even if you cancel during mirroring.
- If a saved upload is invalid, Feather asks you to attach the file again before uploading anything from that path.

## [0.97.0] - 2026-12-13

### Changed

- Click a video in the feed to hide or show the timeline. Sound and fullscreen stay within reach after it fades. Double-click either side to skip ten seconds and see the direction on screen.
- Inline photos, videos and cover art now have rounded corners even with software rendering. A carousel keeps its outer shape as you swipe between photos.

### Fixed

- When a recording ends, you can still seek or save it. Press `Ctrl+Space` to replay it from the start.

## [0.96.0] - 2026-12-13

### Added

- Open a photo in a quoted post to browse the whole set. Press `M` to do this from the keyboard when the selected note has no photos of its own.

### Changed

- Open a conversation to read the full quotes in the selected post. Photos, videos and audio appear in the order the author shared them. Press `C` to group the photos in a carousel.

## [0.95.0] - 2026-12-13

### Changed

- The opening post keeps its full width when you open a reply. A line runs from its reply icon to the next avatar.
- Posts now shows three dots under the last note in a thread preview. Press `.` there to open the conversation, even if Feather has only two notes cached.

### Fixed

- A repost could separate a reply from the author’s earlier note in a thread preview.
- In narrow windows, large counts could push the zap button offscreen. The actions now wrap onto a second line when needed.

## [0.94.0] - 2026-12-13

### Added

- Choose a WebVTT subtitle track on HLS recordings and live streams with `Shift+C`. Press `C` to cycle through languages or turn subtitles off. If a subtitle file fails to load, the video keeps playing.

## [0.93.0] - 2026-12-13

### Added

- Press `A` in fullscreen to choose a separate HLS soundtrack on Linux. Recordings keep your place and live streams pick up near the live edge. Press `Shift+S` to cancel a switch.
- Feather caches each unencrypted recording with its selected soundtrack. Switching back can reuse the file.

## [0.92.0] - 2026-12-13

### Added

- Press `Ctrl+Shift+M` to open a compact player for audio or fullscreen video. Skip back 10 seconds, jump ahead 30 seconds in audio or 10 in video, change speed or return to the post.
- On Linux, run `feather-desktop --player` from another workspace. Add `toggle`, `back`, `forward`, `speed` or `stop` to control playback without opening a window.

## [0.91.0] - 2026-12-13

### Added

- In fullscreen video, press `A` to choose an audio track, `Shift+C` for subtitles or `Shift+X` for playback speed. Press `Enter` to apply the choice.

### Changed

- Play, pause and ten-second skips sit in the center of the video. Close is at the top left. Click the picture or press `H` to hide the controls, even while paused.
- Keyboard and pointer controls now show the same feedback for volume and seeking.

### Fixed

- A stationary pointer could keep the controls on screen while the video played.

## [0.90.0] - 2026-12-13

### Added

- Feather asks the desktop to keep the screen awake while you watch a fullscreen video. Pause, switch windows or leave fullscreen to let the screen dim and lock as usual.

## [0.89.0] - 2026-12-13

### Changed

- Feather can play and save clips up to 512 MiB. The previous limit was 256 MiB.
- The fullscreen player shows progress while it prepares a video for saving, copying or opening in another app. Press `Shift+S` to cancel and keep watching.
- If temporary video storage fills up, Feather tells you how to save the file directly to your Videos folder.

## [0.88.0] - 2026-12-13

### Added

- Public bookmarks can now link to events Feather can’t display. Rows marked **Open in browser** open on njump.to when you select them and press `Enter`.
- A bookmark pointing to another public list shows the list title. Open it to see its public entries.

### Fixed

- Opening a bookmark from the source list now keeps its relay hint. Feather ignores Damus and invalid hints.

## [0.87.0] - 2026-12-13

### Changed

- Public bookmarks and people lists now show one entry per row. Use `J` and `K` to move through them. Press `Enter` to open a post or profile and `Shift+Enter` to see the source list.
- Bookmarks show a preview of the post. If a post is missing, Feather can ask the relay listed alongside that bookmark.

### Fixed

- Embedded articles showed the cover twice.

## [0.86.0] - 2026-12-13

### Added

- Reposts, reactions, zap comments and attestations show a clickable card when the original post is missing. Press `O` to open it. On a repost, `Enter`, `L` and `→` also work.
- Feather can use the relay named in a repost to look up that specific post. When several people repost it, Feather takes the hint from the newest repost.

## [0.85.0] - 2026-12-13

### Added

- You can open missing quotes from a profile bio, article, issue or app description. They also appear in the keyboard picker.
- A quoted article shows the author named in the link while Feather looks for it. After 12 seconds the spinner gives way to an article icon.

### Fixed

- Public links to unsupported Nostr event types now open on njump.to when you click them in a note, bio or article. They leave all quote slots available for posts Feather can display.

## [0.84.0] - 2026-12-13

### Added

- Search, Notifications, Posts, Photos and Videos now show sign-in prompts when you’re logged out. Click the feather or press `N` to connect your signer. The tabs stay empty until you sign in.

### Fixed

- The compose feather now appears on your own profile.
- Pressing `N` on someone else’s Photos tab opens a photo draft with their @mention in the caption. Reopening the draft keeps a single copy of the mention.

## [0.83.0] - 2026-12-13

### Changed

- The reply editor shows the same author, excerpt and media icon you see in Replies. A photo’s caption appears without the image URL.
- Attaching a file gives the reply editor more room. In short windows the thumbnail shrinks so you can still see what you’re typing.

### Fixed

- Pressing `Ctrl+Enter` before a draft is ready to send no longer inserts a blank line. Pressing `Ctrl+N` while writing leaves your draft in place.

## [0.82.0] - 2026-12-13

### Added

- Replies show the original author and a short excerpt. An icon marks photos, videos, audio, articles and highlights. Click the preview or press `Alt+Up` to open the post.

### Fixed

- Comments on web pages now appear in Replies. When the author includes an HTTPS link to the page, you can open it in your browser.

## [0.81.0] - 2026-12-13

### Added

- Notes and polls now show posts quoted only in `q` tags. They appear after inline quotes in the feed and in the `Shift+O` picker.
- Click a missing quote’s short ID to open its thread.

### Fixed

- A post linked twice takes up one quote slot. Replies no longer repeat the parent as a quote.

## [0.80.0] - 2026-12-13

### Added

- Notification search finds names and quoted passages shown in previews. A magnifying glass marks an empty search. Click it to edit your query.
- Older posts that use references like `#[0]` now show the tagged profile or note. Invalid references stay as written.

### Changed

- Notifications show how long ago each event happened. Click the text or the time to open a notification. If account actions are open, the first click closes them.

### Fixed

- Long Nostr links in reactions, reposts and zap comments no longer crowd the text out of the preview. Feather looks up the author and a short excerpt before trimming the text.

## [0.79.0] - 2026-12-13

### Added

- Press `Alt+H` or click the heart on the audio player to send 🧡 to the playing post. You can keep reading another feed while you listen. Other emoji you’ve sent stay in place.

### Fixed

- Notices now appear above the audio player, leaving playback controls within reach in narrow windows.

## [0.78.0] - 2026-12-13

### Added

- Drag the share button from a thread or profile into another app to drop a web link.
- Click the button or press `Ctrl+Shift+S` to copy the link, scan a QR code or choose an email app on Linux. Feather generates the code locally. `Alt+L` still copies the link directly.

## [0.77.0] - 2026-12-13

### Added

- Select text in a poll question, attestation or quoted note and press `Ctrl+T` to translate it offline. You can also translate passages in notes quoted in a profile bio. Expand the bio with `Shift+X` first.

## [0.76.0] - 2026-12-13

### Changed

- Pull down to refresh any relay feed, profile or thread, even when there’s nothing to scroll. A blue arrow shows when to let go.
- Refreshing a thread keeps your place and leaves expanded replies open. You can keep reading while Feather checks for new replies.
- The refresh indicator clears when the relevant relays finish or after about 12 seconds. It no longer waits for unrelated lookups.

## [0.75.0] - 2026-12-13

### Changed

- The main feed selector now floats at the bottom, as it does on Android. Its icons move, grow and fade together as you switch feeds. Profile tabs stay below the bio.
- In narrow windows, Compose sits beside the selector so it leaves the note actions clear.

### Added

- Swipe left or right on a touchscreen to change feeds. Swipes inside a photo carousel only change photos.

## [0.74.0] - 2026-12-13

### Added

- Search has its own tab beside Notifications. Press `/` to find someone, then use the arrow keys and `Enter` to open their profile. Going back restores the query and selection.
- Search now flags malformed Nostr links in the field and respects your content filters before opening a Nostr pointer.

### Fixed

- Switching feeds cancels pending photo carousel updates for rows that have already closed.

## [0.73.0] - 2026-12-13

### Added

- Profile bios show names for mentions and up to three quoted posts. Press `Shift+X` to read them in place or `Ctrl+Shift+O` to open one in its own thread.

## [0.72.0] - 2026-12-13

### Added

- In Settings, you can give Feather up to two minutes after quitting to deliver signed posts, replies, reactions, reposts and their undos. The option starts off for each account. Signing out still pauses delivery.

## [0.71.0] - 2026-12-13

### Added

- Press `W` to enable quick zaps for the current session. A click on a blue bolt or a press of `Z` sends 21 sats without a review screen. Quick zaps are off by default.
- Hold the bolt or press `Ctrl+Shift+Z` to pick an amount and add a message. Posts with zap splits still open the picker.

## [0.70.0] - 2026-12-13

### Added

- On Linux, press `Alt+O` on a gallery photo or fullscreen video to choose an app. Feather opens a temporary copy and leaves your clipboard alone.

### Fixed

- Fullscreen video now receives keyboard shortcuts, including `Esc` to return to the feed and `Space` to pause.
- The toolbar returns when you switch feeds and restores its previous position when you go back.

## [0.69.0] - 2026-12-13

### Changed

- After `Ctrl+U`, you can move or delete uploaded links in notes and replies. Photo captions stay as you wrote them.
- Feather now tells you which Blossom servers failed to confirm a copy when at least one server accepted the file.
- The 8,000-character limit now includes links added at send time.

## [0.68.0] - 2026-12-13

### Added

- Press `Ctrl+U` to upload photos or videos while you write a note, reply or caption. Uploaded files are public on Blossom. The post stays in your drafts until you send it.
- Press `Esc` to cancel an upload and keep writing. Feather remembers which files already uploaded, even after you close the draft.

## [0.67.1] - 2026-12-13

### Changed

- Keyboard selection now uses the same square blue border as the photo grid. The note’s background stays unchanged.

## [0.67.0] - 2026-12-13

### Changed

- A thin blue outline and a faint tint mark the note selected with the keyboard. The old left bar looked like a quote marker.
- `V` sends 🧡 or removes your latest reaction. `T` reposts or undoes a repost. Both go straight to your signer. Use `Ctrl+Shift+V` or `Ctrl+Shift+T` to review first.
- Hold the heart or press `;` to pick from six reactions. Hold the repost icon to quote a post.
- The repost icon turns as the count updates. If your signer declines, the previous state returns.

## [0.66.0] - 2026-12-13

### Added

- Feather now plays HLS recordings and live streams with AES-128 encryption, including streams that change keys during playback. Keys stay in memory. Files you save or copy are unencrypted.

## [0.65.0] - 2026-12-13

### Added

- On Linux, Feather can now play HLS recordings and live streams that deliver sound and picture separately. It picks the default soundtrack and combines the tracks locally without re-encoding. Saved recordings include both tracks.

## [0.64.0] - 2026-12-13

### Added

- You can open and publish hashtags with emoji, including flags and joined characters. Feather also recognizes tags inside parentheses, such as `(#Madeira)`.

## [0.63.0] - 2026-12-13

### Changed

- Press `Shift+R` to review a public account report. Each reason has the same icon as on Android, and **Mute after reporting** starts checked. Clear it before sending if you want to keep seeing the account’s posts.

### Fixed

- The report menu now has a solid background even when Qt uses software rendering.

## [0.62.0] - 2026-12-13

### Added

- Japanese menus, keyboard help and post dates. You can switch languages in Omarchy while Feather is open.

### Changed

- Feather now uses your system locale when Omarchy hasn’t set a language.
- The sign-in button now says **Show QR code**. Scan the code with your signer.

## [0.61.0] - 2026-12-13

### Added

- Zap activity now shows the referenced post with replies, reposts, reactions and verified zap totals. Use the controls inside the card or press `R`, `T`, `V` or `Z` to act on that post.

### Changed

- Photos and GIFs in zap and nutzap comments now appear above the referenced post. The gallery keeps your place in the carousel and displays image descriptions when available.
- Blossom image links no longer appear twice in zap comments.

## [0.60.0] - 2026-12-13

### Added

- Select a phrase in a note or quote and choose **Mute** from the selection menu. Feather checks that the phrase appears in the original text or title.

### Changed

- Muted words now filter posts and quotes while your signer handles the request. If the change fails, Feather restores the previous filter and keeps any later changes you queued.

### Fixed

- A hidden quote no longer leaves a shortened link in the surrounding post.
- Arrow keys skip hidden actions in the text selection menu.

## [0.59.0] - 2026-12-13

### Added

- Press `Shift+←` or `Shift+→` to change photos in a carousel. Open the conversation from the gallery or photo grid and the carousel shows the photo you picked.
- Press `A` in the gallery to read the author’s image description. Screen readers can also use those descriptions in the feed, quoted posts and the photo grid.

### Changed

- Photos reserve space using the dimensions in the post until the image loads. Carousel dots and rounded corners now match Android more closely.

## [0.58.0] - 2026-12-13

### Changed

- Posts can show several videos and audio clips alongside photos and quotes, in the order the author mentioned them. In carousel mode, the photos share the first picture’s spot.
- Quoted posts show their first attachment, even when a photo comes later.
- Playback shortcuts follow the clip closest to the middle of the feed in the selected post.

## [0.57.0] - 2026-12-13

### Added

- Press `Ctrl+M` to preview draft attachments and use the arrow keys to switch files. Photos support zoom and pan. Videos have sound, a seek bar and playback controls.
- Direct HTTPS image and video links in notes and replies now have preview tiles. Feather waits until you open a linked preview before fetching it.

### Changed

- The attachment strip now sits below the text in notes and replies. Photo posts still show pictures above the caption.
- Press `Delete` in the preview to remove a file from the draft or all exact matches of a pasted link. Local files stay on disk.

## [0.56.0] - 2026-12-13

### Added

- Press `P` in the gallery to open the author’s profile, or `Alt+M` for image actions. `Ctrl+C` copies the original file, `Y` copies its link and `O` opens HTTPS images in a browser.
- `Shift+S` saves the whole gallery to Pictures/Feather after you confirm the count. Press it again to stop. `R` retries a failed image.

### Changed

- Double-click or scroll to zoom at the pointer. Pan with `H J K L` or drag the photo. At normal size, drag sideways to change pictures.
- Gallery controls now follow Android’s layout. Press `D` for a black, white or gray background and `Shift+↑` or `Shift+↓` to adjust brightness inside the gallery.

## [0.55.0] - 2026-12-13

### Added

- When a link preview finds a photo or video, Feather can show it in Photos or Videos even if the URL has no file extension. Replies, quotes and poll options can reuse the same discovery.
- Feather now recognizes HLS video links from the server’s response even when the URL doesn’t end in `.m3u8`.

## [0.54.0] - 2026-12-13

### Changed

- Feather starts loading images up to six posts ahead and two back. Visible images get priority. Image hosts can see your IP address before you scroll to a post.
- Photos and poll options use recently decoded image dimensions to reserve space while they load.
- Video preloading now includes clips in quoted posts.

## [0.53.0] - 2026-12-13

### Added

- Press `Alt+M` in a thread or profile to open the new toolbar menu. Use `Alt+L` to copy a web link or `Ctrl+Shift+Y` to copy a Nostr reference or npub.
- Press `Alt+O` to choose another Nostr app. On Linux the chooser excludes Feather, even when it’s your default app.
- Article titles now appear in the toolbar. Click the title to return to the top.
- Offline translation now includes the written text of voice notes and replies.

## [0.52.0] - 2026-12-13

### Added

- A gold ring around your avatar on the main feed bar shows that your wallet is connected. Hold the avatar to open notifications.
- Feather now saves small profile pictures in the image cache and checks for updates each week. The last cached picture stays visible while you’re offline.

### Fixed

- Wide and tall profile pictures now crop to the center before resizing. Avatars stay round in poll results and when Qt uses software rendering.

## [0.51.0] - 2026-12-13

### Added

- Opening a profile now checks all the author’s usable write relays, four at a time. Switching windows pauses the remaining work.

### Fixed

- A busy timeline could hide tabs for less frequent posts. Feather now asks for each type separately and checks for apps and issues from any profile tab.
- Scrolling back on a profile checks the author’s relays for older posts even when a cached page is ready.

## [0.50.0] - 2026-12-13

### Added

- Press `Shift+Home` anywhere in a conversation to return to the post you opened.

### Fixed

- Going back to a thread keeps your place even if you made the window taller while reading a profile.
- When a missing parent arrives, Feather keeps the next visible reply in place. It now waits up to 15 seconds for missing posts, as on Android.

## [0.49.0] - 2026-12-13

### Added

- Press `Alt+D` to check the reader’s relay connections and see why a view is empty. Press `Enter` on an unavailable post to see what Feather checked.
- You can select text or press `Y` to copy reader details and Linux crash notices.

### Changed

- Cache warnings now say whether Feather couldn’t open, read or save the timeline, or the file exceeded the size limit.

## [0.48.0] - 2026-12-13

### Added

- Highlights show the reader’s comment, the passage in context and a linked credit. Press `O` to open the source or `Alt+P` to visit the original author.
- Press `Ctrl+0` to browse project cards. Open the project website with `Enter` or read its issues with `I`.

### Fixed

- Feather now marks repeated passages and matches across Markdown formatting and differences in spacing. Long previews start near the first match. Unrelated context no longer hides the excerpt.

## [0.47.0] - 2026-12-13

### Added

- Apps now use compact cards. Open a listing to see screenshots, the full description, website and source links. Press `Alt+Z`, `Alt+W` or `Alt+G` to open Zapstore, the website or the repository.
- You can react to an app or zap its publisher while viewing screenshots.

### Fixed

- App discussions now include older comments that reference only the app address. Feather checks Zapstore for missing parents, replies, reactions and public zap receipts.
- Public replies and reactions in app discussions can reach Zapstore even if all four regular relay slots are full.

## [0.46.0] - 2026-12-13

### Added

- Note details recognize the same 33 clients as Feather for Android. Click the name or press `Alt+A` to open one of 21 Zapstore listings in Feather. The other 12 clients open their official websites.
- Client icons ship with Feather. Showing them makes no network requests.

## [0.45.0] - 2026-12-13

### Added

- The feed and photo viewer show your reaction while you wait for your signer. A new emoji briefly grows and settles into place, as on Android. If the request fails, Feather restores the previous reaction.

## [0.44.0] - 2026-12-13

### Added

- Threads fold suspected duplicate replies behind a gray octagon. Press `Enter` to read one copy. Feather checks cached replies and skips people you follow.
- Press `.` on a folded or muted reply to see the conversation beneath it.

## [0.43.0] - 2026-12-13

### Added

- The zap picker shows who receives a split and each person’s percentage. Repeated entries for the same recipient appear together.
- Click an avatar or press `Alt+S` and use the arrow keys to select a recipient. Press `Enter` to open their profile or `↓` to return to the amount.
- Invalid splits now show a warning before you reach payment review.

## [0.42.0] - 2026-12-13

### Added

- Press `W` to see your wallet name and balance. Feather shows the name as soon as it arrives. Wallets without balance access still work.
- The lightning bolt in the feed and photo viewer shimmers while a zap is pending and pulses gold on confirmation. With reduced motion, an hourglass marks a pending zap.

### Changed

- Wallet details refresh when you open the sheet, return to Feather or finish a zap with the sheet open. Press `Ctrl+R` for another look.
- You can close the wallet while details load. Closing it cancels the lookup. Pending payments continue.

## [0.41.0] - 2026-12-13

### Added

- Open wallet setup with `W`. Use `Ctrl+R` to scan a Nostr Wallet Connect QR code or `Ctrl+O` to open a QR image. Feather checks the link locally and waits for you to choose **Connect**.
- Press `C` to switch cameras. The scanner pauses when you switch windows and closes when you press `Esc`.

### Changed

- Building Feather now requires ZXing-C++. On Omarchy, install `zxing-cpp`.

## [0.40.0] - 2026-12-13

### Added

- Feather’s first launch now walks you through signer login and choosing a feed. Press `[` or `]` to preview a tab, then `Enter` to open it. Press `Esc` to skip the introduction.
- If Feather remembers your signer, you’ll see a brief hint under the tabs when you return.

### Changed

- When notes arrive in quick succession, Feather checks for new feed tabs every five seconds. Refreshing the feed updates the tabs right away.
- The Hashtags tab appears when Feather finds a visible tagged note from the past day. Recipes can appear when someone outside your follows shares one.

## [0.39.0] - 2026-12-13

### Added

- Press `Home` or hold any main feed tab to return to the post you were reading. The tab bar comes back into view.

### Changed

- After sign-in, Feather shows up to 120 verified posts from disk while it loads the rest of the cache. When space runs low, it keeps recent home posts, reposts and their authors’ profiles first.
- The main tabs now match Android’s spacing. New tabs wait until you finish dragging or swiping before they move into place.

## [0.38.0] - 2026-12-13

### Added

- Articles, issues and app descriptions show quoted posts between paragraphs. Click a profile mention to open the profile. References inside code stay literal.
- Press `Shift+O` to choose a quote with the arrow keys or `J` and `K`. Press `Enter` to open it.
- Quotes can show an article summary, a recipe, an app, an emoji pack or a media attachment.

### Changed

- `O` opens the first quote in reading order. Feather used to sort quotes by their encoded links.
- Feather keeps the open document in memory so new relay messages can update names and quoted posts without parsing the whole article again.

## [0.37.0] - 2026-12-13

### Added

- Play a voice note inside a quote. Feather shows the title, artwork, waveform and duration when the author includes them.
- Click **1×** to choose a speed or press `Ctrl+Shift+Space` to cycle through eight speeds. Your choice follows you from a podcast to a voice note and back.
- Linux media controls now show audio artwork. You can change speed there too.

### Changed

- Drag the audio slider to preview a time. Playback jumps when you let go.
- Recordings longer than an hour show hours, minutes and seconds.

## [0.36.0] - 2026-12-13

### Added

- Open an article to see the title over its cover and photos alongside the paragraphs they illustrate. Click a photo or press `M` to open the gallery.
- Recipes show prep time, cooking time and servings under the title when the author includes them.

### Changed

- Article previews put the author and reading time above the title. Feather uses the author’s summary when available and leaves image links out of the word count.
- Headings, quotes, code and tables follow the reader’s color scheme. You can still select a passage across paragraphs.

## [0.35.0] - 2026-12-13

### Added

- Watch HLS video in the feed or press `F` for fullscreen. Feather recognizes `.m3u8` links and playlist types in the post’s media tags.
- Recordings play as segments arrive. Once the download finishes, you can seek, save the video or copy the file.
- Live streams show a **Live** label and keep recent segments in memory. Press `Ctrl+C` in fullscreen to copy the stream link.

## [0.34.0] - 2026-12-13

### Added

- Open `nostr:` links from other apps, drop them on the reader or paste them with `Ctrl+V`. Press `Esc` to return to your place.
- A link waits while you write or sign in. You can discard it on the sign-in screen.
- Feather checks content filters before opening a link. Valid pointers to unsupported event kinds open on njump.to.

### Changed

- The profile toolbar asks the desktop which app to use when you want to open a profile elsewhere.

## [0.33.0] - 2026-12-13

### Added

- Press `Ctrl+G` to add a GIF to a note, reply or photo post. Search requires a gifs.nostr.build client key. You can pick a local file without one.
- Drafts remember GIFs you picked online. Feather includes their dimensions and descriptions when you post and uses the original URL without uploading another copy.
- Animated WebP images now play in the picker and feed. They pause when you switch windows or scroll past them.

## [0.32.0] - 2026-12-13

### Added

- Select a passage and press `R` to quote it above your draft. Select text in an embedded post to reply directly to its author.
- Press `Shift+Q` to quote the whole post. Feather adds a link at the end of your draft and leaves the clipboard alone.
- Press `N` on someone else’s profile to mention them in a note.
- Hold a link or preview to copy its address. With a link focused, press `Ctrl+C`.

### Changed

- Replies open at the bottom of the window with the author’s name and a line from the post. New notes get the full window.
- Uploads show the original and final file sizes when they differ.

## [0.31.0] - 2026-12-13

### Added

- On Linux, videos, voice notes and podcasts from ordinary HTTPS links can start playing during download. Blossom links still wait for the full file to pass its hash check.
- Feather reads ahead in the feed and caches up to 4 MiB per upcoming video. If the server supports resuming, playback can pick up where the background request stopped.

### Changed

- Portrait videos use their published dimensions while loading. Feather remembers the actual shape of up to 256 clips until you switch accounts or quit.

## [0.30.0] - 2026-12-13

### Added

- In fullscreen, `C` cycles through embedded subtitles and `X` changes the playback speed. Drag to seek or adjust picture brightness and volume.
- `Ctrl+C` copies the video file from fullscreen. You can paste it into a file manager or another app.
- Linux media controls show artwork for fullscreen and unmuted videos. Playback continues when you switch windows.

### Changed

- The clip nearest the middle of the feed starts first. Neighboring clips wait on their first frame until you scroll to them or press play.

## [0.29.0] - 2026-12-13

### Added

- Up to three notices can stay on screen. Press `Alt+N` to cycle through them, `Alt+Shift+N` to pause a countdown and `Alt+C` to copy details.
- Press `Ctrl+Shift+N` to reopen a draft you just closed. Each unfollow now has its own undo arrow.

### Changed

- Failed actions name the affected note, poll, account or mute phrase. Zap warnings distinguish a failed profile lookup from a missing Lightning address and identify the affected recipient in a split.

## [0.28.0] - 2026-12-13

### Added

- Feather checks visible NIP-05 addresses against the public key each domain publishes. Press `Shift+I` on a profile or `Alt+I` on a selected person to inspect the result.
- Press `Shift+W` to open the profile’s website or `Shift+Z` to copy its Lightning address.

### Changed

- Profile headers show the NIP-05 address under the display name when available. Copy and share actions moved to the toolbar.

## [0.27.0] - 2026-12-13

### Added

- Press `Ctrl+T` to translate a note, reply, article or issue offline. Click the language icon beside its timestamp to see the original.
- Select a passage and press `Ctrl+T` to read or copy its translation in a small dialog.
- Feather asks before downloading the translator or a language model. The text stays on your device.

## [0.26.0] - 2026-12-13

### Added

- Choose **Open With → Feather** in your file manager to add photos and videos to an open reply or draft. If you’re signed out, Feather shows how many files are waiting and lets you discard them.
- Drop files on the feed, press `Ctrl+O` to choose them, or paste files with `Ctrl+V`. You can review each attachment before sending.

## [0.25.0] - 2026-12-13

### Changed

- Keep reading, reacting, reposting and voting while the wallet confirms a zap. Feather sends one request at a time to Amber.
- An hourglass marks pending actions on each note. Press `W` to see how many zaps are in progress.
- Feather now keeps up to 512 zaps per account and wallet. Only completed payments make way for new ones.

### Fixed

- Feather waits for a zap to finish before letting you check that payment, disconnect the wallet or sign out.

## [0.24.0] - 2026-12-13

### Added

- Press `Shift+V` in the feed or gallery to search 3,944 Unicode emoji by name or keyword. Browse nine categories, including skin tone variants.
- Your public emoji and the packs you’ve added appear above the grid. Type a shortcode to find a custom emoji.
- The gallery shows your latest reaction on each photo.

### Changed

- The quick reaction sheet starts with 🧡 on notes you haven’t reacted to. Press `V` to review the six suggestions and `Ctrl+Enter` to confirm.

## [0.23.0] - 2026-12-13

### Added

- Open note details with `D`, move between relays with `Alt+←` and `Alt+→`, and copy an address with `Alt+Y`.
- Feather now remembers up to twelve relays per event, up from five. It imports the delivery records in your existing cache and keeps them on this device, separately for each account.

### Fixed

- A confirmed post can clear the outbox after a restart even if the timeline no longer has a copy.

## [0.22.0] - 2026-12-13

### Added

- Press `X` or click the arrow at the end of a long note to read the rest in place. Feather remembers which notes you opened as you move through the feed.
- Press `Shift+X` on a profile to expand or collapse the bio. Links and hashtags in bios are clickable.

### Changed

- Note previews now fit 12 lines at your window width. Quotes show up to eight lines. Opening a conversation shows the full text of the selected note.
- Profile bios can show up to 2,000 characters, up from 500.

## [0.21.0] - 2026-12-13

### Added

- Open photos, videos and voice notes shared with `blossom:` links. Feather checks the file hash and tries another server if the copy doesn’t match.
- Notes with both video and audio now show controls for each.

### Fixed

- A server address inside a Blossom link no longer triggers a separate website preview.

## [0.20.0] - 2026-12-13

### Added

- Attestation cards show the issuer’s status, dates and explanation alongside a preview of the note they refer to. Press `O` to read that note.
- Press `Ctrl+8` for Attestations or `Ctrl+9` for Recipes.

### Fixed

- A note quoting the same attestation through an Attestr link and a Nostr address now shows one card. Feather opens both links without fetching the Attestr website.
- Large follow lists now use separate requests of up to 500 authors for relay lists, feeds and older posts. App and issue discovery includes everyone you follow.

## [0.19.0] - 2026-12-13

### Added

- Keep reading while Feather updates your follows and mutes. Press `Ctrl+Z` just after an unfollow to add that person back.
- Add or remove several muted words without waiting for each signer request. If one fails, later changes stay in the queue.
- Press `Enter` on a muted-word reply with an eye icon to read its cached text.
- Swipe sideways on a touchpad to change feeds. Click the feather to return to the top.

### Changed

- The toolbar follows your scroll and remembers how much was visible when you left a feed.
- List refreshes check four relays at a time. If Feather can’t confirm the latest version, it shows which relays answered.

## [0.18.0] - 2026-12-13

### Added

- Muted replies stay collapsed in conversations. Direct replies from muted accounts appear last. Press `Enter` on a row with an eye to read the cached text.
- Hold `Delete` or the red trash icon for 800 ms to request deletion of your own note, reply or photo post. If no relay confirms, hold again to resend the signed request.

### Changed

- The photo composer keeps the plus tile beside your pictures. It shows upload progress and file sizes above the caption.
- You now have up to three minutes to approve a signing request after login.

## [0.17.0] - 2026-12-13

### Added

- Open Feather’s issue tracker with `Ctrl+I`, or press `I` on an issue to browse its repository. Filter by status and press `Enter` to read the full Markdown.
- File public bug reports and feature requests from Settings or a repository. Feather saves local drafts and keeps the signed issue for retries.
- Press `Y` on an issue to copy its GitWorkshop link. Paste a GitWorkshop issue link into search to open it in Feather.
- On Linux, you can review a previous crash’s signal number and app versions before including them in a report.

## [0.16.0] - 2026-12-13

### Added

- Press `Shift+A` or right-click an avatar to show account actions. On a zap notification, the controls act on the sender.
- Press `Shift+R` to review a public NIP-56 account report. Feather asks your signer only when you send it. You can retry an unconfirmed report with the same signed event.
- Profiles now have shortcuts to copy the npub, open another Nostr app or copy a share link.

### Changed

- Muted accounts have a red indicator in search and on profiles. In the muted accounts list, hold the icon, `Space` or `Delete` for 800 ms to unmute.
- Account mutes take effect while your signer and relays process the change. Feather rolls them back if the update fails.

## [0.15.0] - 2026-12-13

### Added

- Feather keeps up to 1,000 recent notifications per account, along with the notes they refer to. Press `Ctrl+F` to search by name, address, public key or text.
- Pull down to refresh Home or Notifications. You can also select Home again at the top of the feed.

### Changed

- Scrolling past a busy note no longer drops its cached replies, reactions, reposts or zap receipts from the counts. Mutes and deletions still apply.
- Refreshing a feed keeps other relay requests open. When you open a hashtag, Feather asks for the selected tab first.

## [0.14.0] - 2026-12-13

### Added

- Press `0` for recent hashtags. On a profile, pick a tag to read that author’s posts. Inside a hashtag feed, press `0` again to see related tags.
- Press `Shift+H` to see which tags brought a post to Home. Remembered sessions can keep unlocked hashtag names in the desktop keyring until you sign out.
- Photos now has a three-column grid. Use the arrows to pick an image, `Enter` to open the gallery and `L` to read the post.

### Changed

- Home groups reposts with the original and keeps its timestamp. Press `Shift+P` to see who reposted it. Another repost won’t move a card while you read.
- `Ctrl+Tab` and `Ctrl+Shift+Tab` cycle through feeds. Each tab remembers your place.
- `Ctrl+F` opens profile search outside Notifications. Use `Ctrl+Shift+F` for cached notes.

## [0.13.0] - 2026-12-13

### Added

- Type `@` and a name in a note, reply or photo caption to find someone on Vertex. Pick a profile with the arrow keys and `Enter`. The name stays readable when you reopen the draft.
- Click a timestamp or press `Shift+T` to switch between age, local time and Bitcoin block height. Block mode looks up visible timestamps through mempool.space or mempool.emzy.de and saves the results locally.
- Notes, replies and quotes show their own custom emoji. If the image can’t load, you’ll see the shortcode.
- GIFs play in the feed, in custom emoji and in the gallery. Playback stops when you scroll past or switch away from Feather.

## [0.12.0] - 2026-12-13

### Added

- Open a conversation to see earlier notes above the one you picked. Lines between avatars connect replies. Press `.` at the dots to expand a branch or look for a missing parent.
- Posts now groups up to three notes when an author replies to themselves. These previews use cached replies.
- Feather keeps track of the last eight conversations you opened so it can rebuild them from the local cache.
- A deleted note leaves a trash icon in its place. If there’s an eye beside it, press `Enter` to show or hide the cached text.

### Fixed

- A quote could count as a reply, and nested comments could appear directly under the original post.
- Feather checks the author’s signature before hiding a deleted note. Deleting an article no longer hides a later revision at the same address.

## [0.11.0] - 2026-12-13

### Added

- Signed posts, photo posts and replies appear locally while Feather waits for a relay. An hourglass beside the timestamp shows whether Feather is sending or waiting to retry.
- The delivery queue survives restarts. It sends a parent post before its replies and resumes when you sign back in to the same account.
- Reactions and reposts show up as soon as Feather saves them. Undoing one replaces the queued action with its signed deletion request.

### Changed

- The editor stays open if Feather can’t save a signed post. A retry reuses the original signature, timestamp and proof of work.
- Feed connections close after 15 seconds in the background. Delivery can continue in two-minute windows while Feather is open. Wallet payments never enter the delivery queue.

## [0.10.0] - 2026-12-13

### Added

- Feather checks the signed relay lists of people you follow and saves them for the next launch. Threads also look for replies on the author’s read relays.
- Open a shared note, profile or article using the relay hints in its link. Copied note links can use the author’s write relays when the cache has no record of where the note came from.

### Changed

- The reader favors relays that cover several authors. It tries another route when a connection fails and waits two minutes before trying that relay again.
- Scrolling loads older notes from the cache first. A small spinner at the bottom shows when Feather is waiting for relays. Empty feeds stay quiet.

### Fixed

- Reaching the same point in a feed repeatedly no longer requests the same page. Press `Ctrl+R` to refresh and return to the newest notes.

## [0.9.0] - 2026-12-13

### Added

- See web and YouTube previews in notes, quotes and polls. Links in the middle of a sentence stay inline.
- Play podcast episodes from Fountain shares and RSS feeds. Feather checks the episode ID before choosing a recording from a feed.
- Keep listening when you switch feeds. Click the compact player’s title to return to the post, or use Linux media controls to pause and resume.
- Turn off automatic link and podcast lookups in Settings. Previews are on by default.

## [0.8.0] - 2026-12-13

### Added

- Press `D` to see a note’s zap split, reposts, reactions, zaps, relay sources and posting client.
- Press `E` or click a count to browse replies, reposts, reactions and zaps. Open a reply with `Enter` or a profile with `P`.
- See sat totals from verified public zap receipts. Feather checks the invoice and provider in the background and counts each payment hash once per note.

### Changed

- The reaction picker remembers recent and frequent emoji, including custom ones. A check mark shows which reactions you can remove.
- Copied note links and outgoing references can carry relay hints from the local cache.

## [0.7.0] - 2026-12-13

### Added

- Open Settings with `Ctrl+,`. Sync sensitive content, proof of work and notification filters with Android through your signer.
- Check media storage, set a cache limit between 128 MiB and 2 GiB or clear cached media.
- Drag the feed selector to switch categories.

### Changed

- Feather now computes proof of work before asking you to sign a post, reply or reaction. You can turn it off in Settings.
- Click your avatar to open your profile. Category icons sit below the biography and stay within reach as you scroll. Press `A` for account controls.

## [0.6.0] - 2026-12-13

### Added

- Press `W` to connect a wallet, check a pending payment or refresh your balance.
- Choose a zap amount, reuse a recent amount and add a public message. Review each recipient’s share before sending a split zap.
- Zap authors who publish a Lightning address or an encoded LNURL.

### Changed

- Feather records payments locally before sending them. If a split stops halfway, you can finish it without paying a confirmed share twice.
- Feather checks the invoice signature, amount, expiry and description hash. It requires a matching payment preimage before marking a zap paid.

## [0.5.0] - 2026-12-13

### Added

- Open reactions and podcast references from Home or a profile. Follow a reaction back to the original post with `Enter`.
- Browse public bookmarks and people lists. Open a list to navigate its entries with the arrow keys.
- View app descriptions, screenshots, links and emoji packs.
- See zap and nutzap activity, including comments and links to the posts that received them. Amounts are previews. Check your wallet for payment status.

### Changed

- Press `3` for a searchable notifications feed. Combine filters for replies, reactions, zaps, reposts and mentions.
- Profiles put replies immediately after posts, as on Android.

## [0.4.0] - 2026-12-13

### Added

- Search for people by name with `/`. Feather uses a separate connection to Vertex and checks each profile signature. Press `Ctrl+F` to search cached notes locally.
- Open `naddr` links and attestr.xyz attestation links in Feather. Refresh to see the latest version of an article and its comments.

## [0.3.0] - 2026-12-13

### Added

- Follow people and hashtags from a post, profile or hashtag page. Press `0` for posts matching your followed tags.
- Press `Ctrl+L` to manage lists. Select text in a post and press `Shift+M` to mute that phrase.
- Unlock private lists with your signer. New mutes are encrypted. Feather checks for changes made in other clients before publishing an edit.
- Hide posts marked sensitive by default. Change this setting for each account in the list sheet.

### Fixed

- Keep the top of a profile visible while its photos load.

## [0.2.0] - 2026-12-13

### Added

- Press `[` and `]` to browse the feeds Feather finds on your home timeline or a profile.
- Repost with `T` and choose an emoji with `V`. Press the same key again to review an undo request. Use `Delete` to request removal of your own note, reply or photo post.
- Attach photos and videos to a post or reply. Feather saves drafts locally and asks your signer to approve uploads.
- Vote in polls and see who voted. Feather loads votes for polls near the current post.
- Play video and voice notes. Switch between stacked photos and a carousel with `C`, then open a photo with `M` and save it with `S`.
- Read articles and recipes, browse highlights, replies, reposts, voice notes, projects, issues and attestations. Resolve addressable comments against the newest version of each post.

### Changed

- Show confirmed posts immediately. Keep poll selections and playback in place when counts change.
- Keep up to 256 MiB of photos and 768 MiB of clips per account. Clips download before playback.
- Choose up to three relays that answer a NIP-46 subscription before showing the sign-in code. Skip Damus for signing, reading and publishing.

### Fixed

- Keep the same pairing QR code for ten minutes while reconnecting to relays. Give the signer up to five minutes to confirm a new identity and 90 seconds to reconnect.

## [0.1.0] - 2026-12-13

### Added

- Open Feather from the Omarchy launcher. The Qt Quick window follows the desktop's light or dark mode.
- Pair by QR code or bunker link. Feather waits for your signer to confirm your identity before showing any notes. You can save the connection and your NWC link in the desktop keyring.
- Read your follows, photos and mentions. Open a conversation with Enter and return to the same spot with Esc. Press `?` for all shortcuts.
- Search cached notes, follow a hashtag link or open a note, nevent, npub or nprofile reference. Bookmarks stay on this device.
- See profile mentions by name and preview up to three quotes per note. Press `O` to open the first quote.
- Read reposts in the order they were shared. Feather checks the original signature separately and keeps replies and zaps attached to the original.
- Publish text notes, reply to notes and photos, and react with 🧡 through your signer. Feather uses the write relays in your signed relay list.
- See reaction counts and hide notes when their author requests deletion.
- Send 21 sats through Nostr Wallet Connect. Feather checks the invoice against the signed zap request and verifies the payment proof. It never retries a payment automatically.
- Keep a separate cache of verified events and up to 128 MiB of images per account. Each image download is limited to 8 MiB.

### Removed

- Automated tests and their dependencies. GitHub Actions now builds the app on Arch Linux.

[Unreleased]: https://github.com/dergigi/feather-desktop/compare/v0.172.0...HEAD
[0.172.0]: https://github.com/dergigi/feather-desktop/compare/v0.171.6...v0.172.0
[0.171.6]: https://github.com/dergigi/feather-desktop/compare/v0.171.5...v0.171.6
[0.171.5]: https://github.com/dergigi/feather-desktop/compare/v0.171.4...v0.171.5
[0.171.4]: https://github.com/dergigi/feather-desktop/compare/v0.171.3...v0.171.4
[0.171.3]: https://github.com/dergigi/feather-desktop/compare/v0.171.2...v0.171.3
[0.171.2]: https://github.com/dergigi/feather-desktop/compare/v0.171.1...v0.171.2
[0.171.1]: https://github.com/dergigi/feather-desktop/compare/v0.171.0...v0.171.1
[0.171.0]: https://github.com/dergigi/feather-desktop/compare/v0.170.1...v0.171.0
[0.170.1]: https://github.com/dergigi/feather-desktop/compare/v0.170.0...v0.170.1
[0.170.0]: https://github.com/dergigi/feather-desktop/compare/v0.169.0...v0.170.0
[0.169.0]: https://github.com/dergigi/feather-desktop/compare/v0.168.2...v0.169.0
[0.168.2]: https://github.com/dergigi/feather-desktop/compare/v0.168.1...v0.168.2
[0.168.1]: https://github.com/dergigi/feather-desktop/compare/v0.168.0...v0.168.1
[0.168.0]: https://github.com/dergigi/feather-desktop/compare/v0.167.2...v0.168.0
[0.167.2]: https://github.com/dergigi/feather-desktop/compare/v0.167.1...v0.167.2
[0.167.1]: https://github.com/dergigi/feather-desktop/compare/v0.167.0...v0.167.1
[0.167.0]: https://github.com/dergigi/feather-desktop/compare/v0.166.1...v0.167.0
[0.166.1]: https://github.com/dergigi/feather-desktop/compare/v0.166.0...v0.166.1
[0.166.0]: https://github.com/dergigi/feather-desktop/compare/v0.165.1...v0.166.0
[0.165.1]: https://github.com/dergigi/feather-desktop/compare/v0.165.0...v0.165.1
[0.165.0]: https://github.com/dergigi/feather-desktop/compare/v0.164.0...v0.165.0
[0.164.0]: https://github.com/dergigi/feather-desktop/compare/v0.163.0...v0.164.0
[0.163.0]: https://github.com/dergigi/feather-desktop/compare/v0.162.1...v0.163.0
[0.162.1]: https://github.com/dergigi/feather-desktop/compare/v0.162.0...v0.162.1
[0.162.0]: https://github.com/dergigi/feather-desktop/compare/v0.161.1...v0.162.0
[0.161.1]: https://github.com/dergigi/feather-desktop/compare/v0.161.0...v0.161.1
[0.161.0]: https://github.com/dergigi/feather-desktop/compare/v0.160.0...v0.161.0
[0.160.0]: https://github.com/dergigi/feather-desktop/compare/v0.159.2...v0.160.0
[0.159.2]: https://github.com/dergigi/feather-desktop/compare/v0.159.1...v0.159.2
[0.159.1]: https://github.com/dergigi/feather-desktop/compare/v0.159.0...v0.159.1
[0.159.0]: https://github.com/dergigi/feather-desktop/compare/v0.158.0...v0.159.0
[0.158.0]: https://github.com/dergigi/feather-desktop/compare/v0.157.3...v0.158.0
[0.157.3]: https://github.com/dergigi/feather-desktop/compare/v0.157.2...v0.157.3
[0.157.2]: https://github.com/dergigi/feather-desktop/compare/v0.157.1...v0.157.2
[0.157.1]: https://github.com/dergigi/feather-desktop/compare/v0.157.0...v0.157.1
[0.157.0]: https://github.com/dergigi/feather-desktop/compare/v0.156.0...v0.157.0
[0.156.0]: https://github.com/dergigi/feather-desktop/compare/v0.155.0...v0.156.0
[0.155.0]: https://github.com/dergigi/feather-desktop/compare/v0.154.0...v0.155.0
[0.154.0]: https://github.com/dergigi/feather-desktop/compare/v0.153.0...v0.154.0
[0.153.0]: https://github.com/dergigi/feather-desktop/compare/v0.152.2...v0.153.0
[0.152.2]: https://github.com/dergigi/feather-desktop/compare/v0.152.1...v0.152.2
[0.152.1]: https://github.com/dergigi/feather-desktop/compare/v0.152.0...v0.152.1
[0.152.0]: https://github.com/dergigi/feather-desktop/compare/v0.151.0...v0.152.0
[0.151.0]: https://github.com/dergigi/feather-desktop/compare/v0.150.0...v0.151.0
[0.150.0]: https://github.com/dergigi/feather-desktop/compare/v0.149.0...v0.150.0
[0.149.0]: https://github.com/dergigi/feather-desktop/compare/v0.148.0...v0.149.0
[0.148.0]: https://github.com/dergigi/feather-desktop/compare/v0.147.0...v0.148.0
[0.147.0]: https://github.com/dergigi/feather-desktop/compare/v0.146.0...v0.147.0
[0.146.0]: https://github.com/dergigi/feather-desktop/compare/v0.145.0...v0.146.0
[0.145.0]: https://github.com/dergigi/feather-desktop/compare/v0.144.0...v0.145.0
[0.144.0]: https://github.com/dergigi/feather-desktop/compare/v0.143.0...v0.144.0
[0.143.0]: https://github.com/dergigi/feather-desktop/compare/v0.142.1...v0.143.0
[0.142.1]: https://github.com/dergigi/feather-desktop/compare/v0.142.0...v0.142.1
[0.142.0]: https://github.com/dergigi/feather-desktop/compare/v0.141.2...v0.142.0
[0.141.2]: https://github.com/dergigi/feather-desktop/compare/v0.141.1...v0.141.2
[0.141.1]: https://github.com/dergigi/feather-desktop/compare/v0.141.0...v0.141.1
[0.141.0]: https://github.com/dergigi/feather-desktop/compare/v0.140.0...v0.141.0
[0.140.0]: https://github.com/dergigi/feather-desktop/compare/v0.139.0...v0.140.0
[0.139.0]: https://github.com/dergigi/feather-desktop/compare/v0.138.1...v0.139.0
[0.138.1]: https://github.com/dergigi/feather-desktop/compare/v0.138.0...v0.138.1
[0.138.0]: https://github.com/dergigi/feather-desktop/compare/v0.137.1...v0.138.0
[0.137.1]: https://github.com/dergigi/feather-desktop/compare/v0.137.0...v0.137.1
[0.137.0]: https://github.com/dergigi/feather-desktop/compare/v0.136.0...v0.137.0
[0.136.0]: https://github.com/dergigi/feather-desktop/compare/v0.135.1...v0.136.0
[0.135.1]: https://github.com/dergigi/feather-desktop/compare/v0.135.0...v0.135.1
[0.135.0]: https://github.com/dergigi/feather-desktop/compare/v0.134.2...v0.135.0
[0.134.2]: https://github.com/dergigi/feather-desktop/compare/v0.134.1...v0.134.2
[0.134.1]: https://github.com/dergigi/feather-desktop/compare/v0.134.0...v0.134.1
[0.134.0]: https://github.com/dergigi/feather-desktop/compare/v0.133.0...v0.134.0
[0.133.0]: https://github.com/dergigi/feather-desktop/compare/v0.132.2...v0.133.0
[0.132.2]: https://github.com/dergigi/feather-desktop/compare/v0.132.1...v0.132.2
[0.132.1]: https://github.com/dergigi/feather-desktop/compare/v0.132.0...v0.132.1
[0.132.0]: https://github.com/dergigi/feather-desktop/compare/v0.131.1...v0.132.0
[0.131.1]: https://github.com/dergigi/feather-desktop/compare/v0.131.0...v0.131.1
[0.131.0]: https://github.com/dergigi/feather-desktop/compare/v0.130.0...v0.131.0
[0.130.0]: https://github.com/dergigi/feather-desktop/compare/v0.129.0...v0.130.0
[0.129.0]: https://github.com/dergigi/feather-desktop/compare/v0.128.1...v0.129.0
[0.128.1]: https://github.com/dergigi/feather-desktop/compare/v0.128.0...v0.128.1
[0.128.0]: https://github.com/dergigi/feather-desktop/compare/v0.127.0...v0.128.0
[0.127.0]: https://github.com/dergigi/feather-desktop/compare/v0.126.0...v0.127.0
[0.126.0]: https://github.com/dergigi/feather-desktop/compare/v0.125.0...v0.126.0
[0.125.0]: https://github.com/dergigi/feather-desktop/compare/v0.124.3...v0.125.0
[0.124.3]: https://github.com/dergigi/feather-desktop/compare/v0.124.2...v0.124.3
[0.124.2]: https://github.com/dergigi/feather-desktop/compare/v0.124.1...v0.124.2
[0.124.1]: https://github.com/dergigi/feather-desktop/compare/v0.124.0...v0.124.1
[0.124.0]: https://github.com/dergigi/feather-desktop/compare/v0.123.0...v0.124.0
[0.123.0]: https://github.com/dergigi/feather-desktop/compare/v0.122.0...v0.123.0
[0.122.0]: https://github.com/dergigi/feather-desktop/compare/v0.121.0...v0.122.0
[0.121.0]: https://github.com/dergigi/feather-desktop/compare/v0.120.0...v0.121.0
[0.120.0]: https://github.com/dergigi/feather-desktop/compare/v0.119.0...v0.120.0
[0.119.0]: https://github.com/dergigi/feather-desktop/compare/v0.118.0...v0.119.0
[0.118.0]: https://github.com/dergigi/feather-desktop/compare/v0.117.0...v0.118.0
[0.117.0]: https://github.com/dergigi/feather-desktop/compare/v0.116.1...v0.117.0
[0.116.1]: https://github.com/dergigi/feather-desktop/compare/v0.116.0...v0.116.1
[0.116.0]: https://github.com/dergigi/feather-desktop/compare/v0.115.0...v0.116.0
[0.115.0]: https://github.com/dergigi/feather-desktop/compare/v0.114.0...v0.115.0
[0.114.0]: https://github.com/dergigi/feather-desktop/compare/v0.113.0...v0.114.0
[0.113.0]: https://github.com/dergigi/feather-desktop/compare/v0.112.4...v0.113.0
[0.112.4]: https://github.com/dergigi/feather-desktop/compare/v0.112.3...v0.112.4
[0.112.3]: https://github.com/dergigi/feather-desktop/compare/v0.112.2...v0.112.3
[0.112.2]: https://github.com/dergigi/feather-desktop/compare/v0.112.1...v0.112.2
[0.112.1]: https://github.com/dergigi/feather-desktop/compare/v0.112.0...v0.112.1
[0.112.0]: https://github.com/dergigi/feather-desktop/compare/v0.111.12...v0.112.0
[0.111.12]: https://github.com/dergigi/feather-desktop/compare/v0.111.11...v0.111.12
[0.111.11]: https://github.com/dergigi/feather-desktop/compare/v0.111.10...v0.111.11
[0.111.10]: https://github.com/dergigi/feather-desktop/compare/v0.111.9...v0.111.10
[0.111.9]: https://github.com/dergigi/feather-desktop/compare/v0.111.8...v0.111.9
[0.111.8]: https://github.com/dergigi/feather-desktop/compare/v0.111.7...v0.111.8
[0.111.7]: https://github.com/dergigi/feather-desktop/compare/v0.111.6...v0.111.7
[0.111.6]: https://github.com/dergigi/feather-desktop/compare/v0.111.5...v0.111.6
[0.111.5]: https://github.com/dergigi/feather-desktop/compare/v0.111.4...v0.111.5
[0.111.4]: https://github.com/dergigi/feather-desktop/compare/v0.111.3...v0.111.4
[0.111.3]: https://github.com/dergigi/feather-desktop/compare/v0.111.2...v0.111.3
[0.111.2]: https://github.com/dergigi/feather-desktop/compare/v0.111.1...v0.111.2
[0.111.1]: https://github.com/dergigi/feather-desktop/compare/v0.111.0...v0.111.1
[0.111.0]: https://github.com/dergigi/feather-desktop/compare/v0.110.0...v0.111.0
[0.110.0]: https://github.com/dergigi/feather-desktop/compare/v0.109.0...v0.110.0
[0.109.0]: https://github.com/dergigi/feather-desktop/compare/v0.108.0...v0.109.0
[0.108.0]: https://github.com/dergigi/feather-desktop/compare/v0.107.0...v0.108.0
[0.107.0]: https://github.com/dergigi/feather-desktop/compare/v0.106.0...v0.107.0
[0.106.0]: https://github.com/dergigi/feather-desktop/compare/v0.105.0...v0.106.0
[0.105.0]: https://github.com/dergigi/feather-desktop/compare/v0.104.0...v0.105.0
[0.104.0]: https://github.com/dergigi/feather-desktop/compare/v0.103.0...v0.104.0
[0.103.0]: https://github.com/dergigi/feather-desktop/compare/v0.102.0...v0.103.0
[0.102.0]: https://github.com/dergigi/feather-desktop/compare/v0.101.0...v0.102.0
[0.101.0]: https://github.com/dergigi/feather-desktop/compare/v0.100.0...v0.101.0
[0.100.0]: https://github.com/dergigi/feather-desktop/compare/v0.99.0...v0.100.0
[0.99.0]: https://github.com/dergigi/feather-desktop/compare/v0.98.0...v0.99.0
[0.98.0]: https://github.com/dergigi/feather-desktop/compare/v0.97.0...v0.98.0
[0.97.0]: https://github.com/dergigi/feather-desktop/compare/v0.96.0...v0.97.0
[0.96.0]: https://github.com/dergigi/feather-desktop/compare/v0.95.0...v0.96.0
[0.95.0]: https://github.com/dergigi/feather-desktop/compare/v0.94.0...v0.95.0
[0.94.0]: https://github.com/dergigi/feather-desktop/compare/v0.93.0...v0.94.0
[0.93.0]: https://github.com/dergigi/feather-desktop/compare/v0.92.0...v0.93.0
[0.92.0]: https://github.com/dergigi/feather-desktop/compare/v0.91.0...v0.92.0
[0.91.0]: https://github.com/dergigi/feather-desktop/compare/v0.90.0...v0.91.0
[0.90.0]: https://github.com/dergigi/feather-desktop/compare/v0.89.0...v0.90.0
[0.89.0]: https://github.com/dergigi/feather-desktop/compare/v0.88.0...v0.89.0
[0.88.0]: https://github.com/dergigi/feather-desktop/compare/v0.87.0...v0.88.0
[0.87.0]: https://github.com/dergigi/feather-desktop/compare/v0.86.0...v0.87.0
[0.86.0]: https://github.com/dergigi/feather-desktop/compare/v0.85.0...v0.86.0
[0.85.0]: https://github.com/dergigi/feather-desktop/compare/v0.84.0...v0.85.0
[0.84.0]: https://github.com/dergigi/feather-desktop/compare/v0.83.0...v0.84.0
[0.83.0]: https://github.com/dergigi/feather-desktop/compare/v0.82.0...v0.83.0
[0.82.0]: https://github.com/dergigi/feather-desktop/compare/v0.81.0...v0.82.0
[0.81.0]: https://github.com/dergigi/feather-desktop/compare/v0.80.0...v0.81.0
[0.80.0]: https://github.com/dergigi/feather-desktop/compare/v0.79.0...v0.80.0
[0.79.0]: https://github.com/dergigi/feather-desktop/compare/v0.78.0...v0.79.0
[0.78.0]: https://github.com/dergigi/feather-desktop/compare/v0.77.0...v0.78.0
[0.77.0]: https://github.com/dergigi/feather-desktop/compare/v0.76.0...v0.77.0
[0.76.0]: https://github.com/dergigi/feather-desktop/compare/v0.75.0...v0.76.0
[0.75.0]: https://github.com/dergigi/feather-desktop/compare/v0.74.0...v0.75.0
[0.74.0]: https://github.com/dergigi/feather-desktop/compare/v0.73.0...v0.74.0
[0.73.0]: https://github.com/dergigi/feather-desktop/compare/v0.72.0...v0.73.0
[0.72.0]: https://github.com/dergigi/feather-desktop/compare/v0.71.0...v0.72.0
[0.71.0]: https://github.com/dergigi/feather-desktop/compare/v0.70.0...v0.71.0
[0.70.0]: https://github.com/dergigi/feather-desktop/compare/v0.69.0...v0.70.0
[0.69.0]: https://github.com/dergigi/feather-desktop/compare/v0.68.0...v0.69.0
[0.68.0]: https://github.com/dergigi/feather-desktop/compare/v0.67.1...v0.68.0
[0.67.1]: https://github.com/dergigi/feather-desktop/compare/v0.67.0...v0.67.1
[0.67.0]: https://github.com/dergigi/feather-desktop/compare/v0.66.0...v0.67.0
[0.66.0]: https://github.com/dergigi/feather-desktop/compare/v0.65.0...v0.66.0
[0.65.0]: https://github.com/dergigi/feather-desktop/compare/v0.64.0...v0.65.0
[0.64.0]: https://github.com/dergigi/feather-desktop/compare/v0.63.0...v0.64.0
[0.63.0]: https://github.com/dergigi/feather-desktop/compare/v0.62.0...v0.63.0
[0.62.0]: https://github.com/dergigi/feather-desktop/compare/v0.61.0...v0.62.0
[0.61.0]: https://github.com/dergigi/feather-desktop/compare/v0.60.0...v0.61.0
[0.60.0]: https://github.com/dergigi/feather-desktop/compare/v0.59.0...v0.60.0
[0.59.0]: https://github.com/dergigi/feather-desktop/compare/v0.58.0...v0.59.0
[0.58.0]: https://github.com/dergigi/feather-desktop/compare/v0.57.0...v0.58.0
[0.57.0]: https://github.com/dergigi/feather-desktop/compare/v0.56.0...v0.57.0
[0.56.0]: https://github.com/dergigi/feather-desktop/compare/v0.55.0...v0.56.0
[0.55.0]: https://github.com/dergigi/feather-desktop/compare/v0.54.0...v0.55.0
[0.54.0]: https://github.com/dergigi/feather-desktop/compare/v0.53.0...v0.54.0
[0.53.0]: https://github.com/dergigi/feather-desktop/compare/v0.52.0...v0.53.0
[0.52.0]: https://github.com/dergigi/feather-desktop/compare/v0.51.0...v0.52.0
[0.51.0]: https://github.com/dergigi/feather-desktop/compare/v0.50.0...v0.51.0
[0.50.0]: https://github.com/dergigi/feather-desktop/compare/v0.49.0...v0.50.0
[0.49.0]: https://github.com/dergigi/feather-desktop/compare/v0.48.0...v0.49.0
[0.48.0]: https://github.com/dergigi/feather-desktop/compare/v0.47.0...v0.48.0
[0.47.0]: https://github.com/dergigi/feather-desktop/compare/v0.46.0...v0.47.0
[0.46.0]: https://github.com/dergigi/feather-desktop/compare/v0.45.0...v0.46.0
[0.45.0]: https://github.com/dergigi/feather-desktop/compare/v0.44.0...v0.45.0
[0.44.0]: https://github.com/dergigi/feather-desktop/compare/v0.43.0...v0.44.0
[0.43.0]: https://github.com/dergigi/feather-desktop/compare/v0.42.0...v0.43.0
[0.42.0]: https://github.com/dergigi/feather-desktop/compare/v0.41.0...v0.42.0
[0.41.0]: https://github.com/dergigi/feather-desktop/compare/v0.40.0...v0.41.0
[0.40.0]: https://github.com/dergigi/feather-desktop/compare/v0.39.0...v0.40.0
[0.39.0]: https://github.com/dergigi/feather-desktop/compare/v0.38.0...v0.39.0
[0.38.0]: https://github.com/dergigi/feather-desktop/compare/v0.37.0...v0.38.0
[0.37.0]: https://github.com/dergigi/feather-desktop/compare/v0.36.0...v0.37.0
[0.36.0]: https://github.com/dergigi/feather-desktop/compare/v0.35.0...v0.36.0
[0.35.0]: https://github.com/dergigi/feather-desktop/compare/v0.34.0...v0.35.0
[0.34.0]: https://github.com/dergigi/feather-desktop/compare/v0.33.0...v0.34.0
[0.33.0]: https://github.com/dergigi/feather-desktop/compare/v0.32.0...v0.33.0
[0.32.0]: https://github.com/dergigi/feather-desktop/compare/v0.31.0...v0.32.0
[0.31.0]: https://github.com/dergigi/feather-desktop/compare/v0.30.0...v0.31.0
[0.30.0]: https://github.com/dergigi/feather-desktop/compare/v0.29.0...v0.30.0
[0.29.0]: https://github.com/dergigi/feather-desktop/compare/v0.28.0...v0.29.0
[0.28.0]: https://github.com/dergigi/feather-desktop/compare/v0.27.0...v0.28.0
[0.27.0]: https://github.com/dergigi/feather-desktop/compare/v0.26.0...v0.27.0
[0.26.0]: https://github.com/dergigi/feather-desktop/compare/v0.25.0...v0.26.0
[0.25.0]: https://github.com/dergigi/feather-desktop/compare/v0.24.0...v0.25.0
[0.24.0]: https://github.com/dergigi/feather-desktop/compare/v0.23.0...v0.24.0
[0.23.0]: https://github.com/dergigi/feather-desktop/compare/v0.22.0...v0.23.0
[0.22.0]: https://github.com/dergigi/feather-desktop/compare/v0.21.0...v0.22.0
[0.21.0]: https://github.com/dergigi/feather-desktop/compare/v0.20.0...v0.21.0
[0.20.0]: https://github.com/dergigi/feather-desktop/compare/v0.19.0...v0.20.0
[0.19.0]: https://github.com/dergigi/feather-desktop/compare/v0.18.0...v0.19.0
[0.18.0]: https://github.com/dergigi/feather-desktop/compare/v0.17.0...v0.18.0
[0.17.0]: https://github.com/dergigi/feather-desktop/compare/v0.16.0...v0.17.0
[0.16.0]: https://github.com/dergigi/feather-desktop/compare/v0.15.0...v0.16.0
[0.15.0]: https://github.com/dergigi/feather-desktop/compare/v0.14.0...v0.15.0
[0.14.0]: https://github.com/dergigi/feather-desktop/compare/v0.13.0...v0.14.0
[0.13.0]: https://github.com/dergigi/feather-desktop/compare/v0.12.0...v0.13.0
[0.12.0]: https://github.com/dergigi/feather-desktop/compare/v0.11.0...v0.12.0
[0.11.0]: https://github.com/dergigi/feather-desktop/compare/v0.10.0...v0.11.0
[0.10.0]: https://github.com/dergigi/feather-desktop/compare/v0.9.0...v0.10.0
[0.9.0]: https://github.com/dergigi/feather-desktop/compare/v0.8.0...v0.9.0
[0.8.0]: https://github.com/dergigi/feather-desktop/compare/v0.7.0...v0.8.0
[0.7.0]: https://github.com/dergigi/feather-desktop/compare/v0.6.0...v0.7.0
[0.6.0]: https://github.com/dergigi/feather-desktop/compare/v0.5.0...v0.6.0
[0.5.0]: https://github.com/dergigi/feather-desktop/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/dergigi/feather-desktop/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/dergigi/feather-desktop/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/dergigi/feather-desktop/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/dergigi/feather-desktop/tree/v0.1.0
