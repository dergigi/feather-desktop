# Video

## Playback controls

Videos play in every visible column, even while you work in another window. Scrolling a video out of view stops it. Press `Space` to pause or resume a visible video in the selected note. If there’s no video, `Space` opens the selected photo or scrolls down one page. Use `PgDn` to scroll past media. Feather remembers the position and volume of up to 64 clips until you quit or sign out.

Click a [video in the feed](../inline-video.png) to show or hide its timeline. Double-click the left or right side to skip ten seconds. Press `U` to toggle sound or `F` to go fullscreen, even when the timeline is hidden.

Press `F` for [fullscreen](../video.png). Click the picture or press `H` to hide or show the controls. Press `Space` to pause. Double-click the left or right side of the picture to skip back or ahead ten seconds. The arrow keys do the same.

Press `A` for the audio tracks in the file, `Shift+C` for [subtitles](../video-subtitles.png) or `Shift+X` for playback speed. Move with `J` and `K`, then press `Enter` to choose or `Esc` to go back. Switching audio tracks keeps a muted clip muted. Press `U` to hear it. You can still cycle subtitles with `C` and speed with `X`.

Drag horizontally to preview a new position, then release to seek. Drag up or down on the left to dim or brighten the picture, or on the right to adjust the clip’s volume. These controls leave your desktop settings alone.

## Fullscreen and desktop controls

While a fullscreen video is playing in the active window, Feather asks the desktop to keep the screen awake. This can delay automatic locking. Pausing, switching windows or leaving fullscreen releases the request. Inline video and audio leave the idle timer alone.

On Omarchy, Feather uses Wayland’s idle inhibition protocol. Rebuild Feather after upgrading Qt to keep native support. If the build lacks the matching Qt platform headers or the compositor lacks the protocol, Feather tries the desktop’s D-Bus screensaver service.

Fullscreen and unmuted videos stay available in Linux media controls when you switch windows. Other apps on the session bus can see the artist and a temporary copy of the artwork. Feather tries a cached thumbnail first, then a video frame, the author’s avatar and finally the Feather icon.

## Share and save

On Linux, press `Ctrl+Shift+S` in fullscreen to share the video file. Press `Alt+O` to open a temporary copy in another player or editor. Wait for the download to finish first. Live streams have no file to open.

Press `Ctrl+C` in fullscreen to copy a video file for pasting into another app. Feather keeps temporary copies for a day and removes expired files the next time you save, copy or open a video in another app. They can use up to 512 MiB or your media budget, whichever is smaller. Press `S` to keep a permanent copy in your Videos folder, even when temporary storage is full.

If the video is still downloading, Feather waits for it to finish before copying the file. The top of the player shows progress. Press `Shift+S` or click **Cancel** to stop the copy and keep watching. Leaving fullscreen also cancels a pending copy.

## What loads as you scroll

<a id="bookmark-media"></a>

For images, Feather looks six posts ahead and two back. It loads up to two images in the background. Image hosts can see your IP address before you reach a post. This includes YouTube thumbnails when link previews are on. Feather remembers the shape of recent photos and poll images so the text below them moves less as you scroll.

For video, Feather looks twelve notes ahead and two behind, including clips in quoted posts. It queues up to three videos and reads up to 4 MiB from each, two at a time. Video hosts can see your IP address before you scroll to a post. These requests stop when another window takes focus, you open a dialog or you go fullscreen.

## Streaming limits

Feather can download whole files up to 512 MiB each. HLS playback supports MPEG-TS and fragmented MP4 with up to 2,048 parts per playlist and segments up to 32 MiB. Separate soundtracks can use MPEG-TS, fragmented MP4 or packed AAC. Feather can’t play SAMPLE-AES or DRM streams.

On Linux, ordinary HTTPS videos and audio can start playing while they download if the server gives Feather the file size. When you jump ahead, Feather can fetch that part immediately if the server supports byte ranges and provides a strong ETag to identify the file. Otherwise playback waits for the download to catch up. Some formats need the whole file.

For HTTPS and Blossom recordings over 512 MiB and up to 1 TiB, Feather needs all three features from the server. It checks the size and ETag of each response. It can’t verify the whole-file hash of a Blossom recording this large. It keeps a short opening section and up to four 1 MiB chunks while you watch. Skipping ahead or replaying a section can fetch it again. These recordings play online only. Saving, copying and opening the file in another app still require a complete download of 512 MiB or less.

## Live streams and recordings

[Portrait clips](../portrait-video.png) use the width of the feed. Feather reads the dimensions from the post when available and corrects them once playback starts.

Feather plays HLS recordings and [live streams](../live-video.png) in the feed. It favors a rendition near 720p. On Linux, if the sound comes from a separate playlist, Feather selects the default track and combines it with the video using FFmpeg. Feather fetches both tracks and passes the media bytes to FFmpeg through local pipes. The playlist can point to several hosts, each of which can see your IP address. Feather skips known playlists when it preloads videos ahead of you.

If the stream offers [alternate soundtracks](../audio-tracks.png), press `A` in fullscreen, choose a track with `J` or `K`, then press `Enter`. The current track keeps playing while Feather loads your choice. Press `Shift+S` to cancel.

On Linux, Feather can switch languages at an upcoming segment boundary while the recording downloads. If you pause, the picture stays put. If the new track falls too far behind, Feather waits for the full file and switches at your current position. Live streams rejoin near the live edge.

Switching languages can download the video again. Feather checks the playlists when you switch back and reuses a matching recording if it’s still in the cache.

For [WebVTT subtitles](../hls-captions.png) on HLS recordings and live streams, press `Shift+C` and choose a language. Press `C` to cycle through tracks. Feather requests a separate subtitle playlist only when you choose it. Its host can see your IP address. Choose **Subtitles off** to stop those requests.

Feather displays WebVTT as plain text. It ignores custom styling and positioning. Separate subtitles stay in memory and don’t appear in saved video files.

Feather can play [AES-128 HLS](https://www.rfc-editor.org/rfc/rfc8216.html#section-4.3.2.4) when the playlist links to a key over HTTPS. The key server can see your IP address. Feather keeps the keys in memory. It uses a temporary file for decrypted recordings and removes it when the last player releases the clip. Saving, copying or opening the file in another app creates an unencrypted copy.

On Linux, HLS recordings can keep playing past 512 MiB. Feather keeps up to 512 MiB of the opening segments in a temporary file. After that it fetches more as you watch and drops segments the player has read. Seeking can fetch a segment again. Recordings over 512 MiB require a connection and can’t be saved, copied or opened in another app.

On Linux, you can seek through an HLS recording as it downloads. Press `←` or `→` or drag the timeline. Feather starts at the time you pick, even in the middle of a segment. Long segments can take a moment to decode. If you seek while paused, the picture updates and stays paused.

The original download continues so you can save the whole recording. A jump can fetch some parts again, especially for encrypted recordings or separate audio tracks. If a jump fails, Feather waits for the full file and resumes there.

Live streams keep a rolling buffer in memory. In fullscreen, `Ctrl+C` copies the live stream URL.

[Guide](README.md) · [Feather Desktop](../../README.md)
