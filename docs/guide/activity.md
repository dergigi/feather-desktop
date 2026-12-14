# Activity and notifications

## Note activity

Press `D` for [details under the note](../note-details.png). You can see the zap split, who reposted or reacted, and which relays accepted the note or sent Feather a copy. Click a relay to copy its address, or use `Alt+←` and `Alt+→` to move between relays and `Alt+Y` to copy the selected address.

If the author included a client name, it appears to the right of the relays. Click a recognized name or press `Alt+A` to open its Zapstore listing in Feather or its website in your browser. The author can put any name here. Feather uses [bundled names, icons and destinations](../../src/Clients.js) and leaves unfamiliar names unlinked.

Feather keeps up to 24 relay addresses per event in a local database for each account. It trims the history to the 16,384 most recent events in batches. The history can outlast the cached notes. If Feather has no record of a delivery, it leaves the relay list empty.

Copied note links, replies, quotes, reposts and reactions can include public relay hints. When Feather hasn’t seen the note arrive, those hints can come from the author’s relay list.

Press `E` or click a count to see the people behind it. Use `1` through `4` for replies, reposts, reactions and zaps. Move with `J` and `K`. Press `Enter` to read a reply or `P` to visit a profile.

Counts reflect the events Feather has found. Feather keeps a separate cache of replies, reposts, reactions and zap receipts so a busy feed won’t push them out. To check a public zap receipt, Feather contacts the recipient’s Lightning provider for its public key. The provider can see your IP address. Only verified receipts contribute to the sat total under a note. Your wallet remains the place to check a payment.

## Reactions and reposts

Press `V` or click the heart to send 🧡. If you’ve already reacted, the same action removes your latest reaction. Press `T` or click the repost icon to repost or undo a repost. Right-click the repost icon or press `Shift+Q` to quote the post instead.

**Quick actions go straight to your signer.** If it approves automatically, the action can be public immediately. For a review first, press `Ctrl+Shift+V` for reactions or `Ctrl+Shift+T` for reposts. In the reaction sheet, `Alt+1` through `Alt+6` select a suggestion. Press `Ctrl+Enter` to confirm.

Right-click the heart or press `;` in the feed or gallery to see six choices. Click one or press `1` through `6` to send it. Choosing a checked emoji removes it. Click the plus or press `Ctrl+F` for the full picker.

Press `Shift+V` to [browse all emoji](../emoji-picker.png) directly. Type an English name, keyword or custom shortcode. With the search field empty, `Ctrl+Tab` and `Ctrl+Shift+Tab` cycle through categories. Use the arrows and `Enter` to choose an emoji. Review your choice and press `Ctrl+Enter` to ask your signer.

Search runs on your computer using the [Unicode catalog](../../src/emoji/emoji-search.tsv) bundled with Feather for Android. Feather reads the public tags on your emoji list and up to 16 packs it names. Private entries stay encrypted. Custom images load through Feather’s media cache, so their hosts can see your IP address when Feather needs to download them.

The feed and photo viewer show your reaction or undo while your signer responds. If your signer declines, the previous emoji returns. An hourglass marks pending reactions and reposts. Hover over the button to see whether Feather is waiting for approval or delivering the signed event. Amber gets one request at a time. Quitting discards requests that still need approval.

Right-click a post for its actions. You can also use the Menu key.

Custom emoji come from the tags on each note. If an image fails to load, its shortcode stays in the text. GIFs play in the feed and gallery while you’re looking at them. Large GIFs or a busy screen can leave some images still.

## Notifications

Press `3` for notifications. These rows always show relative time, even if you use dates or Bitcoin blocks on posts. Toggle replies, reactions, zaps, reposts and mentions with `Alt+1` through `Alt+5`. Combine filters or press `Alt+0` to clear them.

Press `Ctrl+F` to [search up to 1,000 recent notifications](../notification-search.png) on this device. Try a name, NIP-05 address, public key or phrase from a note. Search also finds names and excerpts from quoted posts in the preview. `Esc` leaves the results in place so you can move through them with `J` and `K`. Press `Enter` to open the conversation or `P` to see who sent the notification. Switch feeds and press `3` to return to the same result.

Feather keeps up to three signed posts behind each notification’s quoted excerpts in the account’s activity cache. Search can still find those excerpts offline after the posts leave the timeline. Feather checks your current filters and any known deletions before showing them.

If a zap or nutzap points to an article by address, Feather keeps the latest signed revision it has seen in the notification cache. You can search the article text and open it offline with `Enter` while that copy is available.

For a zap without a post, `Enter` opens the sender’s profile if they’re identified. Anonymous profile zaps stay in Notifications. When the original post is missing, Feather can use the relay hint on a reaction or repost to look it up. Opening a reaction to an unsupported kind sends the public note ID to njump.to in your browser.

## Public lists

Press `Ctrl+3` for public bookmarks or `Ctrl+4` for [people lists](../people.png). Both shortcuts work from the feed and on a profile. Move with `J` and `K`. Press `Enter` to open the post or profile, or `Shift+Enter` to open the list it came from.

Inside a bookmark list you’ll see author pictures and article covers. Use `↑` and `↓` to move within the list. In the Bookmarks tab, Feather can load [images and video](video.md#bookmark-media) before you scroll to them.

Feather reads up to 5,000 public entries per tab. As you scroll through bookmarks, Feather looks up missing posts and checks for newer versions of articles, even inside an open list. Your local saves are under `4`.

When a bookmark says **Open in browser**, pressing `Enter` sends its public Nostr address to [njump.to](https://njump.to/). The address can include a relay hint from the bookmark. If Feather finds the post while you’re browsing, the preview replaces the link and opens inside Feather. Zapstore apps always open inside Feather.

[Guide](README.md) · [Feather Desktop](../../README.md)
