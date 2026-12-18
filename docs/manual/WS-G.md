# Manual steps: interface, phone, social, store, platform and live ops

Do sections 1 to 3 before the first playtest. Sections 4 to 8 need accounts or a device. Nothing here costs money except the Play Console account, which the founder needs anyway.

None of this code has been compiled yet, because this machine has no Unreal Engine. Expect a first round of small compile fixes.

## 1. Before you compile

1. The shared settings (`DefaultEngine.ini`, `DefaultGame.ini`) are already in place.
2. Put these font files in `Game/Content/UI/Fonts/`. Both families are free under the SIL Open Font Licence, from Google Fonts: `Teko-SemiBold.ttf`, `Mukta-Regular.ttf`, `Mukta-Bold.ttf`. Until then the game shows the engine font, which may lack Devanagari.
3. Check the Android library versions in `Game/Plugins/BharatPlatform` against the current releases. They were written from memory: Firebase BoM 33.7.0, Crashlytics Gradle plugin 3.0.2, google-services plugin 4.4.2, Play Integrity 1.4.0, Play Age Signals 0.0.1-beta02, Google Mobile Ads 23.6.0.

## 2. Compile and run the tests

1. Build the editor target.
2. Open **Tools > Session Frontend > Automation**, tick `Bharat.UI`, `Bharat.Phone`, `Bharat.Social`, `Bharat.LiveOps` and `Bharat.Platform`, then **Start Tests**.
3. In a test build, open any screen with `Bharat.UI.Open <app>`. Other commands: `Bharat.UI.Look`, `Bharat.Phone.Open`, `Bharat.Phone.Notify`, `Bharat.Platform.Tier`, `Bharat.Platform.RemoteConfig`, `Bharat.LiveOps.Schedule`, `Bharat.Store.Status`, `Bharat.Social.FilterChat`, `Bharat.Social.Voice`.

## 3. Look at every screen

1. Set the viewport to 844×390 and compare the title, creator, map, phone, store, health and Kaagaz screens with `design/mockups/`.
2. Repeat with text size **Largest** and with each colour-blind mode. No text may be cut off.
3. Switch to Hindi and Hinglish. Ask a native reader to check `Game/Content/Localization/StringTables/hi/BharatUI.csv` and `hi-Latn/BharatUI.csv`.
4. The OpenStreetMap credit must be visible on the mini-map, on the Map app at every zoom, and in **Settings > Credits**. If the map is ever built with the Copernicus elevation data instead of SRTM, change `Credits.ElevationBody` in all three files.
5. The game is named DABDABA, but the title screen still says "Project Bharat" (`Title.Name`). It changes with the pending rename (D-701).

## 4. Founder settings

1. **Privacy policy.** `PrivacyPolicyUrl` is `https://example.invalid/privacy`. Publish the policy, then set the real address under **Project Settings > Bharat Platform**. Until then the "Read the privacy policy" button is hidden on the consent screen and in Settings. Do not release to players without it.
2. **Advertising id.** Confirm row 16 of `legal/DATA_INVENTORY.md`: rewarded ads bring the Android advertising id into scope.
3. **AdMob.** The app uses Google's public sample ids. Replace `AdMobAppId` and `RewardedAdUnitId` in the same settings page before release. Keep the maximum ad rating at Teen.

## 5. Firebase and Play services

1. Create the Firebase project and download `google-services.json` to `Game/Build/Android/google-services.json`. Do not commit it.
2. Turn on the Play Integrity API in the linked Google Cloud project, set `CloudProjectNumber` in Bharat Platform settings, and give Nakama `GOOGLE_PLAY_PACKAGE_NAME`, `GOOGLE_IAP_CLIENT_EMAIL` and `GOOGLE_IAP_PRIVATE_KEY`. Without them the app check is skipped.
3. Remote config keys the game reads include `city_address_<server id>` (the address of each city server) and `content_overrides`. Game servers read the same values from the file named in `BHARAT_REMOTE_CONFIG_FILE`.
4. On a phone, sign in with a test account aged 16 or 17. Confirm in Firebase DebugView that no analytics events arrive, and that the consent screen shows no analytics or ads choice. Then sign out of an adult account and confirm events stop.

## 6. Purchases (needs a licence tester)

1. In Play Console, create the seven Gold packs, the starter pack and the season pass as in-app products, and the two VIP packs as set out in `data/tables/store.json`. The ids must match the `sku` values.
2. Add a Google account under **Settings > Licence testing**. Licence testers are not charged.
3. Install the build from the internal testing track and buy `gold_pack_10` with that account.
4. **Check what Unreal puts in `ValidationInfo`** (decision D-226). The client looks for Google's purchase token there and sends it as `purchase_token`. If the server refuses the purchase, look at the shape of the value on the device and correct the token reading in `Game/Source/Bharat/LiveOps/BharatBillingSubsystem.cpp`. Never paste the token into a chat or an issue.
5. Confirm that the Gold arrives only after Nakama answers, that a second tap during a purchase does nothing, and that **Restore purchases** brings back an interrupted purchase once.

## 7. Moderation

1. Set `BHARAT_CLIP_STORAGE_DIR` on each game server to a folder in India that only moderators can read. Clips are deleted after 30 days by the game server.
2. Set `BHARAT_FACTION_RADIO_KEY` on each game server to a long random value. It is a secret.
3. Tell moderators: **the chat excerpt in a report comes from the reporter's own phone** (`chat_log_source: "reporter_client"`). It is a claim, not proof. Check it against the server's chat history before any ban. The movement recording comes from the game server and can be trusted.
4. The clip has no voice recording, by design.

## 8. Voice

Voice is off for everyone (decision D-223), and the settings page and HUD say so. To turn it on later, three things are needed: an age check that the backend itself verifies, a backend call that issues voice room tokens, and an Epic Online Services product for the `EOSVoiceChat` plugin. Voice must stay limited to verified adults.

## 9. Assets to make

| What | Where |
| --- | --- |
| Title picture | `/Game/UI/Art/T_TitleArt` |
| Phone wallpapers | `/Game/UI/Wallpapers/T_<cosmetic id>` |
| 40 emote animations | Named in `data/tables/emotes.json` |
| Store and wardrobe pictures | None exist; cards show a symbol |
| Interface sounds and a sound mix for voice | None exist |
| Police stations | Give each actor the tag `Bharat.PoliceStation` so it shows on the map |

## 10. On real phones

1. On one phone of each tier, run **Settings > Picture > Test this phone again** and check that the chosen tier is right and play holds 30 fps.
2. Try one-thumb driving, left-handed layout, moved and swapped buttons, vibration and battery saver.
3. Take a photo with the Camera app. Check that the picture has no buttons in it.
4. Open the phone while driving near a police officer. It should count as phone use.
5. Start two history missions within a minute. The message should say to wait a minute.
