# Manual steps: interface, phone, social, store, platform and live ops

Do sections 1 to 3 before the first playtest. Sections 4 to 8 need accounts or a device. Nothing here costs money except the Play Console account, which the founder needs anyway.

None of this code has been compiled yet, because this machine has no Unreal Engine. Expect a first round of small compile fixes.

## 1. Before you compile

1. The shared settings (`DefaultEngine.ini`, `DefaultGame.ini`) are already in place.
2. Put these font files in `Game/Content/UI/Fonts/`. Both families are free under the SIL Open Font Licence, from Google Fonts: `Teko-SemiBold.ttf`, `Mukta-Regular.ttf`, `Mukta-Bold.ttf`. Until then the game shows the engine font, which may lack Devanagari.
3. Check the Android library versions in `Game/Plugins/DabdabaPlatform` against the current releases. They were written from memory: Firebase BoM 33.7.0, Crashlytics Gradle plugin 3.0.2, google-services plugin 4.4.2, Play Integrity 1.4.0, Play Age Signals 0.0.1-beta02, Google Mobile Ads 23.6.0.

## 2. Compile and run the tests

1. Build the editor target.
2. Open **Tools > Session Frontend > Automation**, tick `Dabdaba.UI`, `Dabdaba.Phone`, `Dabdaba.Social`, `Dabdaba.LiveOps` and `Dabdaba.Platform`, then **Start Tests**.
3. In a test build, open any screen with `Dabdaba.UI.Open <app>`. Other commands: `Dabdaba.UI.Look`, `Dabdaba.Phone.Open`, `Dabdaba.Phone.Notify`, `Dabdaba.Platform.Tier`, `Dabdaba.Platform.RemoteConfig`, `Dabdaba.LiveOps.Schedule`, `Dabdaba.Store.Status`, `Dabdaba.Social.FilterChat`, `Dabdaba.Social.Voice`.

## 3. Look at every screen

1. Set the viewport to 844×390 and compare the title, creator, map, phone, store, health and Kaagaz screens with `design/mockups/`.
2. Repeat with text size **Largest** and with each colour-blind mode. No text may be cut off.
3. Switch to Hindi and Hinglish. Ask a native reader to check `Game/Content/Localization/StringTables/hi/DabdabaUI.csv` and `hi-Latn/DabdabaUI.csv`.
4. The OpenStreetMap credit must be visible on the mini-map, on the Map app at every zoom, and in **Settings > Credits**. If the map is ever built with the Copernicus elevation data instead of SRTM, change `Credits.ElevationBody` in all three files.
5. The title screen shows DABDABA (`Title.Name`).

## 4. Founder settings

1. **Privacy policy.** `PrivacyPolicyUrl` is `https://example.invalid/privacy`. Publish the policy, then set the real address under **Project Settings > Dabdaba Platform**. Until then the "Read the privacy policy" button is hidden on the consent screen and in Settings. Do not release to players without it.
2. **Ads are off** (decision D-805). Leave **Include Rewarded Ads** unticked on the same settings page. After the first Android build, prove that the advertising id is really gone: run `aapt2 dump permissions <app>.apk` from the Android build tools and check that `com.google.android.gms.permission.AD_ID` is not in the list.
3. To turn ads on one day: rewrite row 16 of `legal/DATA_INVENTORY.md` and the Play forms, replace `AdMobAppId` and `RewardedAdUnitId` (Google's public sample ids now), tick the setting, build, set `DABDABA_REWARDED_ADS=on` on Nakama, then set the remote config key `ads.rewarded_enabled` to true. All of them are needed.

## 5. Firebase and Play services

1. Create the Firebase project and download `google-services.json` to `Game/Build/Android/google-services.json`. Do not commit it.
2. Turn on the Play Integrity API in the linked Google Cloud project, set `CloudProjectNumber` in Dabdaba Platform settings, and give Nakama `GOOGLE_PLAY_PACKAGE_NAME`, `GOOGLE_IAP_CLIENT_EMAIL` and `GOOGLE_IAP_PRIVATE_KEY`. Without them the app check is skipped.
3. Remote config keys the game reads include `city_address_<server id>` (the address of each city server) and `content_overrides`. Game servers read the same values from the file named in `DABDABA_REMOTE_CONFIG_FILE`.
4. On a phone, type a birth year 17 years ago. Confirm that the game refuses, that nothing was saved in Nakama, and that typing an older year straight afterwards does not get round it. Then sign in as an adult, agree to analytics, see events in Firebase DebugView, sign out and confirm they stop.

## 6. Purchases (needs a licence tester)

1. In Play Console, create the seven Gold packs, the starter pack and the season pass as in-app products, and the two VIP packs as set out in `data/tables/store.json`. The ids must match the `sku` values.
2. Add a Google account under **Settings > Licence testing**. Licence testers are not charged.
3. Install the build from the internal testing track and buy `gold_pack_10` with that account.
4. **Check what Unreal puts in `ValidationInfo`** (decision D-226). The client looks for Google's purchase token there and sends it as `purchase_token`. If the server refuses the purchase, look at the shape of the value on the device and correct the token reading in `Game/Source/Dabdaba/LiveOps/DabdabaBillingSubsystem.cpp`. Never paste the token into a chat or an issue.
5. Confirm that the Gold arrives only after Nakama answers, that a second tap during a purchase does nothing, and that **Restore purchases** brings back an interrupted purchase once.

## 7. Moderation

1. Set `DABDABA_CLIP_STORAGE_DIR` on each game server to a folder in India that only moderators can read. Clips are deleted after 30 days by the game server.
2. Set `DABDABA_FACTION_RADIO_KEY` on each game server to a long random value. It is a secret.
3. Tell moderators: **the chat excerpt in a report comes from the reporter's own phone** (`chat_log_source: "reporter_client"`). It is a claim, not proof. Check it against the server's chat history before any ban. The movement recording comes from the game server and can be trusted.
4. The clip has no voice recording, by design.

## 8. Voice

The code is ready, but voice stays off until you do these steps. Only players verified as 18 or over ever get in. It is free, but you must accept Epic's terms yourself.

1. In the Epic Developer Portal, create an organisation, a product and one deployment for each environment (test, live).
2. Create **two clients**. One for Nakama: type *Trusted Server*, with the voice feature (`createRoomToken`, `removeParticipant`) and the Connect permission to look up external accounts of any user. One for the phone: type *Peer2Peer* or *Game Client*, with Connect only.
3. Under **Identity Providers**, add **OpenID**. Type: *UserInfo endpoint*. Address: `https://<your Nakama address>/v2/rpc/voice_identity?unwrap`. Account field: `sub`. The address must be public and use HTTPS.
4. Put the server client in Nakama's secrets: `EOS_DEPLOYMENT_ID`, `EOS_CLIENT_ID`, `EOS_CLIENT_SECRET`. Restart Nakama.
5. Put the phone client in `Game/Platforms/Android/Config/AndroidEngine.ini`. Git ignores this file. Anyone can read these values out of an app, so never use the server client here:

   ```ini
   [EOSVoiceChat]
   ProductId=
   SandboxId=
   DeploymentId=
   ClientId=
   ClientSecret=
   ```

6. Compile. If `EOSShared` or `EOSSDK` is reported as an unknown module, turn on the **EOS Shared** plugin in the editor.
7. **Verify an adult.** Google Play's age signal works only in some countries and may answer nothing in India. Until it does, support checks a player and calls `srv_set_verified_adult` from the Nakama console. Decide with your lawyer what proof support may look at, and do not keep it.
8. On two phones with verified accounts, stand 3, 12 and 30 m apart and try whisper, talk and shout. Then mute one account from the moderation panel: its voice must stop within half a minute.
9. With a third account that is not verified, check that the microphone is never asked for and that the Epic portal shows no new user.

## 9. Assets to make

| What | Where |
| --- | --- |
| Title picture | `/Game/UI/Art/T_TitleArt` |
| Phone wallpapers | `/Game/UI/Wallpapers/T_<cosmetic id>` |
| 40 emote animations | Named in `data/tables/emotes.json` |
| Store and wardrobe pictures | None exist; cards show a symbol |
| Interface sounds and a sound mix for voice | None exist |
| Police stations | Give each actor the tag `Dabdaba.PoliceStation` so it shows on the map |

## 10. On real phones

1. On one phone of each tier, run **Settings > Picture > Test this phone again** and check that the chosen tier is right and play holds 30 fps.
2. Try one-thumb driving, left-handed layout, moved and swapped buttons, vibration and battery saver.
3. Take a photo with the Camera app. Check that the picture has no buttons in it.
4. Open the phone while driving near a police officer. It should count as phone use.
5. Start two history missions within a minute. The message should say to wait a minute.
