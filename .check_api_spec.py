#!/usr/bin/env python3
"""Fail if docs/openapi.yaml and the firmware disagree on routes, settings or /about fields.

Compares names only, not types, defaults or behaviour, and only top-level /about fields.
Needs PyYAML.
"""

import re
import sys
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parent

# Pages for browsers, not part of the REST API. Routes registered with a variable instead
# of a string literal (the UI bundles) are not matched below at all.
NOT_API = {("GET", "/"), ("GET", "/description.xml")}

# Routes registered with HTTP_ANY: the spec only has to document one method.
ANY = "ANY"

# A JSON key in brackets: ["x"], [F("x")] or [FPSTR("x")]
KEY = r'\[(?:FPSTR\(|F\()?"(\w+)"\)?\]'


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def anonymous(path):
    """Replace path variables, which are named differently in code and spec."""
    return re.sub(r":\w+|\{[^}]+\}", "{}", path)


def code_routes():
    source = read("lib/WebServer/MiLightHttpServer.cpp")
    routes = set()
    for path, chain in re.findall(
        r'buildHandler\("([^"]+)"\)(.*?)(?=server\.buildHandler\(|server\.clearBuilders\()', source, re.S
    ):
        methods = re.findall(r"\.on(?:Simple)?\(\s*HTTP_(\w+)", chain)
        if ".handleOTA(" in chain:
            methods.append("POST")
        if not methods:
            sys.exit(f"Cannot tell which methods {path} handles. Update {Path(__file__).name}.")
        routes |= {(method, anonymous(path)) for method in methods}
    routes |= {
        (method, anonymous(path))
        for path, method in re.findall(r'httpServer->on\(\s*"([^"]+)",\s*HTTP_(\w+)', read("src/main.cpp"))
    }
    return routes - NOT_API


def spec_routes(spec):
    verbs = {"get", "put", "post", "delete", "patch"}
    return {
        (verb.upper(), anonymous(path))
        for path, item in spec["paths"].items()
        for verb in item
        if verb in verbs
    }


def code_settings():
    """Declared keys. Exits if one is declared but not both read and written."""
    keys = dict(re.findall(r'(\w+)\[\] PROGMEM = "(\w+)"', read("lib/Settings/Settings.h")))
    source = read("lib/Settings/Settings.cpp")
    for function, exempt in (("applyFields", set()), ("serialize", {"GROUP_ID_ALIASES"})):
        body = re.search(rf"^\w+ Settings::{function}\(.*?^}}", source, re.S | re.M).group(0)
        unused = set(keys) - exempt - set(re.findall(r"SettingsKeys::(\w+)", body))
        if unused:
            sys.exit(f"Settings::{function}() does not use: {', '.join(sorted(unused))}")
    return set(keys.values())


def code_about():
    fields = set(re.findall(r"\bobj" + KEY, read("lib/Settings/AboutHelper.cpp")))
    server = read("lib/WebServer/MiLightHttpServer.cpp")
    handler = re.search(r"::handleAbout\(.*?\n}", server, re.S)
    fields |= set(re.findall(r"response\.json" + KEY, handler.group(0)))
    callback = re.search(r"void aboutHandler\(.*?\n}", read("src/main.cpp"), re.S)
    fields |= set(re.findall(r"\bjson" + KEY, callback.group(0)))
    return fields


def main():
    spec = yaml.safe_load(read("docs/openapi.yaml"))
    schemas = spec["components"]["schemas"]

    in_code, in_spec = code_routes(), spec_routes(spec)
    for route in {r for r in in_code if r[0] == ANY}:
        in_code.remove(route)
        in_code |= {r for r in in_spec if r[1] == route[1]} or {route}

    problems = 0
    for what, code, documented in (
        ("route", in_code, in_spec),
        ("setting", code_settings(), set(schemas["Settings"]["properties"])),
        ("/about field", code_about(), set(schemas["About"]["properties"])),
    ):
        if not code:
            sys.exit(f"Found no {what}s in the code. Update {Path(__file__).name}.")
        for title, names in (
            ("missing from the spec", code - documented),
            ("in the spec but not in the code", documented - code),
        ):
            for name in sorted(names):
                problems += 1
                print(f"{what} {title}: {name if isinstance(name, str) else ' '.join(name)}")
        print(f"checked {len(code)} {what}s")

    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
