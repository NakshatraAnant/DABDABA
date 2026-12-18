# DABDABA

Online open-world roleplay set in India, for Android first. Rated 16+.

To see everything on your PC, run `Scripts\dev_up.ps1` (or `bash Scripts/dev_up.sh`). It runs the tests and opens the Dev Portal at http://localhost:4000.

## Design pack

Everything a coding agent needs to start building the game, plus the master prompt that drives it.

### Start here

1. Install Git, Git LFS, Python 3.11+, Node.js 20+ and Docker. Install Unreal Engine 5 with Android support if you can: then Claude Code can compile and test the game itself.
2. Unzip this pack into an empty folder and run `claude` in that folder.
3. Paste the text from `MASTER_PROMPT.md` (below its line) as your first message.
4. Claude Code builds every milestone in one run, saves progress in `PROGRESS.md`, and ends with `HANDOVER.md` and `MANUAL_STEPS.md` for the steps only you can do in the Unreal Editor, on phones and in online consoles.
5. If the run stops, start Claude Code again in the same folder and say: "Resume from PROGRESS.md".

## What is inside

| Path | What it is |
| --- | --- |
| `MASTER_PROMPT.md` | The one-shot prompt for Claude Code: builds milestones M0 to M10 in one run |
| `CLAUDE.md` | Permanent rules Claude Code loads automatically: tech stack, legal and history rules, when to stop |
| `docs/01_Game_design.md` | Game design document |
| `docs/02_Technical_design.md` | Technical design document |
| `docs/03_World_and_story.md` | World and story bible |
| `docs/04_Art_and_UI.md` | Art direction and UI |
| `docs/05_History_and_heritage.md` | History missions, sensitivity rules, all-India heritage layer |
| `data/india_history_places.csv` | 128 battles, monuments and events (open in Excel or Google Sheets) |
| `data/india_history_places.json` | The same data for code |
| `design/india_history_map.html` | Interactive map of the dataset (open in any browser) |
| `design/mockups/*.dc.html` | 8 UI screen mockups (open in a browser) |

## Notes

- Diagrams drawn in the live design bible appear in these Markdown files as one-line placeholders. The live versions are in the online design bible.
- The earlier research slide deck still describes Unity. The engine is now Unreal Engine 5, as these documents say, so the deck is not included.
- Coordinates marked "Approximate" in the dataset must be checked before a mission is built there.
- The legal points are planning notes, not legal advice. Have a lawyer review them before launch.
