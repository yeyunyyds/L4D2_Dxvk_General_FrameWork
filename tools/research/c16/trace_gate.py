"""Explain a missing C16 export from the two existing, same-run field logs.

  py -3 trace_gate.py --f7 LDGFF7Stage.log --host LDGFHost.log

This tool only reads files. It never opens the game/Host or retries a capture.
Pass the two fresh logs from one known run; these logs have no common run ID.
Use result_gate.py to validate exported bytes, not this tool.
"""
import argparse
import json
from pathlib import Path

PRODUCER = ('LDGF_F7_PREHUD_CONFIG', 'LDGF_F7_INTERNAL_READY', 'LDGF_F7_PREHUD_HOOK')
HOST = ('LDGF_F7_CONTINUOUS_CONFIG', 'LDGF_F7_ASYNC_GPU_CONFIG',
        'LDGF_C03_PREHUD_CONFIG', 'LDGF_C03_DISPLAY_RESIDUAL_CONFIG')
SCHEMA = {PRODUCER[0]: '1', PRODUCER[1]: None, PRODUCER[2]: '1',
          **dict(zip(HOST, ('2', '1', '1', '1'))),
          'LDGF_C16_WINDOW_ARM': None, 'LDGF_C03_PREHUD_PRESENT': '2',
          'LDGF_F7_ASYNC_GPU_READY': '1'}
ARM, PRESENT, READY = tuple(SCHEMA)[-3:]


def records(lines):
    for lineno, line in enumerate(lines, 1):
        words = line.strip().split()
        if not words or words[0] not in SCHEMA:
            continue
        tag, *words = words
        pairs = [word.split('=', 1) for word in words]
        if any(len(p) != 2 for p in pairs):
            raise ValueError(f'{tag} line {lineno}: malformed fields')
        fields = dict(pairs)
        if len(fields) != len(pairs) or fields.get('schema') != SCHEMA[tag]:
            raise ValueError(f'{tag} line {lineno}: duplicate field or unexpected schema')
        yield tag, lineno, fields


def number(fields, key):
    value = fields.get(key, '')
    if not value.isascii() or not value.isdecimal() or len(value) > 20:
        raise ValueError(f'invalid {key}')
    return int(value)


def identity(fields):
    return tuple(number(fields, k) for k in ('device', 'generation', 'epoch'))


def assess(f7, host):
    a, b = list(records(f7)), list(records(host))
    out = dict(pair_verified=False, logs_share_verified_run_id=False)
    expected = (*zip(PRODUCER, ('enabled', 'hook', 'installed'), ('1', 'postcall', '1')),
                *((tag, 'enabled', '1') for tag in HOST))
    for tag, key, want in expected:
        hits = [(lineno, f) for t, lineno, f in (a if tag in PRODUCER else b) if t == tag]
        if len(hits) != 1:
            return dict(out, state='ambiguous_startup' if hits else 'missing_startup',
                        marker=tag, lines=[lineno for lineno, _ in hits])
        lineno, f = hits[0]
        value = f.get(key)
        if value not in ((want,) if key == 'hook' else ('0', '1')):
            raise ValueError(f'{tag} line {lineno}: invalid {key}')
        if value != want:
            return dict(out, state='startup_disabled', marker=tag, lines=[lineno])
    arms = [(lineno, f) for t, lineno, f in b if t == ARM]
    if len(arms) > 1:
        return dict(out, state='ambiguous_window', lines=[lineno for lineno, _ in arms])
    if not arms:
        receipts = [(lineno, f) for t, lineno, f in b if t == PRESENT]
        # These receipts are sampled; these counts never account for unlogged work.
        checks = ('ledger_matched', 'original_present_ok', 'd3d9_final_copy')
        return dict(out, state='no_window_logged', sampled_receipts=len(receipts),
                    sampled_missing={k: sum(number(f, k) == 0 for _, f in receipts)
                                     for k in checks})
    line, arm = arms[0]
    key, warmup = identity(arm), number(arm, 'after_serial')
    if not warmup or not number(arm, 'present_uid') or number(arm, 'allowance') != 8:
        raise ValueError('invalid C16 arm identity or allowance')
    # GPU_READY is only a source receipt. It neither proves a matching final-color
    # receipt nor that either mailbox row made it into the export.
    later = [lineno for t, lineno, f in b if t == READY and lineno > line
             and identity(f) == key and number(f, 'serial') > warmup
             and all(number(f, k) == 1 for k in
                     ('copy_fenced', 'dxvk_return_fenced', 'original_present_ok'))]
    return dict(out, state='source_receipt_logged' if later else 'window_armed_only',
                arm_line=line, source_receipt_count=len(later), source_receipt_lines=later[:8])


def read_log(path):
    # This pinned runtime writes ASCII markers via fprintf; preserve unknown lines.
    with path.open(encoding='utf-8-sig', errors='replace') as f:
        return list(f)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('--f7', '--host'):
        parser.add_argument(arg, type=Path, required=True)
    ns = parser.parse_args()
    try:
        out = assess(read_log(ns.f7), read_log(ns.host))
    except (OSError, ValueError) as e:
        print(json.dumps(dict(state='invalid_log', error=str(e), pair_verified=False)))
        return 2
    print(json.dumps(out, sort_keys=True))
    return 0  # report produced; does not signify a verified export


if __name__ == '__main__':
    raise SystemExit(main())
