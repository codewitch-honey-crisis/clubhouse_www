# PlatformIO pre-build script: runs clasptree over www/ and writes include/httpd_content.h
# Expects clasptree.py, clasp.py, clstat.py and luthor.py (from clasp's py/ folder) in tools/clasp/
Import("env")

import os
import subprocess
import sys

proj = env.subst("$PROJECT_DIR")
www = os.path.join(proj, "www")
tools = os.path.join(proj, "tools")
out = os.path.join(proj, "include", "httpd_content.h")


def newest_mtime(folder):
    newest = 0
    for dp, dn, fns in os.walk(folder):
        for f in fns:
            newest = max(newest, os.path.getmtime(os.path.join(dp, f)))
    return newest


if os.path.exists(out) and os.path.getmtime(out) >= newest_mtime(www):
    print("clasptree: httpd_content.h is up to date")
else:
    print("clasptree: generating httpd_content.h")
    # clasptree.py shells out to "python clasp.py" / "python clstat.py",
    # so make sure "python" resolves to PlatformIO's own interpreter
    run_env = dict(os.environ)
    run_env["PATH"] = os.path.dirname(sys.executable) + os.pathsep + run_env.get("PATH", "")
    subprocess.check_call(
        [
            sys.executable, "clasptree.py", www,
            "-o", out,
            "-p", "httpd_",
            "-b", "httpd_send_block",
            "-e", "httpd_send_expr",
            "-s", "resp_arg",
            "-H", "extended",
            "-m",
            "-x", "httpd_application.h",
            "--progmem",  # static data and page text go to flash
        ],
        cwd=tools,
        env=run_env,
    )
