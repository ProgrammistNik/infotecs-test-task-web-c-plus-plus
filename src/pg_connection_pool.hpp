#pragma once

#include "pg_async_connection.hpp"

#include <boost/asio/awaitable.hpp>
#include <boost/asio/experimental/channel.hpp>
#include <boost/asio/io_context.hpp>

#include <memory>
#include <string>
#include <vector>

class PgConnectionPool {
public:
    PgConnectionPool(boost::asio::io_context& ioc, std::string conninfo, unsigned size);

    boost::asio::awaitable<void> init();
    void close();

    class Lease {
    public:
        Lease(PgConnectionPool& pool, PgAsyncConnection* conn) : pool_(&pool), conn_(conn) {}

        Lease(Lease&& other) noexcept : pool_(other.pool_), conn_(other.conn_) {
            other.pool_ = nullptr;
            other.conn_ = nullptr;
        }

        Lease& operator=(Lease&& other) noexcept {
            if (this != &other) {
                release();
                pool_ = other.pool_;
                conn_ = other.conn_;
                other.pool_ = nullptr;
                other.conn_ = nullptr;
            }
            return *this;
        }

        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;

        ~Lease() {
            release();
        }

        PgAsyncConnection& operator*() {
            return *conn_;
        }

        PgAsyncConnection* operator->() {
            return conn_;
        }

    private:
        void release();

        PgConnectionPool* pool_;
        PgAsyncConnection* conn_;
    };

    boost::asio::awaitable<Lease> acquire();

private:
    friend class Lease;
    void give_back(PgAsyncConnection* conn);

    boost::asio::io_context& ioc_;
    std::string conninfo_;
    unsigned size_;
    boost::asio::experimental::channel<void(boost::system::error_code, PgAsyncConnection*)> channel_;
    std::vector<std::unique_ptr<PgAsyncConnection>> connections_;
};
