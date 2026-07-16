#include "pg_connection_pool.hpp"

#include <boost/asio/use_awaitable.hpp>

namespace asio = boost::asio;

PgConnectionPool::PgConnectionPool(asio::io_context& ioc, std::string conninfo, unsigned size)
    : ioc_(ioc), conninfo_(std::move(conninfo)), size_(size), channel_(ioc, size) {}

asio::awaitable<void> PgConnectionPool::init() {
    connections_.reserve(size_);
    for (unsigned i = 0; i < size_; ++i) {
        auto conn = std::make_unique<PgAsyncConnection>(ioc_);
        co_await conn->connect(conninfo_);
        PgAsyncConnection* raw = conn.get();
        connections_.push_back(std::move(conn));
        channel_.try_send(boost::system::error_code{}, raw);
    }
}

void PgConnectionPool::close() {
    channel_.close();
    for (auto& conn : connections_) {
        conn->close();
    }
    connections_.clear();
}

void PgConnectionPool::give_back(PgAsyncConnection* conn) {
    channel_.try_send(boost::system::error_code{}, conn);
}

void PgConnectionPool::Lease::release() {
    if (pool_ != nullptr && conn_ != nullptr) {
        pool_->give_back(conn_);
    }
    pool_ = nullptr;
    conn_ = nullptr;
}

asio::awaitable<PgConnectionPool::Lease> PgConnectionPool::acquire() {
    PgAsyncConnection* conn = co_await channel_.async_receive(asio::use_awaitable);
    co_return Lease(*this, conn);
}
