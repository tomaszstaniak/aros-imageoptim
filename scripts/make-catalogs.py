#!/usr/bin/env python3
"""Make the window's catalogs: build/catalogs/<language>/ImageOptim.catalog.

    scripts/make-catalogs.py            (IO_FLEXCAT from local.env, or $IO_FLEXCAT)

Texts: src/gui/strings.h (ID, English, ImageOptim's English). Translations, per
language: locale/<language>.txt (ours, UTF-8, "MSG_ID = text") first, then
ImageOptim for macOS (work/imageoptim/imageoptim/<code>.lproj: the xib strings,
whose English is in Base.lproj, and Localizable.strings). Each catalog is
written in the 8-bit set AROS uses for that language (its own catalogs' "##
codeset"); a text that set cannot hold, or whose printf formats differ from
the English, stays English (the report says which). Also writes
build/catalogs/ImageOptim.cd and the .ct files it compiled, with FlexCat.
"""
import os
import re
import subprocess
import sys
from pathlib import Path

R = Path(__file__).resolve().parents[1]
UP = R / "work/imageoptim/imageoptim"
OUT = R / "build/catalogs"

# ImageOptim's .lproj -> AROS language (catalog drawer), its native name, MIBenum, codec.
# Languages AROS has a language and an 8-bit set for; the others of ImageOptim
# (ar, el, fa, ja, ko, lt, uk, vi, zh) are left out: Zune draws menus and
# labels in the system's 8-bit set.
LANGS = {
    "cs": ("czech", "czech", 5, "iso8859_2"),
    "da": ("danish", "dansk", 0, "latin_1"),
    "de": ("german", "deutsch", 0, "latin_1"),
    "es": ("spanish", "español", 0, "latin_1"),
    "fi": ("finnish", "suomi", 0, "latin_1"),
    "fr": ("french", "français", 0, "latin_1"),
    "it": ("italian", "italiano", 0, "latin_1"),
    "nl": ("dutch", "nederlands", 0, "latin_1"),
    "no": ("norwegian", "norsk", 0, "latin_1"),
    "pl": ("polish", "polski", 5, "iso8859_2"),
    "pt": ("portuguese", "português", 0, "latin_1"),
    "pt-BR": ("portuguese-brazil", "português-brasil", 0, "latin_1"),
    "ro": ("romanian", "română", 5, "iso8859_2"),
    "ru": ("russian", "russian", 2104, "cp1251"),
    "sk": ("slovak", "slovenčina", 5, "iso8859_2"),
    "sv": ("swedish", "svenska", 0, "latin_1"),
    "tr": ("turkish", "türkçe", 12, "iso8859_9"),
}
# Buttons that share a window: their key letters must differ.
KEY_GROUPS = [["MSG_BTN_ADD", "MSG_BTN_AGAIN", "MSG_BTN_STOP"], ["MSG_P_SAVE", "MSG_P_USE", "MSG_P_CANCEL"]]
FMT = re.compile(r"%[-+ #0]*\d*(?:\.\d+)?l?[sdfxc%]")
CSTR = r'"((?:[^"\\]|\\.)*)"'


def strings():
    text = (R / "src/gui/strings.h").read_text().replace("\\\n", " ")
    return [(m.group(1), m.group(2), m.group(3))
            for m in re.finditer(r"S\((MSG_\w+),\s*" + CSTR + r",\s*" + CSTR + r"\)", text)]


def unescape_strings(s):
    return s.replace('\\"', '"').replace("\\n", "\n").replace("\\\\", "\\")


def parse_strings(path):
    if not path.exists():
        return {}
    t = path.read_text(encoding="utf-8", errors="replace")
    return {unescape_strings(k): unescape_strings(v) for k, v in re.findall(CSTR + r"\s*=\s*" + CSTR + ";", t)}


def xib_english(xib):
    """ID.attribute -> English text of a Base.lproj xib."""
    t = xib.read_text(encoding="utf-8")
    out = {}
    for m in re.finditer(r'<(\w+)\b[^>]*\bid="([^"]+)"[^>]*>', t):
        tag, i = m.group(0), m.group(2)
        for a, v in re.findall(r'\b(title|label|alternateTitle|placeholderString)="([^"]*)"', tag):
            out[f"{i}.{a}"] = v
        h = re.match(r'\s*<tableHeaderCell[^>]*title="([^"]*)"', t[m.end():m.end() + 600])
        if h:
            out[f"{i}.headerCell.title"] = h.group(1)
    return {k: v.replace("&quot;", '"').replace("&amp;", "&").replace("&lt;", "<").replace("&gt;", ">")
            for k, v in out.items()}


def upstream(code):
    """English text of ImageOptim -> its translation in code."""
    tr = {}
    d = UP / f"{code}.lproj"
    for name in ("ImageOptim", "PrefsController"):
        en = xib_english(UP / "Base.lproj" / f"{name}.xib")
        for k, v in parse_strings(d / f"{name}.strings").items():
            if k in en and v:
                tr.setdefault(en[k], v)
    for k, v in parse_strings(d / "Localizable.strings").items():
        if v:
            tr.setdefault(k.replace("%@", "%s"), v.replace("%@", "%s"))
    return tr


def own(lang):
    p = R / "locale" / f"{lang}.txt"
    out = {}
    if p.exists():
        for line in p.read_text(encoding="utf-8").splitlines():
            if line.strip() and not line.startswith("#"):
                k, _, v = line.partition("=")
                out[k.strip()] = v.strip().replace("\\n", "\n")
    return out


def plain(s):
    for a, b in (("…", "..."), ("“", '"'), ("”", '"'), ("„", '"'), ("‘", "'"), ("’", "'"), (" ", " "),
                 (" ", " "), ("–", "-"), ("—", "-"), ("ș", "ş"), ("ț", "ţ"), ("Ș", "Ş"), ("Ț", "Ţ")):
        s = s.replace(a, b)
    return s


def key_letter(text, used):
    """Put "_" before the first letter not used yet in the group."""
    for i, ch in enumerate(text):
        if ch.isalnum() and ch.lower() not in used:
            used.add(ch.lower())
            return text[:i] + "_" + text[i:]
    return text


def ct_escape(s):
    return s.replace("\\", "\\\\").replace("\n", "\\n")


def main():
    flexcat = os.environ.get("IO_FLEXCAT")
    if not flexcat:
        sys.exit("make-catalogs: set IO_FLEXCAT (FlexCat 2.x) in local.env")
    texts = strings()
    ids = [t[0] for t in texts]
    OUT.mkdir(parents=True, exist_ok=True)
    cd = OUT / "ImageOptim.cd"
    with cd.open("w", encoding="latin-1") as f:
        f.write("; ImageOptim window texts, from src/gui/strings.h (made by scripts/make-catalogs.py)\n")
        for n, (i, en, _) in enumerate(texts):
            f.write(f"{i} ({n}//)\n{en}\n;\n")
    report = []
    for code, (lang, native, mib, codec) in LANGS.items():
        up, mine = upstream(code), own(lang)
        lines, done, skipped, used = [], 0, [], {}
        for i, en, up_en in texts:
            english = unescape_strings(en)
            t = mine.get(i) or (up.get(up_en) if up_en else None)
            if not t:
                continue
            t = plain(t)
            if "_" in english and "_" not in t:
                group = next((g for g in KEY_GROUPS if i in g), None)
                t = key_letter(t, used.setdefault(tuple(group) if group else i, set()))
            if FMT.findall(t) != FMT.findall(english):
                skipped.append(f"{i} (formats)")
                continue
            try:
                t.encode(codec)
            except UnicodeEncodeError:
                skipped.append(f"{i} (not in the set)")
                continue
            lines.append(f"{i}\n{ct_escape(t)}\n;\n")
            done += 1
        if not done:
            continue
        ct = OUT / f"{lang}.ct"
        with ct.open("w", encoding=codec) as f:
            f.write(f"## version $VER: ImageOptim.catalog 1.0 (06.12.2026)\n## codeset {mib}\n## language {native}\n;\n")
            f.writelines(lines)
        (OUT / lang).mkdir(exist_ok=True)
        subprocess.run([flexcat, str(cd), str(ct), "CATALOG", str(OUT / lang / "ImageOptim.catalog"), "QUIET"], check=True)
        report.append(f"{lang}: {done}/{len(texts)} translated" + (f"; English: {', '.join(skipped)}" if skipped else ""))
    print("\n".join(report))


if __name__ == "__main__":
    main()
