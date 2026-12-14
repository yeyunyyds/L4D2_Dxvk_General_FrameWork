# C16 offline ROI review

Run `python3 tools/offline/c16/check.py path/to/manifest.jsonl`. Run `python3 tools/offline/c16/test_known.py` for the known-coordinate synthetic controls and expected decoded endpoint values. Python 3 standard library. This tool reads only the supplied manifest and referenced package files.

The S fixture uses version=c16-v1 and stage=f7_hdr or final. Each row carries the nine-part pair key (build, session, device, generation, epoch, serial, stage_uid, present_uid, roi_id); missing or duplicate keys never authorize a two-sided join. A different serial yields two missing-side rows. Each stage retains resource_generation, capture_event, complete_event, present_result, source and skip_reason independently. Nonempty event references assert completion only as reported by the producer.

size=[width,height]; viewport and rect=[x,y,width,height] in the declared origin. roi_uv=[left,top,right,bottom] uses normalized top-left viewport coordinates. Map lower bounds with floor and upper bounds with ceil, clip to viewport and image, and compare effective coverage using rational coordinates. Bottom-left also reverses stored row order for decoding. Bounds are half-open. A mapping pass describes coordinates and does not certify scene identity or pixel values.

A blob contains stride*height bytes including row padding, SHA-256 in sha256 and a package-relative raw path. Supported encodings are little-endian R16G16B16A16_SFLOAT/RGBA and B8G8R8A8_UNORM/BGRA. RGBA output preserves float range and normalizes unsigned bytes. Transfer metadata is reported separately from storage decoding. Unknown transfer yields bytes-only. No game tone-map inference is performed.

The synthetic fixture's clipped viewport fraction is [3/4,1] by [1/4,1/2] at two resolutions. The 2x2 HDR ROI decodes first/last RGBA [2,.5,0,1]/[3,.5,1,1]; the 4x4 final ROI decodes [10,20,30,255]/[13,20,33,255] divided by 255. The deliberately nonzero padding is excluded. Missing side, cross-frame, duplicates, unknown transfer, unexpected coordinates, corrupt hash and a busy skip exercise separate refusal cases. No capture or rendering component is installed.
