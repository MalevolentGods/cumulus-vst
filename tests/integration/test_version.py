import re
import unittest
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]


class VersionTests(unittest.TestCase):
    def test_versions_agree(self):
        # The release workflow requires the tag to equal the CMake project
        # version, and commitizen makes the tags. Keep the two in step, and
        # let the plug-in report the CMake version rather than its own copy.
        cmake=re.search(r"project\(Cumulus VERSION (\S+)",(ROOT/"CMakeLists.txt").read_text())[1]
        cz=re.search(r'^version = "(.+)"',(ROOT/".cz.toml").read_text(),re.M)[1]
        self.assertEqual(cmake,cz)
        self.assertIn('"CMakeLists.txt:project\\\\(Cumulus VERSION"',(ROOT/".cz.toml").read_text())
        self.assertNotRegex((ROOT/"src/vst3/Factory.cpp").read_text(),r'"\d+\.\d+\.\d+"')


if __name__=="__main__":
    unittest.main()
