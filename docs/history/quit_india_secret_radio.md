# Congress Radio, 42.34: the Quit India secret radio (Bombay, 1942)

Mission id `quit_india_radio_1942` · dataset row **H122** (Quit India Movement launch, Maharashtra, Playable mission, **Low** sensitivity, Exact location) · type **non-violent** (stealth and broadcast) · solo or co-op up to 4 · 35–45 minutes · level `/Game/Maps/History/QuitIndia1942/QuitIndia1942` with the present-day ending sub-level `QuitIndia1942_Today`.

The data source of truth is the `quit_india_radio_1942` row of `data/tables/history_missions.json`. The dialogue table below is generated from that row by `docs/history/tools/generate_history_test_data.mjs`; edit the JSON, not the table.

## 1. What the player is

**Kamla, aged twelve**: the hero's grandmother as a child, with the hero's inherited face and family mark (docs/06_Story_campaign.md). She is fictional, and so is Madhav Kulkarni, the student who brings her in. She carries parts and messages, because nobody looks twice at a child with a tiffin box. In co-op, friends play other young messengers of the same group. The real people of the Congress Radio are shown as historians record them; the player never replaces them, never changes what they did and never prevents the raid. Kamla watches it from a roof across the lane: no child is arrested, struck or hurt anywhere in the chapter. If a constable finds a part, he takes it and sends her home, and the player returns to the checkpoint.

**No player violence.** Weapons are disabled for the whole session (`ADabdabaHistoryGameMode` sets `bWeaponsEnabled = false` in every player's loadout and `UDabdabaHistorySubsystem::IsDamageAllowed` refuses every damage event in a `nonviolent` mission). The police can question, search and detain the player; the player can only talk, hide, walk away or blend into a crowd.

## 2. Historical frame (checked against standard histories)

| Fact | Used as | Source |
| --- | --- | --- |
| The AICC passed the Quit India resolution at Gowalia Tank Maidan, Bombay, on 8 August 1942; Gandhi's speech gave the mantra "Do or Die" | Act 1 | Gandhi's speech (CWMG vol. 83); Bipan Chandra et al. 1988 |
| Before dawn on 9 August the government arrested Gandhi and the Congress leadership | Act 1 | Bipan Chandra et al. 1988; Sarkar 1983 |
| On 9 August Aruna Asaf Ali hoisted the Congress flag at the maidan; police used tear gas | Act 1 | Bipan Chandra et al. 1988 |
| A group in Bombay including Usha Mehta (then 22), Vithalbhai Jhaveri, Chandrakant Jhaveri and Babubhai Khakhar ran a secret transmitter, the Congress Radio, with technical help from Nariman Printer | Acts 2–4 | Thakkar 2021 |
| It announced itself as "the Congress Radio calling on 42.34 from somewhere in India" | Act 2 | Thakkar 2021 |
| Ram Manohar Lohia and other underground leaders gave talks broadcast by the station | Act 3 | Thakkar 2021; Bipan Chandra et al. 1988 |
| The station moved between locations to avoid the police | Act 3 | Thakkar 2021 |
| The police raided the station on 12 November 1942; accounts say an arrested technician had given information | Act 4 | Thakkar 2021 |
| Usha Mehta was sentenced to four years and released in 1946 | Act 4 | Thakkar 2021 |
| The maidan is now August Kranti Maidan; 9 August is remembered there as August Kranti Din | Ending | Present-day site |

**Where historians disagree** (shown on the "What really happened" screen):

1. The **date of the first broadcast**: most accounts give 14 August 1942, some a later date in August. The mission says "mid-August".
2. **How the station was found**: accounts, including Usha Mehta's own recollections, credit information from an arrested technician. The **detection vans** in the mission are a game representation of the police's wireless monitoring; the screen says plainly that the record does not show the vans finding the station.
3. The **number of locations** the station used differs between accounts; the mission shows two.

**To confirm with the historian panel before production** (two independent reviews, docs/05): the exact buildings used and the raid address; the names of the raiding officers from the trial record (until then the officer is a labelled composite); the full list of those arrested on 12 November.

## 3. Sides

| Side | Kind | Playable | Named commanders | Motive |
| --- | --- | --- | --- | --- |
| Congress Radio volunteers (Quit India movement, Bombay) | movement | yes | Usha Mehta, Vithalbhai Jhaveri, Babubhai Khakhar | Keep people informed after the arrests and press censorship, without violence |
| Bombay Police and CID under the Government of Bombay (1942) | state force | no | Lord Linlithgow (Viceroy), Sir Roger Lumley (Governor of Bombay); raiding officers to be confirmed | Suppress the movement under wartime powers and find the transmitter |

Neither side is described by religion or community; the police are the state force of the time.

## 4. Objectives (the graph)

Each objective unlocks when everything in "Requires" is complete. The mission completes when the final objective is complete.

| Id | Kind | Objective | Target (level point / item) | Count | Requires | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| o01_reach_maidan | reach | Reach Gowalia Tank Maidan for the AICC session | `pt_maidan_crowd` | 1 | – | Night, monsoon drizzle, dense crowd |
| o02_witness_resolution | witness | Hear the resolution and Gandhi's speech | `scene_resolution` | 120 s | o01 | Player stays in the crowd; lines d03–d04 |
| o03_witness_arrests | witness | 9 August: the morning after the arrests | `scene_flag_hoisting` | 90 s | o02 | Flag hoisting and tear gas in a cutscene; the player is never harmed in gameplay |
| o04_speak_madhav | speak | Find Madhav near the tram stop | `npc_madhav` | 1 | o03 | Recruitment, d07–d09 |
| o05_gather_parts | gather | Collect four transmitter parts from three shops | `item_radio_part` ×4 (valves, crystal, coil, microphone) | 4 | o04 | Parts are hidden in a concealment item (tiffin 0.5, basket 0.6, newspaper bundle 0.4) |
| o06_carry_past_checks | stealth_avoid | Carry the parts past the police checks to the first station | `pt_station_1` | 1 | o05 | Two `ADabdabaHistoryPoliceCheck` posts on the route |
| o07_assemble | interact | Assemble the transmitter with Nariman Printer | `transmitter` | 4 parts | o06 | Each interaction installs one carried part |
| o08_first_broadcast | broadcast | First broadcast: hold 42.34 m | `transmitter` | 3 segments | o07 | Slot 60 s after activation ±45 s; no vans yet |
| o09_keep_schedule | broadcast | Keep the evening schedule while the vans listen | `transmitter` | 4 segments | o08 | Three detection vans active; switch off between segments to break their lock |
| o10_escort_recording | escort (optional) | Escort the courier with Lohia's recorded talk | courier to `pt_station_1` | 1 | o08 | Courier carries 1 contraband item, concealment 0.5 |
| o11_dismantle | interact | Dismantle and pack the transmitter | `transmitter` | 1 | o09 | Packed trunk counts as 4 contraband items, concealment 0.6 |
| o12_move_station | stealth_avoid | Move the station to its new location | `pt_station_2` | 1 | o11 | One police check, vans patrolling |
| o13_broadcast_new | broadcast | Back on air from the new station | `transmitter` | 3 segments | o12 | Vans active |
| o14_last_broadcast | broadcast | 12 November: the evening broadcast | `transmitter` | 2 segments | o13 | Vans inactive; the raid is scripted, not a fail state |
| o15_witness_raid | witness | Witness the raid | `scene_raid` | 75 s | o14 | Arrests play out as recorded; no player violence possible |
| o16_maidan_today | reach (final) | August Kranti Maidan today: reach the memorial | `pt_memorial_today` | 1 | o15 | Loads `QuitIndia1942_Today`; ends the mission |

## 5. Checkpoints

| Id | Saved after | Respawn point | Title |
| --- | --- | --- | --- |
| cp1_recruited | o04_speak_madhav | `pt_tram_stop` | Recruited |
| cp2_assembled | o07_assemble | `pt_station_1` | The transmitter |
| cp3_on_air | o08_first_broadcast | `pt_station_1` | Somewhere in India |
| cp4_new_station | o12_move_station | `pt_station_2` | A new station |
| cp5_november | o13_broadcast_new | `pt_station_2` | 12 November 1942 |

## 6. Fail states

| Id | Trigger | Consequence | Line |
| --- | --- | --- | --- |
| f_caught_with_parts | A police check searches a player who carries parts and the concealment roll fails | Restart from the last checkpoint (parts and transmitter state restored) | d16 |
| f_station_fixed_early | The detection vans fix the station before 12 November (any broadcast before o14) | Restart from the last checkpoint; the narrator says this is not what happened | d29 |
| f_missed_schedule | A broadcast does not start within its slot ±45 s | Restart from the last checkpoint | d30 |
| f_courier_taken | The escorted courier is searched with the recording | The optional objective is lost; the mission continues | d41 |

There is no fail state for violence because violence is impossible.

## 7. Mechanics (all numbers in the `mechanics` block of the data row)

**Broadcast minigame** (`HistoryMechanics.h`, `ADabdabaHistoryTransmitter`): after assembly, the transmitter goes on air; the dial starts near 41.9 m and drifts by up to 0.015 m/s while warm. The player turns the dial (server clamps to 0.05 m/s) to hold 42.34 m. Signal quality is `1 - |dial - 42.34| / 0.10`; a bulletin segment progresses only while quality ≥ 0.6, and takes 20 s of good signal. Switching off resets the continuous-on-air time.

**Detection vans** (`ADabdabaHistoryDetectionVan`): three vans take a bearing to the transmitter every 6 s while it is on air. A bearing's error starts at 12°, halves after 40 s of continuous transmission (never below 1.5°) and grows with distance (+100% per 1.5 km). Crossings of the vans' bearings give an estimate and an uncertainty; vans drive towards the estimate at 7 m/s. When the uncertainty and the miss are both under 60 m the station is fixed. Players beat the vans by keeping segments short, switching off when a lookout warns, and moving the station.

**Police checks** (`ADabdabaHistoryPoliceCheck`): each constable has an 18 m, ±55° view with line of sight. Suspicion rises with proximity, with the number of hidden parts (reduced by concealment), and 2.5× when running; each person in the crowd nearby removes 7% (up to 60%). Above 0.5 the constable questions the player (d13–d15); at 1.0 he searches. A search finds the parts unless the server's roll falls below the concealment value.

## 8. Loadouts, weather, languages

* **Volunteers:** khadi kurta and dhoti or khadi saree; no weapons; tiffin carrier, vegetable basket, newspaper bundle as concealment.
* **Police:** 1942 constable khaki (no real insignia), lathi, whistle. Non-player only.
* **Weather:** Acts 1–3 monsoon rain and overcast (August–October); Act 4 clear, dry November evening.
* **Languages:** Hindustani, Gujarati, Marathi and English as spoken; subtitles in English and Hindi.

## 9. Ending at the real site today

The final objective loads the present-day sub-level at the same coordinates (18.962, 72.810): **August Kranti Maidan**, with its memorial column, as it is today. A heritage guide says that people gather there every 9 August. Then the "What really happened" screen, the guide-licence quiz, and the return to the exact spot in the city where the player started.

## 10. Rewards

Badge "Somewhere in India", guide knowledge for August Kranti Maidan (H122), and two period cosmetics (khadi kurta set, khadi saree). Never Cash, Gold, items or weapons.

## 11. Dialogue (English with Hindi subtitles)

"Recorded" lines are the person's documented words; "Dramatised" lines are short scene lines written for the game and marked as such in the credits. Hindi subtitles need a native-speaker review before release.

<!-- dialogue:begin (generated from data/tables/history_missions.json) -->
| Id | Objective | Speaker | Spoken in | Words | English | Hindi subtitle |
| --- | --- | --- | --- | --- | --- | --- |
| d42 | o01_reach_maidan | Kamla Dadi | Hindustani | Dramatised | I was twelve. I never told anyone this, not even your father. Sit. This is my page. | मैं बारह साल की थी। यह मैंने किसी को नहीं बताया, तेरे पिता को भी नहीं। बैठ। यह मेरा पन्ना है। |
| d01 | o01_reach_maidan | Narrator | Hindustani | Dramatised | Bombay, 8 August 1942. The All India Congress Committee meets at Gowalia Tank Maidan. | बंबई, 8 अगस्त 1942। गोवालिया टैंक मैदान में अखिल भारतीय कांग्रेस कमेटी की बैठक है। |
| d02 | o01_reach_maidan | Madhav Kulkarni, student volunteer | Hindustani | Dramatised | Kamla! Does your mother know you are here? Then stay close. Half of Bombay is here tonight, and so is the CID. | कमला! तुम्हारी माँ को पता है तुम यहाँ हो? तो पास रहो। आज रात आधा बंबई यहाँ है, और सीआईडी भी। |
| d03 | o02_witness_resolution | Mohandas Karamchand Gandhi | English | Recorded | Here is a mantra, a short one, that I give you. The mantra is: 'Do or Die'. | यह एक मंत्र है, छोटा-सा, जो मैं आपको देता हूँ। मंत्र है: 'करो या मरो'। |
| d04 | o02_witness_resolution | Mohandas Karamchand Gandhi | English | Recorded | We shall either free India or die in the attempt; we shall not live to see the perpetuation of our slavery. | हम या तो भारत को आज़ाद करेंगे या इस कोशिश में मर मिटेंगे; हम अपनी गुलामी को बने रहते देखने के लिए जीवित नहीं रहेंगे। |
| d05 | o03_witness_arrests | Narrator | Hindustani | Dramatised | Before dawn on 9 August, the police arrested Gandhi and the Congress leaders across the country. | 9 अगस्त की भोर से पहले, पुलिस ने देश भर में गांधीजी और कांग्रेस के नेताओं को गिरफ़्तार कर लिया। |
| d06 | o03_witness_arrests | Narrator | Hindustani | Dramatised | That morning Aruna Asaf Ali hoisted the Congress flag at the maidan. The police fired tear gas into the crowd. | उस सुबह अरुणा आसफ़ अली ने मैदान में कांग्रेस का झंडा फहराया। पुलिस ने भीड़ पर आँसू गैस छोड़ी। |
| d07 | o04_speak_madhav | Madhav Kulkarni, student volunteer | Hindustani | Dramatised | The leaders are in jail and the papers are censored. People need to hear the truth somehow. | नेता जेल में हैं और अख़बारों पर सेंसर है। लोगों तक सच किसी तरह पहुँचना चाहिए। |
| d08 | o04_speak_madhav | Madhav Kulkarni, student volunteer | Hindustani | Dramatised | Some people are building a radio. A secret one. They need someone nobody looks at twice. | कुछ लोग एक रेडियो बना रहे हैं। एक गुप्त रेडियो। उन्हें कोई ऐसा चाहिए जिस पर कोई दूसरी नज़र न डाले। |
| d09 | o04_speak_madhav | Kamla, aged twelve (player) | Hindustani | Dramatised | Nobody looks at me once. I'll carry. But no hitting anyone. My mother walked to Dandi and she never did. | मुझ पर तो कोई पहली नज़र भी नहीं डालता। मैं ले जाऊँगी। पर किसी को मारेंगे नहीं। मेरी माँ दांडी तक चली थीं, उन्होंने कभी नहीं मारा। |
| d10 | o05_gather_parts | Usha Mehta | Hindustani | Dramatised | We need four things: valves, a crystal, a coil and a microphone. Each from a different shop, so no one sees the whole. | हमें चार चीज़ें चाहिए: वाल्व, एक क्रिस्टल, एक कॉइल और एक माइक्रोफ़ोन। हर चीज़ अलग दुकान से, ताकि कोई पूरी तस्वीर न देख सके। |
| d11 | o05_gather_parts | Vithalbhai Jhaveri | Gujarati | Dramatised | Carry nothing in your hands that a constable would want to open. Use the tiffin carrier. | हाथ में ऐसा कुछ मत रखना जिसे कोई हवलदार खोलना चाहे। टिफ़िन का डिब्बा ले जाओ। |
| d12 | o05_gather_parts | Radio repair shopkeeper | Marathi | Dramatised | Radio parts? Everyone wants radio parts this month. Take it, and you were never here. | रेडियो के पुर्ज़े? इस महीने सबको रेडियो के पुर्ज़े चाहिए। ले जाओ, और तुम यहाँ कभी आए ही नहीं। |
| d43 | o05_gather_parts | Kamla, aged twelve (player) | Hindustani | Dramatised | Valves, crystal, coil, microphone. Valves, crystal, coil, microphone. Like a skipping song. | वाल्व, क्रिस्टल, कॉइल, माइक्रोफ़ोन। वाल्व, क्रिस्टल, कॉइल, माइक्रोफ़ोन। जैसे रस्सी कूदने का गाना। |
| d13 | o06_carry_past_checks | Police constable | Marathi | Dramatised | You there. What's in the tiffin? | ऐ, तुम। टिफ़िन में क्या है? |
| d14 | o06_carry_past_checks | Kamla, aged twelve (player) | Marathi | Dramatised | Lunch for my father at the mill, havaldar-ji. | मिल में पिताजी का खाना है, हवलदार जी। |
| d15 | o06_carry_past_checks | Police constable | Marathi | Dramatised | Go on. Don't loiter here. | चलो, जाओ। यहाँ मत रुको। |
| d16 | o06_carry_past_checks | Police constable | Marathi | Dramatised | Valves? In a tiffin? Give me that. Go home, girl, before I tell your father. | वाल्व? टिफ़िन में? इधर दो। घर जाओ, बच्ची, इससे पहले कि मैं तुम्हारे पिताजी को बताऊँ। |
| d17 | o07_assemble | Nariman Abarbad Printer, radio technician | English | Dramatised | Small fingers. Good. Set the valves here. Gently. If the coil is wound wrong, nobody will hear us. | छोटी उँगलियाँ। बढ़िया। वाल्व यहाँ लगाओ। आराम से। अगर कॉइल ग़लत लपेटी गई, तो हमारी आवाज़ किसी तक नहीं पहुँचेगी। |
| d18 | o07_assemble | Nariman Abarbad Printer, radio technician | English | Dramatised | It holds. Bring it to forty-two thirty-four and keep it there. It drifts as it warms. | चल गया। इसे बयालीस दशमलव तीन चार पर लाओ और वहीं रखो। गरम होने पर यह खिसकता है। |
| d19 | o08_first_broadcast | Usha Mehta | English | Recorded | This is the Congress Radio calling on 42.34 from somewhere in India. | यह कांग्रेस रेडियो है, 42.34 पर, भारत में कहीं से बोल रहा है। |
| d20 | o08_first_broadcast | Narrator | Hindustani | Dramatised | Most accounts date the first broadcast to mid-August 1942. For three months the voice came back. | अधिकतर विवरण पहले प्रसारण को अगस्त 1942 के मध्य में रखते हैं। तीन महीने तक यह आवाज़ लौटती रही। |
| d44 | o08_first_broadcast | Kamla, aged twelve (player) | Hindustani | Dramatised | Is it going out? Can they hear us in Poona? In Delhi? | क्या आवाज़ जा रही है? पूना में सुनाई देता है? दिल्ली में? |
| d45 | o08_first_broadcast | Nariman Abarbad Printer, radio technician | English | Dramatised | Nobody can tell us that. That is what makes it brave. | यह हमें कोई नहीं बता सकता। इसीलिए तो यह हिम्मत का काम है। |
| d21 | o09_keep_schedule | Babubhai Khakhar | Gujarati | Dramatised | The police have vans listening for us. Every minute on air brings them closer. | पुलिस की गाड़ियाँ हमें सुनने के लिए घूम रही हैं। हवा में हर मिनट उन्हें और पास ले आता है। |
| d22 | o09_keep_schedule | Lookout | Marathi | Dramatised | A closed van just turned onto the main road. Two men with headphones. | एक बंद गाड़ी अभी मुख्य सड़क पर मुड़ी है। दो आदमी, कानों पर हेडफ़ोन। |
| d23 | o09_keep_schedule | Usha Mehta | Hindustani | Dramatised | Finish the bulletin, then off. Not one minute more. | बुलेटिन पूरा करो, फिर बंद। एक मिनट भी ज़्यादा नहीं। |
| d24 | o09_keep_schedule | Usha Mehta | English | Dramatised | News from across the country: strikes in the mills, students out of the colleges, arrests in every province. | देश भर से ख़बरें: मिलों में हड़ताल, कॉलेजों से बाहर निकले छात्र, हर प्रांत में गिरफ़्तारियाँ। |
| d25 | o10_escort_recording | Madhav Kulkarni, student volunteer | Hindustani | Dramatised | This is a recording of Dr Lohia's talk. If the courier is stopped, it's lost. Stay with him. | यह डॉ. लोहिया के भाषण की रिकॉर्डिंग है। अगर संदेशवाहक रोका गया, तो यह खो जाएगी। उसके साथ रहना। |
| d26 | o10_escort_recording | Narrator | Hindustani | Dramatised | Living underground, Ram Manohar Lohia gave talks that the station broadcast. | भूमिगत रहते हुए राम मनोहर लोहिया ने भाषण दिए, जिन्हें इस स्टेशन ने प्रसारित किया। |
| d27 | o11_dismantle | Vithalbhai Jhaveri | Gujarati | Dramatised | We move tonight. Take it apart, pack it in the trunk, and walk like you're carrying wedding clothes. | आज रात हम जगह बदलेंगे। इसे खोलो, संदूक में भरो, और ऐसे चलो जैसे शादी के कपड़े ले जा रहे हो। |
| d28 | o13_broadcast_new | Nariman Abarbad Printer, radio technician | English | Dramatised | New aerial, same frequency. Bring it back to 42.34. | नया एरियल, वही आवृत्ति। इसे फिर 42.34 पर लाओ। |
| d29 | o09_keep_schedule | Narrator | Hindustani | Dramatised | The vans have the station's position. That is not what happened: the station ran until November. Return to the checkpoint. | गाड़ियों ने स्टेशन का पता लगा लिया। असल में ऐसा नहीं हुआ था: स्टेशन नवंबर तक चलता रहा। चेकपॉइंट पर लौटें। |
| d30 | o09_keep_schedule | Narrator | Hindustani | Dramatised | The listeners waited and heard only static. Keep the schedule. | सुनने वाले इंतज़ार करते रहे और उन्हें बस खरखराहट सुनाई दी। समय का पालन करें। |
| d31 | o14_last_broadcast | Narrator | Hindustani | Dramatised | 12 November 1942. | 12 नवंबर 1942। |
| d32 | o14_last_broadcast | Usha Mehta | Hindustani | Dramatised | Last bulletin, then Vande Mataram. | आख़िरी बुलेटिन, फिर वंदे मातरम्। |
| d46 | o15_witness_raid | Madhav Kulkarni, student volunteer | Hindustani | Dramatised | Kamla, now. Go to the roof across the lane. You watch, and whatever happens, you do not come down. | कमला, अब जाओ। गली के पार वाली छत पर। तुम देखोगी, और चाहे कुछ भी हो, नीचे नहीं आओगी। |
| d33 | o15_witness_raid | Lookout | Marathi | Dramatised | Police! On the stairs! | पुलिस! सीढ़ियों पर! |
| d34 | o15_witness_raid | Narrator | Hindustani | Dramatised | As Usha Mehta later recalled, the record of Vande Mataram was still playing when the police came in. | जैसा उषा मेहता ने बाद में याद किया, जब पुलिस अंदर आई तब भी वंदे मातरम् का रिकॉर्ड बज रहा था। |
| d35 | o15_witness_raid | CID officer (composite) | English | Dramatised | Switch it off. You are all under arrest. | इसे बंद करो। तुम सब गिरफ़्तार हो। |
| d36 | o15_witness_raid | Narrator | Hindustani | Dramatised | The station was closed. Usha Mehta was tried and sentenced to four years in prison; she was released in 1946. | स्टेशन बंद कर दिया गया। उषा मेहता पर मुक़दमा चला और उन्हें चार साल की क़ैद हुई; 1946 में वे रिहा हुईं। |
| d37 | o15_witness_raid | Narrator | Hindustani | Dramatised | Accounts say the police found the station after an arrested technician gave them information. | विवरणों के अनुसार पुलिस को स्टेशन का पता तब चला जब गिरफ़्तार एक तकनीशियन ने उन्हें जानकारी दी। |
| d47 | o15_witness_raid | Kamla, aged twelve (player) | Hindustani | Dramatised | The song is still playing. They are taking them down the stairs, and the song is still playing. | गाना अब भी बज रहा है। वे उन्हें सीढ़ियों से नीचे ले जा रहे हैं, और गाना अब भी बज रहा है। |
| d38 | o16_maidan_today | Narrator | Hindustani | Dramatised | August Kranti Maidan, today. The ground where the resolution was passed keeps its memory in its name. | अगस्त क्रांति मैदान, आज। जिस मैदान में यह प्रस्ताव पारित हुआ था, उसकी याद उसके नाम में बसी है। |
| d39 | o16_maidan_today | Heritage guide at the maidan today | Hindustani | Dramatised | Every year on 9 August, people gather here to remember. | हर साल 9 अगस्त को लोग यहाँ याद करने के लिए इकट्ठा होते हैं। |
| d40 | o16_maidan_today | Narrator | Hindustani | Dramatised | Mission complete. Read what really happened, then return to where you started. | मिशन पूरा। जानिए असल में क्या हुआ था, फिर वहीं लौटिए जहाँ से आपने शुरू किया था। |
| d48 | o16_maidan_today | Kamla Dadi | Hindustani | Dramatised | I kept one thing. The spare microphone, the one that never worked. It is in the trunk. Now you know what I saw. | मैंने एक चीज़ रख ली थी। फ़ालतू माइक्रोफ़ोन, जो कभी चला ही नहीं। वह संदूक में है। अब तू जानता है मैंने क्या देखा। / feminine hero: मैंने एक चीज़ रख ली थी। फ़ालतू माइक्रोफ़ोन, जो कभी चला ही नहीं। वह संदूक में है। अब तू जानती है मैंने क्या देखा। |
| d49 | o16_maidan_today | Narrator | Hindustani | Dramatised | Kamla and Madhav are fictional. The radio, its wavelength and the people who were tried for it are not. | कमला और माधव काल्पनिक हैं। रेडियो, उसकी तरंग और जिन लोगों पर मुक़दमा चला, वे काल्पनिक नहीं। |
| d41 | o10_escort_recording | Narrator | Hindustani | Dramatised | The courier was taken in and the recording is lost. The station goes on without it. | संदेशवाहक पकड़ा गया और रिकॉर्डिंग खो गई। स्टेशन इसके बिना चलता रहेगा। |
<!-- dialogue:end -->

## 12. Sources

1. Usha Thakkar, *Congress Radio: Usha Mehta and the Underground Radio Station of 1942* (Penguin Vintage, 2021).
2. Bipan Chandra, Mridula Mukherjee, Aditya Mukherjee, K. N. Panikkar and Sucheta Mahajan, *India's Struggle for Independence, 1857–1947* (Penguin, 1988), chapter on the Quit India Movement.
3. Sumit Sarkar, *Modern India, 1885–1947* (Macmillan, 1983).
4. M. K. Gandhi, speech at the AICC, Bombay, 8 August 1942, *Collected Works of Mahatma Gandhi*, vol. 83.

The Gandhi lines (d03, d04) are short quotations from his 8 August 1942 speech, which is in the public domain in India. "Vande Mataram" (Bankim Chandra Chattopadhyay) is in the public domain; the recording used in the level must be a new recording, not a copy of a commercial one.
