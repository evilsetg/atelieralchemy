#!/usr/bin/env python3
"""Translation files: Data/Interface/Translations/AtelierAlchemy_<LANGUAGE>.txt.

Skyrim's format: UTF-16 LE with a BOM, one "$KEY<Tab>text" per line. The English file is
generated - from the Tr("$AA_...", "English") calls in src/ and from the names and
descriptions in the data - so it always lists every key.

i18n/<LANGUAGE>.json remembers, per key, the English a translation was made from. A key whose
English has changed since is outdated until the translation is edited or accepted. Usage:

    python3 tools/i18n.py                 # rewrite the English file, report on translations
    python3 tools/i18n.py --check         # fail if the English file is out of date
    python3 tools/i18n.py --sync GERMAN   # create/update AtelierAlchemy_GERMAN.txt: keeps its
                                          # translations, adds new keys in English, drops old ones
    python3 tools/i18n.py --todo GERMAN   # list what needs translating, with the old English
    python3 tools/i18n.py --accept GERMAN $AA_Key...  # the translation still fits the new English
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_assets import EFFECTS  # noqa: E402
from validate_data import DEFAULT_DIR, load  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
TRANSLATIONS = ROOT / "data" / "Interface" / "Translations"
SNAPSHOTS = ROOT / "i18n"
PREFIX = "AtelierAlchemy_"

# Tr("$AA_Key", "English" "continued", args...) - adjacent literals are joined, as in C++.
TR_CALL = re.compile(r'\bTr\(\s*"(\$AA_[A-Za-z0-9_]+)"\s*,\s*((?:"(?:[^"\\]|\\.)*"\s*)+)')
LITERAL = re.compile(r'"((?:[^"\\]|\\.)*)"')
PLACEHOLDER = re.compile(r"(?<!\{)\{[^{}]*\}")


def slugify(name: str) -> str:
    """Same as atelier::Slugify (src/core/Text.cpp)."""
    out = ""
    for c in name:
        if c.isascii() and c.isalnum():
            out += c.lower()
        elif c in " -_" and out and out[-1] != "_":
            out += "_"
    return out.rstrip("_")


def cpp_unescape(text: str) -> str:
    return re.sub(r"\\(.)", lambda m: {"n": "\n", "t": "\t"}.get(m.group(1), m.group(1)), text)


def escape(text: str) -> str:
    return text.replace("\\", "\\\\").replace("\n", "\\n").replace("\t", "\\t")


def unescape(text: str) -> str:
    return re.sub(r"\\([nt\\])", lambda m: {"n": "\n", "t": "\t", "\\": "\\"}[m.group(1)], text)


class Table:
    def __init__(self) -> None:
        self.entries: dict[str, str] = {}
        self.errors: list[str] = []

    def add(self, key: str, text: str, where: str) -> None:
        if key in self.entries and self.entries[key] != text:
            self.errors.append(f"{where}: {key} is already '{self.entries[key]}', not '{text}'")
            return
        self.entries.setdefault(key, text)


def code_strings(table: Table) -> None:
    for path in sorted(SRC.rglob("*")):
        if path.suffix not in {".cpp", ".h"}:
            continue
        source = path.read_text(encoding="utf-8")
        for match in TR_CALL.finditer(source):
            text = "".join(cpp_unescape(m.group(1)) for m in LITERAL.finditer(match.group(2)))
            line = source.count("\n", 0, match.start()) + 1
            table.add(match.group(1), text, f"{path.relative_to(ROOT)}:{line}")


def data_strings(table: Table) -> None:
    # Later files add to and override earlier ones, as in Database::Load.
    recipes: dict[str, dict] = {}
    traits: dict[str, dict] = {}
    catalysts: dict[str, dict] = {}
    effects: dict[str, dict] = {}
    patterns: dict[str, list] = {}
    categories: list[str] = []
    for path in sorted(DEFAULT_DIR.glob("*.json")):
        doc = load(path)
        recipes.update({r["id"]: r for r in doc.get("recipes", [])})
        traits.update({t["id"]: t for t in doc.get("traits", [])})
        catalysts.update({c["item"]: c for c in doc.get("catalysts", [])})
        effects.update(doc.get("effects", {}))
        patterns.update(doc.get("ringPatterns", {}))
        categories += list(doc.get("categoryKeywords", {}))
        for ingredient in doc.get("ingredients", []):
            categories += ingredient.get("categories", [])

    for rid, recipe in recipes.items():
        where = f"recipe {rid}"
        table.add(f"$AA_Recipe_{rid}", recipe.get("name", rid), where)
        if recipe.get("description"):
            table.add(f"$AA_Recipe_{rid}_Desc", recipe["description"], where)
        categories += recipe.get("categories", [])
        categories += [req["category"] for req in recipe.get("ingredients", []) if "category" in req]
        for i, rule in enumerate(recipe.get("unlocks", []), start=1):
            if rule.get("hint"):
                table.add(f"$AA_Recipe_{rid}_Hint{i}", rule["hint"], where)
    # Line names and labels are shared: the same word means the same in every recipe.
    for rid, recipe in recipes.items():
        for line in recipe.get("lines", []):
            if line.get("name"):
                table.add(f"$AA_Line_{slugify(line['name'])}", line["name"], f"recipe {rid}")
            for tier in line.get("tiers", []):
                if tier.get("label"):
                    table.add(f"$AA_Label_{slugify(tier['label'])}", tier["label"], f"recipe {rid}")
    for name in sorted(set(categories) | {"Potions", "Poisons", "Misc"}):
        table.add(f"$AA_Category_{slugify(name)}", name, "categories")
    for tid, trait in traits.items():
        table.add(f"$AA_Trait_{tid}", trait.get("name", tid), f"trait {tid}")
        if trait.get("description"):
            table.add(f"$AA_Trait_{tid}_Desc", trait["description"], f"trait {tid}")
    for item, catalyst in catalysts.items():
        if catalyst.get("description"):
            table.add(f"$AA_Catalyst_{item}_Desc", catalyst["description"], f"catalyst {item}")
    for name in patterns:
        table.add(f"$AA_Ring_{name}", name.replace("_", " "), "ring patterns")
    # The plugin's own magic effects (tools/build_assets.py), renamed in game by their effects.json key.
    for edid, name, description, *_ in EFFECTS:
        key = edid.removeprefix("AA_Alch")
        if key not in effects:
            table.errors.append(f"build_assets.py: effect {edid} has no effects.json entry '{key}'")
            continue
        table.add(f"$AA_Effect_{key}", name, "effects")
        table.add(f"$AA_Effect_{key}_Desc", description, "effects")
    # A font file in SKSE/Plugins/AtelierAlchemy/fonts for letters Alegreya Sans lacks.
    table.add("$AA_FallbackFont", "", "fonts")


def read_file(path: Path) -> dict[str, str]:
    raw = path.read_bytes()
    if raw.startswith(b"\xff\xfe") or raw.startswith(b"\xfe\xff"):
        text = raw.decode("utf-16")
    else:
        text = raw.decode("utf-8-sig")
    entries = {}
    for line in text.splitlines():
        if line.startswith("$") and "\t" in line:
            key, value = line.split("\t", 1)
            entries[key] = unescape(value.lstrip("\t"))
    return entries


def render(entries: dict[str, str]) -> bytes:
    text = "".join(f"{key}\t{escape(value)}\r\n" for key, value in entries.items())
    return b"\xff\xfe" + text.encode("utf-16-le")


def placeholder_problem(english: str, text: str) -> str | None:
    """Why std::format would reject text with english's arguments (the plugin then shows English).

    A translation may leave values out, reorder them with {0} {1}, and drop a format spec, but
    a spec it keeps must be the English one ("{:.0f}" stays "{:.0f}", or "{1:.0f}")."""
    specs = [m.partition(":")[2] for m in (p[1:-1] for p in PLACEHOLDER.findall(english))]
    fields = [m[1:-1].partition(":") for m in PLACEHOLDER.findall(text)]
    if not fields:
        return None
    indexed = [f[0] != "" for f in fields]
    if any(indexed) and not all(indexed):
        return "mixes {} and {0}-style placeholders"
    for n, (index, _, spec) in enumerate(fields):
        if index and not index.isdigit():
            return f"has an unknown placeholder {{{index}}}"
        i = int(index) if index else n
        if i >= len(specs):
            return f"uses more values than the English, which has {len(specs)}"
        if spec and spec != specs[i]:
            shown = f"{{:{specs[i]}}}" if specs[i] else "{}"
            return f"formats value {i} as '{{:{spec}}}', the English as '{shown}'"
    return None


class Language:
    """A translation file and its snapshot: {key: {"english": ..., "translation": ...}}, the
    English each translation was last checked against."""

    def __init__(self, name: str, english: dict[str, str]) -> None:
        self.name = name
        self.english = english
        self.path = TRANSLATIONS / f"{PREFIX}{name}.txt"
        self.snapshot_path = SNAPSHOTS / f"{name}.json"
        self.entries = read_file(self.path) if self.path.exists() else {}
        self.snapshot: dict[str, dict[str, str]] = (
            json.loads(self.snapshot_path.read_text(encoding="utf-8")) if self.snapshot_path.exists() else {}
        )

    def state(self, key: str) -> str:
        """missing, untranslated, outdated, edited (changed since the snapshot) or done."""
        english, text, seen = self.english[key], self.entries.get(key), self.snapshot.get(key)
        if text is None:
            return "missing"
        unchanged = seen is not None and seen["translation"] == text
        if text == english or (unchanged and text == seen["english"]):
            return "untranslated"  # still the English, maybe an older one
        if unchanged:
            return "done" if seen["english"] == english else "outdated"
        return "edited"

    def update(self, sync: bool) -> None:
        """Records edited translations against the current English. With sync, also fills in
        missing keys, refreshes untranslated ones to the current English and drops old keys."""
        snapshot = {}
        entries = {}
        for key, english in self.english.items():
            state = self.state(key)
            if sync and state in {"missing", "untranslated"}:
                self.entries[key] = english
                state = "edited"
            if state == "edited" or (state == "untranslated" and self.entries[key] == english):
                snapshot[key] = {"english": english, "translation": self.entries[key]}
            elif state != "missing":
                snapshot[key] = self.snapshot[key]  # done, outdated, or still an older English
            if key in self.entries:
                entries[key] = self.entries[key]
        if sync:
            self.entries = entries
        self.snapshot = snapshot

    def accept(self, keys: list[str]) -> list[str]:
        errors = [] if keys else ["name the keys to accept, e.g. --accept GERMAN $AA_ErrorNoTier"]
        for key in keys:
            if key not in self.english:
                errors.append(f"{key} is not a key")
            elif key not in self.entries:
                errors.append(f"{key} is not in {self.path.name}")
            else:
                self.snapshot[key] = {"english": self.english[key], "translation": self.entries[key]}
        return errors

    def save(self, write_translation: bool) -> None:
        if write_translation:
            content = render(self.entries)
            if not self.path.exists() or self.path.read_bytes() != content:
                self.path.write_bytes(content)
                print(f"wrote {self.path.relative_to(ROOT)}")
        if not self.path.exists():
            return  # --todo for a language nobody has started yet
        content = json.dumps(self.snapshot, ensure_ascii=False, indent=2) + "\n"
        if not self.snapshot_path.exists() or self.snapshot_path.read_text(encoding="utf-8") != content:
            SNAPSHOTS.mkdir(exist_ok=True)
            self.snapshot_path.write_text(content, encoding="utf-8", newline="\n")
            print(f"wrote {self.snapshot_path.relative_to(ROOT)}")

    def keys(self) -> list[str]:
        return [k for k in self.english if self.english[k]]  # $AA_FallbackFont is empty in English

    def report(self) -> int:
        states = {key: self.state(key) for key in self.keys()}
        count = lambda *names: sum(1 for s in states.values() if s in names)
        obsolete = sum(1 for k in self.entries if k not in self.english)
        outdated = [k for k, s in states.items() if s == "outdated"]
        print(
            f"{self.name}: {count('done', 'edited', 'outdated')}/{len(states)} translated, "
            f"{count('outdated')} outdated, {count('missing')} missing, {count('untranslated')} still English, "
            f"{obsolete} obsolete"
        )
        if outdated:
            print(f"  outdated: {', '.join(outdated)} (see --todo {self.name})")
        status = 0
        for key in self.keys():
            if key in self.entries and (problem := placeholder_problem(self.english[key], self.entries[key])):
                print(f"  error: {key} {problem}")
                status = 1
        return status

    def todo(self) -> None:
        for wanted in ("outdated", "missing", "untranslated"):
            for key in self.keys():
                if self.state(key) != wanted:
                    continue
                print(f"\n{wanted} {key}")
                if wanted == "outdated":
                    print(f"  was:   {escape(self.snapshot[key]['english'])}")
                    print(f"  now:   {escape(self.english[key])}")
                    print(f"  yours: {escape(self.entries[key])}")
                else:
                    print(f"  English: {escape(self.english[key])}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="fail if the English file is out of date")
    parser.add_argument("--sync", metavar="LANGUAGE", help="create or update the file for LANGUAGE, e.g. GERMAN")
    parser.add_argument("--todo", metavar="LANGUAGE", help="list the outdated, missing and untranslated keys of LANGUAGE")
    parser.add_argument(
        "--accept", nargs="+", metavar=("LANGUAGE", "KEY"), help="mark translations as still fitting the current English"
    )
    args = parser.parse_args()

    table = Table()
    code_strings(table)
    data_strings(table)
    for error in table.errors:
        print(f"error: {error}")
    if table.errors:
        return 1

    english_path = TRANSLATIONS / f"{PREFIX}ENGLISH.txt"
    content = render(table.entries)
    if args.check:
        if not english_path.exists() or english_path.read_bytes() != content:
            print(f"{english_path.relative_to(ROOT)} is out of date: run tools/i18n.py")
            return 1
    elif not english_path.exists() or english_path.read_bytes() != content:
        TRANSLATIONS.mkdir(parents=True, exist_ok=True)
        english_path.write_bytes(content)
        print(f"wrote {english_path.relative_to(ROOT)}")
    print(f"ENGLISH: {len(table.entries)} keys")

    names = {path.stem.removeprefix(PREFIX) for path in TRANSLATIONS.glob(f"{PREFIX}*.txt")} - {"ENGLISH"}
    for arg in (args.sync, args.todo, args.accept and args.accept[0]):
        if arg:
            names.add(arg.upper())
    languages = {name: Language(name, table.entries) for name in sorted(names)}

    status = 0
    for name, language in languages.items():
        sync = bool(args.sync) and name == args.sync.upper()
        if not args.check:
            language.update(sync)
            if args.accept and name == args.accept[0].upper():
                for error in language.accept(args.accept[1:]):
                    print(f"error: {error}")
                    status = 1
            language.save(write_translation=sync)
        status |= language.report()
    if args.todo:
        languages[args.todo.upper()].todo()
    return status


if __name__ == "__main__":
    sys.exit(main())
