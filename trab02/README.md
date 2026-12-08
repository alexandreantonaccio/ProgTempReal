# Laboratório 2 — Simulação com duas threads

Programa em C que simula o movimento do robô usando exatamente duas threads periódicas:

- Thread 1: gera `u(t)` e registra os dados a cada 30 ms.
- Thread 2: integra o modelo da planta a cada 50 ms.

Os dados compartilhados são protegidos por mutexes. O experimento executa a simulação em duas condições: sem carga adicional e com carga de CPU gerada por `stress-ng`. O atraso de ativação (jitter) é medido para as duas threads como o atraso positivo entre o instante periódico esperado e a ativação real.

## Compilar e executar

```sh
make
make run
```

`make run` executa as duas condições em sequência e, ao terminar, gera os gráficos. É necessário ter `stress-ng` instalado. Para executar somente as simulações, sem gerar os gráficos:

```sh
make simulacoes
```

Por padrão, são criados `dados_simulacao_sem_carga.txt` e `dados_simulacao_com_carga.txt`. Para escolher o prefixo dos arquivos:

```sh
make run OUTPUT=resultado.txt
```

Isso gera `resultado_sem_carga.txt` e `resultado_com_carga.txt`. Cada condição também gera um arquivo complementar `.jitter.tsv` com tempo, thread e atraso de ativação em microssegundos. Os relatórios de simulação mantêm o formato ASCII separado por tabulações:

```text
t\tu1\tu2\ty1\ty2\ty3
```

## Gerar gráficos

Os gráficos podem ser refeitos sem executar novamente as simulações:

```sh
make plot
```

Para processar outros relatórios ou escolher o diretório de saída:

```sh
make plot INPUT=ensaio_sem_carga.txt COMPARE=ensaio_com_carga.txt GRAPH_DIR=figuras
```

São gerados os gráficos existentes, usando a simulação sem carga, e o comparativo adicional:

- `entradas_controle.png`: entradas `u1` e `u2` ao longo do tempo.
- `saidas_planta.png`: posições `y1`, `y2` e orientação `y3` ao longo do tempo.
- `trajetoria_xy.png`: trajetória da saída no plano XY.
- `comparacao_jitter.png`: jitter ao longo do tempo para cada thread, comparando as duas condições. O terminal também apresenta média, desvio-padrão, máximo e número de amostras por thread e condição.
