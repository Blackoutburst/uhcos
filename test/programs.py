#!/usr/bin/env python3
"""Machine.finish: exit codes, and programs that crash or do not exist."""
import os as host
import shutil

import uhcos


def test():
    disk = host.path.join(uhcos.OUT, "programs.img")
    shutil.copyfile(uhcos.DISK, disk)
    uhcos.add_program(disk, "crash", ["test/guest/crash.c"])

    with uhcos.Machine("programs", disk) as os:
        os.wait_desktop()
        for command, expected in (("ls /bin", 0), ("ls /nothing", 1)):
            code = os.finish(os.start(command))
            if code != expected:
                raise uhcos.Failure("%s: exit code %d instead of %d" % (command, code, expected))
        for command, expected in (("crash", "crashed: PAGE FAULT"), ("nothing", "cannot start")):
            try:
                os.finish(os.start(command))
            except uhcos.ProgramCrash as crash:
                uhcos.log("noticed: %s" % crash)
                if expected not in str(crash):
                    raise
            else:
                raise uhcos.Failure("%s: the crash was not noticed" % command)
        os.screenshot("end")


uhcos.main(test)
