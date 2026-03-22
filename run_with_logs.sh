#!/bin/bash

# Скрипт для запуска игры с логированием
# Использование: ./run_with_logs.sh [номер_недели]

WEEK=${1:-w1}
LOG_DIR="./logs"
TIMESTAMP=$(date +%Y%m%d_%H%M%S)
LOG_FILE="${LOG_DIR}/${WEEK}_${TIMESTAMP}.log"

# Создаём директорию для логов если её нет
mkdir -p "${LOG_DIR}"

echo "Запуск ${WEEK} с логированием в: ${LOG_FILE}"
echo "Для просмотра логов в реальном времени: tail -f ${LOG_FILE}"
echo "---"

# Запускаем игру и пишем логи
cd "build/${WEEK}"
./hw${WEEK:1} 2>&1 | tee "../../${LOG_FILE}"

echo ""
echo "Логи сохранены в: ${LOG_FILE}"
