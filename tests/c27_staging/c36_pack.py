# SPDX-License-Identifier: MIT
"""C40 plugin-only integration archive. No Bridge, DXVK, config or CI executable."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import hashlib, struct, json
root=Path('build/join')
x86='bin/neko/plugins/'
host='bin/.l4d2bridge/HostPlugins/'
layer=host+'C27Layer/'
def dll(name,cpu,tokens):
    data=(root/name).read_bytes()
    offset=struct.unpack_from('<I',data,60)[0]
    if data[:2]!=b'MZ' or data[offset:offset+4]!=b'PE\0\0' or struct.unpack_from('<H',data,offset+4)[0]!=cpu or not all(t in data for t in tokens):
        raise ValueError(name)
    return data
cfg=Path('tests/c27_staging/hostplugin.ini').read_text().strip()+'\nC27LayerAuto=1\nC34PrivateJoin=1\nC36Field=1\nC38Field=1\nC39Field=1\nC40Field=1\n'
manifest=(root/'c27.json').read_bytes()
if json.loads(manifest)['layer']['library_path']!=r'.\AsteriaFrameGenerationLayer64.dll':raise ValueError('manifest path')
files={
 x86+'LDGFStudioObserver.dll':dll('LDGFStudioObserver.dll',0x14c,[b'GetL4NPluginInstance',b'LDGF_C32_STUDIO']),
 x86+'LDGFF7Stage.dll':dll('LDGFF7Stage.dll',0x14c,[b'GetL4NPluginInstance',b'LDGF_C19_CONFIG']),
 x86+'LDGF-C18-STEAM-PIXEL.enable':b'C18_STEAM_PIXEL_TEST\n',
 host+'LDBHostExtension.dll':dll('LDBHostExtension.dll',0x8664,[b'LDBHostExtensionGetApiV1',b'LDBHostExtensionOnMessageV1',b'LDGF_C27_BOOT',b'LDGF_C29_PAIR',b'LDGF_C31_BONES',b'LDGF_C31_OVERLAY',b'LDGF_C33_REPLAY',b'rgba8_preview=1',b'LDGF_C34_PRIVATE',b'LDGFC36LayerEvent',b'LDGF_C36_TICKET',b'LDGF_C37_RESET',b'LDGF_C37_BIND',b'LDGF_C38_SHADOW',b'LDGF_C38_WINDOW',b'LDGF_C38_POSE',b'LDGF_C39_MODEL',b'LDGF_C39_SHADOW',b'LDGF_C40_DRAW',b'LDGF_C40_SPARSE']),
 host+'hostplugin.ini':cfg.encode('ascii'),
 layer+'AsteriaFrameGenerationLayer64.dll':dll('AsteriaFrameGenerationLayer64.dll',0x8664,[b'AsteriaArmFrameInputReadyV1',b'AsteriaSubmitFrameInputsV2',b'LDGFC36LayerEvent']),
 layer+'c27.json':manifest,
}
out=Path('LDGF-C40-field-bin.zip')
with ZipFile(out,'x',ZIP_DEFLATED) as z:
    for name,data in files.items():z.writestr(name,data)
with ZipFile(out) as z:
    if z.namelist()!=list(files) or any(z.read(k)!=v for k,v in files.items()):raise ValueError('roundtrip')
print('C40_ZIP_PASS files=7 bridge=0 config_override=0 generated_present=0 sha256='+hashlib.sha256(out.read_bytes()).hexdigest())
