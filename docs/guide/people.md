# People and search

## Search

[Search](../profile-search.png) is the first tab on the main feed. Press `/` to go straight there. From a thread or profile, the same key opens a search dialog. `Ctrl+F` also works, except in Notifications, where it searches your alerts.

Type or paste a name and pause for a moment. Feather sends the name to Vertex and checks the signature on each profile it gets back. The author supplies the display name and NIP-05 address. Use the arrow keys to choose a person and press `Enter` to open their profile. If you started on the Search tab, press `Esc` to return to the results with that person selected.

Press `Alt+I` to inspect the selected person’s NIP-05 address in Search, the People tab or an open list.

Press `Ctrl+Shift+F` to search notes stored on this computer. `Tab` switches between the two search fields and keeps their text separate. Either field opens a hashtag or Nostr link, including `naddr` links to articles. Paste a muted account’s `npub` or `nprofile` to open its profile. Its posts stay hidden until you unmute it.

## Profiles

Press `P` to open the author’s [profile](../profile.png). Press `Shift+W` to visit their website or `Ctrl+Alt+Z` to copy their Lightning address. The toolbar lets you copy their npub, open the profile in another Nostr app or copy a share link.

Click the avatar or banner to open it at full size. Press `Ctrl+M` on a profile to open the first picture, then use `←` and `→` to switch between the two.

Use `[` and `]` to switch profile tabs. The blue line marks the current tab. Once you scroll past the bio, switching tabs keeps the posts in view. Click the selected tab or press `G` to see the bio again.

A green check means the domain lists the profile’s public key for that name. Two checks mark a root identity such as `_@example.org`. Feather displays it as `example.org`. A warning means the claim failed verification. An info icon means Feather couldn’t check it. Click the indicator or press `Shift+I` to inspect and copy the record details.

Feather checks NIP-05 addresses on visible profile headers, search results, mention suggestions and people lists. The domain can see your IP address and the name you’re checking. Feather ignores relay suggestions in the response. It keeps up to 256 results in memory and clears them when you sign out.

## Follows and mutes

Press `Shift+F` on a post, profile or hashtag to follow or unfollow it. When you follow someone, Feather shows their name while the request is pending and confirms when your list updates. Each unfollow gets its own undo arrow. Press `Ctrl+Z` to undo the most recent one still on screen. Feather checks your current list before adding them back.

Click a hashtag like `#⭕` or `#山⛰️` to open its feed. When you write a post, Feather keeps the emoji as part of the tag.

Home shows a badge next to the timestamp when a post matches a hashtag you follow. Click the badge or press `Shift+H` to open the tag or choose among matches.

Press `0` for the most common tags in a sample of up to 600 posts from the past day. On a profile, `0` shows tags from that person’s posts, including older ones. Pick one with `Enter` to see only that author’s posts with the tag. Click the title, such as **#madeira by Theo Marín**, to open the profile. In a [hashtag feed](../hashtag.png), `0` shows tags that appear alongside the one you opened.

Press `Ctrl+L` to manage lists. Cycle through them with `Ctrl+Tab`. In Muted words, type a phrase and press `Ctrl+Enter` to add it. Keep typing to add another while your signer handles the first. In Hashtags, the same shortcut opens a review sheet.

Select text in a post or quote and press `Shift+M`, or right-click the selection and choose **Mute**. The phrase must appear in the original post or title and fit within 256 characters. For a translated phrase or a generated link label, use Muted words to enter the text you want to filter.

Your signer encrypts new mutes. A blue dot on your avatar means a list has private entries. Press `A` to unlock them. Private mutes stay in memory until you sign out. If you remember your session, unlocking private hashtags saves up to 256 names and the list ID in your desktop keyring. Feather uses them only for the same signed list. Signing out clears the saved connection and its tags. Relays can see the hashtags Feather requests, including tags from an unlocked list.

Feather queues up to 16 profile changes and 16 muted-word changes at a time. Matching posts and quotes disappear as soon as you mute a phrase, even while your signer is waiting for approval. If a change fails, Feather rolls it back and keeps later edits. Unsent changes stay in memory and disappear when you quit or sign out.

Before changing a list, Feather checks the latest version on your relays. It checks again after signing. At least two relays must finish the refresh, and one must return the latest known list. Feather asks before creating your first public follow list. If another client changed the list, review the new version before trying again. Two simultaneous edits can still conflict.

## Account actions

Press `Shift+A` or right-click an avatar to show account actions. On a post or quote you can follow or report the author. On a [notification](../notification-actions.png) or profile you can also mute the account.

While the controls are open, `Shift+F` follows or unfollows that person, `Shift+R` opens the report form and `Shift+M` toggles mute. Press `Esc` or click elsewhere in the feed to dismiss the controls.

A profile’s red mute icon shows that you’ve muted the account. Click it to reveal the controls, then click the mute button to unmute. In the Muted accounts list, select a row and hold `Space` or `Delete` for 800 ms. You can also hold the icon. If the signer or relays reject the change, Feather restores the previous state.

**Reports are public.** Press `Shift+R` to review the account and choose a reason. Add an explanation if you want to. Check which account will sign, then click Send or press `Ctrl+Enter`. **Mute after reporting** starts checked. Clear it to leave your mute list alone. Feather requests the mute only after a relay accepts the report.

You can close the form while you wait for approval. Press `Shift+R` on a post by another account to see the pending report again. The original account and reason stay fixed until the request finishes.

Feather keeps the last 32 signed reports per account on this device. If a relay doesn’t confirm delivery, send the same report again to reuse its signature. Changing the reason or explanation can create a new report.

[Guide](README.md) · [Feather Desktop](../../README.md)
