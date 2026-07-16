#include "config.hpp"

#include <cstdlib>
#include <stdexcept>
#include <string_view>

namespace {

std::string env_or(const char* name, std::string fallback) {
    const char* value = std::getenv(name);
    if (value != nullptr && value[0] != '\0') {
        return std::string(value);
    }
    return fallback;
}

bool starts_with(std::string_view s, std::string_view prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

std::string arg_value(std::string_view arg, std::string_view name) {
    return std::string(arg.substr(name.size()));
}

}

std::string Config::conninfo() const {
    std::string result;
    result += "host=" + pg_host;
    result += " port=" + pg_port;
    result += " dbname=" + pg_dbname;
    result += " user=" + pg_user;
    result += " password=" + pg_password;
    result += " application_name=journal_service";
    return result;
}

Config Config::from_env_and_args(int argc, char** argv) {
    Config cfg;

    cfg.pg_host = env_or("PGHOST", cfg.pg_host);
    cfg.pg_port = env_or("PGPORT", cfg.pg_port);
    cfg.pg_dbname = env_or("PGDATABASE", cfg.pg_dbname);
    cfg.pg_user = env_or("PGUSER", cfg.pg_user);
    cfg.pg_password = env_or("PGPASSWORD", cfg.pg_password);
    cfg.http_address = env_or("HTTP_ADDRESS", cfg.http_address);

    cfg.http_port = static_cast<uint16_t>(std::stoi(env_or("HTTP_PORT", std::to_string(cfg.http_port))));
    cfg.threads = static_cast<unsigned>(std::stoul(env_or("SERVICE_THREADS", std::to_string(cfg.threads))));
    cfg.pool_size = static_cast<unsigned>(std::stoul(env_or("PG_POOL_SIZE", std::to_string(cfg.pool_size))));

    for (int i = 1; i < argc; ++i) {
        std::string_view arg(argv[i]);
        if (starts_with(arg, "--pg-host=")) {
            cfg.pg_host = arg_value(arg, "--pg-host=");
        } else if (starts_with(arg, "--pg-port=")) {
            cfg.pg_port = arg_value(arg, "--pg-port=");
        } else if (starts_with(arg, "--pg-dbname=")) {
            cfg.pg_dbname = arg_value(arg, "--pg-dbname=");
        } else if (starts_with(arg, "--pg-user=")) {
            cfg.pg_user = arg_value(arg, "--pg-user=");
        } else if (starts_with(arg, "--pg-password=")) {
            cfg.pg_password = arg_value(arg, "--pg-password=");
        } else if (starts_with(arg, "--http-address=")) {
            cfg.http_address = arg_value(arg, "--http-address=");
        } else if (starts_with(arg, "--http-port=")) {
            cfg.http_port = static_cast<uint16_t>(std::stoi(arg_value(arg, "--http-port=")));
        } else if (starts_with(arg, "--threads=")) {
            cfg.threads = static_cast<unsigned>(std::stoul(arg_value(arg, "--threads=")));
        } else if (starts_with(arg, "--pool-size=")) {
            cfg.pool_size = static_cast<unsigned>(std::stoul(arg_value(arg, "--pool-size=")));
        } else {
            throw std::runtime_error("unknown argument: " + std::string(arg));
        }
    }

    if (cfg.threads == 0) {
        cfg.threads = 1;
    }
    if (cfg.pool_size == 0) {
        cfg.pool_size = 1;
    }

    return cfg;
}
