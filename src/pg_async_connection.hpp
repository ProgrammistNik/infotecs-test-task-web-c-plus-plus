#pragma once

#include "pg_result.hpp"

#include <boost/asio/awaitable.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/posix/stream_descriptor.hpp>

#include <libpq-fe.h>

#include <string>
#include <vector>

class PgAsyncConnection {
public:
    explicit PgAsyncConnection(boost::asio::io_context& ioc);
    ~PgAsyncConnection();

    PgAsyncConnection(const PgAsyncConnection&) = delete;
    PgAsyncConnection& operator=(const PgAsyncConnection&) = delete;

    boost::asio::awaitable<void> connect(const std::string& conninfo);
    boost::asio::awaitable<PgResult> query(const std::string& sql, const std::vector<std::string>& params);
    void close();
    bool connected() const;

private:
    boost::asio::awaitable<void> wait_readable();
    boost::asio::awaitable<void> wait_writable();
    boost::asio::awaitable<void> flush_output();

    boost::asio::io_context& ioc_;
    boost::asio::posix::stream_descriptor socket_;
    PGconn* conn_ = nullptr;
};
