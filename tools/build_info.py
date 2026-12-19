"""Report declared code attribution, not verified AI identity, for exact HEAD."""
import argparse
import html
import json
import os
from pathlib import Path
import re
import subprocess

LABEL = re.compile(r"[A-Za-z0-9][A-Za-z0-9. +_/-]{0,63}")
TRAILERS = ("AI-Requested-Model", "AI-Requested-Effort")


def attribution(event, model, effort, trailers):
    def valid(label):
        return bool(label and LABEL.fullmatch(label))
    if event == "workflow_dispatch" and (model or effort):
        if valid(model) and (not effort or valid(effort)):
            return model, effort or None, "manual dispatch declaration"
        return None, None, "invalid dispatch declaration"
    values = {key: [] for key in TRAILERS}
    for line in trailers.splitlines():
        key, sep, value = line.partition(":")
        if sep and key in values:
            values[key].append(value.strip())
    models, efforts = (values[key] for key in TRAILERS)
    if len(models) == 1 and valid(models[0]) and (
        not efforts or (len(efforts) == 1 and valid(efforts[0]))
    ):
        return models[0], efforts[0] if efforts else None, "exact HEAD commit trailers"
    return None, None, "no unambiguous declaration for HEAD"


def builder_note(trailers):
    notes = [v.strip() for line in trailers.splitlines()
             for key, sep, v in [line.partition(":")] if sep and key == "AI-Builder-Note"]
    if len(notes) == 1 and 0 < len(notes[0]) <= 400 and notes[0].isprintable():
        return notes[0]
    return None


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output", required=True, type=Path)
    args = p.parse_args()
    e = os.environ
    commit = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
    if e.get("GITHUB_SHA") and e["GITHUB_SHA"] != commit:
        p.error("checked-out HEAD differs from GITHUB_SHA")
    trailers = subprocess.check_output(
        ["git", "show", "-s", "--format=%(trailers:only,unfold=true)", commit], text=True
    )
    event = e.get("GITHUB_EVENT_NAME", "local")
    model, effort, source = attribution(
        event, e.get("DISPATCH_MODEL"), e.get("DISPATCH_EFFORT"), trailers
    )
    ref = e.get("GITHUB_REF") or subprocess.run(
        ["git", "symbolic-ref", "-q", "HEAD"], capture_output=True, text=True
    ).stdout.strip() or None
    branch = e.get("GITHUB_HEAD_REF") or (
        ref[len("refs/heads/"):] if ref and ref.startswith("refs/heads/") else None
    )
    note = builder_note(trailers)
    data = {
        "schema_version": 1, "commit": commit, "git_ref": ref, "branch": branch,
        "pull_request_base_branch": e.get("GITHUB_BASE_REF") or None, "event": event,
        "run_id": e.get("GITHUB_RUN_ID") or None, "run_attempt": e.get("GITHUB_RUN_ATTEMPT") or None,
        "build_runner_ai": None,
        "builder_note_exact_head": note,
        "code_contributor": {
            "requested_model": model, "requested_reasoning_effort": effort,
            "source": source, "model_runtime_identity_verified": False,
        },
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    if e.get("GITHUB_STEP_SUMMARY"):
        def code(s):
            return "<code>" + html.escape(s or "unknown") + "</code>"
        lines = [
            "## Build provenance", "",
            f"- Commit: {code(commit)}; ref: {code(ref)}; branch: {code(branch)}",
            f"- Event: {code(event)}; run: {code(data['run_id'])}; attempt: {code(data['run_attempt'])}",
            "- AI used by the build job: **none**",
            f"- Code contributor model requested: {code(model)}; reasoning effort: {code(effort)}",
            f"- Attribution: {code(source)}. **Runtime model identity not independently verified.**",
            "", "This labels the exact checkout, not every change in its history.", "",
        ]
        if note:
            lines += ["### Builder’s note (from the exact commit)", "", f"<p>{html.escape(note)}</p>", ""]
        with open(e["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
