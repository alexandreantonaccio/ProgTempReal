#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Uso: $0 prefixo_dos_arquivos" >&2
    exit 2
fi

prefix="$1"
if ! command -v stress-ng >/dev/null 2>&1; then
    echo "Erro: stress-ng nao encontrado. Instale-o para executar as duas condicoes." >&2
    exit 127
fi

stress_pid=""
stop_stress() {
    if [[ -n "$stress_pid" ]]; then
        kill "$stress_pid" 2>/dev/null || true
        wait "$stress_pid" 2>/dev/null || true
        stress_pid=""
    fi
}
trap stop_stress EXIT INT TERM

for condition in sem_carga com_carga; do
    output="${prefix}_${condition}.txt"
    echo "Executando: $condition -> $output"

    if [[ "$condition" == "com_carga" ]]; then
        stress-ng --cpu 0 --cpu-method all --cpu-load 100 --timeout 30s --quiet >/dev/null 2>&1 &
        stress_pid=$!
    fi

    ./lab2 "$output"
    stop_stress
done

echo "Simulacoes sem carga e com carga concluidas."
