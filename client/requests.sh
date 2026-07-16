#!/usr/bin/env bash
set -euo pipefail

HOST="${JOURNAL_SERVICE_HOST:-localhost}"
PORT="${JOURNAL_SERVICE_PORT:-8080}"
BASE_URL="http://${HOST}:${PORT}"

separator() {
    echo
    echo "==================================================================="
    echo "$1"
    echo "==================================================================="
}

separator "GET /health - проверка работоспособности сервиса"
curl -sS "${BASE_URL}/health"
echo

separator "GET /journal?level=3&time=0 - записи с уровнем > 3 и временем > 1970-01-01 (unix epoch)"
curl -sS "${BASE_URL}/journal?level=3&time=0"
echo

separator "GET /journal?level=0&time=2026-07-10T00:00:00Z - записи с уровнем > 0 после указанной даты (ISO-8601)"
curl -sS "${BASE_URL}/journal?level=0&time=2026-07-10T00:00:00Z"
echo

separator "GET /journal?level=5&time=0 - записи только с максимальным уровнем важности (может быть пустым, так как level строго больше)"
curl -sS "${BASE_URL}/journal?level=5&time=0"
echo

separator "GET /journal - без параметров, ожидается ошибка 400"
curl -sS -w "\nHTTP статус: %{http_code}\n" "${BASE_URL}/journal"
echo

separator "GET /journal?level=abc&time=0 - некорректный уровень, ожидается ошибка 400"
curl -sS -w "\nHTTP статус: %{http_code}\n" "${BASE_URL}/journal?level=abc&time=0"
echo

separator "GET /journal/stream?level=4&time=0 - выдача результата через Server-Sent Events"
curl -sS -N "${BASE_URL}/journal/stream?level=4&time=0"
echo

separator "Параллельные запросы (4 одновременных соединения)"
for i in 1 2 3 4; do
    curl -sS -o "/tmp/journal_parallel_${i}.json" -w "запрос ${i}: HTTP %{http_code}, время %{time_total}s\n" \
        "${BASE_URL}/journal?level=${i}&time=0" &
done
wait
for i in 1 2 3 4; do
    echo "--- результат запроса ${i} ---"
    cat "/tmp/journal_parallel_${i}.json"
    echo
    rm -f "/tmp/journal_parallel_${i}.json"
done
