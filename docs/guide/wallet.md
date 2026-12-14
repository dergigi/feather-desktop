# Wallet and zaps

## Connect a wallet

Press `W` and paste a Nostr Wallet Connect link, or use one of the two buttons below the field.

- Press `Ctrl+R` to scan a QR code with your camera. Press `C` to switch cameras or `Esc` to close the scanner. The camera pauses when you switch windows.
- Press `Ctrl+O` to open a PNG, JPEG or WebP image with a single QR code. The image can be up to 16 MiB and 16 megapixels.

Feather reads the code locally and fills the masked field. Press `Enter` or choose **Connect** to use the link. Treat the QR image like a password. Feather doesn’t save a copy or delete your original.

Press `W` to see your connected wallet. Feather asks the wallet for its name, then for the balance if the connection allows it. Closing the sheet or switching windows stops the lookup. It starts again when you return, once any zaps in progress have finished. You can also press `Ctrl+R` to refresh.

## Send a zap

By default, `Z` opens the amount picker. Pick a recent amount with `Alt+1` through `Alt+7`, or type the number of sats. Use `Alt+M` to add a public message. Press `Ctrl+Enter` to review the Lightning addresses and each recipient’s share. Choose **Zap** to confirm.

For one-tap zaps, press `W` and turn on [Quick zaps for this session](../quick-zaps.png). **Pressing `Z` on a note with a blue bolt or clicking that bolt sends 21 sats to the author without a review screen.** This also works in the gallery. The option turns off when you quit, log out or disconnect the wallet.

Right-click the bolt or press `Ctrl+Shift+Z` to choose another amount or write a message. Feather opens the picker for your own notes, posts with zap splits and posts it knows you’ve already zapped.

## Split zaps

If a post splits zaps, you’ll see each recipient’s avatar and percentage above the amounts. Click an avatar to open the profile, or press `Alt+S`, move with `←` and `→`, and press `Enter`. Press `↓` to return to the amount. Opening a profile closes the picker.

Feather checks the post’s signature and looks up missing profiles on your reading relays while the picker is open. Percentages are rounded to one decimal place. The review shows the exact number of whole sats for each recipient.

## Payment status and history

While the wallet answers, a glint travels across the lightning bolt in the feed and photo viewer. With reduced motion, an hourglass appears instead. When Feather confirms a zap, the bolt pulses once and turns gold. You can keep reading, react, repost or vote while you wait. Press `W` to see how many zaps are in progress. Wait for them to finish before signing out or disconnecting the wallet.

If the wallet doesn't answer, open `W` and choose **Check**. Feather asks for proof of payment and never retries a payment automatically. A wallet that can't provide proof can leave the zap unconfirmed and block another zap on that note. To finish a partial split, use the same total and message. Feather skips confirmed shares.

Feather keeps a payment record on this device for each account and wallet, even after logout. It includes note IDs, recipient keys, amounts, payment hashes and a hash of the message. It leaves out invoices, payment preimages and the message text. After 512 zaps, Feather drops the oldest completed payments to make room. It keeps unconfirmed payments and unfinished splits.

## Zap activity

Press `Ctrl+7` for [zap activity](../zap-activity.png). Photos and GIFs appear with the comment. If an image link has no file extension, Feather can show it once a link preview identifies the image. Notifications keep the original links. Press `C` to group them in a carousel or `M` to open the gallery.

When a zap references a post, Feather shows the post below the comment. Press `R` to reply, `T` to repost, `V` to react or `Z` to zap the post’s author. The author can be someone other than the person who received the original zap. Press `E` to see activity on the post. These actions become available once Feather finds the post and verifies its signature.

Zap activity shows the amount on a public invoice or the face value of a nutzap proof. Check your wallet for payment status. Feather can't redeem nutzaps.

[Guide](README.md) · [Feather Desktop](../../README.md)
