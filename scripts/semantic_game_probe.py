"""Independent LDGF render-entry evidence collector (Windows, read-only).

No LDB, injection, hooks, interface calls, writes, or guessed game addresses.
Static candidates alone do not prove a signature, ABI, runtime thread or coverage.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
from rt_game_probe import MappedImage, WindowsProcess, file_identity, u32

TARGETS = {
    'client.dll': ('CViewRender', 'CModelRenderSystem', 'C_BaseAnimating'),
    'engine.dll': ('CModelRender', 'CVRenderView', 'CViewRender'),
    'studiorender.dll': ('CStudioRenderContext', 'CStudioRender'),
    'materialsystem.dll': ('CMaterialSystem', 'CMatRenderContext', 'CMatQueuedRenderContext'),
}
INTERFACES = re.compile(rb'(?:VClient|VEngineModel|VEngineRenderView|VStudioRender|VMaterialSystem)[0-9]{3}\x00')
# Diagnostic/profiling labels, not signatures or guaranteed literals.
LABELS = (
    b'CViewRender::RenderView', b'CViewRender::ViewDrawScene', b'CViewRender::DrawViewModels',
    b'CViewRender::UpdateFullScreenDepthTexture', b'UpdateFullScreenDepthTexture',
    b'CModelRenderSystem::DrawModels', b'CModelRenderSystem::RenderModels',
    b'C_BaseAnimating::SetupBones', b'CModelRender::DrawModelExecute',
    b'CStudioRenderContext::DrawModel', b'CStudioRenderContext::DrawModelArray',
    b'CStudioRender::DrawModel', b'CStudioRender::DrawModelArray2',
    b'VGui_Paint', b'DoEnginePostProcessing', b'Render2DEffectsPreHUD',
)
MAX_CANDIDATES = 32
MAX_SLOTS = 192


def bounded_occurrences(data, needle, limit=MAX_CANDIDATES):
    hits = []
    pos = 0
    while True:
        at = data.find(needle, pos)
        if at < 0:
            return hits, False
        if len(hits) == limit:
            return hits, True
        hits.append(at)
        pos = at + 1


def code_owner(images, address):
    for name, image in images.items():
        if image.executable(address - image.base):
            return name, image, address - image.base
    return None


def data_owner(images, address, size):
    for name, image in images.items():
        rva = address - image.base
        value = image.data_at(rva, size)
        if value is not None:
            return name, image, rva, value
    return None


def table_slots(images, address):
    """Bounded contiguous executable pointers; NOT a verified vtable length."""
    slots = []
    for i in range(MAX_SLOTS):
        found = data_owner(images, address + i * 4, 4)
        if not found:
            break
        target = code_owner(images, u32(found[3]))
        if not target:
            break
        name, image, rva = target
        code = image.data_at(rva, 32)
        slots.append({'slot': i, 'module': name, 'rva': rva,
                      'entry_bytes': code.hex() if code else None,
                      'code_window': image.code_window(rva, before=0, after=96)})
    return slots


def interface_candidates(name, image, images):
    result = []
    seen = set()
    for section in image.sections:
        data = section['data']
        if data is None or section['flags'] & 0x20000000:
            continue
        for match in INTERFACES.finditer(data):
            label = match.group()[:-1].decode('ascii')
            address = image.base + section['rva'] + match.start()
            refs = image.occurrences(struct.pack('<I', address))
            for pointer in refs:
                entry = pointer - 4
                raw = image.data_at(entry, 12)
                if entry % 4 or raw is None or entry in seen:
                    continue
                factory, _, next_entry = struct.unpack('<3I', raw)
                owner = code_owner(images, factory)
                if not owner or (next_entry and not data_owner(images, next_entry, 12)):
                    continue
                seen.add(entry)
                if len(result) >= MAX_CANDIDATES:
                    return {'candidates': result, 'truncated': True}
                module, factory_image, rva = owner
                code = factory_image.data_at(rva, 6)
                obj = None
                shape = 'unresolved'
                if code and code[5] == 0xc3:
                    if code[0] == 0xb8:
                        obj = u32(code, 1)
                        shape = 'mov_eax_immediate_ret'
                    elif code[0] == 0xa1:
                        storage = data_owner(images, u32(code, 1), 4)
                        if storage:
                            obj = u32(storage[3])
                            shape = 'mov_eax_absolute_ret'
                object_data = data_owner(images, obj, 4) if obj else None
                table = u32(object_data[3]) if object_data else None
                slots = table_slots(images, table) if table else []
                result.append({'name': label, 'registry_module': name, 'registry_rva': entry,
                               'factory_module': module, 'factory_rva': rva,
                               'factory_code': factory_image.code_window(rva, before=0),
                               'getter_shape': shape, 'object_candidate': obj if slots else None,
                               'table_candidate': table if slots else None, 'slots': slots,
                               'abi_verified': False})
    return {'candidates': result, 'truncated': False}


def label_candidates(image):
    """Raw literal and absolute operand hits: not disassembled instructions."""
    results = []
    for label in LABELS:
        literals = []
        truncated = False
        for section in image.sections:
            data = section['data']
            if data is None or section['flags'] & 0x20000000:
                continue
            offsets, extra = bounded_occurrences(data, label + b'\0')
            truncated |= extra
            for offset in offsets:
                if offset and data[offset - 1] not in (0, 32, 9, 10, 13):
                    continue
                if len(literals) >= MAX_CANDIDATES:
                    truncated = True
                    break
                literals.append(section['rva'] + offset)
        if not literals:
            continue
        refs = []
        for literal in literals:
            needle = struct.pack('<I', image.base + literal)
            for section in image.sections:
                if section['data'] is None or not section['flags'] & 0x20000000:
                    continue
                offsets, extra = bounded_occurrences(section['data'], needle)
                truncated |= extra
                for offset in offsets:
                    if len(refs) >= MAX_CANDIDATES:
                        truncated = True
                        break
                    rva = section['rva'] + offset
                    refs.append({'literal_rva': literal, 'raw_operand_rva': rva,
                                 'code_window': image.code_window(rva, before=48, after=96)})
        results.append({'label': label.decode('ascii'), 'literal_rvas': literals,
                        'raw_references': refs, 'truncated': truncated,
                        'instruction_boundary_verified': False})
    return results


def module_candidates(name, image, images):
    return {
        'rtti': {cls: image.rtti(cls, list(range(64))) for cls in TARGETS[name]},
        'interfaces': interface_candidates(name, image, images),
        'labels': label_candidates(image),
        'abi_verified': False,
    }


def collect(pid):
    report = {'schema': 1, 'scope': 'ldgf_read_only_render_entry_candidates',
              'execution': 'incomplete', 'hook_install_allowed': False,
              'runtime_calls_observed': False, 'snapshot_atomic': False,
              'collector_sha256': hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
              'reader_sha256': hashlib.sha256(Path(__file__).with_name('rt_game_probe.py').read_bytes()).hexdigest(),
              'modules': []}
    try:
        with WindowsProcess(pid) as proc:
            identity = proc.identity()
            report['process'] = identity
            if not identity['alive']:
                raise OSError('Target exited')
            before = proc.modules()
            if len([m for m in before if m['name'] == 'left4dead2.exe']) != 1:
                raise ValueError('Target must be a loaded left4dead2.exe process')
            images, entries = {}, {}
            stable = True
            for name in TARGETS:
                item = {'name': name, 'result': 'unavailable'}
                report['modules'].append(item)
                matches = [m for m in before if m['name'] == name]
                if len(matches) != 1:
                    item['error'] = 'Missing or ambiguous module'
                    stable = False
                    continue
                m = matches[0]
                try:
                    item['file'] = file_identity(m['path'])
                    image = MappedImage(proc.read, m['base'], m['size'])
                    images[name], entries[name] = image, m
                    item.update(timestamp=image.timestamp, mapped_size=image.size,
                                read_errors=image.read_errors,
                                sections=[{'name': s['name'], 'rva': s['rva'], 'size': s['size'],
                                           'mapped_sha256': hashlib.sha256(s['data']).hexdigest()
                                           if s['data'] is not None else None} for s in image.sections])
                    item['result'] = 'incomplete' if image.read_errors else 'snapshot_collected'
                    stable &= not image.read_errors
                except (OSError, ValueError, struct.error) as exc:
                    item['error'] = str(exc)
                    stable = False
            for item in report['modules']:
                name = item['name']
                if name in images:
                    item.update(module_candidates(name, images[name], images))
            after = proc.modules()
            after_identity = proc.identity()
            def key(entries):
                return sorted((m['name'], m['base'], m['size'], m['path']) for m in entries
                              if m['name'] in TARGETS or m['name'] == 'left4dead2.exe')
            report['module_list_stable'] = key(before) == key(after)
            report['process_after'] = after_identity
            stable &= report['module_list_stable'] and after_identity == identity
            for item in report['modules']:
                name = item['name']
                if name in entries:
                    try:
                        if file_identity(entries[name]['path']) != item['file']:
                            stable = False
                            item['result'] = 'file_changed'
                    except OSError as exc:
                        stable = False
                        item['error'] = str(exc)
            report['execution'] = 'snapshot_collected' if stable else 'incomplete'
    except (OSError, ValueError, struct.error) as exc:
        report['error'] = str(exc)
    return report


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--pid', type=int, required=True)
    p.add_argument('--output', type=Path, required=True, help='New JSON output file')
    args = p.parse_args()
    report = collect(args.pid)
    with args.output.open('x', encoding='utf-8') as out:
        json.dump(report, out, indent=2)
        out.write('\n')
    print(json.dumps({'execution': report['execution'], 'output': str(args.output),
                      'hook_install_allowed': False}))
    raise SystemExit(0 if report['execution'] == 'snapshot_collected' else 1)
