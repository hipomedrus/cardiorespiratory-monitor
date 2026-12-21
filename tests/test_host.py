import pathlib
import subprocess
import tempfile
import unittest

HERE=pathlib.Path(__file__).resolve().parent
SRC=HERE.parent/"firmware"/"src"

class Host(unittest.TestCase):
    def test_register_control_and_failure_paths(self):
        # Stubs exercise host logic only. No Zephyr scheduler or real peripherals.
        with tempfile.TemporaryDirectory() as d:
            exe=pathlib.Path(d)/"logic"
            host=exe.with_suffix(".c")
            app="\n".join(x for x in (SRC/"main.c").read_text().splitlines()
                          if not x.startswith("#include <zephyr/"))
            host.write_text('#include "host_mock.h"\n#define main board_main\n'
                            +app+'\n#include "host_cases.c"\n')
            subprocess.run(["cc","-std=c11","-Wall","-Werror","-Wno-unused-function",
                            "-Wno-unused-variable","-Wno-unused-const-variable",
                            "-I",str(HERE),"-I",str(SRC),str(host),"-o",str(exe)],check=True)
            subprocess.run([str(exe)],timeout=3,check=True)
