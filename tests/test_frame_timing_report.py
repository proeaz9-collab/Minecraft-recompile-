import unittest

from ios.verify_frame_timing_report import check


class FrameTimingReportTests(unittest.TestCase):
    def setUp(self):
        self.identity={"profile":"original-indexed-cell-valley-timing-v1",
                       "elf_sha256":"a"*64,"mesh_sha256":"b"*64,"scalar_runtime_sha256":"c"*64}
        self.report={"app_pid":589,"environment":"iPhone Simulator","clock":"CACurrentMediaTime",
            "preferred_fps":30,"width":256,"height":144,"warmup":60,"frames":128,"identity":self.identity,
            "ios_version":"26.0","submitted":125,"not_submitted":3,
            "callback_interval_ms":{"p50":32,"p95":34,"max":110},
            "guest_step_elapsed_ms":{"p50":.4,"p95":1.2,"max":3.0},
            "draw_to_submit_elapsed_ms":{"p50":.6,"p95":4.2,"max":8.5}}

    def test_smoke_accepts_complete_proof_without_enforcing_speed(self):
        self.assertEqual(check(self.report,self.identity,589),(125,3))
        self.report["callback_interval_ms"]={"p50":40,"p95":400,"max":800}
        self.assertEqual(check(self.report,self.identity,589),(125,3))

    def test_wrong_process_or_hardware_label_is_not_simulator_proof(self):
        with self.assertRaisesRegex(ValueError,"workload"):
            check(self.report,self.identity,590)
        self.report["environment"]="iPhoneOS"
        with self.assertRaisesRegex(ValueError,"environment"):
            check(self.report,self.identity,589)

    def test_bad_counts_and_stats_cannot_pass_smoke(self):
        for diff in (
                {"submitted":0,"not_submitted":128},
                {"submitted":125,"not_submitted":1},
                {"callback_interval_ms":{"p50":-1,"p95":34,"max":110}},
                {"callback_interval_ms":{"p50":32,"p95":34,"max":float("inf")}},
                {"draw_to_submit_elapsed_ms":{"p50":.1,"p95":1.0,"max":1.0}},
                {"draw_to_submit_elapsed_ms":None}):
            with self.subTest(diff=diff), self.assertRaises(ValueError):
                check(self.report | diff,self.identity,589)
