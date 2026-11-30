import pandas as pd
import matplotlib.pyplot as plt
import numpy as np
import sys
import os
import argparse

def load_data(filepath):
    """
    Carrega os dados do arquivo CSV ou TXT.
    Lida com diferentes separadores (vírgula, ponto e vírgula, espaço/tab).
    """
    if not os.path.exists(filepath):
        print(f"Erro: O arquivo '{filepath}' não foi encontrado.")
        sys.exit(1)

    with open(filepath, "rb") as file:
        if file.read(4) == b"\x7fELF":
            print(f"Erro: '{filepath}' é um executável ELF, não um arquivo CSV/TXT.")
            print("Execute o simulador primeiro e carregue o arquivo gerado: dados_simulacao.csv.")
            sys.exit(1)

    print(f"Carregando dados de: {filepath}")
    
    try:
        # Tenta ler como CSV padrão (vírgula)
        df = pd.read_csv(filepath)
    except Exception:
        try:
            # Tenta ler como TXT separado por espaços/tabs
            df = pd.read_csv(filepath, sep=r'\s+')
        except Exception as e:
            print(f"Erro ao ler o arquivo: {e}")
            sys.exit(1)

    # Se o arquivo não tiver cabeçalho, atribui nomes padrão baseados na saída do C
    if df.columns[0].startswith('Unnamed') or len(df.columns) == 7 and not 'time' in df.columns:
        print("Aviso: Cabeçalho não detectado. Atribuindo nomes padrão.")
        if len(df.columns) == 7:
            df.columns = ['time', 'y1', 'y2', 'ref_x', 'ref_y', 'ymx', 'ymy']
        else:
            print("Erro: O número de colunas não corresponde ao esperado (7).")
            sys.exit(1)

    # Remove linhas com valores nulos (NaN)
    df = df.dropna()
    
    return df

def plot_trajectory(df):
    """
    Gera o gráfico 2D da trajetória (X vs Y) - Item 5 do roteiro.
    """
    plt.figure(figsize=(8, 8))
    
    # Plotando a referência
    plt.plot(df['ref_x'], df['ref_y'], 'r--', linewidth=1.5, label=r'Referência (\(x_{ref}, y_{ref}\))')
    
    # Plotando o modelo de referência (opcional, para ver a dinâmica do filtro)
    if 'ymx' in df.columns and 'ymy' in df.columns:
        plt.plot(df['ymx'], df['ymy'], 'g:', linewidth=1.5, label=r'Modelo de Ref (\(y_{mx}, y_{my}\))')
    
    # Plotando a trajetória real do robô (frente do robô)
    plt.plot(df['y1'], df['y2'], 'b-', linewidth=1.5, label=r'Trajetória Robô (\(y_1, y_2\))')
    
    # Marcando o ponto inicial
    plt.plot(df['y1'].iloc[0], df['y2'].iloc[0], 'ko', label='Início')

    plt.title('Trajetória no Plano XY')
    plt.xlabel('Posição X (m)')
    plt.ylabel('Posição Y (m)')
    plt.legend()
    plt.grid(True, linestyle='--', alpha=0.7)
    plt.axis('equal') # Garante que a escala X e Y sejam iguais para não distorcer a trajetória
    plt.tight_layout()
    plt.show()

def plot_time_series(df):
    """
    Gera gráficos de série temporal (X vs Tempo e Y vs Tempo) para avaliar convergência.
    """
    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(10, 8), sharex=True)

    # Subplot 1: Eixo X
    ax1.plot(df['time'], df['ref_x'], 'r--', label=r'\(x_{ref}\)')
    if 'ymx' in df.columns:
        ax1.plot(df['time'], df['ymx'], 'g:', label=r'\(y_{mx}\)')
    ax1.plot(df['time'], df['y1'], 'b-', label=r'\(y_1\) (Robô)')
    ax1.set_ylabel('Posição X (m)')
    ax1.set_title('Posições no Eixo X ao longo do tempo')
    ax1.legend()
    ax1.grid(True)

    # Subplot 2: Eixo Y
    ax2.plot(df['time'], df['ref_y'], 'r--', label=r'\(y_{ref}\)')
    if 'ymy' in df.columns:
        ax2.plot(df['time'], df['ymy'], 'g:', label=r'\(y_{my}\)')
    ax2.plot(df['time'], df['y2'], 'b-', label=r'\(y_2\) (Robô)')
    ax2.set_xlabel('Tempo (s)')
    ax2.set_ylabel('Posição Y (m)')
    ax2.set_title('Posições no Eixo Y ao longo do tempo')
    ax2.legend()
    ax2.grid(True)

    plt.tight_layout()
    plt.show()

def plot_errors(df):
    """
    Opcional: Gráfico do erro de rastreamento (y - ref).
    Útil para o relatório.
    """
    if 'ref_x' in df.columns and 'ref_y' in df.columns:
        error_x = df['ref_x'] - df['y1']
        error_y = df['ref_y'] - df['y2']
        
        plt.figure(figsize=(10, 5))
        plt.plot(df['time'], error_x, 'b-', label=r'Erro X (\(x_{ref} - y_1\))')
        plt.plot(df['time'], error_y, 'r-', label=r'Erro Y (\(y_{ref} - y_2\))')
        plt.title('Erro de Rastreamento')
        plt.xlabel('Tempo (s)')
        plt.ylabel('Erro (m)')
        plt.legend()
        plt.grid(True)
        plt.tight_layout()
        plt.show()

def main():
    parser = argparse.ArgumentParser(description="Visualizador de dados de simulação do robô.")
    parser.add_argument("filepath", nargs='?', default="dados_simulacao.csv", 
                        help="Caminho para o arquivo .csv ou .txt (padrão: dados_simulacao.csv)")
    
    args = parser.parse_args()

    # Carregar dados
    df = load_data(args.filepath)

    # Exibir as primeiras linhas no console para debug
    print("\nPrimeiras 5 linhas dos dados carregados:")
    print(df.head())

    # Gerar gráficos
    print("\nGerando gráficos...")
    plot_trajectory(df)
    plot_time_series(df)
    
    # Descomente a linha abaixo se quiser ver o gráfico de erro
    # plot_errors(df)

if __name__ == "__main__":
    main()