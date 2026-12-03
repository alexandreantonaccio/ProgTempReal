CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
LDLIBS ?= -pthread -lm
OUTPUT ?= dados_simulacao.txt
KERNEL ?= normal
VENV := .venv
PYTHON := $(VENV)/bin/python

.PHONY: all run simulacoes plot deps clean ensure-compiler ensure-stress-ng ensure-python

all: simulacao_rt

simulacao_rt: simulacao_rt.c | ensure-compiler
	$(CC) $(CFLAGS) -pthread $< -o $@ $(LDLIBS)

ensure-compiler:
	@if command -v "$(CC)" >/dev/null 2>&1; then \
		exit 0; \
	fi; \
	if command -v apt-get >/dev/null 2>&1; then \
		if [ "$$(id -u)" -eq 0 ]; then apt-get update && apt-get install -y build-essential; else sudo apt-get update && sudo apt-get install -y build-essential; fi; \
	elif command -v dnf >/dev/null 2>&1; then \
		if [ "$$(id -u)" -eq 0 ]; then dnf install -y gcc make; else sudo dnf install -y gcc make; fi; \
	elif command -v pacman >/dev/null 2>&1; then \
		if [ "$$(id -u)" -eq 0 ]; then pacman -Sy --needed --noconfirm gcc make; else sudo pacman -Sy --needed --noconfirm gcc make; fi; \
	elif command -v apk >/dev/null 2>&1; then \
		if [ "$$(id -u)" -eq 0 ]; then apk add build-base; else sudo apk add build-base; fi; \
	else echo "Nenhum gerenciador de pacotes Linux suportado (apt, dnf, pacman ou apk). Instale GCC manualmente." >&2; exit 1; \
	fi
	@command -v "$(CC)" >/dev/null 2>&1 || { echo "Compilador $(CC) continua indisponivel." >&2; exit 1; }

run: simulacao_rt
	./simulacao_rt "$(OUTPUT)"

simulacoes: simulacao_rt ensure-stress-ng
	./run_simulacoes.sh "$(KERNEL)"

ensure-stress-ng:
	@if command -v stress-ng >/dev/null 2>&1; then \
		exit 0; \
	fi; \
	if command -v apt-get >/dev/null 2>&1; then \
		if [ "$$(id -u)" -eq 0 ]; then apt-get update && apt-get install -y stress-ng; else sudo apt-get update && sudo apt-get install -y stress-ng; fi; \
	elif command -v dnf >/dev/null 2>&1; then \
		if [ "$$(id -u)" -eq 0 ]; then dnf install -y stress-ng; else sudo dnf install -y stress-ng; fi; \
	elif command -v pacman >/dev/null 2>&1; then \
		if [ "$$(id -u)" -eq 0 ]; then pacman -Sy --needed --noconfirm stress-ng; else sudo pacman -Sy --needed --noconfirm stress-ng; fi; \
	elif command -v apk >/dev/null 2>&1; then \
		if [ "$$(id -u)" -eq 0 ]; then apk add stress-ng; else sudo apk add stress-ng; fi; \
	else echo "Nao encontrei um gerenciador de pacotes suportado para instalar stress-ng." >&2; exit 1; \
	fi
	@command -v stress-ng >/dev/null 2>&1 || { echo "stress-ng continua indisponivel." >&2; exit 1; }

ensure-python:
	@if ! command -v python3 >/dev/null 2>&1; then \
		if command -v apt-get >/dev/null 2>&1; then \
			if [ "$$(id -u)" -eq 0 ]; then apt-get update && apt-get install -y python3 python3-venv python3-pip; else sudo apt-get update && sudo apt-get install -y python3 python3-venv python3-pip; fi; \
		elif command -v dnf >/dev/null 2>&1; then \
			if [ "$$(id -u)" -eq 0 ]; then dnf install -y python3 python3-pip; else sudo dnf install -y python3 python3-pip; fi; \
		elif command -v pacman >/dev/null 2>&1; then \
			if [ "$$(id -u)" -eq 0 ]; then pacman -Sy --needed --noconfirm python python-pip; else sudo pacman -Sy --needed --noconfirm python python-pip; fi; \
		elif command -v apk >/dev/null 2>&1; then \
			if [ "$$(id -u)" -eq 0 ]; then apk add python3 py3-pip; else sudo apk add python3 py3-pip; fi; \
		else echo "Nao encontrei um gerenciador de pacotes suportado para instalar Python 3." >&2; exit 1; \
		fi; \
	fi
	@if [ ! -x "$(PYTHON)" ]; then \
		if ! python3 -m venv "$(VENV)" >/dev/null 2>&1; then \
			if command -v apt-get >/dev/null 2>&1; then \
				if [ "$$(id -u)" -eq 0 ]; then apt-get update && apt-get install -y python3-venv; else sudo apt-get update && sudo apt-get install -y python3-venv; fi; \
			elif command -v dnf >/dev/null 2>&1; then \
				if [ "$$(id -u)" -eq 0 ]; then dnf install -y python3; else sudo dnf install -y python3; fi; \
			elif command -v pacman >/dev/null 2>&1; then \
				if [ "$$(id -u)" -eq 0 ]; then pacman -Sy --needed --noconfirm python; else sudo pacman -Sy --needed --noconfirm python; fi; \
			elif command -v apk >/dev/null 2>&1; then \
				if [ "$$(id -u)" -eq 0 ]; then apk add py3-virtualenv; else sudo apk add py3-virtualenv; fi; \
			else echo "Nao encontrei como instalar o suporte a venv do Python." >&2; exit 1; \
			fi; \
			python3 -m venv "$(VENV)" || { echo "Falha ao criar o ambiente virtual do Python." >&2; exit 1; }; \
		fi; \
	fi
	@"$(PYTHON)" -m pip install pandas matplotlib

deps: ensure-compiler ensure-stress-ng ensure-python

plot: ensure-python
	"$(PYTHON)" plot_simulacao.py $(FILES)

clean:
	rm -f simulacao_rt
	rm -rf "$(VENV)"