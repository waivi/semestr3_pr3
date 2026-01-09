#!/bin/bash
# File: test_auth_bash.sh

echo "=== Тест работы bash_history и аутентификации ==="
echo ""

# Проверка текущего пользователя
CURRENT_USER=$(whoami)
echo "Текущий пользователь: $CURRENT_USER"
echo ""

# 1. Тест bash_history
echo "1. Тестирование bash_history:"
echo "------------------------------"

# Создаем тестовую команду в bash_history пользователя
echo "Создаем тестовые команды в bash_history..."
echo "# Test command 1: $(date '+%Y-%m-%d %H:%M:%S') - Тестовая команда 1" >> ~/.bash_history
echo "# Test command 2: $(date '+%Y-%m-%d %H:%M:%S') - Тестовая команда 2" >> ~/.bash_history
echo "sudo apt update" >> ~/.bash_history
echo "ls -la /var/log/" >> ~/.bash_history
echo "echo 'Test bash history event'" >> ~/.bash_history

# Показываем последние команды
echo "Последние 5 команд из .bash_history:"
tail -5 ~/.bash_history
echo ""

# 2. Тест аутентификации
echo "2. Тестирование аутентификации:"
echo "--------------------------------"

# Создаем тестовые события аутентификации
echo "Создаем тестовые события аутентификации..."
sudo logger -p auth.info "Test auth event: Successful login for user $CURRENT_USER from terminal"
sudo logger -p auth.info "Test auth event: Failed password for user testuser from 192.168.1.100"
sudo logger -p auth.info "Test auth event: Accepted publickey for user ubuntu from 10.0.0.1"
sudo logger -p auth.err "Test auth event: PAM authentication error for user root"
sudo logger -p auth.info "Test auth event: Session opened for user $CURRENT_USER"

echo "Проверяем записанные события в auth.log:"
echo "Последние 5 записей в /var/log/auth.log:"
sudo tail -5 /var/log/auth.log
echo ""

# 3. Проверка прав доступа
echo "3. Проверка прав доступа к файлам:"
echo "-----------------------------------"

echo "Права на .bash_history:"
ls -la ~/.bash_history

echo ""
echo "Права на /var/log/auth.log:"
ls -la /var/log/auth.log | head -1

echo ""
echo "Права на /var/log/syslog:"
ls -la /var/log/syslog | head -1

# 4. Запуск агента в тестовом режиме
echo ""
echo "4. Запуск агента в тестовом режиме:"
echo "-----------------------------------"

# Создаем тестовый конфиг
TEST_CONFIG="/tmp/test_siem_config.json"
cat > $TEST_CONFIG << EOF
{
    "server": {
        "host": "127.0.0.1",
        "port": 8080
    },
    "agent": {
        "id": "test-agent-01",
        "log_level": "debug"
    },
    "sources": [
        {
            "name": "auth",
            "enabled": true,
            "path": "/var/log/auth.log"
        },
        {
            "name": "bash_history",
            "enabled": true,
            "path": "/home/$CURRENT_USER/.bash_history"
        }
    ],
    "sender": {
        "batch_size": 10,
        "send_interval": 2
    },
    "buffer": {
        "max_memory_events": 100,
        "disk_backup": false
    }
}
EOF

echo "Создан тестовый конфиг: $TEST_CONFIG"
echo ""

# Проверяем, запущен ли агент
if pgrep -f "siem_agent" > /dev/null; then
    echo "Агент уже запущен, перезапускаем..."
    pkill -f "siem_agent"
    sleep 2
fi

# Запускаем агент в фоне
echo "Запускаем агент с тестовым конфигом..."
cd ~/coding/пиздец/agent
timeout 30 ./bin/siem_agent -c $TEST_CONFIG > /tmp/agent_test.log 2>&1 &
AGENT_PID=$!
echo "PID агента: $AGENT_PID"

echo ""
echo "5. Генерация дополнительных тестовых событий:"
echo "---------------------------------------------"

# Ждем запуска агента
sleep 3

# Генерируем больше событий
for i in {1..3}; do
    echo "# Additional test command $i: $(date)" >> ~/.bash_history
    sudo logger -p auth.info "Additional auth test $i: Command executed by $CURRENT_USER"
    echo "Создано событие $i..."
    sleep 1
done

# Тестовый SSH login (симуляция)
sudo logger -p auth.info "sshd[12345]: Accepted password for $CURRENT_USER from 192.168.1.50 port 22"
sudo logger -p auth.info "sshd[12345]: pam_unix(sshd:session): session opened for user $CURRENT_USER"

# Тестовая команда с sudo
echo "sudo ls /root" >> ~/.bash_history

# Ждем обработки событий
echo ""
echo "Ждем 10 секунд для обработки событий..."
sleep 10

# Останавливаем агент
echo "Останавливаем агент..."
kill $AGENT_PID 2>/dev/null
wait $AGENT_PID 2>/dev/null

# 6. Анализ результатов
echo ""
echo "6. Анализ результатов:"
echo "----------------------"

echo "Лог агента:"
echo "-----------"
tail -20 /tmp/agent_test.log

echo ""
echo "Проверка файла позиций:"
if [ -f "/tmp/siem_positions.json" ]; then
    echo "Файл позиций существует:"
    cat /tmp/siem_positions.json
else
    echo "Файл позиций не найден"
fi

echo ""
echo "Проверка данных в СУБД:"
echo "----------------------"

# Проверяем, запущен ли сервер СУБД
if netstat -tuln | grep :8080 > /dev/null; then
    echo "Сервер СУБД запущен на порту 8080"
    
    # Проверяем директорию с данными
    DB_DATA_DIR="./data/security_db"
    if [ -f "$DB_DATA_DIR/security_events.json" ]; then
        echo "Файл с событиями: $DB_DATA_DIR/security_events.json"
        echo ""
        echo "Последние 10 событий в СУБД (ищем bash и auth):"
        grep -i -E "bash|auth" "$DB_DATA_DIR/security_events.json" | tail -10
        echo ""
        echo "Общее количество событий:"
        wc -l "$DB_DATA_DIR/security_events.json" 2>/dev/null || echo "Файл не найден"
    else
        echo "Файл событий не найден в $DB_DATA_DIR"
        echo "Проверяем текущую директорию:"
        find . -name "security_events.json" -type f 2>/dev/null
    fi
else
    echo "Сервер СУБД не запущен на порту 8080"
    echo "Запустите сервер: ./bin/db_server (или аналогичную команду)"
fi

echo ""
echo "7. Проверка файлов логов:"
echo "-------------------------"

echo "Размер .bash_history: $(wc -l ~/.bash_history | cut -d' ' -f1) строк"
echo "Последние 3 команды:"
tail -3 ~/.bash_history

echo ""
echo "Размер auth.log: $(sudo wc -l /var/log/auth.log | cut -d' ' -f1) строк"
echo "Последние 3 события аутентификации:"
sudo tail -3 /var/log/auth.log

# 8. Тест разрешений (попытка чтения root .bash_history)
echo ""
echo "8. Тест с root .bash_history (если доступно):"
echo "---------------------------------------------"

if [ -f "/root/.bash_history" ]; then
    echo "Файл /root/.bash_history существует"
    echo "Права: $(ls -la /root/.bash_history)"
    
    # Пробуем прочитать (обычно требует sudo)
    echo "Попытка чтения последней строки (через sudo):"
    sudo tail -1 /root/.bash_history 2>/dev/null || echo "Не удалось прочитать (требуются права)"
else
    echo "Файл /root/.bash_history не существует"
fi

# Очистка
echo ""
echo "9. Очистка:"
echo "----------"
rm -f $TEST_CONFIG
echo "Удален тестовый конфиг: $TEST_CONFIG"

echo ""
echo "=== Тест завершен ==="
echo ""
echo "Рекомендации:"
echo "1. Проверьте, что агент имеет права на чтение ~/.bash_history"
echo "2. Убедитесь, что файл auth.log доступен для чтения"
echo "3. Проверьте конфигурацию источников в основном конфиге"
echo "4. Убедитесь, что сервер СУБД запущен и принимает соединения"