"""Classify Host admission without reporting another process's path."""
from pathlib import Path
from subprocess import CompletedProcess
from unittest.mock import patch
import summary

def main():
    root=Path('.').resolve()
    exe=(root/summary.HOST).resolve()
    ms=1000000
    before=ms*1000000
    def row(pid=22,start=ms,path=exe): return dict(exe=str(path) if path else None,started=start,pid=pid)
    for entries,reason in [([], 'host_process_absent'),([row(path=root/'else.exe')],'host_path_mismatch'),
        ([row(path=None)],'host_path_unavailable'),([row(start=None)],'host_start_unavailable'),
        ([row(start=ms-1)],'host_predates_launch'),([row(),row(pid=23)],'host_ambiguous')]:
        assert summary.host_candidate(entries,exe,before)==(None,reason),(entries,reason)
    assert summary.host_candidate([row(start=ms-1),row(pid=23)],exe,before)==((23,ms),'candidate')
    ft=116444736000000000+before//100+100
    def probe(code,output,since=before):
        with patch.object(summary,'host_rows',return_value=[row()]), \
             patch.object(summary.subprocess,'run',return_value=CompletedProcess([],code,stdout=output)):
            return summary.probe_host(root,since)
    assert probe(0,str(ft))==((22,ft),'observed')
    assert probe(0,str(ft+30000))==(None,'host_instance_changed')
    assert probe(0,str(ft),since=before+10100)==(None,'host_instance_changed')
    assert probe(1,str(ft))==(None,'instance_unavailable')
    print('PASS absent/mismatched/old/ambiguous host and same-path PID change controls')

if __name__=='__main__':
    main()
