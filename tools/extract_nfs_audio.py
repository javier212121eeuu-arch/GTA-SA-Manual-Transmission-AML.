#!/usr/bin/env python3
"""Extract user-supplied NFS MW ABK/GIN banks with vgmstream."""
from __future__ import annotations
import argparse
import json
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path, PurePosixPath

AUDIO_EXTENSIONS = {".abk", ".gin"}

def safe_member_path(name: str) -> Path | None:
    posix = PurePosixPath(name)
    if posix.is_absolute() or any(part in ("..", "") for part in posix.parts):
        return None
    return Path(*posix.parts)

def run_capture(command: list[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(command, text=True, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, check=False)

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--vgmstream", type=Path, required=True)
    args = parser.parse_args()
    if not args.vgmstream.is_file():
        print(f"ERROR: vgmstream CLI not found: {args.vgmstream}", file=sys.stderr)
        return 2
    archives = sorted(args.input.glob("*.zip"))
    if not archives:
        print(f"ERROR: no ZIP archives found in {args.input}. Upload the supplied archives there first.",
              file=sys.stderr)
        return 2
    args.output.mkdir(parents=True, exist_ok=True)
    manifest: list[dict[str, object]] = []
    decoded = failed = original_gins = 0
    import tempfile
    with tempfile.TemporaryDirectory(prefix="nfs_audio_") as temporary:
        temp_root = Path(temporary)
        for archive in archives:
            archive_name = archive.stem
            archive_temp = temp_root / archive_name
            archive_temp.mkdir(parents=True, exist_ok=True)
            output_root = args.output / archive_name
            print(f"\n=== {archive.name} ===")
            try:
                with zipfile.ZipFile(archive) as zf:
                    members = []
                    for info in zf.infolist():
                        rel = safe_member_path(info.filename)
                        if rel is None or info.is_dir() or rel.suffix.lower() not in AUDIO_EXTENSIONS:
                            continue
                        members.append((info, rel))
                    for info, rel in members:
                        destination = archive_temp / rel
                        destination.parent.mkdir(parents=True, exist_ok=True)
                        with zf.open(info) as src, destination.open("wb") as dst:
                            shutil.copyfileobj(src, dst)
                audio_files = sorted(p for p in archive_temp.rglob("*")
                                     if p.is_file() and p.suffix.lower() in AUDIO_EXTENSIONS)
                if not audio_files:
                    print("No ABK/GIN files in this archive; skipped.")
                    continue
                for source in audio_files:
                    rel = source.relative_to(archive_temp)
                    out_dir = output_root / rel.parent
                    out_dir.mkdir(parents=True, exist_ok=True)
                    if source.suffix.lower() == ".gin":
                        shutil.copy2(source, out_dir / source.name)
                        original_gins += 1
                    metadata = run_capture([str(args.vgmstream), "-m", str(source)])
                    if metadata.returncode != 0:
                        failed += 1
                        manifest.append({"archive": archive.name, "source": rel.as_posix(),
                                         "status": "unsupported", "details": metadata.stdout[-3000:]})
                        print(f"UNSUPPORTED: {rel}")
                        continue
                    match = re.search(r"(?:subsong|stream)\s+count\s*:\s*(\d+)",
                                      metadata.stdout, re.IGNORECASE)
                    count = max(1, int(match.group(1))) if match else 1
                    stem = source.stem
                    if count > 1:
                        output_pattern = out_dir / f"{stem}_?03s.wav"
                        command = [str(args.vgmstream), "-s", "1", "-S", "0",
                                   "-o", str(output_pattern), str(source)]
                    else:
                        output_file = out_dir / f"{stem}.wav"
                        command = [str(args.vgmstream), "-o", str(output_file), str(source)]
                    result = run_capture(command)
                    produced = sorted(out_dir.glob(f"{stem}*.wav"))
                    if result.returncode == 0 and produced:
                        decoded += len(produced)
                        normalized = []
                        if archive_name.lower() == "shifting":
                            ready_dir = out_dir / "READY_44100_MONO"
                            ready_dir.mkdir(parents=True, exist_ok=True)
                            for wav in produced:
                                ready_wav = ready_dir / wav.name
                                converted = run_capture([
                                    "ffmpeg", "-v", "error", "-y", "-i", str(wav),
                                    "-ac", "1", "-ar", "44100", "-c:a", "pcm_s16le",
                                    str(ready_wav)
                                ])
                                if converted.returncode == 0 and ready_wav.is_file():
                                    normalized.append(ready_wav.relative_to(output_root).as_posix())
                                else:
                                    failed += 1
                                    print(f"SHIFT NORMALIZATION FAILED: {wav}")
                        manifest.append({"archive": archive.name, "source": rel.as_posix(),
                                         "status": "decoded", "streams_reported": count,
                                         "wav_files": [p.name for p in produced],
                                         "shift_wav_44100_mono": normalized})
                        print(f"OK: {rel} -> {len(produced)} WAV")
                    else:
                        failed += 1
                        manifest.append({"archive": archive.name, "source": rel.as_posix(),
                                         "status": "decode_failed", "streams_reported": count,
                                         "details": result.stdout[-3000:]})
                        print(f"FAILED: {rel}")
    (args.output / "manifest.json").write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    summary = (f"Archives: {len(archives)}\nDecoded WAV files: {decoded}\n"
               f"Original GIN files copied unchanged: {original_gins}\n"
               f"Failed/unsupported banks: {failed}\nManifest: manifest.json\n")
    (args.output / "EXTRACTION_REPORT.txt").write_text(summary, encoding="utf-8")
    shifting_dir = args.output / "SHIFTING"
    if shifting_dir.exists():
        (shifting_dir / "USO_EN_EL_MOD.txt").write_text(
            "Los archivos de READY_44100_MONO están en PCM 16-bit, mono, 44100 Hz. "
            "Ese formato coincide con el lector de ShiftSound.h. "
            "Escoge el efecto de cambio que prefieras y copia una copia con el nombre "
            "cambio.wav a configs/ManualTransmission/. No se elige un efecto automáticamente "
            "para no asignar un sonido incorrecto sin escucharlo.\n",
            encoding="utf-8"
        )
    print("\n" + summary)
    if decoded == 0:
        print("ERROR: no WAV files were decoded.", file=sys.stderr)
        return 1
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
