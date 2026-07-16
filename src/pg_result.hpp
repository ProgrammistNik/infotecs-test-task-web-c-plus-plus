#pragma once

#include <libpq-fe.h>

#include <string>

class PgResult {
public:
    PgResult() = default;
    explicit PgResult(PGresult* res) : res_(res) {}

    PgResult(const PgResult&) = delete;
    PgResult& operator=(const PgResult&) = delete;

    PgResult(PgResult&& other) noexcept : res_(other.res_) {
        other.res_ = nullptr;
    }

    PgResult& operator=(PgResult&& other) noexcept {
        if (this != &other) {
            reset();
            res_ = other.res_;
            other.res_ = nullptr;
        }
        return *this;
    }

    ~PgResult() {
        reset();
    }

    void reset() {
        if (res_ != nullptr) {
            PQclear(res_);
            res_ = nullptr;
        }
    }

    bool ok() const {
        if (res_ == nullptr) {
            return false;
        }
        ExecStatusType status = PQresultStatus(res_);
        return status == PGRES_TUPLES_OK || status == PGRES_COMMAND_OK;
    }

    std::string error_message() const {
        if (res_ == nullptr) {
            return "no result";
        }
        return PQresultErrorMessage(res_);
    }

    int row_count() const {
        return res_ != nullptr ? PQntuples(res_) : 0;
    }

    int column_count() const {
        return res_ != nullptr ? PQnfields(res_) : 0;
    }

    bool is_null(int row, int col) const {
        return PQgetisnull(res_, row, col) != 0;
    }

    std::string value(int row, int col) const {
        if (is_null(row, col)) {
            return {};
        }
        return std::string(PQgetvalue(res_, row, col), static_cast<size_t>(PQgetlength(res_, row, col)));
    }

    std::string column_name(int col) const {
        return PQfname(res_, col);
    }

private:
    PGresult* res_ = nullptr;
};
