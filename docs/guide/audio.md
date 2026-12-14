# Audio and link previews

## Voice notes and podcasts

Press `9` for [voice notes](../voice-note.png) or `Ctrl+2` for podcasts. Press `Ctrl+Space` to play or pause. You can play a quoted voice note right inside the post. When a recording ends, drag the slider to revisit a passage or press `Ctrl+Space` to play it again. When the author includes a waveform or duration, Feather shows it before you download the recording.

Click **1×** to pick a speed or press `Ctrl+Shift+Space` to cycle from 0.75× to 3×. You can choose a speed before you press play. Voice notes and podcasts share that speed until you quit or sign out.

Switch feeds and the player follows you. Click the title to return to the post. The arrows skip back 10 seconds or ahead 30. Linux media controls can also pause, resume and change speed. Other apps on the session bus can see the track title, artist and a temporary copy of the artwork.

Press `Ctrl+Shift+M` during audio or fullscreen video to open the [compact player](../mini-player.png). Press `Space` to pause or resume, `←` to go back 10 seconds, `→` to skip ahead 30 seconds in audio or 10 in video, and `X` to change speed. `Enter` takes you to the post. `Esc` closes the controls and leaves playback alone.

On Linux, run `feather-desktop --player` to bring up the controls from another workspace. Append `toggle`, `back`, `forward`, `speed` or `stop` to control playback directly. If several Feather windows are playing media, use the shortcut in the window you want.

Click the heart on the player or press `Alt+H` to ask your signer to send 🧡 to the post you’re listening to. This works even after you switch feeds. For a quoted voice note, the heart goes to the recording. The button fills in once you’ve signed a heart. Pressing it again leaves the reaction in place.

Some podcast links lack a public audio file or enough information to identify the episode.

## Link previews

Feather shows [a preview](../previews.png) where a link sits on its own line or ends a paragraph. If the site doesn’t supply a preview, the link stays clickable.

YouTube links show a play button over the thumbnail. Click it to open the video in your default web handler at the time the author linked. Right-click the card to copy the full link.

Automatic previews are on by default. Sites you scroll past can see your IP address. YouTube supplies video details. For podcasts, Feather can send public identifiers to Fountain and lookup.wherever.audio and read the show’s RSS feed. Turn off **Load link and podcast previews** in Settings to skip those requests. This setting stays on your device.

A link can point to a photo, video or recording even when its URL has no file extension. When a preview identifies the file, Feather can show it in other posts and replies too. Poll options can use the same picture. Feather won’t contact a site just to identify a poll option. Turning previews off clears these matches.

[Guide](README.md) · [Feather Desktop](../../README.md)
