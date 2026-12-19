# Photos and the gallery

## Browse photos

Press `2` to browse photos. Press `Alt+F` to fill the window with the grid. New arrivals go after the photos already in the expanded grid. Press `Ctrl+R` to put the newest posts first.

Feather saves square previews in your media cache as you browse. Opening or saving a photo uses the original.

The grid holds up to 600 photos at a time. As you scroll, whole posts move out of view to make room for older ones. Press `Shift+S` in the gallery to save the current set.

New photos appear in the grid without changing the order or zoom in an open gallery. Use `H J K L` or the arrow keys to pick a photo, `Enter` to open the gallery or `Shift+L` to read the post. In the gallery, `H` or `K` goes back one photo and `J` or `L` goes forward. At any zoom level, use `N` or `→` for the next photo and `Shift+N` or `←` for the previous one. Press `Enter` there to open the current photo’s conversation. Click the avatar or press `P` to visit the author. In a wide window, their profile opens beside the grid.

Press `F` on a note to open its visible video, photos or first link, in that order. Press `F` again to leave fullscreen video or close the gallery. If the note has both a video and photos, `M` takes you straight to the photos.

In carousel mode, use `Shift+←` and `Shift+→` to change photos in the feed. Press `M` to open the selected photo. The carousel keeps your place when you open the thread or go back.

Click a photo in a quoted post to browse the original author’s photos. If the selected note has no photos of its own, `M` opens the first quoted photo set. In that gallery, `Enter` opens the quoted post and `P` opens its author’s profile. Reactions and zaps go to the quoted post.

## Gallery controls

In the gallery, press `A` to read the author’s image description if they wrote one. Use `Page Up` and `Page Down` to scroll long descriptions. Press `A` again to hide it.

The gallery opens with the controls visible. Click the photo or press `Space` to hide or show them. With a screen reader, use Press on the photo to toggle controls, Increase to zoom in and Decrease to fit the picture again. Double-click to zoom in at the pointer, then drag or use `H J K L` to pan. Press `0` to fit the picture again. At normal size, drag sideways to change photos or vertically to dim the viewer. `D` cycles through black, white and gray backgrounds.

If a photo fails to load, Feather tries again after one second and once more four seconds later. Click the missing photo to open the gallery and press `R` to retry.

Feather downloads photos up to 50 MiB. It can display JPEGs up to 64 megapixels when the decoder can scale them as it reads. Other formats have a 24-megapixel limit.

## Save, share and copy

Press `S` to save the original to **Pictures/Feather**. `Shift+S` asks before saving the whole gallery. In Photos, this includes pictures from other posts. Feather fetches missing files one at a time. Press `Shift+S` again or close the gallery to stop. Files already saved stay in Pictures.

On Linux, click the share icon or press `Ctrl+Shift+S` to [share the image file](../share-image.png). You can copy it, pass it to LocalSend or open it in another app.

Press `Alt+O` to [open the photo in another app](../open-file.png). Pick an app with `J` or `K` and press `Enter`. Press `Esc` to return to the gallery. Feather gives the app a temporary copy and leaves the clipboard alone. Save your changes elsewhere if you want to keep them.

Use `Ctrl+C` to paste the original file into another app. Feather keeps a private copy in its cache and removes copies older than a day the next time you copy a photo. The folder holds up to 128 MiB. Press `Y` to copy the original image link or `O` to open the image in your browser.

For a `blossom:` link, Feather opens the HTTPS address that supplied a verified copy. It remembers that address for up to five minutes. If it only has the photo on disk, Feather downloads a copy again to check the server’s response against the hash. Moving to another photo or closing the gallery cancels a pending browser launch.

## Blossom media

Feather opens `blossom:` photos, audio and video in the feed. On Linux, audio and video can start playing before Feather finishes checking the SHA-256 hash if it knows the file size. If the check fails, playback stops. Feather checks the next copy in full before playing it.

Feather checks the hash and any size in the link before showing a photo, saving a file or confirming a draft upload. It checks cached copies again when you open them.

Feather tries servers named in the link first. If the link includes an author key, Feather can ask relays for that author’s signed server list. As a last resort it tries blossom.primal.net and cdn.satellite.earth. Each media server you contact can see your IP address and the file hash.

[Guide](README.md) · [Feather Desktop](../../README.md)
