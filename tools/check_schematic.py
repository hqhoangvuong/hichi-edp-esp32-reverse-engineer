#!/usr/bin/env python3
"""Validate schematic.yaml and print the derived netlist + BOM.

Usage:
    python3 tools/check_schematic.py reverse-engineering/schematic.yaml         # report
    python3 tools/check_schematic.py reverse-engineering/schematic.yaml --json  # JSON export

Exit code: 0 = no errors (warnings allowed), 1 = errors found.
Requires: PyYAML  (pip install pyyaml)
"""
import json
import re
import sys
from collections import defaultdict

import yaml

NET_NAME = re.compile(r"^\+?[A-Z0-9_]+$")


def load(path):
    with open(path, encoding="utf-8") as f:
        return yaml.safe_load(f)


def check(doc):
    errors, warnings, infos = [], [], []
    nets_meta = doc.get("nets") or {}
    comps = doc.get("components") or []
    rules = doc.get("mcu_pin_rules") or {}

    # --- declared nets are well-formed
    for name in nets_meta:
        if not NET_NAME.match(str(name)):
            errors.append(f"Net name '{name}' is not UPPER_SNAKE (optional leading '+').")

    # --- build connectivity from component pin maps
    netlist = defaultdict(list)          # net -> ["U1.GPIO0", ...]
    nc_pins = []
    refs = set()
    for c in comps:
        ref = c.get("ref")
        if not ref:
            errors.append(f"Component without ref: {c}")
            continue
        if ref in refs:
            errors.append(f"Duplicate ref {ref}.")
        refs.add(ref)
        pins = c.get("pins") or {}
        if not pins:
            errors.append(f"{ref} has no pins.")
        for pin, net in pins.items():
            node = f"{ref}.{pin}"
            if net is None:
                nc_pins.append(node)
                continue
            if net not in nets_meta:
                errors.append(f"{node} uses undeclared net '{net}'. Add it under nets:.")
            netlist[net].append(node)

    # --- net-level checks
    for name, meta in nets_meta.items():
        meta = meta or {}
        nodes = netlist.get(name, [])
        if not nodes:
            warnings.append(f"Net '{name}' is declared but not used by any pin.")
        elif len(nodes) == 1 and not meta.get("allow_single"):
            warnings.append(f"Net '{name}' has only one connection ({nodes[0]}) — dangling?")
        elif len(nodes) == 1:
            warnings.append(f"Net '{name}' is single-ended by declaration ({nodes[0]}) — review.")
        src = meta.get("source")
        if meta.get("kind") == "power":
            if not src:
                warnings.append(f"Power net '{name}' has no 'source'.")
            elif src not in nodes:
                errors.append(f"Power net '{name}' source {src} is not connected to it.")

    # --- MCU capability rules
    mcu = rules.get("component")
    caps = rules.get("capabilities") or {}
    cautions = rules.get("cautions") or {}
    if mcu:
        mcu_pins = next((c.get("pins") or {} for c in comps if c.get("ref") == mcu), None)
        if mcu_pins is None:
            errors.append(f"mcu_pin_rules.component '{mcu}' not found.")
        else:
            for pin, net in mcu_pins.items():
                if net is None:
                    continue
                for req in (nets_meta.get(net) or {}).get("requires", []) or []:
                    allowed = caps.get(req)
                    if allowed is None:
                        warnings.append(f"Net '{net}' requires unknown capability '{req}'.")
                    elif pin not in allowed:
                        errors.append(f"{mcu}.{pin} carries '{net}' which requires {req}; "
                                      f"allowed pins: {', '.join(allowed)}.")
                if pin in cautions:
                    infos.append(f"{mcu}.{pin} ({net}): {cautions[pin]}")

    return netlist, nc_pins, errors, warnings, infos


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    doc = load(sys.argv[1])
    netlist, nc_pins, errors, warnings, infos = check(doc)

    if "--json" in sys.argv:
        out = {
            "meta": doc.get("meta"),
            "nets": {n: sorted(v) for n, v in sorted(netlist.items())},
            "no_connect": sorted(nc_pins),
            "bom": [{k: c.get(k) for k in ("ref", "type", "value")} for c in doc["components"]],
            "errors": errors, "warnings": warnings, "infos": infos,
        }
        print(json.dumps(out, indent=2, ensure_ascii=False, default=str))
        sys.exit(1 if errors else 0)

    m = doc.get("meta", {})
    print(f"# {m.get('title')}  (rev {m.get('revision')})\n")
    print("## Netlist")
    for net in sorted(netlist):
        print(f"  {net:<12} {', '.join(sorted(netlist[net]))}")
    print(f"  {'(NC)':<12} {', '.join(sorted(nc_pins))}\n")
    print("## BOM")
    for c in doc["components"]:
        print(f"  {c['ref']:<4} {c.get('type',''):<15} {c.get('value','')}")
    print()
    for title, items in (("ERRORS", errors), ("WARNINGS", warnings), ("NOTES (pin cautions)", infos)):
        print(f"## {title}: {len(items)}")
        for i in items:
            print(f"  - {i}")
        print()
    oq = doc.get("open_questions") or []
    if oq:
        print(f"## Open questions: {len(oq)}")
        for q in oq:
            print(f"  - {q['id']}: {q['text']}")
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()
