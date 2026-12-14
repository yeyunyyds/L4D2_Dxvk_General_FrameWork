"""Run with python3 crosscheck_preflight.py /path/to/M-checkout (1b870949)."""
import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

# Git blobs of the unmodified fixture and its project header dependencies.
BLOBS = {
    "tools/host_extension/fsr_c03_exact_ticket_contract.h": "bc88127cc37f14ccd8542cfee263b321cbd3e175",
    "tools/host_extension/fsr_integrated_gate.h": "47a809e36410ef951a60c5cf978ac94d0baa346a",
    "tools/host_extension/fsr_asteria_v2_ticket.h": "209e9aa235a23b1407f1195b5f63679be713bc79",
    "tests/c15_host_preflight.cpp": "5a03d14e39ea824eafdb4b7d710c4295189d2db7",
    "tools/host_extension/fsr_live_handoff.h": "cc01f01e0c19de1382b48f4a5b42586c6ee32e77",
    "tools/host_extension/fsr_c15_preflight.h": "d8e88f37f4b72d7c35f6a5c94b2a8c5c93d7a482"
}
COLUMNS = "device generation epoch uid serial prior slot acquire depth_input gpu_ordered color_complete".split()
M_REASONS = ["color_completion_unknown", "authenticated_inputs_and_clone_waits_missing"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkout", type=Path)
    args = parser.parse_args()
    checker = Path(__file__).with_name("check_sources.py").resolve()
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        for name, expected in BLOBS.items():
            data = (args.checkout / name).read_bytes()
            blob = b"blob " + str(len(data)).encode() + b"\0" + data
            if hashlib.sha1(blob).hexdigest() != expected:
                raise SystemExit("Pinned fixture differs: " + name)
            dest = root / name
            dest.parent.mkdir(exist_ok=True, parents=True)
            dest.write_bytes(data)

        # Observe the actual fixture's input in its report callback. Preserve
        # all original calls, state mutations, reason assertions and fallback lines.
        test = root / "tests/c15_host_preflight.cpp"
        original = test.read_text()
        anchor = "++reports;assert"
        if original.count(anchor) != 1:
            raise ValueError("unexpected fixture reporter")
        trace = ('std::printf("STATE %llu %u %u %u %llu %llu %u %llu %d %d %d\\n",'
                 '(unsigned long long)input.device,input.generation,input.colorEpoch,input.uid,'
                 '(unsigned long long)input.current,(unsigned long long)input.previous,input.slot,'
                 '(unsigned long long)input.acquired.acquireId,int(input.depthInput),'
                 'int(input.queued),int(input.colorComplete));')
        test.write_text(original.replace(anchor, trace + anchor))
        binary = root / "m-test"
        subprocess.run(["c++", "-std=c++17", str(test), "-o", str(binary)], check=True)
        lines = subprocess.check_output([binary], text=True).splitlines()
        rows = []
        for raw, outcome in zip(lines[::2], lines[1::2]):
            if not raw.startswith("STATE "):
                raise ValueError(raw)
            fields = dict(zip(COLUMNS, map(int, raw.split()[1:])))
            receipt = dict(token.split("=") for token in outcome.split())
            if receipt["reason"] not in M_REASONS:
                continue
            if receipt["origin"] != "synthetic" or receipt["native_fallback"] != "1":
                raise ValueError(receipt)
            expected = [1,4,1,9,14,13,0,2,1,1,M_REASONS.index(receipt["reason"])]
            if list(fields.values()) != expected:
                raise ValueError(fields)
            # Fixture reports a synthetic ticket and makes no claim of native authenticity.
            rows.append(dict(case=receipt["reason"], origin=receipt["origin"],
                             source="1b870949/tests/c15_host_preflight.cpp",
                             frame={k:fields[k] for k in ("device","generation","epoch","serial")},
                             observations=dict(fields, host_receipt=receipt)))
        if [row["case"] for row in rows] != M_REASONS:
            raise ValueError("missing Host refusal")
        input_file = root / "handoff.jsonl"
        input_file.write_text("".join(json.dumps(row)+"\n" for row in rows))
        output = subprocess.check_output([sys.executable, str(checker), "--input", str(input_file)], text=True)
        checks = [json.loads(line) for line in output.splitlines()]
        if len(checks) != len(rows):
            raise ValueError("missing content review")
        for source, result in zip(rows, checks):
            if (result["case"] != source["case"] or result["decision"] != "reject"
                    or result["observations"] != source["observations"]
                    or len(result["inputs"]) != 8
                    or any(v["status"] != "insufficient" for v in result["inputs"].values())
                    or not result["first_reason"].startswith("trueWorldPhase:")):
                raise ValueError(result)
            print(result["case"], "native_fallback=1", result["decision"],
                  result["first_reason"], "insufficient=8/8")


if __name__ == "__main__":
    main()
