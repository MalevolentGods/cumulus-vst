import unittest
from tools.host.validate import validate_log


class ValidatorTests(unittest.TestCase):
    def test_results(self):
        identity = "7044BEB7D99844DD80E7D12F065A7357"
        success = identity+"\nResult: 47 tests passed, 0 tests failed"
        self.assertEqual(validate_log(success)[0],47)
        for log in (success[1:], success.replace("47","0"),success.replace("0 tests","1 tests"),
                    "nothing", success+"\n48000 Hz not supported"):
            with self.assertRaises(ValueError):
                validate_log(log)
