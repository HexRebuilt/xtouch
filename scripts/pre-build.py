import json
import subprocess
import os
import hashlib

Import("env")

env = DefaultEnvironment()


# Make sure 'vscode init' is not the current command
def is_pio_build():
    from SCons.Script import DefaultEnvironment
    env = DefaultEnvironment()
    if "IsCleanTarget" in dir(env) and env.IsCleanTarget():
        return False
    return not env.IsIntegrationDump()


def sync_tft_lvgl_configs():
    """Copy the repo's lv_conf.h and User_Setup.h into the downloaded library
    dirs. The LVGL/TFT_eSPI packages look for these next to their sources, and
    a fresh clone otherwise fails to compile with 'lv_conf.h not found'."""
    project_dir = env.subst("$PROJECT_DIR")
    libdeps = os.path.join(project_dir, ".pio", "libdeps", env.subst("$PIOENV"))

    copies = [
        (os.path.join(project_dir, "resources", "lv_conf.h"),
         os.path.join(libdeps, "lv_conf.h")),
        (os.path.join(project_dir, "resources", "User_Setup.h"),
         os.path.join(libdeps, "TFT_eSPI", "User_Setup.h")),
    ]

    for src, dst in copies:
        if not os.path.exists(src):
            print(f"[xtouch prebuild] missing {src}")
            continue
        if not os.path.isdir(os.path.dirname(dst)):
            # library not downloaded yet; a later build will copy it
            continue
        try:
            with open(src, "rb") as f:
                want = f.read()
            have = None
            if os.path.exists(dst):
                with open(dst, "rb") as f:
                    have = f.read()
            if have != want:
                with open(dst, "wb") as f:
                    f.write(want)
                print(f"[xtouch prebuild] synced {os.path.basename(dst)}")
        except Exception as e:
            print(f"[xtouch prebuild] could not sync {dst}: {e}")


if is_pio_build() == True:
    print(f"XTOUCH PREBUILD")
    sync_tft_lvgl_configs()
    result = subprocess.run(['node', 'scripts/download-errors.js'],
                            text=True, check=True, capture_output=True)
    print(result.stdout)
