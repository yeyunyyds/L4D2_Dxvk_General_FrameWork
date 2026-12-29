# SPDX-License-Identifier: MIT
"""C50 plugin-only integration archive. No Bridge, DXVK, config or CI executable."""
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
cfg=Path('tests/c27_staging/c50.ini').read_text().strip()+'\n'
if not all(k in cfg.splitlines() for k in ['F7ShadowDraw=0','F7ShadowAlphaJoin=0','F7DisplayResidual=1','C41FrameEvidence=1','C42PrivateReader=1','C43Pace=1','C44Motion=1','C45Field=1','C46Capture=1','C47Join=1','C48Evidence=1','C49EarlyGrid=1','C50Pair=1']):raise ValueError('frame mode')
manifest=(root/'c27.json').read_bytes()
if json.loads(manifest)['layer']['library_path']!=r'.\AsteriaFrameGenerationLayer64.dll':raise ValueError('manifest path')
files={
 x86+'LDGFStudioObserver.dll':dll('LDGFStudioObserver.dll',0x14c,[b'GetL4NPluginInstance',b'LDGF_C32_STUDIO',b'LDGF_C48_STUDIO']),
 x86+'LDGFF7Stage.dll':dll('LDGFF7Stage.dll',0x14c,[b'GetL4NPluginInstance',b'LDGF_C19_CONFIG',b'LDGF_C45_FAST',b'LDGF_C48_F7',b'LDGF_C50_POST']),
 x86+'LDGF-C50-DRAW.enable':b'C50_DRAW_WITNESS\n',
 x86+'LDGF-C18-STEAM-PIXEL.enable':b'C18_STEAM_PIXEL_TEST\n',
 host+'LDBHostExtension.dll':dll('LDBHostExtension.dll',0x8664,[b'LDBHostExtensionGetApiV1',b'LDBHostExtensionOnMessageV1',b'LDGF_C27_BOOT',b'LDGF_C29_PAIR',b'LDGF_C31_BONES',b'LDGF_C31_OVERLAY',b'LDGF_C33_REPLAY',b'rgba8_preview=1',b'LDGF_C34_PRIVATE',b'LDGFC36LayerEvent',b'LDGF_C36_TICKET',b'LDGF_C37_RESET',b'LDGF_C37_BIND',b'LDGF_C38_SHADOW',b'LDGF_C38_WINDOW',b'LDGF_C38_POSE',b'LDGF_C39_MODEL',b'LDGF_C39_SHADOW',b'LDGF_C40_DRAW',b'LDGF_C40_SPARSE',b'LDGF_C41_CONFIG',b'LDGF_C41_HOLDOUT',b'LDGF_C42_GPU',b'LDGF_C42_READ',b'LDGF_C43_PACE',b'LDGF_C44_MOTION',b'LDGF_C45_ADMISSION',b'LDGF_C45_FIELD',b'LDGF_C46_PAIR',b'LDGF_C47_JOIN',b'LDGF_C47_READ',b'LDGF_C50_CONFIG',b'LDGF_C50_DRAW',b'LDGF_C50_RIGID',b'LDGF_C50_MARK',b'LDGF_C50_SOURCE',b'LDGF_C50_COST',b'LDGF_C50_PAIR',b'LDGF_C50_TIMING',b'LDGF_C49_CONFIG',b'LDGF_C49_QUEUE',b'LDGF_C49_DONE',b'LDGF_C49_FLOW',b'LDGF_C49_SPIKE',b'LDGF_C48_CONFIG',b'LDGF_C48_RX',b'LDGF_C48_PIXELS',b'LDGF_C48_GRID',b'LDGF_C48_REPROJECT',b'LDGF_C48_WINDOW',b'LDGF_C48_ABBA',b'LDGF_C48_TAIL',b'LDGF_C46_COLOR',b'LDGF_C44_PEAK']),
 host+'hostplugin.ini':cfg.encode('ascii'),
 layer+'AsteriaFrameGenerationLayer64.dll':dll('AsteriaFrameGenerationLayer64.dll',0x8664,[b'LDGFC50PrivateReader',b'AsteriaArmFrameInputReadyV1',b'AsteriaSubmitFrameInputsV2',b'LDGFC36LayerEvent']),
 layer+'c27.json':manifest,
}
out=Path('LDGF-C50-field-bin.zip')
with ZipFile(out,'x',ZIP_DEFLATED) as z:
    for name,data in files.items():z.writestr(name,data)
with ZipFile(out) as z:
    if z.namelist()!=list(files) or any(z.read(k)!=v for k,v in files.items()):raise ValueError('roundtrip')
print('C50_ZIP_PASS files=8 bridge=0 config_override=0 generated_present=0 sha256='+hashlib.sha256(out.read_bytes()).hexdigest())
