# Changelog

Changes follow [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added

- Qt Quick desktop shell with live Omarchy theme and language support and a launcher entry.
- Verify Nostr event IDs and Schnorr signatures. Read note, nevent, npub and nprofile links.
- Load the connected account’s public follows from relays. Keep a separate verified cache for each account.
- Pair with an external signer by QR code or bunker link. The signer approves posts, replies and reactions.
- Zap a note with 21 sats through Nostr Wallet Connect. Check the invoice against the signed zap request and the payment proof against the invoice.
- Read the account’s signed relay list and publish to its advertised write relays.
- Navigate the home feed, mentions, photos, profiles and conversations by keyboard. Search cached notes, open hashtag feeds and bookmark notes on this device.
- Remember the signer connection and NWC link in the desktop keyring. Reconnect only after the signer confirms the same identity.
- Open photos with M. The reader keeps up to 128 MiB of images per account and limits downloads to 8 MiB each.
- Reply to photos, see reaction counts and hide notes when their author requests deletion.
- Show reposts at the time they were shared. Verify the original separately and keep replies and zaps attached to it.
- Resolve profile mentions and preview up to three quoted notes. Press O to open the first quote.

### Removed

- Automated tests and their dependencies. GitHub Actions now builds the app on Arch Linux.
