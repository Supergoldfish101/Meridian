# Error messages compiled into the framework name their source file. Shorten those
# paths so released firmware does not contain the builder's user folder.
Import("env")

packages = env.subst("$PROJECT_PACKAGES_DIR").replace("\\", "/")
env.Append(CCFLAGS=[f"-fmacro-prefix-map={packages}/="])
