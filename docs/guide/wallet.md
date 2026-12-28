# Wallet, invoices and zaps

## Connect a wallet

Press `W` and paste a Nostr Wallet Connect link, or use one of the two buttons below the field.

- Press `Ctrl+R` to scan a QR code with your camera. Press `C` to switch cameras or `Esc` to close the scanner. The camera pauses when you switch windows.
- Press `Ctrl+O` to open a PNG, JPEG or WebP image with a single QR code. The image can be up to 16 MiB and 16 megapixels.

Feather reads the code locally and fills the masked field. Press `Enter` or choose **Connect** to use the link. Treat the QR image like a password. Feather doesn’t save a copy or delete your original.

Press `W` to see your connected wallet. Feather asks the wallet for its name, then for the balance if the connection allows it. Closing the sheet or switching windows stops the lookup. It starts again when you return, once any zaps in progress have finished. You can also press `Ctrl+R` to refresh.

## Pay an invoice

Feather recognizes Bitcoin mainnet BOLT11 invoices in notes, with or without a `lightning:` or `nostr:` prefix. The card shows the amount when specified and the expiry in your local time. You can open a valid invoice in your Lightning wallet. Expired invoices stay visible with payment disabled.

For a fixed amount, choose **Pay** to review it with your connected wallet. Choose **Confirm** within 10 seconds to send the payment. Feather ignores a second press in the first half second. Choose **×** to cancel. Zap keys only send zaps.

If the wallet disconnects after Feather sends the request, use **Check status**. It asks your wallet what happened without paying again. Feather keeps a local payment record separate from zap history so you can check again after a restart. If your wallet can’t answer, check its payment history before paying elsewhere.

## Send a zap

**Press `Z` or click the blue bolt to send 21 sats without a confirmation screen.** This works in the feed and gallery whenever your wallet is connected.

Press `Shift+Z` or right-click the bolt for the quick menu. **Clicking an amount sends it immediately.** The shortcuts `Alt+1` through `Alt+7` send 21, 42, 69, 210, 420, 2,100 or 9,001 sats. For a split, the amount covers all recipients together.

Choose **+** (`Alt+A`) for a custom amount or the speech bubble (`Alt+M`) for a public message. `Ctrl+Shift+Z` opens the full dialog directly. Press `Ctrl+Enter` to review the addresses and amounts, then choose **Zap**.

Use the full dialog for repeat payments, your own notes or a split that includes you. If a payment is pending, check it in Wallet with `W`.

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
