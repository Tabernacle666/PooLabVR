import unittest
from mg2_report import summarize, distribution


class ReportTests(unittest.TestCase):
    def test_nearest_rank(self):
        self.assertEqual(distribution(range(1, 21)), dict(n=20, median=10.5, p95=19, max=20))

    def test_legacy(self):
        r = summarize(["mg2_schedule requests=1 interval_ms=10", "mg2_schedule requests=1 interval_ms=10",
                       "mg2_publication publications=1 mg2_pack_worker_ms=-1 mg2_generation_age_ms=80"])
        self.assertEqual(r["stats"]["schedule.interval_ms"]["n"], 1)
        self.assertNotIn("publication.mg2_pack_worker_ms", r["stats"])

    def test_stereo(self):
        r = summarize(["mg2_continent path=graph executed=2 failure=0 requiredReadback=0 local=0,2,1,2 pending=0,1,0,1",
                       "mg2_detail eye=0 type=grass poseToDetailMs=15.1",
                       "mg2_detail eye=1 type=grass poseToDetailMs=90", "mg2_journal lost=0"])
        self.assertEqual(r["executed"], {"continent.graph": 1})
        self.assertEqual(r["stats"]["eye0.grass.poseToDetailMs"]["median"], 15.1)
        self.assertEqual(r["stats"]["eye1.grass.poseToDetailMs"]["median"], 90)
        self.assertNotIn("eye1.leaf.poseToDetailMs", r["stats"])
        self.assertEqual(len(r["warnings"]), 2)

    def test_no_diagnostics(self):
        r = summarize([f"mg2_progress scene=continent completed={i} diagnosticBytes=0 requiredReadback=0"
                       for i in (72, 144)] + ["mg2_journal lost=0"])
        self.assertFalse(r["executed"])
        self.assertFalse(r["warnings"])

    def test_reject_mismatch(self):
        r = summarize(["mg2_campus path=graph executed=1 failure=1 requiredReadback=4", "mg2_journal lost=8"])
        self.assertFalse(r["executed"])
        self.assertGreaterEqual(len(r["warnings"]), 4)


if __name__ == "__main__":
    unittest.main()
