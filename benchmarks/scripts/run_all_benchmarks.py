#!/usr/bin/env python3
"""
run_all_benchmarks.py
Cross-platform master orchestrator for the Layered BigInt Benchmark Suite.
Executes Layer 1-4 benchmarks across C++, GMP, .NET (JIT & Native AOT), and Python,
aggregates results, and generates a structured, multi-tier Markdown report.
"""

import argparse
import json
import os
import platform
import shutil
import subprocess
import sys
from collections import defaultdict

os.environ["DOTNET_CLI_TELEMETRY_OPTOUT"] = "1"
os.environ["DOTNET_NOLOGO"] = "1"

ROOT_DIR = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BENCH_DIR = os.path.join(ROOT_DIR, "benchmarks")
DATA_DIR = os.path.join(BENCH_DIR, "data")
SCRIPTS_DIR = os.path.join(BENCH_DIR, "scripts")


def find_dotnet() -> str | None:
    d = shutil.which("dotnet")
    if d:
        return d
    home_dotnet = os.path.expanduser("~/.dotnet/dotnet")
    if os.path.isfile(home_dotnet) and os.access(home_dotnet, os.X_OK):
        return home_dotnet
    return None


def detect_rid() -> str:
    sys_name = platform.system().lower()
    machine = platform.machine().lower()
    if machine in ("x86_64", "amd64"):
        arch = "x64"
    elif machine in ("aarch64", "arm64"):
        arch = "arm64"
    else:
        arch = machine

    if sys_name == "windows":
        return f"win-{arch}"
    elif sys_name == "darwin":
        return f"osx-{arch}"
    return f"linux-{arch}"


def ensure_dataset():
    sweep_txt = os.path.join(DATA_DIR, "sweep_64.txt")
    if not os.path.exists(sweep_txt):
        print("[Orchestrator] Generating full layered dataset (including dense sweep)...")
        subprocess.run([sys.executable, os.path.join(SCRIPTS_DIR, "generate_datasets.py")], check=True)
    else:
        print("[Orchestrator] Found pre-generated dataset.")


def run_cmd(cmd, cwd=ROOT_DIR, env=None):
    print(f"\n[Orchestrator] Running: {' '.join(cmd)}", flush=True)
    subprocess.run(cmd, cwd=cwd, env=env, check=True)


def find_bench_exe(build_dir: str, name: str) -> str | None:
    ext = ".exe" if os.name == "nt" else ""
    candidates = [
        os.path.join(build_dir, "benchmarks", "Release", f"{name}{ext}"),
        os.path.join(build_dir, "benchmarks", f"{name}{ext}"),
        os.path.join(BENCH_DIR, "cpp", f"{name}{ext}"),
    ]
    for c in candidates:
        if os.path.exists(c):
            return c
    return None


def execute_benchmarks(build_dir: str, results_dir: str, skip_dotnet: bool, skip_aot: bool):
    os.makedirs(results_dir, exist_ok=True)
    ext = ".exe" if os.name == "nt" else ""

    # 1. Layer 1 Kernels
    l1_exe = find_bench_exe(build_dir, "bench_layer1_kernels")
    if l1_exe:
        run_cmd([l1_exe, DATA_DIR, os.path.join(results_dir, "results_layer1_kernels.json")])

    # 2. Layer 2 C++ BigInt
    b_exe = find_bench_exe(build_dir, "bench_bigint")
    if b_exe:
        run_cmd([b_exe, DATA_DIR, os.path.join(results_dir, "results_cpp_bigint.json")])

    # 3. Layer 2 C++ GMP
    g_exe = find_bench_exe(build_dir, "bench_gmp")
    if g_exe:
        run_cmd([g_exe, DATA_DIR, os.path.join(results_dir, "results_cpp_gmp.json")])

    # 4. Layer 2 Boost (Optional)
    boost_exe = find_bench_exe(build_dir, "bench_boost")
    if boost_exe:
        run_cmd([boost_exe, DATA_DIR, os.path.join(results_dir, "results_cpp_boost.json")])

    # 5. .NET 10 (JIT / Dynamic PGO & Native AOT)
    dotnet_proj = os.path.join(BENCH_DIR, "dotnet", "BenchmarkBigInt.csproj")
    dotnet_bin = find_dotnet()
    if not skip_dotnet and dotnet_bin and os.path.exists(dotnet_proj):
        env = os.environ.copy()
        dotnet_dir = os.path.dirname(dotnet_bin)
        env["DOTNET_ROOT"] = dotnet_dir
        env["PATH"] = f"{dotnet_dir}{os.pathsep}{env.get('PATH', '')}"

        run_cmd([
            dotnet_bin, "run", "--project", dotnet_proj, "-c", "Release", "--",
            DATA_DIR, os.path.join(results_dir, "results_dotnet_jit.json"), ".NET 10 (JIT)"
        ], env=env)

        if not skip_aot:
            try:
                rid = detect_rid()
                aot_out_dir = os.path.join(BENCH_DIR, "dotnet", "bin", f"aot-{rid}")
                print(f"\n[Orchestrator] Publishing .NET 10 with Native AOT ({rid})...", flush=True)
                run_cmd([
                    dotnet_bin, "publish", dotnet_proj, "-c", "Release", "-r", rid,
                    "/p:PublishAot=true", "-o", aot_out_dir
                ], env=env)
                aot_exe = os.path.join(aot_out_dir, f"BenchmarkBigInt{ext}")
                if os.path.exists(aot_exe):
                    run_cmd([
                        aot_exe, DATA_DIR, os.path.join(results_dir, "results_dotnet_aot.json"), ".NET 10 (Native AOT)"
                    ], env=env)
            except Exception as e:
                print(f"[Orchestrator] Native AOT publish skipped: {e}", flush=True)
    elif not skip_dotnet:
        print("[Orchestrator] dotnet SDK not found; skipping .NET benchmarks.", flush=True)

    # 6. Python (Built-in int & gmpy2)
    python_bench = os.path.join(BENCH_DIR, "python", "bench_python.py")
    if os.path.exists(python_bench):
        run_cmd([sys.executable, python_bench, DATA_DIR, results_dir])

    # 7. Layer 3 Overhead
    l3_exe = find_bench_exe(build_dir, "bench_layer3_overhead")
    if l3_exe:
        run_cmd([l3_exe, DATA_DIR, os.path.join(results_dir, "results_layer3_overhead.json")])

    # 8. Layer 4 Scaling
    l4_exe = find_bench_exe(build_dir, "bench_layer4_scaling")
    if l4_exe:
        run_cmd([l4_exe, DATA_DIR, os.path.join(results_dir, "results_layer4_scaling.json")])


def load_metrics_from_file(filepath):
    if not os.path.exists(filepath):
        return None
    try:
        with open(filepath, "r", encoding="utf-8") as f:
            content = json.load(f)
            target = content.get("target") or content.get("Target") or "Unknown"
            raw_metrics = content.get("metrics") or content.get("Metrics") or []
            normalized = []
            for m in raw_metrics:
                normalized.append({
                    "target": target,
                    "layer": m.get("layer") or m.get("Layer") or "layer2_user",
                    "tier": m.get("tier") or m.get("Tier") or "",
                    "bits": int(m.get("bits") or m.get("Bits") or 0),
                    "operation": m.get("operation") or m.get("Operation") or "",
                    "iterations": int(m.get("iterations") or m.get("Iterations") or 0),
                    "total_ns": float(m.get("total_ns") or m.get("TotalNs") or 0.0),
                    "ns_per_op": float(m.get("ns_per_op") or m.get("NsPerOp") or 0.0),
                    "ops_per_sec": float(m.get("ops_per_sec") or m.get("OpsPerSec") or 0.0)
                })
            return {"target": target, "metrics": normalized}
    except Exception as e:
        print(f"[Orchestrator] Warning: failed to load {filepath}: {e}")
        return None


def generate_layered_markdown_report(results_dir: str, report_path: str, platform_desc: str):
    print(f"\n[Orchestrator] Generating layered benchmark report: {report_path}")

    files = {
        "l1": "results_layer1_kernels.json",
        "cpp": "results_cpp_bigint.json",
        "gmp": "results_cpp_gmp.json",
        "boost": "results_cpp_boost.json",
        "dotnet_jit": "results_dotnet_jit.json",
        "dotnet_aot": "results_dotnet_aot.json",
        "python": "results_python.json",
        "gmpy2": "results_gmpy2.json",
        "l3": "results_layer3_overhead.json",
        "l4": "results_layer4_scaling.json",
    }

    loaded = {}
    for k, v in files.items():
        res = load_metrics_from_file(os.path.join(results_dir, v))
        if res:
            loaded[k] = res

    data = defaultdict(lambda: defaultdict(lambda: defaultdict(lambda: defaultdict(dict))))
    for item in loaded.values():
        target = item["target"]
        for m in item["metrics"]:
            data[m["layer"]][m["tier"]][m["bits"]][m["operation"]][target] = {
                "ns": m["ns_per_op"],
                "ops": m["ops_per_sec"]
            }

    targets_list = ", ".join(f"`{v['target']}`" for v in loaded.values())

    report = []
    report.append("# Cross-Library BigInt 分層測量基準測試報告 (Layered Benchmark Report)\n")
    report.append("本報告依據**「分層測量架構」**，將算術核心、使用者語法、記憶體配置與演算法漸近擴展性完全解耦。\n")
    report.append(f"- **評測環境**: {platform_desc}\n")
    report.append(f"- **評測目標**: {targets_list}\n")
    report.append("\n---\n")

    # Section 1: Layer 1 Kernels
    report.append("## 第一章：純 Arithmetic Kernel 效能對比\n")
    l1_data = data.get("layer1_kernel", {})
    l1_bits_list = [64, 128, 256, 512, 1024, 2048, 4096, 16384, 65536]

    def get_l1_ns(bits, op_name):
        for tier_map in l1_data.values():
            if bits in tier_map and op_name in tier_map[bits]:
                vals = list(tier_map[bits][op_name].values())
                if vals:
                    return vals[0]["ns"]
        return 0.0

    report.append("### 1.1 純加法核心 (`add_n`) 延遲對比 (ns/op)\n")
    report.append("| 位元大小 (Bits) | Limbs (64-bit) | CPP-BigInt Core (ns) | GMP `mpn_add_n` (ns) | Scalar Loop (ns) | CPP vs GMP 比值 | CPP vs Scalar 比值 |")
    report.append("| :--- | :--- | :--- | :--- | :--- | :--- | :--- |")
    for bits in l1_bits_list:
        cpp_add = get_l1_ns(bits, "Kernel_Add_CPP")
        gmp_add = get_l1_ns(bits, "Kernel_Add_GMP")
        sca_add = get_l1_ns(bits, "Kernel_Add_Scalar")
        if cpp_add > 0:
            rg = f"**{gmp_add / cpp_add:.2f}x**" if gmp_add > 0 else "N/A"
            rs = f"**{sca_add / cpp_add:.2f}x**" if sca_add > 0 else "N/A"
            report.append(f"| **{bits}** | {(bits + 63) // 64} | {cpp_add:.2f} | {gmp_add:.2f} | {sca_add:.2f} | {rg} | {rs} |")

    report.append("\n### 1.2 純乘法核心 (`mul_n`) 延遲對比 (ns/op)\n")
    report.append("| 位元大小 (Bits) | Limbs | CPP-BigInt Mul Core (ns) | GMP `mpn_mul_n` (ns) | CPP vs GMP 比值 | 運算演算法 |")
    report.append("| :--- | :--- | :--- | :--- | :--- | :--- |")
    for bits in l1_bits_list:
        cpp_mul = get_l1_ns(bits, "Kernel_Mul_CPP")
        gmp_mul = get_l1_ns(bits, "Kernel_Mul_GMP")
        limbs = (bits + 63) // 64
        algo = "Schoolbook O(N^2)" if limbs < 16 else "Karatsuba O(N^1.585)"
        if cpp_mul > 0:
            rg = f"**{gmp_mul / cpp_mul:.2f}x**" if gmp_mul > 0 else "N/A"
            report.append(f"| **{bits}** | {limbs} | {cpp_mul:.2f} | {gmp_mul:.2f} | {rg} | {algo} |")

    report.append("\n---\n")

    # Section 2: Layer 2 User Code
    report.append("## 第二章：使用者實際高階語法評測 (Layer 2)\n")
    ops = [
        "Add", "Add_InPlace", "Sub", "Sub_InPlace",
        "Mul", "Mul_InPlace", "Div", "Div_InPlace",
        "Mod", "Mod_InPlace", "And", "And_InPlace",
        "Or", "Or_InPlace", "Xor", "Xor_InPlace",
        "Shl", "Shl_InPlace", "Shr", "Shr_InPlace",
        "Neg", "Not", "Cmp", "ToString_10", "FromString_10",
        "MemPressure", "Chained_Expr"
    ]
    for tier_idx, tier in enumerate(["small", "medium", "large"], 1):
        tier_title = {
            "small": "小位數階層 (64 ~ 256 bits) - SBO 零配置與微延遲",
            "medium": "中位數階層 (512 ~ 4096 bits) - 密碼學區間",
            "large": "大位數階層 (16384 ~ 65536 bits) - 大數與分治演算法"
        }[tier]
        report.append(f"### 2.{tier_idx} {tier_title}\n")
        bits_set = sorted({
            m["bits"]
            for item in loaded.values()
            for m in item["metrics"]
            if m["layer"] == "layer2_user" and m["tier"] == tier
        })
        for bits in bits_set:
            report.append(f"#### {bits} Bits 高階語法運算延遲 (ns/op)\n")
            header = ["Operation", "CPP-BigInt", "GMP", ".NET 10 (JIT)", ".NET 10 (AOT)", "Python", "vs .NET JIT", "vs .NET AOT", "vs GMP"]
            report.append("| " + " | ".join(header) + " |")
            report.append("| " + " | ".join(["---"] * len(header)) + " |")
            for op in ops:
                cpp_v = gmp_v = jit_v = aot_v = py_v = None
                for key, item in loaded.items():
                    t_name = item["target"]
                    for m in item["metrics"]:
                        if m["layer"] == "layer2_user" and m["bits"] == bits and m["operation"] == op:
                            if key == "cpp" or "CPP-BigInt" in t_name:
                                cpp_v = m["ns_per_op"]
                            elif key == "gmp" or "GMP" in t_name or "MPIR" in t_name:
                                gmp_v = m["ns_per_op"]
                            elif key == "dotnet_jit" or "JIT" in t_name:
                                jit_v = m["ns_per_op"]
                            elif key == "dotnet_aot" or "AOT" in t_name:
                                aot_v = m["ns_per_op"]
                            elif key == "python" or "Python 3" in t_name:
                                py_v = m["ns_per_op"]
                if cpp_v is None and gmp_v is None and jit_v is None and aot_v is None:
                    continue

                def fmt(v):
                    return f"{v:.1f}" if v is not None else "N/A"

                def ratio(ref):
                    if cpp_v and ref and cpp_v > 0:
                        return f"**{ref / cpp_v:.2f}x**"
                    return "-"

                row = [f"**{op}**", fmt(cpp_v), fmt(gmp_v), fmt(jit_v), fmt(aot_v), fmt(py_v), ratio(jit_v), ratio(aot_v), ratio(gmp_v)]
                report.append("| " + " | ".join(row) + " |")
            report.append("")

    # Section 3: Layer 3 Overhead
    l3_all = data.get("layer3_overhead", {})
    if l3_all:
        report.append("---\n")
        report.append("## 第三章：開銷歸因拆解 (Layer 3)\n")
        report.append("| 分組 (Tier) | 位元 (Bits) | 操作 (Operation) | 延遲 (ns/op) |")
        report.append("| :--- | :--- | :--- | :--- |")
        for tier in sorted(l3_all.keys()):
            for bits in sorted(l3_all[tier].keys()):
                for op in sorted(l3_all[tier][bits].keys()):
                    vals = list(l3_all[tier][bits][op].values())
                    if vals:
                        report.append(f"| {tier} | **{bits}** | `{op}` | {vals[0]['ns']:.2f} |")
        report.append("")

    # Section 4: Layer 4 Scaling
    l4_all = data.get("layer4_scaling", {})
    if l4_all:
        report.append("---\n")
        report.append("## 第四章：演算法切換門檻與漸近縮放 (Layer 4)\n")
        report.append("| 分組 (Tier) | 位元 (Bits) | 操作 (Operation) | 延遲 (ns/op) |")
        report.append("| :--- | :--- | :--- | :--- |")
        for tier in sorted(l4_all.keys()):
            for bits in sorted(l4_all[tier].keys()):
                for op in sorted(l4_all[tier][bits].keys()):
                    vals = list(l4_all[tier][bits][op].values())
                    if vals:
                        report.append(f"| {tier} | **{bits}** | `{op}` | {vals[0]['ns']:.2f} |")
        report.append("")

    os.makedirs(os.path.dirname(os.path.abspath(report_path)), exist_ok=True)
    with open(report_path, "w", encoding="utf-8") as f:
        f.write("\n".join(report))
    print(f"\n[Orchestrator] Successfully generated Layered Markdown Report: {report_path}")


def main():
    parser = argparse.ArgumentParser(description="CPP-BigInt cross-platform layered benchmark orchestrator.")
    parser.add_argument("--build-dir", default=os.path.join(ROOT_DIR, "build"), help="CMake build directory containing benchmark binaries")
    parser.add_argument("--results-dir", default=os.path.join(BENCH_DIR, "results"), help="Directory for output JSON results")
    parser.add_argument("--report-path", default=os.path.join(BENCH_DIR, "results", "BENCHMARK_REPORT.md"), help="Output Markdown report path")
    parser.add_argument("--platform-desc", default=f"{platform.system()} {platform.release()} ({platform.machine()}), Python {platform.python_version()}", help="Platform description for report header")
    parser.add_argument("--skip-dotnet", action="store_true", help="Skip .NET benchmarks")
    parser.add_argument("--skip-aot", action="store_true", help="Skip .NET Native AOT publish/run")
    args = parser.parse_args()

    ensure_dataset()
    execute_benchmarks(args.build_dir, args.results_dir, args.skip_dotnet, args.skip_aot)
    generate_layered_markdown_report(args.results_dir, args.report_path, args.platform_desc)


if __name__ == "__main__":
    main()
