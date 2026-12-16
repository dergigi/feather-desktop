# Photos, videos and GIFs

## Attach files

Drop photos or videos anywhere on the reader, draft or reply, paste an image with `Ctrl+V` or choose files with `Ctrl+O`.

**Auto-upload is on by default.** Once your signer approves the upload, anyone with the link can see the file. You can keep writing while it uploads. Feather waits for you to send the post.

To skip an upload, drop files on **Attach only**. You can also hold `Shift` and check that the overlay says **Attach only**. To keep all new attachments local until you press `Ctrl+U` or **Send**, turn off **Auto-upload media to Blossom (public)** in Settings. Feather remembers your choice for this account on this computer.

If the file picker hides a picture or video, switch its filter to **All files**. Feather reads the file header to recognize supported media even when the name has no extension.

If you have a draft or reply open, Feather adds the files there. Otherwise it opens your note draft. You can paste or drag a picture directly from an app that offers PNG, JPEG, GIF, WebP, APNG, HEIC or AVIF data. If the app offers both an animation and a still PNG, Feather takes the animation. When you drag an image from a browser that also supplies a web address, Feather uses the image data and leaves the address out of your post.

Feather can prepare still HEIC and AVIF photos up to 50 MiB and 24 megapixels. It keeps the orientation you see in the preview and preserves transparency. If a file contains several photos, export the one you want to share first.

When a picture has no file path, Feather keeps a private copy alongside the draft. GIF, WebP and animated PNG keep their original frames. Feather stores other images as PNG and removes the copy when you send the post or close the draft after removing the picture.

Pasting an image into Search or the notification filter opens the draft and keeps the image local. Like files copied in a file manager, shared through **Open With → Feather** or restored from a draft, it waits for `Ctrl+U` or **Send**. If you’re signed out, shared files wait in memory until you connect your signer, discard them or quit.

You can queue up to 256 local files in a note or reply. The links count toward the 8,000-character limit. If Feather runs out of room, it stops uploading and keeps the remaining files in the draft. Photo posts hold up to 32 pictures. If two uploads return the same Blossom URL, Feather keeps the last copy in the strip and frees up one spot.

If a file is already on Blossom and its link won’t fit, click the copy icon on the thumbnail. You can also press `Ctrl+M`, select the uploaded file and press `Y` to copy its link, even while viewing the local original.

Video uploads include every audio and video track, even if your player only plays one. Remove any private microphone or camera tracks before dropping a recording into Feather. Feather drops subtitle tracks, chapters and container tags such as location.

## Image quality and upload settings

For screenshots and transparent pictures over 2 MiB, Feather tries lossless WebP at the original resolution. Higher bit depths stay in PNG when Feather re-encodes them. For large photos, including lossy WebP, Feather tries a JPEG up to 2,560 pixels on its longest side. If the original fits after metadata removal and is smaller, Feather uses that copy.

Feather saves local file paths with the draft. Keep each file in place until its upload finishes. You’ll need an HTTPS Blossom server in your Nostr profile’s server list.

If your profile lists two or more usable servers, open Settings with `Ctrl+,` and choose **Preferred upload server**. Feather tries that server first and mirrors the file to the others. Choose **Use profile order** to restore the default. The choice stays on this computer for this account.

Add more files during an upload and they go next. To upload just one file already in the draft, pick it again with `Ctrl+O` and choose **Upload publicly**.

The ring shows the current file’s upload percentage. In Photos, look for it in the plus tile. Click it or press `Esc` to stop uploading and keep writing. To stop uploading and close the draft, click × or press `Ctrl+W`. Pending files stay in the draft. Files already on Blossom remain public. Feather reuses their links when you send.

In notes and replies, Feather puts each uploaded link on its own line. Move the link to place the photo or video where you want it. Delete the link to drop the attachment. Photo posts keep the links out of the caption.

If one Blossom server accepts the file and others fail, Feather keeps the working link and names the servers that didn’t confirm a copy.

## Check an uploaded file

After an upload, press `B` in the preview to switch between the original and the [Blossom copy](../upload-preview.png). If you reopen a draft after moving or deleting the original, the preview starts on the Blossom copy. Opening it contacts the server that confirmed the upload unless Feather already has the file cached. Feather checks the size and SHA-256 hash before showing it.

While viewing a Blossom copy or a linked picture, press `S` to save it, `Y` to copy its link or `Ctrl+Shift+S` to share the file on Linux. Press `Shift+S` to save all linked and uploaded pictures in the draft. These actions skip local originals and videos.

If you move or replace a local file, Feather still sends the confirmed link. To use a replacement, remove the old attachment and add the new file. If you cancel while Feather is copying a file to other servers, the draft remembers which servers haven’t confirmed their copies.

**Uploaded files are public.** Closing the draft or removing a thumbnail leaves the file on Blossom.

## GIFs

Press `Ctrl+G` to add a GIF while you write or wait for an upload. Press `Esc` to close the GIF picker or attachment preview and leave the upload running. You can choose a local file with `Ctrl+O` at any time. To search online, register a client at [gifs.nostr.build](https://gifs.nostr.build/developers/) and set `GIFS_NOSTR_BUILD_API_KEY` in Feather’s launch environment. Quit and reopen Feather after setting the key.

With search enabled, opening the picker asks gifs.nostr.build for “gm”. Feather sends your search terms after a short pause. Press `↓` to enter the results, move with the arrow keys or `H J K L`, and press `Enter` to choose a GIF. Use `Ctrl+F` to search again.

Search results already have a public URL. Feather uses it directly and skips the Blossom upload. In a note or reply, delete the URL to remove the GIF. In a photo post, use the × on its thumbnail.

[Guide](README.md) · [Feather Desktop](../../README.md)
