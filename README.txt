Веб-сервис на C++ 17/20 с хранением данных в PostgreSQL
=========================================================

Состав репозитория
-------------------
db/                 - SQL-скрипты создания и наполнения БД
    01_schema.sql   - создание таблицы journal
    02_seed.sql     - наполнение таблицы journal 1 000 000 строк тестовых данных
    init_db.sh      - shell-скрипт, создающий базу и последовательно выполняющий
                      01_schema.sql и 02_seed.sql
src/                - исходный код веб-сервиса
CMakeLists.txt      - сборка проекта (CMake)
client/requests.sh  - shell-скрипт с примерами curl-запросов к сервису
openapi/openapi.yaml - спецификация OpenAPI 3.1
README.txt          - этот файл

Технологии: C++20, gcc, CMake, Boost.Asio/Boost.Beast/Boost.JSON, libpq (асинхронный
режим), PostgreSQL.

Возможности веб-сервиса
-----------------------
- GET /journal?level=<N>&time=<T>   - вернуть до 10 строк из таблицы journal,
  у которых level > N и event_time > T, отсортированных по времени.
  Параметр time принимает ISO-8601 (например 2026-07-01T00:00:00Z) либо unix-epoch
  в секундах (например 1751328000).
- GET /journal/stream?level=<N>&time=<T> - тот же запрос, но результат отдаётся
  через Server-Sent Events (асинхронная выдача построчно).
- GET /health - проверка работоспособности сервиса.
- Обработка SIGTERM/SIGINT и graceful shutdown: сервис перестаёт принимать новые
  соединения, дожидается завершения текущих запросов (до 10 секунд) и закрывает
  соединения с БД.
- Асинхронная работа с PostgreSQL через libpq (PQconnectStart/PQsendQueryParams
  в неблокирующем режиме, интеграция с Boost.Asio через posix::stream_descriptor).
- Поддержка параллельного выполнения не менее 4 запросов одновременно (пул из 4
  соединений с БД и 4 рабочих потока по умолчанию, настраивается).

1. Требования
-------------
- Linux (Ubuntu 22.04/24.04 или аналог).
- gcc/g++ с поддержкой C++20 (проверено на gcc 13).
- cmake >= 3.20.
- Boost >= 1.75 (компоненты system, json; используются также Asio, Beast).
- libpq-dev (клиентская библиотека PostgreSQL).
- Сервер PostgreSQL (локально или в контейнере), psql (клиент) для наполнения БД.
- curl для демонстрации работы сервиса.

Установка зависимостей на Ubuntu:

    sudo apt-get update
    sudo apt-get install -y build-essential cmake libboost-all-dev libpq-dev \
        postgresql postgresql-client curl

Если PostgreSQL нужно развернуть отдельно (например в Docker):

    docker run -d --name journal-postgres -p 5432:5432 \
        -e POSTGRES_USER=postgres -e POSTGRES_PASSWORD=postgres \
        postgres:16-alpine

2. Создание и наполнение базы данных
-------------------------------------
Скрипт db/init_db.sh создаёт базу данных (если её нет), выполняет 01_schema.sql
(создание таблицы journal с полями: время события, уровень важности, текст
сообщения) и 02_seed.sql (наполнение 1 000 000 строк тестовых данных).

Параметры подключения задаются переменными окружения (значения по умолчанию
указаны в скобках):

    PGHOST     - хост PostgreSQL (localhost)
    PGPORT     - порт PostgreSQL (5432)
    PGUSER     - пользователь (postgres)
    PGPASSWORD - пароль (postgres)
    PGDATABASE - имя создаваемой базы данных (journal_db)

Запуск:

    cd db
    PGHOST=localhost PGPORT=5432 PGUSER=postgres PGPASSWORD=postgres \
        PGDATABASE=journal_db bash init_db.sh

В конце скрипт выводит количество строк в таблице journal (должно быть 1000000).

Наполнение выполняется одним SQL-запросом на стороне PostgreSQL (INSERT ... SELECT
FROM generate_series) и занимает от нескольких секунд до пары минут в зависимости
от производительности БД.

3. Сборка веб-сервиса
----------------------
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j

В результате появится исполняемый файл build/journal_service.

4. Запуск веб-сервиса
----------------------
Параметры подключения к БД и настройки сервиса задаются переменными окружения
либо аргументами командной строки.

Переменные окружения:

    PGHOST, PGPORT, PGDATABASE, PGUSER, PGPASSWORD - подключение к PostgreSQL
    HTTP_ADDRESS      - адрес, на котором слушает сервис (0.0.0.0)
    HTTP_PORT         - порт HTTP (8080)
    SERVICE_THREADS   - количество рабочих потоков (4)
    PG_POOL_SIZE      - размер пула соединений с БД (4)

Эквивалентные аргументы командной строки: --pg-host=, --pg-port=, --pg-dbname=,
--pg-user=, --pg-password=, --http-address=, --http-port=, --threads=,
--pool-size=.

Пример запуска:

    PGHOST=localhost PGPORT=5432 PGUSER=postgres PGPASSWORD=postgres \
        PGDATABASE=journal_db HTTP_PORT=8080 ./build/journal_service

При успешном запуске в стандартный вывод печатается строка вида:

    journal_service listening on 0.0.0.0:8080

Для остановки сервиса отправьте SIGTERM (Ctrl+C отправляет SIGINT, обрабатывается
аналогично) - сервис завершится корректно, закрыв соединения:

    kill -TERM <pid>

5. Проверка работы сервиса с помощью curl
-------------------------------------------
Скрипт client/requests.sh посылает набор запросов к запущенному сервису и
выводит результаты (успешные запросы, ошибки валидации, SSE-поток, параллельные
запросы). По умолчанию обращается к http://localhost:8080, адрес и порт можно
переопределить переменными окружения JOURNAL_SERVICE_HOST и JOURNAL_SERVICE_PORT.

    bash client/requests.sh

Примеры отдельных запросов:

    curl 'http://localhost:8080/journal?level=3&time=0'
    curl 'http://localhost:8080/journal?level=0&time=2026-07-01T00:00:00Z'
    curl -N 'http://localhost:8080/journal/stream?level=4&time=0'
    curl 'http://localhost:8080/health'

6. Спецификация OpenAPI
-------------------------
Описание REST API в формате OpenAPI 3.1 находится в openapi/openapi.yaml.

7. Примечания
--------------
- Уровень важности (level) хранится как целое число 0..5
  (0=DEBUG, 1=INFO, 2=NOTICE, 3=WARNING, 4=ERROR, 5=CRITICAL). Условие в запросе -
  строгое "больше", как указано в задании: level > N и event_time > time.
- Результат ограничен 10 строками (LIMIT 10) и сортируется по времени события.
- Результаты сборки (каталог build/) и содержимое базы данных не входят в архив
  и создаются локально по инструкции выше.
