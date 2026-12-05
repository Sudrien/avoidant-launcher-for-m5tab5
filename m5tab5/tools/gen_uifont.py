#!/usr/bin/env python3
"""
gen_uifont.py -- the glyphs the screen's own words need, Avoidant's and
its apps', built into the firmware (u-avoidant-0017). Defeatist's
tools/gen_uifont.py (its 9007), by way of Errant Moving Map's, with the
apps' characters added.

    ./tools/gen_uifont.py           # writes main/uifont_tab.c
    ./tools/gen_uifont.py check     # fails if that would change the file
    ./tools/gen_uifont.py apps DIR...   # writes i18n/apps.txt from the
                                    # m5tab5/ folders of the apps named
    ... --feckless DIR              # a feckless_graphics_handler other
                                    # than ../components/ or
                                    # ../managed_components/

WHY. With CONFIG_FECKLESS_GFX_FONT_FILES the firmware carries only
ark12_min (Latin through Extended-A); kana, CJK, Cyrillic, Greek, Hangul
and Arabic are PSF2 files on the card. So a reader who picks Japanese
with no card, or before the fonts are fetched, would get a screen of
boxes. This builds in every character the screen's words use, in every
language, and nothing else: a file's or a network's name in another
script comes from the card's files, and asking for them is what the
download prompt is for.

AND THE APPS'. An app Avoidant runs, in a box or trusted, draws through
this firmware's gfx.c, so it is this table that draws its words too:
Defeatist's settings in Japanese, Errant's in Chinese, and their own
fonts prompts. i18n/apps.txt lists the characters those apps' words
use, committed, so `check` needs nothing but this tree; `apps` rewrites
it from the apps' trees, each an m5tab5/ folder with i18n/*.yml and
main/ -- run it when an app's translations change.

WHAT IS COUNTED.
  - i18n/*.yml: every key and value of an entry whose "# file" comment
    names a .c file.
  - main/*.c and main/*.h string literals (comments skipped, \\u and
    \\U escapes decoded), not the generated *_tab.c: the language
    row's own names among them.
  - i18n/apps.txt's characters.
  - For an Arabic letter, its presentation forms too (and a lam-alef
    ligature when both letters are there), since feckless's shaping
    draws those, not the letter.
Less what ark12_min already has, read from its ark12_runs.

WHERE THE GLYPHS COME FROM. feckless_graphics_handler's fonts/psf, the
same files the card holds, in gfx_fontfiles.h's order, so where two have
a codepoint the one gfx_font_load() would draw wins. A character none of
them has is listed on stderr and left out (it draws as notdef, as it
would with the card's fonts).

HOW IT IS DRAWN. main/uifont.c wraps feckless's fontfiles_glyph()
(-Wl,--wrap, main/CMakeLists.txt): gfx.c asks it after ark12_min misses,
so this table answers first and the card's files after it.

WHY COMMITTED: as i18n_tab.c, so a build needs no Python beyond
ESP-IDF's. Run this after ./tools/i18n.py compile, after `apps`, and
after the feckless-libs commit in dependencies.lock moves; `check` says
when it is stale.

SPDX-License-Identifier: MIT
"""
import glob
import os
import re
import struct
import sys
import unicodedata

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
OUT = os.path.join(ROOT, "main", "uifont_tab.c")
H = 12
PSF2_MAGIC = 0x864AB572


def find_feckless(argv):
    if "--feckless" in argv:
        i = argv.index("--feckless")
        return argv[i + 1]
    for d in ("components", "managed_components"):
        p = os.path.join(ROOT, d, "feckless_graphics_handler")
        if os.path.isdir(p):
            return p
    sys.exit("gen_uifont: feckless_graphics_handler not found in ../components/ or "
             "../managed_components/ -- run `idf.py reconfigure` in m5tab5/ first, "
             "or pass --feckless DIR")


# --- what the screen draws ------------------------------------------------

YML_LINE = re.compile(r'^\s*(?:"((?:\\.|[^"\\])*)"|one|other|few|many|two|zero)\s*:\s*(?:"((?:\\.|[^"\\])*)"|~)?\s*$')


def unjson(s):
    import json
    return json.loads('"' + s + '"')


def yml_text(root=ROOT):
    text = []
    for f in sorted(glob.glob(os.path.join(root, "i18n", "*.yml"))):
        drawn = False
        for line in open(f, encoding="utf-8"):
            s = line.strip()
            if s.startswith("#"):
                # "# panel.c, remote.html": drawn on the screen if any is C.
                drawn = any(w.strip().endswith((".c", ".h")) for w in s[1:].split(","))
                continue
            m = YML_LINE.match(line)
            if not m or not drawn:
                continue
            for g in m.groups():
                if g:
                    text.append(unjson(g))
    return text


C_TOKENS = re.compile(r'//[^\n]*|/\*.*?\*/|"((?:\\.|[^"\\\n])*)"|\'(?:\\.|[^\'\\\n])*\'', re.S)
C_UESC = re.compile(r'\\u([0-9A-Fa-f]{4})|\\U([0-9A-Fa-f]{8})')


def c_text(root=ROOT):
    text = []
    for f in sorted(glob.glob(os.path.join(root, "main", "*.[ch]"))):
        if f.endswith("_tab.c"):
            continue
        for m in C_TOKENS.finditer(open(f, encoding="utf-8").read()):
            if m.group(1):
                text.append(C_UESC.sub(lambda e: chr(int(e.group(1) or e.group(2), 16)), m.group(1)))
    return text


def arabic_forms(cps):
    """Presentation forms (FB50-FDFF, FE70-FEFF) of the Arabic letters in cps."""
    out = set()
    for cp in list(range(0xFB50, 0xFE00)) + list(range(0xFE70, 0xFF00)):
        d = unicodedata.decomposition(chr(cp))
        if not d.startswith("<"):
            continue
        parts = [int(x, 16) for x in d.split()[1:]]
        if parts and all(p in cps for p in parts):
            out.add(cp)
    return out


# --- what is there --------------------------------------------------------

def builtin_cps(comp):
    src = open(os.path.join(comp, "fonts", "ark12_min", "ark12.c")).read()
    have = set()
    for first, count in re.findall(r"\{ 0x([0-9A-Fa-f]+), 0x([0-9A-Fa-f]+), +\d+ \}", src):
        first, count = int(first, 16), int(count, 16) & 0x7FFF
        have.update(range(first, first + count))
    if not have:
        sys.exit("gen_uifont: no ark12_runs in ark12_min/ark12.c")
    return have


def font_files(comp):
    hdr = open(os.path.join(comp, "include", "gfx_fontfiles.h")).read()
    names = re.findall(r'\{ "([^"]+\.psfu)", \d+u,', hdr)
    if not names:
        sys.exit("gen_uifont: no files listed in gfx_fontfiles.h")
    return names


def read_psf(path):
    """{cp: (w, adv, rows)}, rows with bit 0 leftmost, as fontfiles.c reads them."""
    b = open(path, "rb").read()
    magic, ver, hs, flags, n, cs, h, w = struct.unpack_from("<8I", b)
    if magic != PSF2_MAGIC or h != H or not flags & 1:
        sys.exit(f"gen_uifont: {path}: not a 12-row PSF2 font with a Unicode table")
    adv = b[40:40 + n] if hs >= 40 and b[32:36] == b"FKAD" else None
    rb = (w + 7) // 8
    out = {}
    p = hs + n * cs
    for g in range(n):
        seq = False
        cps = []
        while True:
            c = b[p]
            if c == 0xFF:
                p += 1
                break
            if c == 0xFE:
                seq = True
                p += 1
                continue
            ln = 1 if c < 0x80 else 2 if c < 0xE0 else 3 if c < 0xF0 else 4
            cp = ord(b[p:p + ln].decode("utf-8"))
            p += ln
            if not seq:
                cps.append(cp)
        q = hs + g * cs
        rows = []
        for y in range(H):
            v = int.from_bytes(b[q + y * rb:q + (y + 1) * rb], "big") << (8 * (2 - rb))
            rows.append(sum(1 << x for x in range(w) if v & (0x8000 >> x)))
        gw, ga = (adv[g], adv[g]) if adv else (w, w + 1)
        for cp in cps:
            out.setdefault(cp, (gw, ga, rows))
    return out


# --- the apps' characters (i18n/apps.txt) ----------------------------------

APPS = os.path.join(ROOT, "i18n", "apps.txt")


def apps_text():
    """The characters apps.txt lists: every line not a comment."""
    if not os.path.exists(APPS):
        return ""
    return "".join(l.rstrip("\n") for l in open(APPS, encoding="utf-8") if not l.startswith("#"))


def app_name(d):
    """The app's repository, from its checkout's origin, and the commit."""
    import subprocess
    def git(*a):
        try:
            return subprocess.run(["git", "-C", d] + list(a), capture_output=True,
                                  text=True, check=True).stdout.strip()
        except (OSError, subprocess.CalledProcessError):
            return ""
    url = git("config", "--get", "remote.origin.url")
    name = re.sub(r"\.git$", "", url.rstrip("/").split("/")[-1]) if url else os.path.basename(
        os.path.dirname(d) if os.path.basename(d) == "m5tab5" else d)
    rev = git("rev-parse", "--short", "HEAD")
    return f"{name} {rev}".strip()


def write_apps(dirs):
    chars = set()
    names = []
    for d in dirs:
        d = os.path.abspath(d)
        if not os.path.isdir(os.path.join(d, "i18n")):
            sys.exit(f"gen_uifont: {d} has no i18n/: name an app's m5tab5/ folder")
        names.append(app_name(d))
        chars |= {c for c in "".join(yml_text(d) + c_text(d)) if ord(c) >= 0x80}
    chars = sorted(chars)
    lines = ["".join(chars[i:i + 32]) for i in range(0, len(chars), 32)]
    out = ("# i18n/apps.txt -- the characters the words of the apps Avoidant runs use,\n"
           "# beyond ASCII: their i18n YAML and main/ literals. tools/gen_uifont.py builds\n"
           "# their glyphs in beside Avoidant's own, since an app draws through this\n"
           "# firmware's gfx. GENERATED by `./tools/gen_uifont.py apps` from:\n"
           + "".join(f"#   {n}\n" for n in names)
           + f"# {len(chars)} characters. Lines not starting with # are read, newlines dropped.\n"
           + "\n".join(lines) + "\n")
    open(APPS, "w", encoding="utf-8").write(out)
    print(f"gen_uifont: i18n/apps.txt, {len(chars)} characters from {', '.join(names)}", file=sys.stderr)


# --- the table ------------------------------------------------------------

def generate(comp):
    text = "".join(yml_text() + c_text()) + apps_text()
    want = {ord(c) for c in text if ord(c) >= 0x20}
    want |= arabic_forms(want)
    want -= builtin_cps(comp)
    want = {cp for cp in want if not (cp < 0x80 or 0xFE00 <= cp <= 0xFE0F or cp in (0xA0, 0xAD))}

    names = font_files(comp)
    glyphs = {}
    for name in names:
        for cp, g in read_psf(os.path.join(comp, "fonts", "psf", name)).items():
            if cp in want and cp not in glyphs:
                glyphs[cp] = g
    missing = sorted(want - glyphs.keys())
    if missing:
        print("gen_uifont: in no font, left out: "
              + " ".join(f"U+{cp:04X}" for cp in missing), file=sys.stderr)

    ver = "?"
    m = re.search(r'^version:\s*"?([^"\s]+)', open(os.path.join(comp, "idf_component.yml")).read(), re.M)
    if m:
        ver = m.group(1)
    rows = []
    for cp in sorted(glyphs):
        w, a, r = glyphs[cp]
        rows.append(f"    {{ 0x{cp:05X}, {w:2d}, {a:2d}, {{ " + ", ".join(f"0x{x:03X}" for x in r)
                    + f" }} }},  /* {chr(cp) if unicodedata.category(chr(cp))[0] != 'M' else ' '} */")
    return f"""/*
 * uifont_tab.c -- the glyphs the screen's own text needs beyond
 * ark12_min, Avoidant's and its apps', in every language: {len(glyphs)} of
 * them.
 *
 * GENERATED by tools/gen_uifont.py from the i18n YAML, i18n/apps.txt,
 * main/ sources and feckless_graphics_handler {ver}'s fonts/psf
 * ({", ".join(names)}); do not edit. main/uifont.c draws from it.
 *
 * The glyphs are cut from those files, so they carry their licences:
 * Fusion Pixel -- itself Ark Pixel, Cubic 11 and Galmuri -- and the
 * supplement drawn from Ark are SIL OFL-1.1 (LICENSE-OFL-fusion,
 * LICENSE-OFL-ark, LICENSE-OFL-cubic11, LICENSE-OFL-galmuri,
 * LICENSE-OFL), Arabixel Basic is CC BY 4.0 (LICENSE-CC-BY), as that
 * component's fonts/psf/README.md says; the licences page lists them.
 *
 * SPDX-License-Identifier: OFL-1.1 AND CC-BY-4.0
 */
#include "uifont.h"

const uifont_glyph_t uifont_glyphs[] = {{
{chr(10).join(rows)}
}};
const unsigned uifont_count = {len(glyphs)};
"""


def main():
    argv = sys.argv[1:]
    if argv and argv[0] == "apps":
        dirs = [a for a in argv[1:] if not a.startswith("--")]
        if not dirs:
            sys.exit("gen_uifont: apps DIR... -- each an app's m5tab5/ folder")
        write_apps(dirs)
        return
    out = generate(find_feckless(argv))
    old = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else None
    if "check" in argv:
        if old != out:
            sys.exit("gen_uifont: main/uifont_tab.c is stale -- run ./tools/gen_uifont.py")
        print("gen_uifont: main/uifont_tab.c is current")
        return
    if old != out:
        open(OUT, "w", encoding="utf-8").write(out)
    n = out.count("\n    { 0x")
    print(f"gen_uifont: {n} glyphs, {n * 32} bytes", file=sys.stderr)


if __name__ == "__main__":
    main()
