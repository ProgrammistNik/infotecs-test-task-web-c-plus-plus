#pragma once

#include "pg_connection_pool.hpp"

#include <boost/asio/awaitable.hpp>
#include <boost/json/array.hpp>

#include <string>

boost::asio::awaitable<boost::json::array> fetch_journal_entries(
    PgConnectionPool& pool,
    int level,
    const std::string& time_value);
