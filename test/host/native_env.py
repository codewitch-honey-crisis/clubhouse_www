# PlatformIO extra script for the PC (native) environments.
# On Windows: link Winsock, and link statically so program.exe runs without
# MinGW's runtime DLLs on PATH. Nothing extra is needed on Linux/macOS.
Import("env")  # type: ignore  # noqa: F821
import sys

if sys.platform.startswith("win"):
    env.Append(LIBS=["ws2_32"], LINKFLAGS=["-static"])  # type: ignore  # noqa: F821
