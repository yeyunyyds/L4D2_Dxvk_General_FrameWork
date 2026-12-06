"""Generate non-game two-bone indexed fixture for standalone replay CI."""
import struct
import sys
from pathlib import Path
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
identity=(1,0,0,0,0,1,0,0,0,0,1,0)
revision=bytes(range(96))
vertices=[(-1,0,-1),(1,0,-1),(-1,0,1),(1,0,1)]
data=struct.pack("<4s6I",b"LDG1",1,123,2,4,6,1)+revision+struct.pack("<24f",*(identity*2))
for pos in vertices:data+=struct.pack("<3f4I4f",*pos,0,1,0,0,.25,.75,0,0)
data+=struct.pack("<7I6I",0,0,1,1,0,6,0,0,1,2,2,1,3)
(out/"mesh.ldg").write_bytes(data)
m=list(identity);m[3]=.1
(out/"pair.ldp").write_bytes(struct.pack("<4s6I",b"LDP1",123,0,2,2,10,11)+revision+struct.pack("<48f",*(identity*3+tuple(m))))
