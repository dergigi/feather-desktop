# Reading your feeds

## Columns and tabs

Widen the window to see more feeds side by side. Open a thread in one column and keep reading in another. Click a column or press `Ctrl+←` or `Ctrl+→` to move between them. The thin blue line at the top marks the active column.

In a narrow window, use the switcher at the bottom to choose [one feed](../feed.png). At 740 pixels wide, the switcher gives way to two columns. Each extra 370 pixels makes room for another feed. At 1480 pixels, you can see four feeds. Narrow the window again and the feed you’re reading stays in view.

The columns follow the same order as the switcher. New feeds appear after you finish scrolling sideways. Scroll sideways on a touchpad, hold `Shift` and turn the mouse wheel, or drag the scrollbar along the bottom. A swipe inside a photo carousel stays there, even at the last photo.

If you chose **Remember in desktop keyring**, quit with a thread open and Feather brings you back to it after your signer reconnects. Each column keeps its own history and reading position. If you use the photo carousel, the note opens on the same photo. The reading history stores the photo’s position in the note, without its URL. Feather remembers up to 64 expanded branches per thread and how far back you read, up to 255 earlier notes. Press `Esc` to return to the feed. If the post you were reading has dropped out of the cache, you may land at the top.

Feather saves this layout locally in `reading-session.json` when you quit. It includes public post and profile references, hashtags and scroll positions. Search fields reopen empty. Signing out clears the layout.

Press `Ctrl+Tab` or `Ctrl+Shift+Tab` to cycle through feeds. You can also use `[` and `]`. On a profile, these keys browse that person’s posts. New feeds appear as Feather finds articles, polls, voice notes and other posts from people you follow.

If an entire page contains no matching posts, Feather can check up to three older pages before showing an empty feed. For example, Photos can find a picture even when the latest posts are all text.

As you scroll past 600 posts, Feather drops the newest ones from view to make room for older posts. Open a thread and press `Esc` to return to the same post.

Press `Ctrl+R` or pull down from the top of a feed, profile or thread to refresh. Feeds jump to the newest notes. Threads keep your place and leave expanded replies open. You can pull down even when the feed is empty.

In a single column, drag the switcher to cross several feeds at once. If you’ve scrolled it out of sight, switching feeds brings it back for a moment. Click the selected tab or a column’s feed icon to scroll to the top.

## Return to Posts

Photos and Videos always sit next to Posts. Other tabs appear as Feather finds matching notes. Feather looks for hashtags from the past day and recipes from anyone, even if you follow nobody. It checks your reading relays and, for recipes, `pantry.zap.cooking` when a connection is free. Press `0` for Hashtags or `Ctrl+9` for Recipes.

From a main feed, press `Home` or right-click a feed icon to pick up where you left off in Posts. This also works if you left a thread open in the Posts column. Press `G` to jump to the top. Click the Posts icon at the top of the feed to refresh.

After sign-in, Feather checks the signatures and filters on recent cached posts first. You can start reading while it loads the rest of the cache and counts replies, reactions and zaps.

## Articles, quotes and reposts

Photos, clips and quotes appear below the text in the order the author mentioned them. Press `C` to group the photos at the first picture. Press it again to put each photo back in place. If several clips are visible in the selected post, playback shortcuts control the one closest to the middle of the feed.

Press `6` for articles or `Ctrl+9` for recipes. Open one with `Enter`. Click a picture in the article to see it full size, or press `M` to open the gallery. Feather loads up to 32 inline images through the media cache as you scroll. If you copy a passage that includes an image, you get its description or, if the author left that blank, its link.

The clock beside an article’s timestamp shows how long it takes to read. Feather estimates 200 words a minute using the full article. Hover over the clock for the estimate in minutes. Recipes show prep time, cooking time and servings when the author includes them.

A note can quote a post without a link in the text. Feather shows up to three quotes, with those extra posts last. If a post hasn’t arrived yet, click its short ID to open the thread. [Missing articles](../pending-quotes.png) show the author named in the link when available. After 12 seconds the spinner turns into an article icon. You can open the reference at any time.

In an open article, `J` and `K` or the down and up arrows scroll a few lines at a time. Use `Space` and `Shift+Space` or `Page Down` and `Page Up` for larger steps. At the end, `J` moves to the first reply.

Articles show [quoted posts](../article-quotes.png) where the author mentioned them. Press `O` to open the first quote, or `Shift+O` to choose one. Move with `J` and `K` or the arrow keys, then press `Enter`. The list follows the order of the text. Feather can show up to 16 quotes in an article and three in an issue or app description. Further references stay clickable.

Press `X` to expand a long note in place. Press it again to fold the note back to 12 lines. You can also click the little arrow at the end of the text. The arrow between the repost and heart buttons opens note details.

Press `Shift+X` on a profile to [expand the bio](../biography.png). Up to three quoted posts appear where the author linked them. Press `Ctrl+Shift+O` to choose one with `J` and `K`, then press `Enter`. This also works while the bio is folded.

A repost shares a card with the original note. Click the names above the card or press `Shift+P` to see who reposted it. The timestamp belongs to the original.

When the original hasn’t arrived yet, a [small card](../activity-references.png) shows its short ID or the author named in an article link. Click the card or press `O` to open it. This works in reposts, reactions, zap activity and attestations.

## Conversations

When someone replies to their own post, the Posts tab groups up to three notes in a [thread preview](../thread-preview.png). Feather uses replies it already has. Select the last note and press `.` at the three dots to open the conversation. You can also press `Enter` on any note to start there.

Press `Shift+Home` to bring the post you opened back to the top of the window. If you visit a profile or another conversation, press `Backspace` to pick up where you left off.

In [Replies](../reply-context.png), the line above a reply shows who wrote the original post and a few words from it. Click that line or press `Alt+Up` to open the post. If the reply is about a web page, Feather shows the URL and opens it in your browser only when you follow it.

Follow the [line between avatars](../conversation.png) to read one exchange. A break in the line marks another branch. Press `.` on three dots to see more replies or load earlier notes. Feather remembers the last eight conversations on this device so you can reopen them while the relays catch up. Some replies may still be missing.

A crossed-out person marks a muted account. A crossed-out speech bubble marks a muted phrase. Direct replies that match either filter appear at the end of the thread. If you see an eye, press `Enter` to read the cached text and `P` to open the author’s profile. Revealing one reply leaves your filters in place.

A gray octagon marks a suspected duplicate. Feather checks up to 320 cached posts in the conversation. It folds replies when one author posts the same text and tags at least five times. Your own replies, people you follow, replies under 60 characters and short Nostr links are exempt. Press `Enter` to read one copy as plain text or `.` to see replies beneath it. Feather leaves your mute list alone.

A gray trash icon means the author deleted a note. If you also see an eye, press `Enter` to read or hide the cached text. Feather won’t fetch a deleted note for this preview or load its media.

## Timestamps

Click a post’s timestamp or press `Shift+T` to cycle through relative age, local date and time, and Bitcoin block height. Feather remembers the format on this device. Right-click a timestamp to copy the Nostr reference.

In block mode, Feather sends visible timestamps to mempool.space. If that service is unavailable, it tries mempool.emzy.de. The date stays visible until a height arrives. Feather stores the results in a local SQLite database. The height is an estimate based on block timestamps. It doesn’t prove when the author published the note.

## Highlights

Press `7` to browse [highlights](../highlights.png). The reader’s comment appears above the line. Feather marks every matching passage in gold, even when the spacing differs. If the supplied context doesn’t contain the passage, Feather shows the excerpt on its own.

Press `Enter` for the full context or `O` to open the source. When the highlight credits an author, `Alt+P` opens that profile. `P` opens the profile of the person who shared the highlight.

## Attestations

Press `Ctrl+8` to see attestations from the people you follow and your own account. On a profile, the same shortcut shows claims issued by that person. Press `O` to open the note a claim refers to.

The [card](../attestation.png) shows what the issuer said, including any dates they supplied. A “Valid” label reflects the issuer’s opinion. Feather checks the signature but can’t tell you whether the claim is true.

An `naddr` or Attestr link follows the latest version Feather can find. An exact event link opens that version even if the issuer later revoked it.

[Guide](README.md) · [Feather Desktop](../../README.md)
