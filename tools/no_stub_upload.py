# Native USB-Serial/JTAG on the Waveshare S3 (and C3 SuperMini) dies if
# esptool uploads its RAM stub. Keep --no-stub in front of write_flash.
Import("env")

def _add_no_stub(source, target, env):
    flags = env["UPLOADERFLAGS"]
    if "--no-stub" in flags:
        return
    try:
        flags.insert(flags.index("write_flash"), "--no-stub")
    except ValueError:
        flags.insert(0, "--no-stub")

env.AddPreAction("upload", _add_no_stub)
