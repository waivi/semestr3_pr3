# РЕАЛИЗАИЯ КЛИЕНТА И СЕРВЕРА ДЛЯ СОЗДАННОЙ В 2 ПРАКТИКЕ NoSQL
# общая сборка
make

./db_server        запуск сервера

./db_client --host 127.0.0.1 --port 8080 --database mydb        запуск клиента в другом терминале


# запуск только сервера
make db_server

./db_server         запуск сервера на порту 8080 (по умолчанию)

./db_server 9000        запуск сервера на другом порту

# запуск только клиента
make db_client

./db_client --host localhost --port 8080 --database mydb        Подключение к серверу

./db_client         Или интерактивный режим

# Пример комнл клиента
> use testdb
> insert users '{"name": "Alice", "age": 25}'
> find users '{"age": {"$gt": 20}}'
> delete users '{"name": "Alice"}'

# запск агента
./bin/siem_agent --config siem_config.json