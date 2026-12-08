"""Synthetic PE32/RTTI fixtures: never ship proprietary DLL bytes to CI."""
import importlib.util
from pathlib import Path
import struct
import unittest

SPEC=importlib.util.spec_from_file_location("probe",Path(__file__).resolve().parents[1]/"scripts/native_model_pe_attest.py")
probe=importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(probe)

def make_pe():
    b=bytearray(0x4000)
    b[:2]=b"MZ"
    struct.pack_into("<I",b,0x3c,0x80)
    b[0x80:0x84]=b"PE\0\0"
    struct.pack_into("<HHIIIHH",b,0x84,0x14c,3,0x12345678,0,0,0xe0,0x2102)
    o=0x98
    struct.pack_into("<H",b,o,0x10b)
    struct.pack_into("<I",b,o+28,0x10000000)
    for n,(name,virtual,off) in enumerate(((b".text",0x1000,0x400),(b".rdata",0x3000,0x1400),(b".data",0x5000,0x2400))):
        p=0x178+n*40
        b[p:p+8]=name.ljust(8,b"\0")
        struct.pack_into("<IIII",b,p+8,0x1000,virtual,0x1000,off)
    def write(rva,data):
        off=(rva-0x1000+0x400) if rva<0x2000 else ((rva-0x3000+0x1400) if rva<0x4000 else (rva-0x5000+0x2400))
        b[off:off+len(data)]=data
    def ptr(rva,value):
        write(rva,struct.pack("<I",value))
    write(0x5110,b".?AVCModelRenderSystem@@\0")
    write(0x3500,b"CModelRenderSystem::DrawModels\0")
    # RTTI TypeDescriptor in .data at 0x5108; COL in .rdata at 0x3400.\n    write(0x3400,struct.pack("<IIIII",0,12,0,0x10005108,0x100033e0))
    ptr(0x3600,0x10003400)
    for i,r in enumerate((0x1100,0x1200,0x1300,0x1400)):
        write(r,b"\x55\x8b\xec"+b"\x90"*29)
        ptr(0x3604+4*i,0x10000000+r)
    # First method has an immediate reference to its literal label.
    ptr(0x1130,0x10003500)
    return bytes(b)

class BinaryGate(unittest.TestCase):
    def test_positive_secondary_vtable_and_label(self):
        found=probe.resolve_draw_models(probe.PE32(make_pe()))
        self.assertEqual(found["interface_vtable_rva"],0x3604)
        self.assertEqual(found["interface_subobject_offset"],12)
        self.assertEqual(found["draw_models_rva"],0x1100)
    def test_primary_and_secondary_rtti_tables(self):
        # The actual client DLL has both CAutoGameSystem (offset 0) and
        # IModelRenderSystem (offset 12) vftables under the same RTTI type.
        b=bytearray(make_pe())
        def put(rva,value):
            off=(0x2400+rva-0x5000) if rva>=0x5000 else ((0x1400+rva-0x3000) if rva>=0x3000 else 0x400+rva-0x1000)
            struct.pack_into("<I",b,off,value)
        for i,v in enumerate((0,0,0,0x10005108,0x100033e0)):
            put(0x3700+i*4,v)
        put(0x3800,0x10003700)
        for i,fn in enumerate((0x1500,0x1600,0x1700,0x1800)):
            put(0x3804+4*i,0x10000000+fn)
        e=probe.resolve_draw_models(probe.PE32(b))
        self.assertEqual(e["interface_vtable_rva"],0x3604)
        self.assertEqual(e["interface_subobject_offset"],12)
    def test_type_descriptor_is_in_data(self):
        pe=probe.PE32(make_pe())
        self.assertEqual(pe.matches(".data",b".?AVCModelRenderSystem@@\0"),[0x5110])
        self.assertFalse(pe.matches(".rdata",b".?AVCModelRenderSystem@@\0"))
    def test_no_dll_import_execution(self):
        self.assertRaises(probe.UntrustedBinary,probe.PE32,b"not a dll")
    def test_wrong_type_rejected(self):
        b=bytearray(make_pe())
        b[0x2400+0x110:0x2400+0x113]=b"ZZZ"
        with self.assertRaises(probe.UntrustedBinary):
            probe.resolve_draw_models(probe.PE32(b))
    def test_fake_vtable_rejected(self):
        b=bytearray(make_pe())
        struct.pack_into("<I",b,0x1400+0x604,0x00002121)
        with self.assertRaises(probe.UntrustedBinary):
            probe.resolve_draw_models(probe.PE32(b))
    def test_debug_label_not_from_first_method_rejected(self):
        b=bytearray(make_pe())
        struct.pack_into("<I",b,0x400+0x130,0x22222222)
        with self.assertRaises(probe.UntrustedBinary):
            probe.resolve_draw_models(probe.PE32(b))
    def test_known_hash_gate_does_not_accept_synthetic(self):
        from tempfile import TemporaryDirectory
        with TemporaryDirectory() as folder:
            path=Path(folder)/"client.dll";path.write_bytes(make_pe())
            with self.assertRaisesRegex(probe.UntrustedBinary,"SHA-256 mismatch"):
                probe.attest("client",path)

if __name__=="__main__":
    unittest.main()
