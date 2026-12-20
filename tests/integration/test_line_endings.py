import os
import subprocess
import tempfile
import unittest
from pathlib import Path

import tools.inputs as inputs


class LineEndingTests(unittest.TestCase):
    def test_checkouts_keep_upstream_line_endings(self):
        # Windows runners set core.autocrlf=true globally. Pinned inputs are
        # verified byte for byte, so their checkouts must keep LF endings.
        with tempfile.TemporaryDirectory() as tmp:
            home=Path(tmp)/"home"
            home.mkdir()
            (home/".gitconfig").write_text("[core]\n\tautocrlf = true\n[user]\n\tname = t\n\temail = t@t\n")
            env=dict(os.environ,HOME=str(home),USERPROFILE=str(home),GIT_CONFIG_NOSYSTEM="1")
            source=Path(tmp)/"source"
            subprocess.run(["git","init","-q",source],check=True,env=env)
            (source/"a.h").write_bytes(b"one\ntwo\n")
            subprocess.run(["git","-C",source,"-c","core.autocrlf=false","add","a.h"],check=True,env=env)
            subprocess.run(["git","-C",source,"commit","-qm","x"],check=True,env=env)
            target=Path(tmp)/"target"
            old=os.environ.copy()
            os.environ.update(env)
            try:
                subprocess.run(["git","init","-q",target],check=True)
                inputs.git(target,"fetch","-q",str(source),"HEAD")
                inputs.git(target,"checkout","-q","--detach","FETCH_HEAD")
            finally:
                os.environ.clear()
                os.environ.update(old)
            self.assertEqual((target/"a.h").read_bytes(),b"one\ntwo\n")


if __name__=="__main__":
    unittest.main()
