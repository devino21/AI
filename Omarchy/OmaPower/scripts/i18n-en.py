#!/usr/bin/env python3
# Rewrites src/i18n/en.json from the sources: every qsTr()/tr() text as
# itself, and a counted one ("%Ln minutes") with its English one/other forms.
# The catalog test checks the same thing; this saves typing it.
import json, pathlib, re

root = pathlib.Path(__file__).resolve().parent.parent
src = root / "src"
call = re.compile(r'\b(?:qsTr|tr)\(\s*"((?:[^"\\]|\\.)*)"\s*(,\s*"[^"]*"\s*,)?')
found = {}
for path in sorted(src.glob("*")):
    if path.suffix not in {".qml", ".js", ".cpp", ".h"}:
        continue
    code = "\n".join(l for l in path.read_text(encoding="utf-8").split("\n") if not l.lstrip().startswith(("//", "*", "/*")))
    for match in call.finditer(code):
        text = bytes(match.group(1), "utf-8").decode("unicode_escape").encode("latin-1").decode("utf-8")
        counted = match.group(2) is not None
        found[text] = found.get(text, False) or counted

catalog = {}
for text in sorted(found):
    if found[text]:
        one = re.sub(r"(%L?n) (\w+?)s\b", r"\1 \2", text)
        catalog[text] = {"one": one, "other": text}
    else:
        catalog[text] = text
(src / "i18n" / "en.json").write_text(json.dumps(catalog, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
print(f"{len(catalog)} strings")
