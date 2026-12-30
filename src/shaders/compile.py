"""Compiles the shaders to SPIR-V and writes them as arrays, so the app needs no shader files or compiler.
Run it after changing a shader. Needs glslangValidator (it comes with the Vulkan SDK)."""
import pathlib, subprocess, tempfile

here = pathlib.Path(__file__).parent
out = ["// Made by compile.py from solid.vert and solid.frag."]
for stage in ("vert", "frag"):
    with tempfile.TemporaryDirectory() as folder:
        spv = pathlib.Path(folder) / "out.spv"
        subprocess.run(["glslangValidator", "-V", "--quiet", str(here / f"solid.{stage}"), "-o", str(spv)], check=True)
        code = spv.read_bytes()
    out.append(f"alignas(4) static const unsigned char k_solid_{stage}[] = {{")
    out += ["  " + ",".join(str(b) for b in code[i:i + 32]) + "," for i in range(0, len(code), 32)]
    out.append("};")
(here / "shaders.inc").write_text("\n".join(out) + "\n")
