#!/usr/bin/env python3

import argparse
import csv
import statistics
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


def load_jitter(filepath):
    samples = {"thread1": ([], []), "thread2": ([], [])}
    with filepath.open("r", encoding="utf-8") as report:
        reader = csv.DictReader(report, delimiter="\t")
        for row in reader:
            task = row["task"]
            if task in samples:
                samples[task][0].append(float(row["t"]))
                samples[task][1].append(float(row["jitter_us"]))

    if not any(values for _, values in samples.values()):
        raise ValueError(f"O arquivo '{filepath}' não possui amostras de jitter.")
    return samples


def plot_jitter_comparison(unloaded_path, loaded_path, output_dir):
    conditions = [
        ("Sem carga", load_jitter(unloaded_path.with_suffix(unloaded_path.suffix + ".jitter.tsv")), "tab:blue"),
        ("Com carga", load_jitter(loaded_path.with_suffix(loaded_path.suffix + ".jitter.tsv")), "tab:orange"),
    ]
    output_dir.mkdir(parents=True, exist_ok=True)
    fig, axes = plt.subplots(2, 1, figsize=(10, 8), sharex=True)

    for axis, task in zip(axes, ("thread1", "thread2")):
        for condition, samples, color in conditions:
            times, jitter = samples[task]
            axis.plot(times, jitter, linewidth=0.9, color=color, label=condition)
            if jitter:
                print(
                    f"{condition}, {task}: média={statistics.mean(jitter):.2f} us, "
                    f"desvio padrão={statistics.pstdev(jitter):.2f} us, "
                    f"máximo={max(jitter):.2f} us, amostras={len(jitter)}"
                )
        axis.set_ylabel("Atraso (us)")
        axis.set_title(f"Jitter de ativação: {task}")
        axis.grid(True, alpha=0.3)
        axis.legend()

    axes[-1].set_xlabel("Tempo (s)")
    fig.suptitle("Comparação do jitter com e sem carga")
    fig.tight_layout()
    jitter_path = output_dir / "comparacao_jitter.png"
    fig.savefig(jitter_path, dpi=150)
    print(f"Gráfico comparativo de jitter salvo em '{jitter_path}'.")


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
    parser.add_argument("--compare", help="Relatório da simulação com carga para comparação de jitter")
    parser.add_argument("--output-dir", default="graficos",
                        help="Diretório dos gráficos PNG")
    parser.add_argument("--show", action="store_true",
                        help="Exibe os gráficos após salvar")
    args = parser.parse_args()

    filepath = Path(args.input)
    if not filepath.is_file():
        raise SystemExit(f"Arquivo não encontrado: {filepath}")

    plot_results(load_data(filepath), Path(args.output_dir), args.show)
    if args.compare:
        compare_path = Path(args.compare)
        if not compare_path.is_file():
            raise SystemExit(f"Arquivo não encontrado: {compare_path}")
        plot_jitter_comparison(filepath, compare_path, Path(args.output_dir))


if __name__ == "__main__":
    main()
