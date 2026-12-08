Schema 13 same-scope fix: CI 47992337317 successfully compiled the
new Observer, but code inspection found that COHORT constructs a fresh
RecordSample and did not copy the already-validated viewDepth and viewSerial
thread-local values into it. The new inspectClientTail() correctly rejects
viewDepth=0, so the entire COHORT handle witness would silently remain
empty despite correct SAMPLE results. Set tmp.depth=viewDepth and
tmp.view=viewSerial before captureSample/inspectClientTail on the same
render thread. No additional hook, deferred pointer, native function
call, GPU work, or protocol change. Repeat Win32 build and native tests;
do not claim real consecutive-view identity before the next game log.
