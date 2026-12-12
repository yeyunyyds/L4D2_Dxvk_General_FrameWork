# LDGF C01 offline pair check

Python 3 standard library. Run from this directory on one uninterrupted session at a time. Supply the actual build SHA and acquisition origin separately. Keep raw game logs local.

```sh
python3 check.py cases.log --session fixture --build 0eb58958bf34d61eb6ec9a81e11fb7c965a52112 --origin synthetic | diff -u expected.tsv -
python3 check.py /path/to/host.log --session RUN_ID --build FULL_SHA --origin game > pairs.tsv
```

The reader consumes the existing schema=1 ASYNC_GPU_READY and STREAM_CONVERTER_SUBMIT/READY markers. Device, generation and both serials key the pair within a session. The depth label game-D24S8-receipt requires operator-supplied game provenance and both fenced D24_UNORM_S8_UINT (129) source receipts. It reports the captured format, not inspected depth pixels. Baseline zero-fallback comes from the build-specific disabled reprojection path and completion receipt. Counts alone have no frame identity. [Baseline CI job](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48966495856/job/150607388847) emits one six-pair synthetic D32 summary; ci.tsv is its single extracted result row.

cases.log is fabricated. expected.tsv includes wrong or duplicated serials, cross-generation evidence, overlapping use of a converter output slot, missing probes, explicit non-display, measured nonzero motion conflicting with known zero fallback, and matched/mismatched pixel probes. Compare the full TSV including missing values.

Optional S_PROBE annotations belong to the offline input only. Use the JSON shape in cases.log after its pair records. Bind observations to session, build, device, generation and both [serial, slot, stage_uid, present_uid] receipts as strings. Supply pre/post HUD presence at the same independently identified HUD region; camera measured/reference pixel offsets on visible static geometry; model measured/reference offsets after background motion subtraction on a visible tracked model. Tolerance is 0.5 pixels per axis. The checker evaluates supplied observations; independent extraction, calibration and visibility evidence remain the annotator's responsibility. A probe pass covers the sampled point only.

Minimum outstanding evidence for M: sourceEpoch and per-slot incarnation for ambiguous reuse/reset, frame-bound color/depth payload IDs for pixel inspection, stage-tagged HUD captures, independent projection and tracked model/background observations. Baseline source release and converter retirement do not expose downstream copy fence, independent Layer lease identity, last GPU use/release, generated Present identity, visible output or fallback reason. Copy and Layer remain unobserved until an adapter maps M's actual records. Log gaps can mimic early reuse; treat it as a trace violation until the session's completeness is established.
