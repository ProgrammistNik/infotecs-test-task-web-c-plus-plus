#include "config.hpp"
#include "http_server.hpp"
#include "pg_connection_pool.hpp"

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/signal_set.hpp>

#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
    try {
        Config cfg = Config::from_env_and_args(argc, argv);

        boost::asio::io_context ioc(static_cast<int>(cfg.threads));

        PgConnectionPool pool(ioc, cfg.conninfo(), cfg.pool_size);
        HttpServer server(ioc, pool, cfg);

        boost::asio::signal_set signals(ioc, SIGINT, SIGTERM);

        boost::asio::co_spawn(
            ioc,
            [&]() -> boost::asio::awaitable<void> {
                co_await pool.init();
                server.start();
                std::cout << "journal_service listening on " << cfg.http_address << ":" << cfg.http_port << std::endl;
            },
            [&](std::exception_ptr eptr) {
                if (eptr) {
                    try {
                        std::rethrow_exception(eptr);
                    } catch (const std::exception& ex) {
                        std::cerr << "startup failed: " << ex.what() << std::endl;
                    }
                    ioc.stop();
                }
            });

        signals.async_wait([&](const boost::system::error_code&, int signo) {
            std::cout << "received signal " << signo << ", shutting down gracefully" << std::endl;
            server.stop();
            boost::asio::co_spawn(
                ioc,
                [&]() -> boost::asio::awaitable<void> {
                    co_await server.wait_drain(std::chrono::seconds(10));
                    pool.close();
                    ioc.stop();
                },
                boost::asio::detached);
        });

        unsigned extra_threads = cfg.threads > 0 ? cfg.threads - 1 : 0;
        std::vector<std::thread> workers;
        workers.reserve(extra_threads);
        for (unsigned i = 0; i < extra_threads; ++i) {
            workers.emplace_back([&ioc] { ioc.run(); });
        }

        ioc.run();

        for (auto& worker : workers) {
            worker.join();
        }
    } catch (const std::exception& ex) {
        std::cerr << "fatal error: " << ex.what() << std::endl;
        return 1;
    }

    return 0;
}
