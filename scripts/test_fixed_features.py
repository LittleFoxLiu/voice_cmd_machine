"""Numerical/quantized-input checks for opt-in fixed FFT; host timings only."""
from __future__ import annotations
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import numpy as np

ROOT = Path(__file__).resolve().parents[1]

def run(args):
    model_root = Path(args.model_project).resolve()
    sys.path.insert(0, str(model_root))
    from voice_recog.config import load_config, feature_shape
    from voice_recog.features import log_mel
    config = load_config(model_root / "configs/commands.json")
    metadata = json.loads((ROOT / "src/voice/generated/model_metadata.json").read_text())
    if metadata["feature"] != config["feature"]:
        raise ValueError("Installed model and selected training feature configuration differ")
    quant = metadata["input"]
    directory = ROOT / args.output
    directory.mkdir(parents=True, exist_ok=True)
    executables = {}
    for name, fixed, checked in (("float", 0, False), ("fixed", 1, False), ("checked", 1, True)):
        target = directory / (name + (".exe" if os.name == "nt" else ""))
        command = [args.compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-pedantic",
                   f"-DVOICE_FIXED_FFT={fixed}", "-I", str(ROOT / "include"),
                   str(ROOT / "test/native_recording/fixed_feature_reader.cpp"),
                   str(ROOT / "src/voice/voice_features.cpp"), "-o", str(target)]
        if os.name == "nt": command[1:1] = ["-static-libgcc", "-static-libstdc++"]
        if checked: command[1:1] = ["-ftrapv", "-DVOICE_FIXED_FFT_CHECKS=1"]
        subprocess.run(command, check=True, capture_output=True, text=True)
        executables[name] = target

    n = config["feature"]["sample_count"]
    time = np.arange(n) / config["feature"]["sample_rate"]
    random = np.random.default_rng(771)
    vectors = {"silence": np.zeros(n, dtype=np.int16)}
    for value in (-32768, -12000, -1, 1, 1234, 32767): vectors[f"dc_{value}"] = np.full(n, value, dtype=np.int16)
    for amplitude in (1, 2, 10, 100, 1000, 20000, 32767):
        for hz in (80, 437, 440, 1637, 7600):
            vectors[f"tone_{amplitude}_{hz}"] = np.rint(amplitude * np.sin(2*np.pi*hz*time)).astype(np.int16)
    for index in (0, 100, 400, 7999, 15999):
        value = np.zeros(n, dtype=np.int16); value[index] = -32768; vectors[f"impulse_{index}"] = value
    for amplitude in (1, 2, 3, 4, 7, 10, 30, 100, 1000, 32768):
        for seed in range(4):
            vectors[f"random_{amplitude}_{seed}"] = np.random.default_rng(seed).integers(-amplitude, amplitude, n, dtype=np.int16)
    for seed in range(24):
        signal = np.zeros(n, dtype=np.float64)
        for _ in range(4): signal += random.uniform(1, 22000) * np.sin(2*np.pi*random.uniform(30, 7900)*time + random.uniform(-np.pi, np.pi))
        signal += random.uniform(-12000, 12000)
        vectors[f"mixed_clipped_{seed}"] = np.rint(np.clip(signal, -32768, 32767)).astype(np.int16)
    vectors["nyquist_full"] = np.where(np.arange(n) & 1, 32767, -32768).astype(np.int16)
    vectors["clipping_steps"] = np.where((np.arange(n)//313) & 1, 32767, -32768).astype(np.int16)
    vectors["chirp"] = np.rint(30000*np.sin(2*np.pi*(40*time + 0.5*7900*time*time))).astype(np.int16)
    vectors["sparse_low"] = np.where(random.random(n) < 0.1, random.choice((-1, 1), n), 0).astype(np.int16)

    def extract(variant, pcm, oldest=0, iterations=1):
        source = directory / "pcm.bin"
        destination = directory / (variant + ".bin")
        source.write_bytes(np.asarray(pcm, dtype="<i2").tobytes())
        call = subprocess.run([str(executables[variant]), str(source), str(destination), str(oldest), str(iterations)],
                              check=True, capture_output=True, text=True, timeout=30)
        return np.frombuffer(destination.read_bytes(), dtype="<f4"), json.loads(call.stdout)

    def quantize(features):
        value = np.asarray(features, dtype=np.float32) / np.float32(quant["scale"])
        rounded = np.where(value >= 0, np.floor(value + np.float32(0.5)), np.ceil(value - np.float32(0.5)))
        return np.clip(rounded.astype(np.int32) + quant["zero_point"], -128, 127)

    failures = []
    records = []
    for name, pcm in vectors.items():
        expected = log_mel(pcm, config).reshape(-1)
        floating, _ = extract("float", pcm)
        fixed, _ = extract("fixed", pcm)
        checked, _ = extract("checked", pcm)
        np.testing.assert_array_equal(checked, fixed, err_msg=name + " checked arithmetic disagrees")
        float_ok = bool(np.allclose(floating, expected, atol=0.003, rtol=0.0005))
        fixed_ok = bool(np.allclose(fixed, expected, atol=0.003, rtol=0.0005))
        q_float, q_fixed = quantize(floating), quantize(fixed)
        delta = np.abs(q_float - q_fixed)
        record = {"name": name, "max_feature_error_vs_float": float(np.max(np.abs(fixed-floating))),
                  "python_float_pass": float_ok, "python_fixed_pass": fixed_ok,
                  "quantized_changed": int(np.count_nonzero(delta)), "quantized_max_delta": int(delta.max()),
                  "clamped_features": int(np.count_nonzero((q_float == -128) | (q_float == 127)))}
        records.append(record)
        if not float_ok or not fixed_ok or delta.max() > 1: failures.append(record)

    pcm = vectors["mixed_clipped_0"]
    golden = log_mel(pcm, config).reshape(-1)
    for oldest in (1, 319, 511, 15999):
        wrapped = np.roll(pcm, oldest)
        fixed, _ = extract("checked", wrapped, oldest)
        if not np.allclose(fixed, golden, atol=0.003, rtol=0.0005): failures.append({"name": f"wrapped_{oldest}"})
    _, float_bench = extract("float", pcm, iterations=100)
    _, fixed_bench = extract("fixed", pcm, iterations=100)
    report = {"vectors": len(records), "wrapped_cases": 4, "failures": failures,
              "feature_tolerances": {"absolute": 0.003, "relative": 0.0005},
              "max_feature_error_vs_float": max(item["max_feature_error_vs_float"] for item in records),
              "quantization": quant,
              "quantized_changed": sum(item["quantized_changed"] for item in records),
              "quantized_elements": len(records)*int(np.prod(feature_shape(config))),
              "quantized_max_delta": max(item["quantized_max_delta"] for item in records),
              "host_only_float": float_bench, "host_only_fixed": fixed_bench,
              "checked_arithmetic": "GCC -ftrapv plus per-stage int32 range assertions; all vectors completed",
              "records": records}
    (directory / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    summary = {key: value for key,value in report.items() if key != "records"}
    print(json.dumps(summary, indent=2))
    if failures: raise SystemExit(1)

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", default="g++")
    parser.add_argument("--model-project", required=True)
    parser.add_argument("--output", default=".pio/native-fixed-fft")
    run(parser.parse_args())
