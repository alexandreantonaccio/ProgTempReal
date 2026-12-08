#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 || ( "$1" != "normal" && "$1" != "rtos" ) ]]; then
    echo "Uso: $0 normal|rtos" >&2
    exit 2
fi

kernel="$1"
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir"

if ! command -v stress-ng >/dev/null 2>&1; then
    echo "Erro: stress-ng não encontrado. Instale-o para executar as duas condições." >&2
    exit 127
fi

gcc -O2 -Wall -Wextra -pthread simulacao_rt.c -lm -o simulacao_rt
echo "Kernel informado: $kernel"
uname -sr

stress_pid=""
cleanup() {
    if [[ -n "$stress_pid" ]]; then
        kill "$stress_pid" 2>/dev/null || true
        wait "$stress_pid" 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

for carga in sem_carga com_carga; do
    arquivo="dados_simulacao_kernel_${kernel}_${carga}.txt"
    echo "Executando: kernel=$kernel, carga=$carga"

    if [[ "$carga" == "com_carga" ]]; then
        stress-ng --cpu 0 --cpu-method all --cpu-load 100 --timeout 60s --quiet >/dev/null 2>&1 &
        stress_pid=$!
    fi

    ./simulacao_rt "$arquivo"

    if [[ -n "$stress_pid" ]]; then
        cleanup
        stress_pid=""
    fi
done

echo "Execuções concluídas para o kernel $kernel."