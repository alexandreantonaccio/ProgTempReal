CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
LDLIBS ?= -pthread -lm
OUTPUT ?= dados_simulacao.txt
INPUT ?= dados_simulacao.txt
GRAPH_DIR ?= graficos
VENV := .venv
PYTHON := $(VENV)/bin/python

.PHONY: all run plot deps clean ensure-python

all: lab2

lab2: lab2.c
	$(CC) $(CFLAGS) -pthread lab2.c -o lab2 $(LDLIBS)

run: lab2
	./lab2 "$(OUTPUT)"

ensure-python:
	@if [ ! -x "$(PYTHON)" ]; then python3 -m venv "$(VENV)" || { echo "Instale python3-venv." >&2; exit 1; }; fi
	@"$(PYTHON)" -m pip install --upgrade pip matplotlib

deps: ensure-python

plot: ensure-python
	"$(PYTHON)" plot_simulacao.py "$(INPUT)" --output-dir "$(GRAPH_DIR)"

clean:
	rm -f lab2 dados_simulacao.txt
	rm -rf "$(VENV)" "$(GRAPH_DIR)"
