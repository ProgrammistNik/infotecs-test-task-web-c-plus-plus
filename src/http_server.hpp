#pragma once

#include "config.hpp"
#include "pg_connection_pool.hpp"

#include <boost/asio/awaitable.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>

#include <atomic>
#include <chrono>

class HttpServer {
public:
    HttpServer(boost::asio::io_context& ioc, PgConnectionPool& pool, const Config& cfg);

    void start();
    void stop();
    boost::asio::awaitable<void> wait_drain(std::chrono::milliseconds timeout);

private:
    boost::asio::io_context& ioc_;
    PgConnectionPool& pool_;
    const Config& cfg_;
    boost::asio::ip::tcp::acceptor acceptor_;
    std::atomic<std::size_t> active_sessions_{0};
};
