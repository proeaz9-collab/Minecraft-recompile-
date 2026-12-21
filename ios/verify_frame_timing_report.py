#!/usr/bin/env python3
"""Simulator smoke: check shape and provenance, not performance thresholds."""
import argparse
import json
import math
from pathlib import Path
import re


TIMING_BUNDLE = "dev.homebrew.ppuaot.timing"
TIMING_MANIFEST = "frame-timing-identity.json"
TIMING_DOCUMENT_KEYS = ("UIFileSharingEnabled", "LSSupportsOpeningDocumentsInPlace")


def check_timing_plist(info):
    if info.get("CFBundleIdentifier") != TIMING_BUNDLE:
        raise ValueError("timing app needs its separate bundle ID")
    for key in TIMING_DOCUMENT_KEYS:
        if info.get(key) is not True:
            raise ValueError(f"timing app needs {key} = true for Files app access")
    return {key: info[key] for key in TIMING_DOCUMENT_KEYS}


def check_identity(expected_identity):
    if not isinstance(expected_identity, dict) or set(expected_identity) != {
            "profile","elf_sha256","mesh_sha256","scalar_runtime_sha256"}:
        raise ValueError("incomplete scene identity")
    if expected_identity["profile"] != "original-indexed-cell-valley-timing-v1" or any(
            not isinstance(expected_identity[k],str) or not re.fullmatch(r"[a-f0-9]{64}",expected_identity[k])
            for k in ("elf_sha256","mesh_sha256","scalar_runtime_sha256")):
        raise ValueError("wrong timing profile identity")


def check(report, expected_identity, pid):
    check_identity(expected_identity)
    mandatory={"app_pid":pid,"environment":"iPhone Simulator","clock":"CACurrentMediaTime",
               "preferred_fps":30,"width":256,"height":144,"warmup":60,"frames":128,
               "identity":expected_identity}
    if type(pid) is not int or pid<=0 or any(report.get(k)!=v for k,v in mandatory.items()):
        raise ValueError("unexpected app process, environment or workload")
    if not isinstance(report.get("ios_version"),str) or not report["ios_version"]:
        raise ValueError("missing iOS version")
    ok,miss=report.get("submitted"),report.get("not_submitted")
    if type(ok) is not int or type(miss) is not int or ok<1 or miss<0 or ok+miss!=128:
        raise ValueError("missing or inconsistent Metal submission evidence")
    def summary(key):
        values=report.get(key)
        if not isinstance(values,dict) or set(values)!={"p50","p95","max"}:
            raise ValueError(f"incomplete {key}")
        p50,p95,max_=(values[k] for k in ("p50","p95","max"))
        if any(type(x) not in {int,float} or not math.isfinite(x) for x in (p50,p95,max_)) or not 0<=p50<=p95<=max_:
            raise ValueError(f"invalid timing statistics: {key}")
        return p50,p95,max_
    intervals=summary("callback_interval_ms")
    guest=summary("guest_step_elapsed_ms")
    submit=summary("draw_to_submit_elapsed_ms")
    if intervals[0]<=0 or any(a>b for a,b in zip(guest,submit)):
        raise ValueError("callback/guest timestamps disagree with submission")
    return ok,miss


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("proof",type=Path)
    p.add_argument("installed_identity",type=Path)
    p.add_argument("pid",type=int)
    o=p.parse_args()
    ok,miss=check(json.loads(o.proof.read_text()),json.loads(o.installed_identity.read_text()),o.pid)
    print(f"Original timing app reported 128 iPhone Simulator callbacks from PID {o.pid}; "
          f"{ok} CPU submissions, {miss} missed. No performance threshold or physical-device claim.")


if __name__=="__main__":
    main()
