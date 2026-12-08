CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
LDLIBS ?= -pthread -lm
OUTPUT ?= dados_simulacao.txt
GRAPH_DIR ?= graficos
VENV := .venv
PYTHON := $(VENV)/bin/python

.PHONY: all run simulacoes plot deps clean ensure-python ensure-stress-ng

SIM_PREFIX := $(basename $(OUTPUT))
INPUT ?= $(SIM_PREFIX)_sem_carga.txt
COMPARE ?= $(SIM_PREFIX)_com_carga.txt

all: lab2

lab2: lab2.c
	$(CC) $(CFLAGS) -pthread lab2.c -o lab2 $(LDLIBS)

run: lab2 ensure-stress-ng ensure-python
	bash ./run_simulacoes.sh "$(SIM_PREFIX)"
	"$(PYTHON)" plot_simulacao.py "$(INPUT)" --compare "$(COMPARE)" --output-dir "$(GRAPH_DIR)"

simulacoes: lab2 ensure-stress-ng
	bash ./run_simulacoes.sh "$(SIM_PREFIX)"

ensure-stress-ng:
	@command -v stress-ng >/dev/null 2>&1 || { echo "Instale stress-ng para executar as simulacoes com carga." >&2; exit 1; }

ensure-python:
	@if [ ! -x "$(PYTHON)" ]; then python3 -m venv "$(VENV)" || { echo "Instale python3-venv." >&2; exit 1; }; fi
	@"$(PYTHON)" -m pip install --upgrade pip matplotlib

deps: ensure-python

plot: ensure-python
	"$(PYTHON)" plot_simulacao.py "$(INPUT)" --compare "$(COMPARE)" --output-dir "$(GRAPH_DIR)"

clean:
	rm -f lab2 dados_simulacao.txt dados_simulacao_sem_carga.txt dados_simulacao_com_carga.txt *.jitter.tsv
	rm -rf "$(VENV)" "$(GRAPH_DIR)"
