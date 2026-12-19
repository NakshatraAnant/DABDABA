# Release checklist

Tick an item with `[x]` only when it is done. The data build checks this file: **Photo match** and **History chapters** cannot be ticked before their checks pass, and **Ready to release** cannot be ticked while another item is open.

## Game

- [ ] **Unreal build:** editor, Android and Linux server compile, and every `Dabdaba.*` automation test passes.
- [ ] **Frame rate:** a steady 30 fps in the evening rush with rain on one phone of each tier ([steps](docs/manual/WS-E.md)).
- [ ] **Photo match:** every one of the 12 shots passes on High and Ultra ([steps](docs/manual/M14_photo_match.md)).
- [ ] **Readable on Standard:** signs, people, vehicles and the interface are clear on a 4 GB phone in noon sun and at night.
- [ ] **Story:** the Prologue, Act 1 and both chapters can be finished on a phone, alone and with friends.

## People

- [ ] **History chapters:** each playable chapter has two historians, a community reading and a legal check ([steps](docs/manual/M12_story.md)).
- [ ] **Lawyer:** privacy policy, age check, Online Gaming Act and GST are approved in writing.
- [ ] **Languages:** native speakers checked the Hindi and Hinglish text and the blocked-word lists.
- [ ] **Names:** the trademark search found no conflict.

## Services

- [ ] **Backend:** Nakama and its database run in Mumbai, with backups, the hourly deletion job and the nightly ledger check.
- [ ] **Game servers:** city and session servers run in Mumbai, and 100 players have been tested.
- [ ] **Store:** data safety form, content rating, listing and Play Billing are approved, and one purchase was refunded.
- [ ] **Safety:** report, mute, block, bans and voice for verified 18+ players work, and moderators are on duty.
- [ ] **Credits:** OpenStreetMap, sound and asset credits show in the game.

## Decision

- [ ] **Ready to release:** the founder approves the release.
