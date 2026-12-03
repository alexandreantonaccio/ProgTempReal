#!/usr/bin/env python3

import argparse
import csv
from pathlib import Path

import matplotlib.pyplot as plt


def load_data(filepath):
    times = []
    u1 = []
    u2 = []
    y1 = []
    y2 = []
    y3 = []

    with filepath.open("r", encoding="utf-8") as report:
        reader = csv.DictReader(report, delimiter="\t")
        for row in reader:
            times.append(float(row["t"]))
            u1.append(float(row["u1"]))
            u2.append(float(row["u2"]))
            y1.append(float(row["y1"]))
            y2.append(float(row["y2"]))
            y3.append(float(row["y3"]))

    if not times:
        raise ValueError(f"O arquivo '{filepath}' não possui dados.")

    return times, u1, u2, y1, y2, y3


def plot_results(data, output_dir, show):
    times, u1, u2, y1, y2, y3 = data
    output_dir.mkdir(parents=True, exist_ok=True)

    fig, axes = plt.subplots(2, 1, figsize=(10, 8), sharex=True)
    axes[0].plot(times, u1, label="u1 (velocidade)", color="tab:blue")
    axes[0].set_ylabel("u1 (m/s)")
    axes[0].grid(True, alpha=0.3)
    axes[0].legend()

    axes[1].plot(times, u2, label="u2 (velocidade angular)", color="tab:red")
    axes[1].set_xlabel("Tempo (s)")
    axes[1].set_ylabel("u2 (rad/s)")
    axes[1].grid(True, alpha=0.3)
    axes[1].legend()
    fig.suptitle("Entradas de controle")
    fig.tight_layout()
    controls_path = output_dir / "entradas_controle.png"
    fig.savefig(controls_path, dpi=150)

    fig, axes = plt.subplots(3, 1, figsize=(10, 9), sharex=True)
    axes[0].plot(times, y1, label="y1", color="tab:blue")
    axes[0].set_ylabel("y1 (m)")
    axes[0].grid(True, alpha=0.3)
    axes[0].legend()

    axes[1].plot(times, y2, label="y2", color="tab:red")
    axes[1].set_ylabel("y2 (m)")
    axes[1].grid(True, alpha=0.3)
    axes[1].legend()

    axes[2].plot(times, y3, label="y3", color="tab:green")
    axes[2].set_xlabel("Tempo (s)")
    axes[2].set_ylabel("y3 (rad)")
    axes[2].grid(True, alpha=0.3)
    axes[2].legend()
    fig.suptitle("Saídas da planta")
    fig.tight_layout()
    outputs_path = output_dir / "saidas_planta.png"
    fig.savefig(outputs_path, dpi=150)

    fig, axis = plt.subplots(figsize=(8, 8))
    axis.plot(y1, y2, label="Trajetória", color="tab:blue", linewidth=1.5)
    axis.plot(y1[0], y2[0], "go", label="Início")
    axis.plot(y1[-1], y2[-1], "ro", label="Final")
    axis.set_xlabel("y1 (m)")
    axis.set_ylabel("y2 (m)")
    axis.set_title("Trajetória no plano XY")
    axis.set_aspect("equal", adjustable="box")
    axis.grid(True, linestyle="--", alpha=0.6)
    axis.legend()
    fig.tight_layout()
    trajectory_path = output_dir / "trajetoria_xy.png"
    fig.savefig(trajectory_path, dpi=150)

    print(f"Gráficos salvos em '{output_dir.resolve()}':")
    print(f"- {controls_path}")
    print(f"- {outputs_path}")
    print(f"- {trajectory_path}")

    if show:
        plt.show()


def main():
    parser = argparse.ArgumentParser(description="Plota os dados da simulação de duas threads.")
    parser.add_argument("input", nargs="?", default="dados_simulacao.txt",
                        help="Arquivo ASCII gerado pela simulação")
    parser.add_argument("--output-dir", default="graficos",
                        help="Diretório dos gráficos PNG")
    parser.add_argument("--show", action="store_true",
                        help="Exibe os gráficos após salvar")
    args = parser.parse_args()

    filepath = Path(args.input)
    if not filepath.is_file():
        raise SystemExit(f"Arquivo não encontrado: {filepath}")

    plot_results(load_data(filepath), Path(args.output_dir), args.show)


if __name__ == "__main__":
    main()
