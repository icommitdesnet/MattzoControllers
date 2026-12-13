# Prepares one native test environment (called by PlatformIO as "pre:" extra script).
#
# main.cpp includes "../conf/my/controller_config.h". A developer's own conf/my must not be touched
# or picked up by accident, so the firmware source is copied unchanged next to a throw-away conf/my:
#
#   test/_native/<name>/src/main.inc            <- verbatim copy of src/main.cpp
#   test/_native/<name>/conf/my/*.h             <- default network config + the config under test
#
# The test then does  #include "../_native/<name>/src/main.inc"  (.inc: it must not be compiled on its own).
import os
import shutil


def prepare(project_dir, name, config_rel):
    base = os.path.join(project_dir, "test", "_native", name)
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(os.path.join(base, "src"))
    os.makedirs(os.path.join(base, "conf", "my"))
    shutil.copy(os.path.join(project_dir, "src", "main.cpp"), os.path.join(base, "src", "main.inc"))
    shutil.copy(os.path.join(project_dir, "conf", "default", "network_config.h"),
                os.path.join(base, "conf", "my", "network_config.h"))
    shutil.copy(os.path.join(project_dir, config_rel),
                os.path.join(base, "conf", "my", "controller_config.h"))


try:
    Import("env")  # provided by PlatformIO/SCons
except NameError:
    pass  # imported from plain Python
else:
    prepare(env.subst("$PROJECT_DIR"),
            env["PIOENV"].replace("native_", "", 1),
            env.GetProjectOption("custom_mlc_config"))
