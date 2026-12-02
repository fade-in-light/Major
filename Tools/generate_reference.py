#!/usr/bin/env python3
"""Genere un index Markdown des en-tetes publics du SDK.

Ce n'est pas Doxygen : le script extrait les declarations (types, fonctions,
proprietes UPROPERTY) et produit un index navigable, verifie par rapport aux
fichiers reellement livres. Doxygen reste la reference HTML complete.
"""

from __future__ import annotations

import argparse
import re
from pathlib import Path

TYPE_RE = re.compile(
    r"^\s*(?:UCLASS|USTRUCT|UENUM|UINTERFACE)\s*\([^)]*\)\s*$"
    r"|^\s*(?:class|struct|enum\s+class)\s+(?:[A-Z0-9_]+_API\s+)?([A-Za-z_][A-Za-z0-9_]*)"
)
MEMBER_RE = re.compile(
    r"^\s*(?:virtual\s+|static\s+|inline\s+|explicit\s+|constexpr\s+|FORCEINLINE\s+)*"
    r"(?:[A-Za-z_][A-Za-z0-9_:<>,\s\*&]+?)\s+"
    r"([A-Za-z_][A-Za-z0-9_]*)\s*\([^;{}]*\)\s*(?:const)?\s*(?:override)?\s*(?:= 0)?\s*;"
)
UPROPERTY_RE = re.compile(r"^\s*UPROPERTY\s*\(([^)]*)\)")
FIELD_RE = re.compile(
    r"^\s*(?:[A-Za-z_][A-Za-z0-9_:<>,\s\*&]+?)\s+([A-Za-z_][A-Za-z0-9_]*)\s*(?:=[^;]*)?;"
)


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def describe(path: Path) -> list[str]:
    lines = strip_comments(path.read_text(encoding="utf-8", errors="replace")).splitlines()
    entries: list[str] = []
    pending_uproperty = ""
    for line in lines:
        if UPROPERTY_RE.match(line):
            pending_uproperty = "propriete"
            continue
        type_match = TYPE_RE.match(line)
        if type_match:
            name = type_match.group(1)
            if name:
                kind = "type"
                entries.append(f"- `{kind}` `{line.strip()}`")
            continue
        member = MEMBER_RE.match(line)
        if member:
            entries.append(f"- methode `{member.group(1)}` : `{line.strip()}`")
            pending_uproperty = ""
            continue
        if pending_uproperty:
            field = FIELD_RE.match(line)
            if field:
                entries.append(f"- propriete `{field.group(1)}` : `{line.strip()}`")
                pending_uproperty = ""
    return entries


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--include", default="SDK/Include")
    parser.add_argument("--output", default="Docs/API/Reference.md")
    parser.add_argument("--version", default="1.0.0")
    args = parser.parse_args()

    include = Path(args.include)
    if not include.is_dir():
        raise SystemExit(f"repertoire introuvable : {include}")

    headers = sorted(include.rglob("*.h"))
    sections: list[str] = []
    for header in headers:
        relative = header.relative_to(include).as_posix()
        entries = describe(header)
        if not entries:
            entries = ["- (aucune declaration publique detectee)"]
        sections.append(f"### `{relative}`\n\n" + "\n".join(entries))

    output = Path(args.output)
    output.parent.mkdir(parents=True, exist_ok=True)
    body = [
        f"# Reference API ScenoSuite {args.version}",
        "",
        "Index **genere automatiquement** depuis les en-tetes de `SDK/Include` par",
        "`Tools/generate_reference.py`. Il liste les types et signatures declares ;",
        "les commentaires de contrat restent dans les en-tetes. Doxygen n'a pas ete",
        "execute sur cette machine (voir `Docs/Doxyfile`).",
        "",
        f"En-tetes indexes : **{len(headers)}**.",
        "",
        "## Sommaire",
        "",
    ]
    for header in headers:
        relative = header.relative_to(include).as_posix()
        anchor = relative.replace("/", "").replace(".", "").replace("_", "").lower()
        body.append(f"- [{relative}](#{anchor})")
    body.extend(["", "## Declarations", ""])
    for section, header in zip(sections, headers):
        relative = header.relative_to(include).as_posix()
        anchor = relative.replace("/", "").replace(".", "").replace("_", "").lower()
        body.append(f'<a id="{anchor}"></a>')
        body.append(section)
        body.append("")
    output.write_text("\n".join(body) + "\n", encoding="utf-8")
    print(f"{len(headers)} en-tetes -> {output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
