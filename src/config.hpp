#pragma once

#include <cstdint>
#include <string>

struct Config {
    std::string pg_host = "localhost";
    std::string pg_port = "5432";
    std::string pg_dbname = "journal_db";
    std::string pg_user = "postgres";
    std::string pg_password = "postgres";

    std::string http_address = "0.0.0.0";
    uint16_t http_port = 8080;

    unsigned threads = 4;
    unsigned pool_size = 4;

    std::string conninfo() const;

    static Config from_env_and_args(int argc, char** argv);
};
