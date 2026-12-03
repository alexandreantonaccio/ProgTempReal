# Simulacao em tempo real

Projeto em C que simula o controle de um robo e registra posicoes, referencias e tempos de execucao das tarefas. As instrucoes abaixo consideram uma maquina Linux.

## Dependencias

O comando `make` precisa estar instalado para executar os alvos. O Makefile verifica e, quando necessario, tenta instalar automaticamente as demais dependencias usando `apt`, `dnf`, `pacman` ou `apk`:

- Compilador C (GCC ou `cc`), com suporte a pthreads e biblioteca matematica.
- `stress-ng`, para executar os experimentos com carga.
- Python 3 e suporte a ambientes virtuais, mais `pandas` e `matplotlib`, para gerar graficos.

As bibliotecas pthreads e matematica fazem parte do toolchain C usado pelo projeto. A instalacao automatica de pacotes do sistema pode pedir permissao de administrador (`sudo`) e acesso a rede. Se a distribuicao nao usar um dos gerenciadores listados, instale as dependencias manualmente.

## Executar a simulacao

No terminal, entre nesta pasta e rode:

```sh
make run
```

O alvo compila `simulacao_rt.c` se necessario e executa a simulacao por 20 segundos. O relatorio e salvo por padrao em `dados_simulacao.txt`. Para escolher outro caminho ou nome:

```sh
make run OUTPUT=resultado.txt
```

## Executar os experimentos

Para rodar as simulacoes sem carga e com carga de CPU:

```sh
make simulacoes KERNEL=normal
```

O valor de `KERNEL` pode ser `normal` ou `rtos`; ele identifica a configuracao no nome dos relatorios. O alvo instala `stress-ng` se estiver ausente e chama `run_simulacoes.sh`. Os arquivos sao gravados como `dados_simulacao_kernel_<KERNEL>_sem_carga.txt` e `dados_simulacao_kernel_<KERNEL>_com_carga.txt`.

## Gerar graficos

Para instalar as dependencias Python em `.venv/` e abrir os graficos dos relatorios encontrados nesta pasta:

```sh
make plot
```

Para processar arquivos especificos, passe-os em `FILES`:

```sh
make plot FILES="dados_simulacao_kernel_normal_sem_carga.txt dados_simulacao_kernel_normal_com_carga.txt"
```

## Alvos uteis

- `make`: compila o executavel `simulacao_rt`.
- `make deps`: prepara as dependencias de compilacao, experimentos e graficos.
- `make clean`: remove o executavel e o ambiente virtual `.venv/`; nao remove os relatorios de simulacao.