#!/usr/bin/env python3
# Checks the id-based translation catalogue against the sources.
# Fails when one id is given two different English texts in the sources, when an id used in
# the sources is missing from the catalogue, or when the catalogue's English differs from
# the source text.
# Usage: check_translation_ids.py <repository root>
import os
import re
import sys
import xml.etree.ElementTree as ET

root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..")
source_dirs = ["ui/qml", "ui/src", "ui/share", "share-plugin", "src/daemon"]
ts_file = os.path.join(root, "ui/translations/media-share.ts")

text_re = re.compile(r'//%\s*"((?:[^"\\]|\\.)*)"')
id_re = re.compile(r'\b(?:qsTrId|qtTrId|trId)\(\s*"([^"]+)"')
# The daemon's helper carries the English text as its second argument
pair_re = re.compile(r'\btrId\(\s*"([^"]+)",\s*"((?:[^"\\]|\\.)*)"')
any_id_re = re.compile(r'"(media_share-[a-z]+-[a-z0-9_]+)"')


def unescape(text):
    return text.replace('\\"', '"').replace("\\n", "\n").replace("\\\\", "\\")


texts = {}      # id -> {text: [places]}
used = {}       # id -> first place
for d in source_dirs:
    for base, _, names in os.walk(os.path.join(root, d)):
        for name in sorted(names):
            if not name.endswith((".qml", ".js", ".cpp", ".h")):
                continue
            path = os.path.join(base, name)
            pending = None
            with open(path, encoding="utf-8") as f:
                for number, line in enumerate(f, 1):
                    place = "%s:%d" % (os.path.relpath(path, root), number)
                    for found in any_id_re.findall(line):
                        used.setdefault(found, place)
                    for ident, text in pair_re.findall(line):
                        texts.setdefault(ident, {}).setdefault(unescape(text), []).append(place)
                    m = text_re.search(line)
                    if m:
                        # A text continued on the next line ("//% "a" then //% "b"") is joined
                        pending = (pending or "") + unescape(m.group(1))
                        continue
                    m = id_re.search(line)
                    if m and pending is not None:
                        texts.setdefault(m.group(1), {}).setdefault(pending, []).append(place)
                    if line.strip() and not line.strip().startswith("//"):
                        pending = None

errors = []
for ident, variants in sorted(texts.items()):
    if len(variants) > 1:
        errors.append("%s has different texts:\n%s" % (ident, "\n".join(
            "    \"%s\" at %s" % (text, ", ".join(places)) for text, places in variants.items())))

catalogue = {}
for message in ET.parse(ts_file).getroot().iter("message"):
    translation = message.find("translation")
    forms = [n.text or "" for n in translation.findall("numerusform")]
    catalogue[message.get("id")] = forms if forms else [translation.text or ""]

for ident, place in sorted(used.items()):
    if ident not in catalogue:
        errors.append("%s (%s) is not in the catalogue" % (ident, place))
for ident, variants in sorted(texts.items()):
    if ident in catalogue and len(variants) == 1:
        text = next(iter(variants))
        forms = catalogue[ident]
        # A plural message spells out "(s)" in its forms; only plain messages are compared
        if len(forms) == 1 and forms[0] != text:
            errors.append("%s: catalogue has \"%s\", source has \"%s\"" % (ident, forms[0], text))

for e in errors:
    print(e)
print("%d ids in the sources, %d in the catalogue, %d problem(s)" % (len(used), len(catalogue), len(errors)))
sys.exit(1 if errors else 0)
