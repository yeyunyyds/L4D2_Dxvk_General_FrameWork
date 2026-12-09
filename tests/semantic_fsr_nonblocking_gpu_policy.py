#!/usr/bin/env python3
"""Fail CI if opt-in FSR3 host pilots reintroduce a blocking queue idle."""
from pathlib import Path

paths = [
    Path("tools/host_extension/fsr_gpu_snapshot.h"),
    Path("tools/host_extension/fsr_gpu_convert.h"),
]
for path in paths:
    source = path.read_text()
    if "vkQueueWaitIdle(" in source:
        raise SystemExit(f"{path}: unbounded Vulkan queue idle is forbidden")
    if "5000000000ull" in source:
        raise SystemExit(f"{path}: five-second GPU stall budget is forbidden")
    if "250000000ull" not in source:
        raise SystemExit(f"{path}: bounded fence budget missing")
    if "if(pending)return;" not in source:
        raise SystemExit(f"{path}: unretired image quarantine missing")
print("FSR3 Host GPU failure policy: no unbounded queue wait; bounded fence; in-flight quarantine")
