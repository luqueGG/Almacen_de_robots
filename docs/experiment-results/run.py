#!/usr/bin/env python3
"""Ejecuta cinco pares alternados con el mismo mapa, carga y binarios."""
import argparse
import csv
import io
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DURATION_MS = 4000
PAIRS = 5


def configuration(output):
    config = json.loads((ROOT / "data/warehouse.json").read_text())
    config["stepMs"] = 8
    config["chargeMs"] = 80
    for product in config["inventory"]:
        product["stock"] = 100
    skus = [order["sku"] for order in config["orders"]]
    config["orders"] = [{"id": number, "sku": skus[(number - 1) % len(skus)]}
                        for number in range(1, 257)]
    path = output / "config.json"
    path.write_text(json.dumps(config, indent=2) + "\n")
    return path


def write_rows(path, rows):
    with path.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=rows[0].keys(), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)


def run_main(cli, config, output):
    rows = []
    for pair in range(1, PAIRS + 1):
        modes = ("mutex", "spinlock") if pair % 2 else ("spinlock", "mutex")
        for mode in modes:
            directory = output / f"{pair:02d}-{mode}"
            run = subprocess.run(
                [cli, "--config", config, "--mode", mode, "--duration-ms", str(DURATION_MS),
                 "--out", directory], text=True, capture_output=True, timeout=30)
            metrics = directory / "metrics.csv"
            if not metrics.is_file():
                raise RuntimeError(f"corrida {pair} {mode} sin metricas: {run.stderr}")
            row, = csv.DictReader(io.StringIO(metrics.read_text()))
            if int(row["robots"]) != 4 or int(row["pending"]) == 0:
                raise RuntimeError(f"corrida {pair} {mode} sin la carga sostenida prevista")
            rows.append({"pair": pair, "run": len(rows) + 1, **row,
                         "exit_code": run.returncode, "diagnostic": run.stderr.strip()})
            print(f"{pair} {mode}: {row['completed']} completados, salida {run.returncode}", flush=True)
    write_rows(output / "main.csv", rows)


def run_micro(benchmark, output):
    rows = []
    for pair in range(1, PAIRS + 1):
        modes = ("mutex", "spinlock") if pair % 2 else ("spinlock", "mutex")
        for mode in modes:
            run = subprocess.run([benchmark, mode], check=True, capture_output=True, text=True, timeout=30)
            measured_mode, operations, elapsed, wait = run.stdout.strip().split(",")
            rows.append({"pair": pair, "run": len(rows) + 1, "mode": measured_mode, "robots": 4,
                         "operations": operations, "elapsed_ns": elapsed, "lock_wait_ns": wait})
    write_rows(output / "inventory.csv", rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=ROOT / "build")
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    output = args.out.resolve()
    output.mkdir(parents=True, exist_ok=False)
    cli = args.build / "warehouse_cli"
    benchmark = args.build / "tests/concurrency/inventory_benchmark"
    run_main(cli, configuration(output), output)
    run_micro(benchmark, output)


if __name__ == "__main__":
    main()
