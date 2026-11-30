#!/usr/bin/env python3
"""Compare a recorded driver bus trace with the recovered stock sequence.

Builds the expected cold-boot full-refresh trace from
reverse-engineering/display-init-sequence.json and compares it line by line
with the trace written by prototype/host_test (see mock_bus.h for the format).
Standard library only.
"""
import argparse
import json
import sys
from pathlib import Path

# Every condition string in the JSON must be classified, so a change to the
# evidence file forces a review here. True = taken on a stock cold-boot full
# refresh (initial_write set, power flag clear, full window, GPIO3 in use).
CONDITIONS = {
    None: True,
    'stock base init (push-pull)': True,
    'RESET available and (hibernating or initial_write)': True,
    'after conditional register-init reset': True,
    'panel power flag clear': True,
    'after power-on command': True,
    'initial_write flag set; after register initialization': True,
    'initial clear called with 0xff': True,
    'full 400×300 transfer': True,
    'full frame, stock native transfer flags': True,
    'normal full-refresh wrapper': True,
    'normal full refresh': True,
    'partial-update argument nonzero': False,
    'after display refresh command': True,
    'panel power flag set': True,
    'after power-off command': True,
    'after power-off helper, if RESET available': True,
    'application GPIO3 enable flag set': True,
}

ORDER = ['reset', 'init', 'ram_write', 'refresh', 'power_off', 'sleep']

# Not part of the JSON sequences: display setup drives GPIO3 high and waits
# 100 ms before the base reset (display-driver-findings.md, "GPIO, SPI and
# reset"; hardware-tested prototype order).
PRELUDE = ['gpio 3 1', 'delay 100']

# Intentional, documented departures from the stock sequence. A deviation
# either inserts `line` immediately before the first occurrence of `before`,
# or replaces the line right after the first occurrence of `after`. That line
# must equal `was`, so a change in the evidence still fails here.
DEVIATIONS = [
    {
        'before': 'command 0x07',
        'line': 'delay 100',
        'why': 'Good Display GDEY042F51 reference waits >= 100 ms after power off '
               'before deep sleep ("necessary"); stock does not. '
               'See reverse-engineering/PANEL-RESEARCH.md.',
    },
    {
        'after': 'command 0x30',
        'was': 'data 02',
        'now': 'data 04',
        'why': 'PLL 75 Hz instead of stock 50 Hz: refresh 13.9 s instead of 21.0 s. '
               'On the original unit the 75 Hz image looked the same as 50 Hz, and '
               'the owner chose it on 2026-12-01. Untested at low temperature. See '
               'reverse-engineering/PANEL-RESEARCH.md, "Faster refresh".',
    },
]


def expected_trace(evidence):
    lines = list(PRELUDE)
    for name in ORDER:
        for step in evidence['sequences'][name]:
            condition = step.get('condition')
            if condition not in CONDITIONS:
                raise SystemExit(f'FAIL: unclassified condition in {name}: {condition!r}')
            if not CONDITIONS[condition]:
                continue
            kind = step['type']
            if kind == 'gpio':
                lines.append(f"gpio {step['gpio']} {step['level']}")
            elif kind == 'delay_ms':
                lines.append(f"delay {step['value']}")
            elif kind == 'command':
                lines.append(f"command 0x{step['value']:02x}")
            elif kind == 'data':
                lines.append('data ' + ' '.join(f'{b:02x}' for b in step['bytes']))
            elif kind == 'buffer_write':
                if 'fill' in step:
                    lines.append(f"stream {step['count']} fill={step['fill']:02x}")
                else:
                    lines.append(f"stream {step['count']} frame")
            elif kind == 'wait_busy':
                if step.get('timeout_us') != 50_000_000:
                    raise SystemExit(f'FAIL: unexpected BUSY timeout in {name}')
                lines.append('wait_busy')
            else:
                raise SystemExit(f'FAIL: unknown step type {kind!r} in {name}')
    for deviation in DEVIATIONS:
        if 'before' in deviation:
            lines.insert(lines.index(deviation['before']), deviation['line'])
            continue
        index = lines.index(deviation['after']) + 1
        if lines[index] != deviation['was']:
            raise SystemExit(f"FAIL: deviation expects {deviation['was']!r} after "
                             f"{deviation['after']!r}, evidence gives {lines[index]!r}")
        lines[index] = deviation['now']
    return lines


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('trace', type=Path)
    parser.add_argument('--evidence', type=Path,
                        default=Path(__file__).resolve().parent.parent /
                        'reverse-engineering' / 'display-init-sequence.json')
    args = parser.parse_args()
    evidence = json.loads(args.evidence.read_text(encoding='utf-8'))
    if evidence.get('busy_active_level') != 0:
        raise SystemExit('FAIL: evidence BUSY polarity changed')
    spi = evidence['spi']
    if (spi['frequency_hz'], spi['mode'], spi['bit_order']) != (4_000_000, 0, 'MSB_FIRST'):
        raise SystemExit('FAIL: evidence SPI settings changed; review epd_bus_esp32.c')
    expected = expected_trace(evidence)
    actual = args.trace.read_text(encoding='utf-8').splitlines()
    for i, (want, got) in enumerate(zip(expected, actual)):
        if want != got:
            lo = max(0, i - 3)
            print(f'FAIL: trace differs at line {i + 1}', file=sys.stderr)
            for j in range(lo, min(i + 4, max(len(expected), len(actual)))):
                w = expected[j] if j < len(expected) else '<end>'
                g = actual[j] if j < len(actual) else '<end>'
                mark = '>>' if j == i else '  '
                print(f'{mark} {j + 1:4} expected {w!r:40} got {g!r}', file=sys.stderr)
            return 1
    if len(expected) != len(actual):
        print(f'FAIL: expected {len(expected)} lines, got {len(actual)}', file=sys.stderr)
        return 1
    print(f'Trace matches evidence: {len(actual)} events '
          f'({sum(l.startswith("command") for l in actual)} commands, '
          f'{len(DEVIATIONS)} documented deviation(s))')
    return 0


if __name__ == '__main__':
    sys.exit(main())
