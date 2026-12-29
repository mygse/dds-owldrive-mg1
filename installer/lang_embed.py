#!/usr/bin/env python3
"""Puts the page texts (installer/lang/en.json, tr.json, ru.json) into installer/index.html, so the page stays one file.

    python installer/lang_embed.py                    write the texts into index.html (after every change of a json file)
    python installer/lang_embed.py --check            change nothing; exit 1 when index.html is out of date or a language file is wrong
    python installer/lang_embed.py --without PREFIX   first delete every key that starts with PREFIX from the three json files

A text may hold {name} (a value) and {name|form|form|form} (the word form that fits the number: English one / other, Turkish one
form, Russian one / few / many)."""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PAGE = os.path.join(HERE, "index.html")
LANGS = ("en", "tr", "ru")
BEGIN, END = "/* LANG-BEGIN: written by lang_embed.py from lang/*.json, do not edit here */", "/* LANG-END */"
HOLDER = re.compile(r"\{(\w+)((?:\|[^{}|]*)*)\}")
FORMS = {"en": 2, "tr": 1, "ru": 3}


def path(lang):
    return os.path.join(HERE, "lang", lang + ".json")


def load():
    out = {}
    for lang in LANGS:
        with open(path(lang), encoding="utf-8") as f:
            out[lang] = json.load(f)
    return out


def holders(text):
    """The placeholders of a text; a plural one counts as another placeholder than the plain value."""
    return sorted({name + ("|" if forms else "") for name, forms in HOLDER.findall(text)})


def problems(texts):
    """Everything that is wrong with the language files, one line each."""
    out, en = [], texts["en"]
    for lang in LANGS:
        t = texts[lang]
        out += ["%s: key missing: %s" % (lang, k) for k in en if k not in t] + ["%s: key not in en: %s" % (lang, k) for k in t if k not in en]
        for k in t:
            if not isinstance(t[k], str) or not t[k].strip():
                out.append("%s: empty text: %s" % (lang, k))
                continue
            if k in en and holders(t[k]) != holders(en[k]):
                out.append("%s: other placeholders than en: %s" % (lang, k))
            if k in en and sorted(re.findall(r"</?[a-z][^>]*>|&\w+;", t[k])) != sorted(re.findall(r"</?[a-z][^>]*>|&\w+;", en[k])):
                out.append("%s: other markup than en: %s" % (lang, k))
            for name, forms in HOLDER.findall(t[k]):
                if forms and forms.count("|") != FORMS[lang]:
                    out.append("%s: %d word forms expected: %s" % (lang, FORMS[lang], k))
    return out


def embedded(html, texts):
    """The page with the texts between the two marks."""
    if html.count(BEGIN) != 1 or html.count(END) != 1:
        raise SystemExit("STOP: the LANG marks were not found exactly once in index.html")
    a, b = html.index(BEGIN) + len(BEGIN), html.index(END)
    block = "\nvar LANG = {\n" + ",\n".join('"%s": %s' % (l, json.dumps(texts[l], ensure_ascii=False, indent=0).replace("</", "<\\/")) for l in LANGS) + "\n};\n"
    return html[:a] + block + html[b:]


def main(argv):
    if "--without" in argv:
        prefix = argv[argv.index("--without") + 1]
        for lang, t in load().items():
            with open(path(lang), "w", encoding="utf-8", newline="\n") as f:
                f.write(json.dumps({k: v for k, v in t.items() if not k.startswith(prefix)}, ensure_ascii=False, indent=1) + "\n")
    texts = load()
    bad = problems(texts)
    if bad:
        print("\n".join(bad))
        return 1
    with open(PAGE, encoding="utf-8", newline="") as f:
        html = f.read()
    new = embedded(html, texts)
    if "--check" in argv:
        if new != html:
            print("index.html is out of date: run  python installer/lang_embed.py")
            return 1
        print("index.html is in step with lang/*.json (%d texts in %d languages)" % (len(texts["en"]), len(LANGS)))
        return 0
    if new != html:
        with open(PAGE, "w", encoding="utf-8", newline="") as f:
            f.write(new)
    print("%d texts in %d languages are in index.html" % (len(texts["en"]), len(LANGS)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
