# Laboratório 2 — Simulação com duas threads

Programa em C que simula o movimento do robô usando exatamente duas threads periódicas:

- Thread 1: gera `u(t)` e registra os dados a cada 30 ms.
- Thread 2: integra o modelo da planta a cada 50 ms.

Os dados compartilhados são protegidos por mutexes. Não existem variantes com carga, kernel RTOS ou kernel genérico.

## Compilar e executar

```sh
make
make run
```

Para escolher o arquivo de saída:

```sh
make run OUTPUT=resultado.txt
```

A saída é um arquivo ASCII separado por tabulações com o formato:

```text
t\tu1\tu2\ty1\ty2\ty3
```

## Gerar gráficos

Instale a dependência Python e gere os gráficos em `graficos/`:

```sh
make plot
```

Para usar outro relatório ou diretório:

```sh
make plot INPUT=resultado.txt GRAPH_DIR=figuras
```

São gerados:

- `entradas_controle.png`: entradas `u1` e `u2` ao longo do tempo.
- `saidas_planta.png`: posições `y1`, `y2` e orientação `y3` ao longo do tempo.
- `trajetoria_xy.png`: trajetória da saída no plano XY.
