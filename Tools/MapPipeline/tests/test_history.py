"""History importer rules for all 128 dataset rows (docs/05_History_and_heritage.md)."""

import copy
import unittest

from mappipeline.config import Config
from mappipeline.history_import import HistoryRuleError, classify, import_history, is_worship, load_rows, verified_positions

MISSION = ("Playable mission", "Witness mission (no player violence)", "Exploration mission")


class TestHistoryImport(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.config = Config()
        cls.rows = load_rows()
        cls.result = import_history(cls.config, cls.rows)
        cls.sites = cls.result["regions"]["mumbai_slice"]
        cls.pending = cls.result["pending"]
        cls.by_place = {}
        for s in cls.sites:
            cls.by_place.setdefault(s["place_id"], []).append(s)
        for p in cls.pending:
            cls.by_place.setdefault(p["place_id"], []).append(p)

    def test_dataset_counts_per_playability(self):
        self.assertEqual(len(self.rows), 128)
        counts = {}
        for r in self.rows:
            counts[r["playability"]] = counts.get(r["playability"], 0) + 1
        self.assertEqual(counts, {"Playable mission": 65, "Visit + lore": 41, "Exploration mission": 15, "Lore only": 4,
                                  "Witness mission (no player violence)": 3})

    def test_every_row_placed_or_pending_once(self):
        site_rows = [s["place_id"] for s in self.sites if s["kind"] == "site"]
        pending_rows = [p["place_id"] for p in self.pending]
        self.assertEqual(sorted(site_rows + pending_rows), sorted(r["id"] for r in self.rows))
        self.assertEqual(len(set(site_rows + pending_rows)), 128)

    def test_rules_for_all_rows(self):
        cfg = self.config.history
        verified = verified_positions(self.config.verifications)
        expected_triggers = 0
        for r in self.rows:
            rules = classify(r, cfg, verified)
            self.assertTrue(rules["plaque"], r["id"])
            should_trigger = r["playability"] in MISSION and r["sensitivity"] != "High" and (r["location_accuracy"] == "Exact" or r["id"] in verified)
            self.assertEqual(rules["mission_trigger"], should_trigger, r["id"])
            expected_triggers += should_trigger
            if r["playability"] in ("Visit + lore", "Lore only"):
                self.assertFalse(rules["mission_trigger"], r["id"])
            if r["location_accuracy"] == "Approximate":
                self.assertEqual(rules["needs_verification"], r["id"] not in verified, r["id"])
                self.assertFalse(rules["mission_trigger"] and r["id"] not in verified, r["id"])
        emitted = sum(1 for p in self.pending if p["mission_trigger"]) + sum(1 for s in self.sites if s["kind"] == "site" and s["mission_trigger"])
        self.assertEqual(emitted, expected_triggers)
        # Concrete numbers from the dataset: 83 mission rows, minus High, minus Approximate.
        self.assertEqual(expected_triggers, sum(1 for r in self.rows if r["playability"] in MISSION and r["sensitivity"] != "High" and r["location_accuracy"] == "Exact"))

    def test_high_sensitivity_has_no_gameplay(self):
        high = [r for r in self.rows if r["sensitivity"] == "High"]
        self.assertEqual(len(high), 16)
        for r in high:
            for entry in self.by_place[r["id"]]:
                self.assertFalse(entry["mission_trigger"], r["id"])
                self.assertEqual(entry["mission_id"], "", r["id"])
                self.assertFalse(entry["memorial"], r["id"])
                self.assertTrue(entry["plaque"], r["id"])

    def test_places_of_worship_are_safe(self):
        cfg = self.config.history
        must = ["H006", "H009", "H010", "H014", "H016", "H027", "H034", "H035", "H036", "H039", "H065", "H077", "H079"] + cfg["worship_ids"]
        for pid in must:
            self.assertTrue(all(e["safe_zone"] for e in self.by_place[pid]), pid)
        for r in self.rows:
            text = (r["name"] + " " + r["summary"] + " " + r["game_use"]).lower()
            if any(k in text for k in ("temple", "mosque", "gurdwara", "church", "stupa", "monastery", "sacred")):
                self.assertTrue(is_worship(r, cfg), r["id"])
                self.assertTrue(self.by_place[r["id"]][0]["safe_zone"], r["id"])

    def test_launch_slice_contents(self):
        site_ids = sorted(s["place_id"] for s in self.sites if s["kind"] == "site")
        self.assertEqual(site_ids, ["H126"])  # the naval mutiny's approximate position falls in the slice
        h126 = self.by_place["H126"][0]
        self.assertTrue(h126["needs_verification"])
        self.assertFalse(h126["mission_trigger"])
        self.assertEqual(h126["region"], "mumbai_slice")
        self.assertTrue(h126["tile"].startswith("T_"))

    def test_quit_india_board_and_pending_true_site(self):
        boards = [s for s in self.sites if s["kind"] == "heritage_board"]
        self.assertEqual(len(boards), 1)
        b = boards[0]
        self.assertEqual(b["place_id"], "H122")
        self.assertEqual(b["site_id"], "hb_quit_india_terminus")
        self.assertTrue(b["mission_trigger"])
        self.assertTrue(b["mission_id"])
        self.assertEqual(b["zone"], "terminus_square")
        self.assertTrue(b["true_site_pending"])
        self.assertFalse(b["safe_zone"])
        true_site = [p for p in self.pending if p["place_id"] == "H122"]
        self.assertEqual(len(true_site), 1)
        self.assertTrue(true_site[0]["plaque"])
        self.assertEqual(true_site[0]["region_hint"], "mumbai_city")
        self.assertFalse(self.result["regions"].get("quit_india_1942"), "a 1942 map takes no present-day plaques")
        self.assertEqual(true_site[0]["mission_id"], b["mission_id"])

    def test_gateway_pending_for_full_city(self):
        g = [p for p in self.pending if p["place_id"] == "H117"][0]
        self.assertEqual(g["region_hint"], "mumbai_city")
        self.assertIn("city_game_xy_m", g)
        far = [p for p in self.pending if p["place_id"] == "H001"][0]
        self.assertEqual(far["region_hint"], "")

    def test_verification_unlocks_trigger(self):
        cfg = copy.deepcopy(self.config)
        cfg.verifications = {"verified": [{"id": "H126", "lat": 18.94, "lon": 72.84, "verified_by": "test", "date": "2026-12-01", "source": "test"}]}
        res = import_history(cfg, self.rows)
        h126 = [s for s in res["regions"]["mumbai_slice"] if s["place_id"] == "H126"][0]
        self.assertTrue(h126["mission_trigger"])
        self.assertFalse(h126["needs_verification"])

    def test_board_for_high_row_is_refused(self):
        cfg = copy.deepcopy(self.config)
        cfg.regions["mumbai_slice"]["heritage_boards"] = [{"id": "hb_bad", "place_id": "H114", "zone": "terminus_square", "centre": [72.834975, 18.93829]}]
        with self.assertRaises(HistoryRuleError):
            import_history(cfg, self.rows)

    def test_mission_ids_from_missions_table(self):
        res = import_history(self.config, self.rows, {"H122": "quit_india_radio"})
        b = [s for s in res["regions"]["mumbai_slice"] if s["kind"] == "heritage_board"][0]
        self.assertEqual(b["mission_id"], "quit_india_radio")
        fallback = import_history(self.config, self.rows)
        b2 = [s for s in fallback["regions"]["mumbai_slice"] if s["kind"] == "heritage_board"][0]
        self.assertEqual(b2["mission_id"], "history_h122")


if __name__ == "__main__":
    unittest.main()
