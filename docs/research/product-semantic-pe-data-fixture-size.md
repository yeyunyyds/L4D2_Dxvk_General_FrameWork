Native test follow-up: 824f901 CI 47984911083 failed only the
new synthetic PE layout: the added third .data section at file raw offset
0x2400 had a declared 0x1000 bytes but the mock file was still 0x3000
bytes. The strict PE parser correctly rejected all three positive fixtures
as 'section outside image'; negative tests passed. Expand the synthetic
buffer to 0x4000 without changing any production parsing or acceptance
conditions. Actual uploaded client(6).dll, studiorender(10).dll and
engine(5).dll were independently checked locally for SHA, section
placement and RTTI/vtable layout; those exact real-binary results match
the corrected preflight algorithm. CI continues to run synthetic data,
never the proprietary DLLs.