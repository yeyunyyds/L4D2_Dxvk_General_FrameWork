from pathlib import Path
from unittest.mock import patch
import summary

error=PermissionError(13,'sensitive detail','private.log')
error.winerror=32
with patch.object(summary,'probe_host',return_value=(None,'no_unique_host')), \
     patch.object(summary,'fresh',side_effect=[error,FileNotFoundError(2,'missing'),b'',b'']), \
     patch.object(summary,'summarize',side_effect=lambda *args:{}):
    def poll():
        return summary.observe_once(Path('.'),'a'*32,{},None,{},0,'timeout')
    row=poll()
    assert row['log_reads']=={'f7':'read_error','host':'read_error'}
    assert row['log_errors']['f7']=={'errno':13,'winerror':32}
    assert row['log_errors']['host']['errno']==2
    assert 'private.log' not in str(row) and 'sensitive' not in str(row)
    assert 'log_errors' not in poll()
