"""Regenerate Source/PnordeFonts*.h from third_party/fonts (v0.7.7).
Run: python scripts/embed_fonts.py  (from the project root)."""
import pathlib
root = pathlib.Path(__file__).resolve().parent.parent
def emit(header, ns, comment, files):
    bar = "// " + "=" * 76
    out = [bar, f"// {header} - a font of the window, as numbers", bar, "// WHAT IT DOES", f"//   {comment}",
           "//   The font files byte by byte, so PNORDE looks the same on every computer. SIL Open Font License 1.1 (third_party/fonts).",
           "// WHO USES IT", "//   Only PnordeFonts.cpp.",
           "// HOW TO CHANGE IT", "//   scripts/embed_fonts.py makes this file from the TTF files in third_party/fonts.",
           "// BE CAREFUL", "//   Made by a script: never edit it by hand.", bar, "#pragma once",
           f"namespace {ns} {{"]
    for name, path in files:
        data = (root / path).read_bytes()
        out.append(f"inline constexpr unsigned char {name}[] = {{")
        for i in range(0, len(data), 24):
            out.append("    " + ",".join(str(b) for b in data[i:i+24]) + ",")
        out.append("};")
        out.append(f"inline constexpr int {name}Size = sizeof({name});")
    out.append("}")
    (root / "Source" / header).write_text("\n".join(out) + "\n", encoding="ascii", newline="\n")
    print("wrote", header)
emit("PnordeFontChakraPetch.h", "PnordeFontChakraPetch",
     "Chakra Petch (Medium, SemiBold, Bold): labels, buttons, menus.",
     [("medium", "third_party/fonts/ChakraPetch/ChakraPetch-Medium.ttf"),
      ("semiBold", "third_party/fonts/ChakraPetch/ChakraPetch-SemiBold.ttf"),
      ("bold", "third_party/fonts/ChakraPetch/ChakraPetch-Bold.ttf")])
emit("PnordeFontJetBrainsMono.h", "PnordeFontJetBrainsMono",
     "JetBrains Mono (Medium, Bold): numbers.",
     [("medium", "third_party/fonts/JetBrainsMono/JetBrainsMono-Medium.ttf"),
      ("bold", "third_party/fonts/JetBrainsMono/JetBrainsMono-Bold.ttf")])
