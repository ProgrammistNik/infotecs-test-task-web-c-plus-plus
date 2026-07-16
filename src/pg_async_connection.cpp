#include "pg_async_connection.hpp"

#include <boost/asio/use_awaitable.hpp>

#include <stdexcept>

namespace asio = boost::asio;

PgAsyncConnection::PgAsyncConnection(asio::io_context& ioc) : ioc_(ioc), socket_(ioc) {}

PgAsyncConnection::~PgAsyncConnection() {
    close();
}

void PgAsyncConnection::close() {
    if (conn_ != nullptr) {
        if (socket_.is_open()) {
            socket_.release();
        }
        PQfinish(conn_);
        conn_ = nullptr;
    }
}

bool PgAsyncConnection::connected() const {
    return conn_ != nullptr && PQstatus(conn_) == CONNECTION_OK;
}

asio::awaitable<void> PgAsyncConnection::wait_readable() {
    co_await socket_.async_wait(asio::posix::stream_descriptor::wait_read, asio::use_awaitable);
}

asio::awaitable<void> PgAsyncConnection::wait_writable() {
    co_await socket_.async_wait(asio::posix::stream_descriptor::wait_write, asio::use_awaitable);
}

asio::awaitable<void> PgAsyncConnection::connect(const std::string& conninfo) {
    conn_ = PQconnectStart(conninfo.c_str());
    if (conn_ == nullptr) {
        throw std::runtime_error("PQconnectStart: unable to allocate connection");
    }
    if (PQstatus(conn_) == CONNECTION_BAD) {
        std::string message = PQerrorMessage(conn_);
        PQfinish(conn_);
        conn_ = nullptr;
        throw std::runtime_error("connection to database failed: " + message);
    }
    if (PQsetnonblocking(conn_, 1) != 0) {
        throw std::runtime_error("PQsetnonblocking failed: " + std::string(PQerrorMessage(conn_)));
    }

    int fd = PQsocket(conn_);
    if (fd < 0) {
        throw std::runtime_error("PQsocket returned an invalid descriptor");
    }
    socket_.assign(fd);

    for (;;) {
        PostgresPollingStatusType poll_status = PQconnectPoll(conn_);
        if (poll_status == PGRES_POLLING_OK) {
            break;
        }
        if (poll_status == PGRES_POLLING_FAILED) {
            throw std::runtime_error("connection to database failed: " + std::string(PQerrorMessage(conn_)));
        }

        int current_fd = PQsocket(conn_);
        if (current_fd < 0) {
            throw std::runtime_error("PQsocket returned an invalid descriptor");
        }
        if (current_fd != fd) {
            socket_.release();
            socket_.assign(current_fd);
            fd = current_fd;
        }

        if (poll_status == PGRES_POLLING_WRITING) {
            co_await wait_writable();
        } else {
            co_await wait_readable();
        }
    }
}

asio::awaitable<void> PgAsyncConnection::flush_output() {
    for (;;) {
        int rc = PQflush(conn_);
        if (rc == 0) {
            break;
        }
        if (rc < 0) {
            throw std::runtime_error("PQflush failed: " + std::string(PQerrorMessage(conn_)));
        }
        co_await wait_writable();
    }
}

asio::awaitable<PgResult> PgAsyncConnection::query(const std::string& sql, const std::vector<std::string>& params) {
    if (conn_ == nullptr) {
        throw std::runtime_error("query on a closed connection");
    }

    std::vector<const char*> values;
    values.reserve(params.size());
    for (const auto& param : params) {
        values.push_back(param.c_str());
    }

    int sent = PQsendQueryParams(
        conn_,
        sql.c_str(),
        static_cast<int>(params.size()),
        nullptr,
        values.empty() ? nullptr : values.data(),
        nullptr,
        nullptr,
        0);
    if (sent == 0) {
        throw std::runtime_error("PQsendQueryParams failed: " + std::string(PQerrorMessage(conn_)));
    }

    co_await flush_output();

    for (;;) {
        co_await wait_readable();
        if (PQconsumeInput(conn_) == 0) {
            throw std::runtime_error("PQconsumeInput failed: " + std::string(PQerrorMessage(conn_)));
        }
        if (PQisBusy(conn_) == 0) {
            break;
        }
    }

    PgResult final_result;
    for (;;) {
        PGresult* raw = PQgetResult(conn_);
        if (raw == nullptr) {
            break;
        }
        PgResult current(raw);
        if (!current.ok()) {
            throw std::runtime_error("query failed: " + current.error_message());
        }
        final_result = std::move(current);
    }

    co_return final_result;
}
