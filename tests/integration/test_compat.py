import tempfile
import unittest
from pathlib import Path
from unittest import mock

import tools.compat as compat


class CompatTests(unittest.TestCase):
    def test_released_corpus_is_required(self):
        # The released v1 corpus must exist; only unreleased versions may be
        # missing. Without it the driver must fail rather than pass with no
        # replays.
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(compat,"BASE",Path(tmp)):
            with self.assertRaises(FileNotFoundError):
                compat.main()


if __name__=="__main__":
    unittest.main()
