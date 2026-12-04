"""PlatformIO pre: script. Sets the firmware version (and the optional deliberately-bad flag).

  BB_VERSION=0.2.0-beta.1   -> -DFW_VERSION=\"0.2.0-beta.1\"   (CI sets it from the git tag)
  (unset)                   -> LOCAL_VERSION below
  BB_FAIL_VALIDATION=1      -> -DBB_FAIL_VALIDATION=1: the image never marks itself valid, so the
                               bootloader/app rolls back (used to prove rollback works; CI sets it
                               only for tags containing "-bad").

Keep LOCAL_VERSION in step with the last release when cutting one.
"""
import os
import re

Import("env")  # noqa: F821  (provided by PlatformIO/SCons)

LOCAL_VERSION = "0.1.1"
SEMVER = re.compile(
    r"^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(-[0-9A-Za-z-]+(\.[0-9A-Za-z-]+)*)?(\+[0-9A-Za-z.-]+)?$")

version = os.environ.get("BB_VERSION", "").strip() or LOCAL_VERSION
if not SEMVER.match(version):
    raise SystemExit("BB_VERSION %r is not valid semver (e.g. 1.2.3 or 1.2.3-beta.1)" % version)

defines = [("FW_VERSION", env.StringifyMacro(version))]  # noqa: F821
if os.environ.get("BB_FAIL_VALIDATION", "") == "1":
    defines.append(("BB_FAIL_VALIDATION", "1"))
    print("version.py: BB_FAIL_VALIDATION=1 -> this image will NEVER validate itself (rollback test build)")
env.Append(CPPDEFINES=defines)  # noqa: F821
print("version.py: FW_VERSION=%s" % version)
