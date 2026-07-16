#include "journal_repository.hpp"

#include <boost/json/object.hpp>

#include <cctype>
#include <vector>

namespace asio = boost::asio;

namespace {

bool looks_like_epoch_seconds(const std::string& value) {
    if (value.empty()) {
        return false;
    }
    bool seen_digit = false;
    bool seen_dot = false;
    for (char ch : value) {
        if (ch == '.') {
            if (seen_dot) {
                return false;
            }
            seen_dot = true;
        } else if (std::isdigit(static_cast<unsigned char>(ch)) != 0) {
            seen_digit = true;
        } else {
            return false;
        }
    }
    return seen_digit;
}

constexpr const char* kSqlByEpoch =
    "SELECT id, event_time, level, message FROM journal "
    "WHERE level > $1::smallint AND event_time > to_timestamp($2::double precision) "
    "ORDER BY event_time ASC, id ASC LIMIT 10";

constexpr const char* kSqlByTimestamp =
    "SELECT id, event_time, level, message FROM journal "
    "WHERE level > $1::smallint AND event_time > $2::timestamptz "
    "ORDER BY event_time ASC, id ASC LIMIT 10";

}

asio::awaitable<boost::json::array> fetch_journal_entries(
    PgConnectionPool& pool,
    int level,
    const std::string& time_value) {
    const char* sql = looks_like_epoch_seconds(time_value) ? kSqlByEpoch : kSqlByTimestamp;

    std::vector<std::string> params{std::to_string(level), time_value};

    auto lease = co_await pool.acquire();
    PgResult result = co_await lease->query(sql, params);

    boost::json::array entries;
    entries.reserve(static_cast<size_t>(result.row_count()));
    for (int row = 0; row < result.row_count(); ++row) {
        boost::json::object entry;
        entry["id"] = std::stoll(result.value(row, 0));
        entry["time"] = result.value(row, 1);
        entry["level"] = std::stoi(result.value(row, 2));
        entry["message"] = result.value(row, 3);
        entries.push_back(std::move(entry));
    }

    co_return entries;
}
