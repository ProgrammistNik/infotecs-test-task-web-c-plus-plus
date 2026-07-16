#include "http_server.hpp"
#include "journal_repository.hpp"

#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/redirect_error.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/json.hpp>

#include <charconv>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
using tcp = asio::ip::tcp;

namespace {

std::string url_decode(std::string_view input) {
    std::string result;
    result.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        char c = input[i];
        if (c == '%' && i + 2 < input.size()) {
            auto hex_digit = [](char ch) -> int {
                if (ch >= '0' && ch <= '9') return ch - '0';
                if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
                if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
                return -1;
            };
            int hi = hex_digit(input[i + 1]);
            int lo = hex_digit(input[i + 2]);
            if (hi >= 0 && lo >= 0) {
                result.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        }
        result.push_back(c == '+' ? ' ' : c);
    }
    return result;
}

std::map<std::string, std::string> parse_query(std::string_view target) {
    std::map<std::string, std::string> params;
    auto question_pos = target.find('?');
    if (question_pos == std::string_view::npos) {
        return params;
    }
    std::string_view query = target.substr(question_pos + 1);
    while (!query.empty()) {
        auto amp_pos = query.find('&');
        std::string_view pair = query.substr(0, amp_pos);
        auto eq_pos = pair.find('=');
        if (eq_pos != std::string_view::npos) {
            params[url_decode(pair.substr(0, eq_pos))] = url_decode(pair.substr(eq_pos + 1));
        }
        if (amp_pos == std::string_view::npos) {
            break;
        }
        query = query.substr(amp_pos + 1);
    }
    return params;
}

std::string_view path_only(std::string_view target) {
    auto question_pos = target.find('?');
    return question_pos == std::string_view::npos ? target : target.substr(0, question_pos);
}

http::response<http::string_body> make_json_response(http::status status, unsigned version, const boost::json::value& body) {
    http::response<http::string_body> res{status, version};
    res.set(http::field::server, "journal_service");
    res.set(http::field::content_type, "application/json");
    res.body() = boost::json::serialize(body);
    res.prepare_payload();
    return res;
}

http::response<http::string_body> make_error_response(http::status status, unsigned version, const std::string& message) {
    boost::json::object obj;
    obj["error"] = message;
    return make_json_response(status, version, obj);
}

struct ParsedFilter {
    int level;
    std::string time_value;
};

std::optional<ParsedFilter> parse_filter(const std::map<std::string, std::string>& params, std::string& error) {
    auto level_it = params.find("level");
    auto time_it = params.find("time");
    if (level_it == params.end() || time_it == params.end()) {
        error = "both 'level' and 'time' query parameters are required";
        return std::nullopt;
    }
    int level = 0;
    const std::string& level_str = level_it->second;
    auto parse_result = std::from_chars(level_str.data(), level_str.data() + level_str.size(), level);
    if (parse_result.ec != std::errc() || parse_result.ptr != level_str.data() + level_str.size() || level < 0 || level > 5) {
        error = "'level' must be an integer between 0 and 5";
        return std::nullopt;
    }
    if (time_it->second.empty()) {
        error = "'time' must not be empty";
        return std::nullopt;
    }
    return ParsedFilter{level, time_it->second};
}

asio::awaitable<void> write_journal_sse(beast::tcp_stream& stream, PgConnectionPool& pool, int level, const std::string& time_value) {
    boost::json::array entries = co_await fetch_journal_entries(pool, level, time_value);

    std::vector<std::string> chunks;
    chunks.reserve(entries.size() + 1);
    for (const auto& entry : entries) {
        chunks.push_back("event: journal\ndata: " + boost::json::serialize(entry) + "\n\n");
    }
    chunks.push_back("event: done\ndata: {}\n\n");

    http::response<http::buffer_body> res{http::status::ok, 11};
    res.set(http::field::server, "journal_service");
    res.set(http::field::content_type, "text/event-stream");
    res.set(http::field::cache_control, "no-cache");
    res.set(http::field::transfer_encoding, "chunked");
    res.keep_alive(false);

    http::response_serializer<http::buffer_body> sr{res};

    size_t index = 0;
    do {
        if (index < chunks.size()) {
            res.body().data = chunks[index].data();
            res.body().size = chunks[index].size();
            res.body().more = (index + 1 < chunks.size());
            ++index;
        } else {
            res.body().data = nullptr;
            res.body().size = 0;
            res.body().more = false;
        }

        boost::system::error_code ec;
        co_await http::async_write(stream, sr, asio::redirect_error(asio::use_awaitable, ec));
        if (ec == http::error::need_buffer) {
            ec = {};
        }
        if (ec) {
            throw boost::system::system_error(ec);
        }
    } while (!sr.is_done());
}

asio::awaitable<void> handle_connection(tcp::socket socket, PgConnectionPool& pool, std::atomic<std::size_t>& active_sessions) {
    struct SessionGuard {
        std::atomic<std::size_t>& counter;
        SessionGuard(std::atomic<std::size_t>& c) : counter(c) { ++counter; }
        ~SessionGuard() { --counter; }
    } guard(active_sessions);

    beast::tcp_stream stream(std::move(socket));

    try {
        for (;;) {
            beast::flat_buffer buffer;
            http::request<http::string_body> req;
            co_await http::async_read(stream, buffer, req, asio::use_awaitable);

            std::string target(req.target());
            std::string_view path = path_only(target);

            if (req.method() != http::verb::get) {
                auto res = make_error_response(http::status::method_not_allowed, req.version(), "only GET is supported");
                res.keep_alive(req.keep_alive());
                co_await http::async_write(stream, res, asio::use_awaitable);
                if (!res.keep_alive()) break;
                continue;
            }

            if (path == "/health") {
                boost::json::object obj;
                obj["status"] = "ok";
                auto res = make_json_response(http::status::ok, req.version(), obj);
                res.keep_alive(req.keep_alive());
                co_await http::async_write(stream, res, asio::use_awaitable);
                if (!res.keep_alive()) break;
                continue;
            }

            if (path == "/journal/stream") {
                auto params = parse_query(target);
                std::string error;
                auto filter = parse_filter(params, error);
                if (!filter) {
                    auto res = make_error_response(http::status::bad_request, req.version(), error);
                    co_await http::async_write(stream, res, asio::use_awaitable);
                    break;
                }
                co_await write_journal_sse(stream, pool, filter->level, filter->time_value);
                break;
            }

            if (path == "/journal") {
                auto params = parse_query(target);
                std::string error;
                auto filter = parse_filter(params, error);
                if (!filter) {
                    auto res = make_error_response(http::status::bad_request, req.version(), error);
                    res.keep_alive(req.keep_alive());
                    co_await http::async_write(stream, res, asio::use_awaitable);
                    if (!res.keep_alive()) break;
                    continue;
                }

                boost::json::array entries = co_await fetch_journal_entries(pool, filter->level, filter->time_value);

                boost::json::object body;
                body["count"] = entries.size();
                body["items"] = entries;

                auto res = make_json_response(http::status::ok, req.version(), body);
                res.keep_alive(req.keep_alive());
                co_await http::async_write(stream, res, asio::use_awaitable);
                if (!res.keep_alive()) break;
                continue;
            }

            auto res = make_error_response(http::status::not_found, req.version(), "not found");
            res.keep_alive(req.keep_alive());
            co_await http::async_write(stream, res, asio::use_awaitable);
            if (!res.keep_alive()) break;
        }
    } catch (const boost::system::system_error& ex) {
        if (ex.code() != http::error::end_of_stream) {
            std::cerr << "session error: " << ex.what() << std::endl;
        }
    } catch (const std::exception& ex) {
        std::cerr << "session error: " << ex.what() << std::endl;
    }

    boost::system::error_code ec;
    stream.socket().shutdown(tcp::socket::shutdown_send, ec);
}

asio::awaitable<void> listener_loop(tcp::acceptor& acceptor, PgConnectionPool& pool, std::atomic<std::size_t>& active_sessions) {
    for (;;) {
        boost::system::error_code ec;
        tcp::socket socket = co_await acceptor.async_accept(asio::redirect_error(asio::use_awaitable, ec));
        if (ec) {
            break;
        }
        auto executor = socket.get_executor();
        asio::co_spawn(
            executor,
            handle_connection(std::move(socket), pool, active_sessions),
            [](std::exception_ptr eptr) {
                if (eptr) {
                    try {
                        std::rethrow_exception(eptr);
                    } catch (const std::exception& ex) {
                        std::cerr << "connection handler failed: " << ex.what() << std::endl;
                    }
                }
            });
    }
}

}

HttpServer::HttpServer(asio::io_context& ioc, PgConnectionPool& pool, const Config& cfg)
    : ioc_(ioc), pool_(pool), cfg_(cfg), acceptor_(ioc) {}

void HttpServer::start() {
    tcp::endpoint endpoint(asio::ip::make_address(cfg_.http_address), cfg_.http_port);
    acceptor_.open(endpoint.protocol());
    acceptor_.set_option(asio::socket_base::reuse_address(true));
    acceptor_.bind(endpoint);
    acceptor_.listen(asio::socket_base::max_listen_connections);

    asio::co_spawn(ioc_, listener_loop(acceptor_, pool_, active_sessions_), [](std::exception_ptr eptr) {
        if (eptr) {
            try {
                std::rethrow_exception(eptr);
            } catch (const std::exception& ex) {
                std::cerr << "listener terminated: " << ex.what() << std::endl;
            }
        }
    });
}

void HttpServer::stop() {
    boost::system::error_code ec;
    acceptor_.close(ec);
}

asio::awaitable<void> HttpServer::wait_drain(std::chrono::milliseconds timeout) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    asio::steady_timer timer(ioc_);
    while (active_sessions_.load() > 0 && std::chrono::steady_clock::now() < deadline) {
        timer.expires_after(std::chrono::milliseconds(50));
        co_await timer.async_wait(asio::use_awaitable);
    }
}
