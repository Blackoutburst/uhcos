#!/usr/bin/env python3
"""programs/cchan/answer.c with malformed and random server answers. Runs on
this machine, not in QEMU: the compiler's sanitizers check every access."""
import os
import subprocess
import sys

import uhcos


def test():
    os.makedirs(uhcos.OUT, exist_ok=True)
    program = os.path.join(uhcos.OUT, "answer")
    cc = os.environ.get("CC") or ("gcc" if sys.platform == "linux" else "clang")
    for command in ([cc, "-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wall", "-Wextra",
                     "-Iprograms/cchan", "-o", program, "test/host/answer.c", "programs/cchan/answer.c"],
                    [program, "10"]):
        if subprocess.run(command, cwd=uhcos.ROOT).returncode:
            raise uhcos.Failure("%s failed" % command[0])


if __name__ == "__main__":
    try:
        test()
    except uhcos.Failure as error:
        sys.exit("FAILED: %s" % error)
