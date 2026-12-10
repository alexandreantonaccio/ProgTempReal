import pandas as pd
import matplotlib.pyplot as plt
import os
import argparse
import re
from pathlib import Path
from io import StringIO
import matplotlib

matplotlib.use("Agg") # Configura o Matplotlib para modo headless


DATA_MARKER = "[DADOS_DA_SIMULACAO]"
CONFIG_FILENAME_PATTERN = re.compile(
    r"dados_simulacao_kernel_(normal|rtos)_(sem_carga|com_carga)\.txt"
)
TASK_STATS_PATTERN = re.compile(
    r"^Tarefa (.+): n=(\d+), media=([\d.eE+-]+) us, "
    r"variancia=([\d.eE+-]+) us\^2, desvio_padrao=([\d.eE+-]+) us, "
    r"minimo=([\d.eE+-]+) us, maximo=([\d.eE+-]+) us$"
)

def load_data(filepath):
    if not os.path.exists(filepath):
        raise FileNotFoundError(f"Arquivo '{filepath}' não encontrado.")

    with open(filepath, "r", encoding="utf-8") as report_file:
        report = report_file.read()
    if DATA_MARKER not in report:
        raise ValueError(f"O arquivo '{filepath}' nao contem a secao {DATA_MARKER}.")

    table = report.split(DATA_MARKER, 1)[1].strip()
    df = pd.read_csv(StringIO(table), sep=";")
    df = df.rename(columns={
        "time_s": "time",
        "y1_m": "y1",
        "y2_m": "y2",
        "ref_x_m": "ref_x",
        "ref_y_m": "ref_y",
        "ymx_m": "ymx",
        "ymy_m": "ymy",
    })
    required = {"time", "y1", "y2", "ref_x", "ref_y", "ymx", "ymy"}
    missing = required.difference(df.columns)
    if missing:
        raise ValueError(f"Colunas ausentes no relatorio: {', '.join(sorted(missing))}")
    ordered_columns = ["time", "y1", "y2", "ref_x", "ref_y", "ymx", "ymy"]
    if "jitter_robo_us" in df.columns:
        ordered_columns.append("jitter_robo_us")
    if "jitter_robo_classico_us" in df.columns:
        ordered_columns.append("jitter_robo_classico_us")
    df = df[ordered_columns].apply(pd.to_numeric, errors="coerce").dropna()
    if df.empty:
        raise ValueError("A secao de dados do relatorio nao possui amostras validas.")
    return df


def load_task_statistics(filepath):
    with open(filepath, "r", encoding="utf-8") as report_file:
        lines = report_file.readlines()

    statistics = []
    for line in lines:
        match = TASK_STATS_PATTERN.match(line.strip())
        if match:
            name, count, mean, variance, stddev, minimum, maximum = match.groups()
            statistics.append({
                "task": name,
                "count": int(count),
                "mean": float(mean),
                "variance": float(variance),
                "stddev": float(stddev),
                "min": float(minimum),
                "max": float(maximum),
            })
    return statistics

def plot_trajectory(df, title_suffix="", graph_dir=None, output_stem="simulacao"):
    """
    Gera o gráfico 2D da trajetória (X vs Y) - Item 5 do roteiro.
    """
    plt.figure(figsize=(8, 8))
    
    # Plotando a referência
    plt.plot(df['ref_x'], df['ref_y'], 'r--', linewidth=1.5, label='Referencia (x_ref, y_ref)')
    
    # Plotando o modelo de referência (opcional, para ver a dinâmica do filtro)
    if 'ymx' in df.columns and 'ymy' in df.columns:
        plt.plot(df['ymx'], df['ymy'], 'g:', linewidth=1.5, label='Modelo de referencia (ymx, ymy)')
    
    # Plotando a trajetória real do robô (frente do robô)
    plt.plot(df['y1'], df['y2'], 'b-', linewidth=1.5, label='Trajetoria do robo (y1, y2)')
    
    # Marcando o ponto inicial
    plt.plot(df['y1'].iloc[0], df['y2'].iloc[0], 'ko', label='Início')

    plt.title(f'Trajetória no Plano XY{title_suffix}')
    plt.xlabel('Posição X (m)')
    plt.ylabel('Posição Y (m)')
    plt.legend()
    plt.grid(True, linestyle='--', alpha=0.7)
    plt.axis('equal') # Garante que a escala X e Y sejam iguais para não distorcer a trajetória
    plt.tight_layout()
    
    fig = plt.gcf()
    if graph_dir is not None:
        save_figure(fig, graph_dir, f"{output_stem}_trajetoria_xy.png")
    else:
        plt.close(fig)

def plot_time_series(df, title_suffix="", graph_dir=None, output_stem="simulacao"):
    """
    Gera gráficos de série temporal (X vs Tempo e Y vs Tempo) para avaliar convergência.
    """
    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(10, 8), sharex=True)

    # Subplot 1: Eixo X
    ax1.plot(df['time'], df['ref_x'], 'r--', label='x_ref')
    if 'ymx' in df.columns:
        ax1.plot(df['time'], df['ymx'], 'g:', label='ymx')
    ax1.plot(df['time'], df['y1'], 'b-', label='y1 (robo)')
    ax1.set_ylabel('Posição X (m)')
    ax1.set_title(f'Posições no Eixo X ao longo do tempo{title_suffix}')
    ax1.legend()
    ax1.grid(True)

    # Subplot 2: Eixo Y
    ax2.plot(df['time'], df['ref_y'], 'r--', label='y_ref')
    if 'ymy' in df.columns:
        ax2.plot(df['time'], df['ymy'], 'g:', label='ymy')
    ax2.plot(df['time'], df['y2'], 'b-', label='y2 (robo)')
    ax2.set_xlabel('Tempo (s)')
    ax2.set_ylabel('Posição Y (m)')
    ax2.set_title(f'Posições no Eixo Y ao longo do tempo{title_suffix}')
    ax2.legend()
    ax2.grid(True)

    plt.tight_layout()
    if graph_dir is not None:
        save_figure(fig, graph_dir, f"{output_stem}_series_temporais.png")
    else:
        plt.close(fig)


def plot_execution_statistics(statistics, title_suffix="", graph_dir=None, output_stem="simulacao"):
    if not statistics:
        return

    names = [item["task"] for item in statistics]
    means = [item["mean"] for item in statistics]
    lower = [item["mean"] - item["min"] for item in statistics]
    upper = [item["max"] - item["mean"] for item in statistics]

    fig, ax = plt.subplots(figsize=(9, 5))
    ax.errorbar(names, means, yerr=[lower, upper], fmt="o", capsize=5,
                color="tab:blue", ecolor="tab:gray")
    ax.set_ylabel("Tempo de execucao (us)")
    ax.set_title(
        f"Tempo medio de execucao por tarefa (barras: minimo a maximo){title_suffix}"
    )
    ax.grid(True, axis="y", alpha=0.35)
    ax.tick_params(axis="x", rotation=20)
    fig.tight_layout()
    if graph_dir is not None:
        save_figure(fig, graph_dir, f"{output_stem}_estatisticas_execucao.png")
    else:
        plt.close(fig)

def plot_errors(df, graph_dir=None, output_stem="simulacao"):
    """
    Opcional: Gráfico do erro de rastreamento (y - ref).
    Útil para o relatório.
    """
    if 'ref_x' in df.columns and 'ref_y' in df.columns:
        error_x = df['ref_x'] - df['y1']
        error_y = df['ref_y'] - df['y2']
        
        plt.figure(figsize=(10, 5))
        plt.plot(df['time'], error_x, 'b-', label='Erro X (x_ref - y1)')
        plt.plot(df['time'], error_y, 'r-', label='Erro Y (y_ref - y2)')
        plt.title('Erro de Rastreamento')
        plt.xlabel('Tempo (s)')
        plt.ylabel('Erro (m)')
        plt.legend()
        plt.grid(True)
        plt.tight_layout()

        fig = plt.gcf()
        if graph_dir is not None:
            save_figure(fig, graph_dir, f"{output_stem}_erro_rastreamento.png")
        else:
            plt.close(fig)

def plot_activation_jitter(df, title_suffix="", graph_dir=None, output_stem="simulacao"):
    if "jitter_robo_us" not in df.columns:
        return

    fig, ax = plt.subplots(figsize=(10, 4))
    ax.plot(df["time"], df["jitter_robo_us"], linewidth=0.8,
            color="tab:red", label="Atraso absoluto de ativacao")

    if "jitter_robo_classico_us" in df.columns:
        ax.plot(df["time"], df["jitter_robo_classico_us"], linewidth=0.8,
                color="tab:purple", label="Jitter classico")

    ax.axhline(df["jitter_robo_us"].mean(), linestyle="--", linewidth=1,
               color="tab:orange", label="Media do atraso")
    ax.set_xlabel("Tempo (s)")
    ax.set_ylabel("Tempo (us)")
    ax.set_title(f"Atraso e jitter durante a execucao{title_suffix}")
    ax.grid(True, alpha=0.35)
    ax.legend()
    fig.tight_layout()
    if graph_dir is not None:
        save_figure(fig, graph_dir, f"{output_stem}_jitter_ativacao.png")
    else:
        plt.close(fig)

def save_figure(fig, graph_dir, filename):
    graph_dir.mkdir(parents=True, exist_ok=True)
    fig.savefig(graph_dir / filename, dpi=150, bbox_inches="tight")
    plt.close(fig)

def main():
    parser = argparse.ArgumentParser(description="Graficos do relatorio TXT da simulacao.")
    parser.add_argument("filepaths", nargs="*",
                        help="Um ou mais relatorios TXT; sem argumentos busca as quatro configuracoes")
    parser.add_argument("--graph-dir", default=None,
                        help="Diretorio para salvar os graficos PNG")

    args = parser.parse_args()
    report_dir = Path(__file__).resolve().parent
    graph_dir = Path(args.graph_dir) if args.graph_dir else report_dir / "graficos"

    if args.filepaths:
        filepaths = [Path(filepath) for filepath in args.filepaths]
    else:
        filepaths = sorted(
            path for path in report_dir.glob("dados_simulacao_kernel_*.txt")
            if CONFIG_FILENAME_PATTERN.fullmatch(path.name)
        )
        if not filepaths:
            expected = "dados_simulacao_kernel_{normal|rtos}_{sem_carga|com_carga}.txt"
            raise FileNotFoundError(
                f"Nenhum relatorio encontrado em {report_dir}. "
                f"Esperado um arquivo como {expected}."
            )

    for filepath in filepaths:
        df = load_data(filepath)
        task_statistics = load_task_statistics(filepath)
        match = CONFIG_FILENAME_PATTERN.fullmatch(filepath.name)
        title_suffix = f" - {match.group(1)}, {match.group(2)}" if match else f" - {filepath.stem}"

        print(f"\nRelatorio: {filepath}")
        if task_statistics:
            print("Estatisticas de execucao (microsegundos):")
            print(pd.DataFrame(task_statistics).to_string(index=False))

        print("\nGerando graficos...")
        output_stem = filepath.stem
        plot_trajectory(df, title_suffix, graph_dir, output_stem)
        plot_time_series(df, title_suffix, graph_dir, output_stem)
        plot_execution_statistics(task_statistics, title_suffix, graph_dir, output_stem)
        plot_activation_jitter(df, title_suffix, graph_dir, output_stem)
        print(f"Graficos salvos em: {graph_dir}")

if __name__ == "__main__":
    main()