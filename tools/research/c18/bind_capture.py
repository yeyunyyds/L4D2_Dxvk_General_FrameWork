"""Conservatively compare one C16 export with an independently paired C18 report."""
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

def bind(report, receipt, raw):
    unknown={'same_capture_session':False,'pixels_verified':False}
    if not isinstance(report,dict) or not isinstance(receipt,dict):
        return dict(unknown,reason='missing_or_invalid_metadata')
    launch=report.get('launch')
    if (not isinstance(launch,str) or not re.fullmatch(r'[0-9a-f]{32}',launch)
        or receipt.get('version')!='c18-c16-capture-v1' or receipt.get('launch')!=launch):
        return dict(unknown,reason='different_launch')
    endpoints=report.get('endpoints')
    host=endpoints.get('host') if isinstance(endpoints,dict) else None
    if (report.get('version')!='c18-v1' or report.get('linked') is not True
        or not isinstance(host,dict) or host.get('instance_verified') is not True
        or host.get('build_match') is not True or host.get('launch')!=launch):
        return dict(unknown,reason='host_not_independently_verified')
    pid,created=receipt.get('host_pid'),receipt.get('host_created_ft')
    if (type(pid) is not int or not 0<pid<2**32 or pid!=host.get('pid')
        or not isinstance(created,str) or not re.fullmatch(r'[0-9]{1,20}',created)
        or not 0<int(created)<2**64 or created!=host.get('created_ft')):
        return dict(unknown,reason='different_host_instance')
    if (len(raw)!=1136 or receipt.get('size')!=1136
        or receipt.get('sha256')!=hashlib.sha256(raw).hexdigest()):
        return dict(unknown,reason='different_or_incomplete_capture')
    count=sum(struct.unpack_from('<I',raw,offset)[0]==1 for offset in (32,584))
    if not count or type(receipt.get('rows')) is not int or receipt['rows']!=count:
        return dict(unknown,reason='invalid_row_count')
    return dict(same_capture_session=True,pixels_verified=False,reason='matched_export',
                rows=count,build=report.get('build'))

def check(report_path, raw_path):
    def read(path,limit):
        with path.open('rb') as f:
            blob=f.read(limit+1)
        if len(blob)>limit:
            raise ValueError('unexpected metadata size')
        return json.loads(blob.decode('utf-8-sig'))
    try:
        with raw_path.open('rb') as f:
            blob=f.read(1137)
        return bind(read(report_path,256*1024),read(raw_path.with_suffix('.bin.json'),4096),blob)
    except (OSError,ValueError):
        return dict(same_capture_session=False,pixels_verified=False,
                    reason='missing_or_invalid_metadata')

if __name__=='__main__':
    print(json.dumps(check(Path(sys.argv[1]),Path(sys.argv[2]))))
