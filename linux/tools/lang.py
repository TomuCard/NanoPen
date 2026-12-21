#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The iPod's on-screen text in one language, from lang/LANG.txt.

  python3 tools/lang.py LANG OUT_H OUT_SH     (make runs it)
  python3 tools/lang.py --check               every lang/*.txt, nothing written

lang/en.txt is the reference: it has every key. LANG's file gives the
translations; a key it leaves out is the English text (with a warning), a
key English does not have is an error, and so is a %s or %d that is not
the same, in the same order, as in English. Text the screen's font cannot
draw (initramfs/ui.h's ui_next()) is a warning: it would show as "?".

OUT_H: a C header, one "#define L_KEY "text"" a key (the programs include
it through ui.h). OUT_SH: the SH_ keys as shell variables, for the scripts
of perso/scripts (/etc/nanopen-lang on the iPod). TERM_ and SH_ keys are
shown by the terminal, which draws ASCII only: their accents are taken off.
A file is only written when what it holds changes, so that a new .env does
not rebuild every program.
"""
import os
import re
import sys
import unicodedata

HERE = os.path.dirname(os.path.abspath(__file__))
LANG_DIR = os.path.join(HERE, "..", "lang")
UI_H = os.path.join(HERE, "..", "initramfs", "ui.h")
LINE = re.compile(r'^([A-Z][A-Z0-9_]*)\s*=\s*"((?:[^"\\]|\\.)*)"\s*(?:#.*)?$')
FORMAT = re.compile(r"%[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z|j|t)?[diouxXcsp]")
ESCAPES = {'"': '"', "\\": "\\", "n": "\n", "t": "\t"}
# what the terminal cannot draw, put plainly (the rest: accents taken off)
PLAIN = {"«": '"', "»": '"', "’": "'", "‘": "'", "“": '"', "”": '"', "…": "...",
         "–": "-", "—": "-", " ": " ", " ": " ", "ß": "ss", "æ": "ae", "Æ": "AE",
         "œ": "oe", "Œ": "OE", "°": "o", "·": ".", "•": "*", "£": "L"}


class Bad(Exception):
    pass


def read(path):
    """KEY -> text, in the file's order; Bad on a line that is not one"""
    out = {}
    with open(path, encoding="utf-8") as f:
        for n, raw in enumerate(f, 1):
            s = raw.strip()
            if not s or s.startswith("#"):
                continue
            m = LINE.match(s)
            if not m:
                raise Bad('%s:%d: not KEY = "text": %s' % (path, n, s[:60]))
            key, body = m.group(1), m.group(2)
            if key in out:
                raise Bad("%s:%d: %s is there twice" % (path, n, key))
            text, i = "", 0
            while i < len(body):
                c = body[i]
                if c == "\\":
                    e = body[i + 1]
                    if e not in ESCAPES:
                        raise Bad("%s:%d: \\%s: only \\\" \\\\ \\n \\t" % (path, n, e))
                    text += ESCAPES[e]
                    i += 2
                else:
                    text += c
                    i += 1
            out[key] = text
    return out


def drawable():
    """the characters ui_next() maps to the font, besides printable ASCII"""
    src = open(UI_H, encoding="utf-8").read()
    table = src[src.index("ui_next("):]
    table = table[:table.index("};")]
    return {chr(int(u, 16)) for u, _ in re.findall(r"\{\s*0x([0-9a-fA-F]+),\s*0x([0-9a-fA-F]+)\s*\}", table)}


def ascii_only(text):
    out = ""
    for c in text:
        if c in PLAIN:
            out += PLAIN[c]
        elif ord(c) < 128:
            out += c
        else:
            base = "".join(x for x in unicodedata.normalize("NFKD", c) if not unicodedata.combining(x))
            out += base if base and all(ord(x) < 128 for x in base) else "?"
    return out


def c_string(text):
    out = ""
    for c in text:
        if c in '"\\':
            out += "\\" + c
        elif c == "\n":
            out += "\\n"
        elif c == "\t":
            out += "\\t"
        elif ord(c) < 32:
            raise Bad("a control character in %r" % text)
        else:
            out += c
    return '"' + out + '"'


def merge(lang, warn):
    """the reference with lang's translations over it; Bad on an error"""
    ref = read(os.path.join(LANG_DIR, "en.txt"))
    if lang == "en":
        got = ref
    else:
        path = os.path.join(LANG_DIR, lang + ".txt")
        if not os.path.exists(path):
            have = sorted(f[:-4] for f in os.listdir(LANG_DIR) if f.endswith(".txt"))
            raise Bad("NANOPEN_LANG=%s: no lang/%s.txt (there are: %s)" % (lang, lang, ", ".join(have)))
        got = read(path)
    extra = [k for k in got if k not in ref]
    if extra:
        raise Bad("lang/%s.txt: %s not in lang/en.txt (a typo?)" % (lang, ", ".join(extra)))
    missing = [k for k in ref if k not in got]
    if missing:
        warn("lang/%s.txt: %d not translated, in English: %s" % (lang, len(missing), ", ".join(missing)))
    font = drawable()
    out = {}
    for key, en in ref.items():
        text = got.get(key, en)
        if FORMAT.findall(text) != FORMAT.findall(en):
            raise Bad("lang/%s.txt: %s: %s where English has %s" %
                      (lang, key, " ".join(FORMAT.findall(text)) or "no %",
                       " ".join(FORMAT.findall(en)) or "no %"))
        if key.startswith(("TERM_", "SH_")):
            text = ascii_only(text)
        else:
            odd = sorted({c for c in text if not (" " <= c < "\x7f") and c not in font and c != "\n"})
            if odd:
                warn("lang/%s.txt: %s: the iPod's font has no %s (shown as ?)" % (lang, key, " ".join(odd)))
        out[key] = text
    return out


def write_if_changed(path, data):
    try:
        with open(path, encoding="utf-8") as f:
            if f.read() == data:
                return
    except OSError:
        pass
    with open(path + ".tmp", "w", encoding="utf-8") as f:
        f.write(data)
    os.replace(path + ".tmp", path)


def main():
    def warn(m):
        print("lang: " + m, file=sys.stderr)

    a = sys.argv[1:]
    try:
        if a == ["--check"]:
            for f in sorted(os.listdir(LANG_DIR)):
                if f.endswith(".txt"):
                    merge(f[:-4], warn)
            print("lang: every lang/*.txt can be built")
            return 0
        if len(a) != 3 or not re.fullmatch(r"[a-z]{2,3}(_[A-Z]{2})?", a[0]):
            sys.exit(__doc__)
        lang, out_h, out_sh = a
        text = merge(lang, warn)
    except Bad as e:
        print("lang: " + str(e), file=sys.stderr)
        return 1
    h = ["/* The iPod's on-screen text, from lang/%s.txt (NANOPEN_LANG=%s) by" % (lang, lang),
         " * tools/lang.py. Generated: edit the files of lang/ instead. */",
         "#ifndef NANOPEN_LANG_H", "#define NANOPEN_LANG_H",
         '#define NANOPEN_LANG "%s"' % lang]
    h += ["#define L_%s %s" % (k, c_string(v)) for k, v in text.items() if not k.startswith("SH_")]
    h += ["#endif", ""]
    sh = ["# The terminal scripts' text, from lang/%s.txt by tools/lang.py (generated)." % lang]
    sh += ["L_%s='%s'" % (k, v.replace("'", "'\\''")) for k, v in text.items() if k.startswith("SH_")]
    sh += [""]
    write_if_changed(out_h, "\n".join(h))
    write_if_changed(out_sh, "\n".join(sh))
    return 0


if __name__ == "__main__":
    sys.exit(main())
