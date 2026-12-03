# PlatformIO pre-build script.
#
#   1. include/interface.h --buffers_gen_c.py--> src/interface_buffers.c, src/buffers.c,
#                                                include/interface_buffers.h, include/buffers.h
#   2. include/interface.h --buffers_gen_js.py-> www/src/gen/interface_buffers.js, buffers.js
#   3. www/ (React + TS) ----vite build-------> www/dist/
#   4. www/dist/ ------------clasptree.py-----> include/httpd_content.h
#   5. www_portal/ ----------clasptree.py-----> include/portal_content.h  (Wi-Fi setup portal)
#
# Each step only runs when its inputs are newer than its outputs.
# Can also be run by hand from the project root:  python gen_content.py
import os
import shutil
import subprocess
import sys

try:
    Import("env")  # type: ignore  # noqa: F821  (provided by PlatformIO/SCons)
    proj = env.subst("$PROJECT_DIR")  # type: ignore  # noqa: F821
except NameError:
    proj = os.path.dirname(os.path.abspath(sys.argv[0]))

src = os.path.join(proj, "src")
inc = os.path.join(proj, "include")
www = os.path.join(proj, "www")
www_gen = os.path.join(www, "src", "gen")
dist = os.path.join(www, "dist")
tools = os.path.join(proj, "tools")
iface = os.path.join(inc, "interface.h")
out = os.path.join(inc, "httpd_content.h")
www_portal = os.path.join(proj, "www_portal")
portal_out = os.path.join(inc, "portal_content.h")

# the tools shell out to "python ...", so make sure that resolves to
# PlatformIO's own interpreter
run_env = dict(os.environ)
run_env["PATH"] = os.path.dirname(sys.executable) + os.pathsep + run_env.get("PATH", "")

WWW_SKIP_DIRS = {"node_modules", "dist", ".vite"}


def newest_mtime(*paths, skip=frozenset()):
    newest = 0.0
    for p in paths:
        if os.path.isfile(p):
            newest = max(newest, os.path.getmtime(p))
            continue
        for dp, dn, fns in os.walk(p):
            dn[:] = [d for d in dn if d not in skip]
            for f in fns:
                newest = max(newest, os.path.getmtime(os.path.join(dp, f)))
    return newest


def stale(outputs, *inputs, skip=frozenset()):
    if not all(os.path.exists(o) for o in outputs):
        return True
    oldest_out = min(os.path.getmtime(o) for o in outputs)
    return newest_mtime(*inputs, skip=skip) > oldest_out


def run(cmd, cwd):
    print("  >", " ".join(cmd))
    subprocess.check_call(cmd, cwd=cwd, env=run_env)


def find_tool(name):
    # shutil.which honors PATHEXT, so this finds npm.cmd on Windows
    path = shutil.which(name, path=run_env["PATH"])
    if path is None:
        sys.stderr.write(
            f"error: '{name}' was not found on PATH. Install Node.js (https://nodejs.org) "
            "and restart VS Code so PlatformIO picks up the new PATH.\n")
        sys.exit(1)
    return path


# ---- 1. htcw_buffers: C serializers -------------------------------------
print("htcw_buffers: C")
c_outputs = [os.path.join(src, "interface_buffers.c"), os.path.join(src, "buffers.c"),
             os.path.join(inc, "interface_buffers.h"), os.path.join(inc, "buffers.h")]
if stale(c_outputs, iface, os.path.join(tools, "buffers_gen_c.py"), os.path.join(tools, "buffers_schema.py")):
    run([sys.executable, "buffers_gen_c.py",
         "--buffers", "--big-endian",
         "--out", src, "--out_h", inc,
         iface], cwd=tools)
else:
    print("  up to date")

# ---- 2. htcw_buffers: JS serializers for the React app -------------------
print("htcw_buffers: JS")
os.makedirs(www_gen, exist_ok=True)
js_outputs = [os.path.join(www_gen, "interface_buffers.js"), os.path.join(www_gen, "buffers.js")]
if stale(js_outputs, iface, os.path.join(tools, "buffers_gen_js.py"), os.path.join(tools, "buffers_schema.py")):
    run([sys.executable, "buffers_gen_js.py",
         "--buffers", "--big-endian",
         "--out", www_gen,
         iface], cwd=tools)
else:
    print("  up to date")

# ---- 3. React + TS via Vite ---------------------------------------------
print("vite: React+TS")
dist_index = os.path.join(dist, "index.html")
if stale([dist_index], www, skip=WWW_SKIP_DIRS):
    npm = find_tool("npm")
    lock = os.path.join(www, "package-lock.json")
    node_modules = os.path.join(www, "node_modules")
    if not os.path.isdir(node_modules) or (
            os.path.exists(lock) and os.path.getmtime(lock) > os.path.getmtime(node_modules)):
        run([npm, "ci" if os.path.exists(lock) else "install"], cwd=www)
    run([npm, "run", "build"], cwd=www)
else:
    print("  up to date")

# ---- 4. clasptree: embed dist/ into the firmware -------------------------
print("clasptree: httpd_content.h")
if stale([out], dist, os.path.join(inc, "httpd_application.h")):
    run([sys.executable, "clasptree.py", dist,
         "-o", out,
         "-p", "httpd_",
         "-b", "httpd_send_block",
         "-e", "httpd_send_expr",
         "-s", "resp_arg",
         "-H", "extended",
         "-m",
         "-x", "httpd_application.h",
         "--progmem",  # static data and page text go to flash
         ], cwd=tools)
else:
    print("  up to date")

# ---- 5. clasptree: embed the Wi-Fi setup portal ----------------------------
# A separate site with its own prefix, so its handlers and routing table don't
# mix with the main site's. Plain .clasp pages, no build step.
print("clasptree: portal_content.h")
if stale([portal_out], www_portal, os.path.join(inc, "portal_application.h")):
    run([sys.executable, "clasptree.py", www_portal,
         "-o", portal_out,
         "-p", "portal_",
         "-b", "httpd_send_block",
         "-e", "httpd_send_expr",
         "-s", "resp_arg",
         "-H", "extended",
         "-m",
         "-x", "portal_application.h",
         "--progmem",
         ], cwd=tools)
else:
    print("  up to date")
