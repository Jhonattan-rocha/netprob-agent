#include "TcpProbe.hpp"
#include <asio.hpp>
#include <system_error>
#include <chrono>

using nlohmann::json;

TcpProbe::TcpProbe(std::string host, uint16_t port, std::chrono::milliseconds timeout)
: host_(std::move(host)), port_(port), timeout_(timeout) {}

json TcpProbe::run_once() {
    using namespace std::chrono;

    asio::io_context io;
    asio::ip::tcp::resolver resolver(io);
    asio::ip::tcp::socket socket(io);
    asio::steady_timer timer(io);

    std::error_code ec;
    bool finished = false;

    auto start = steady_clock::now();

    // Resolve
    auto results = resolver.resolve(host_, std::to_string(port_), ec);
    if (ec) {
        return json{
            {"probe", "tcp"}, {"host", host_}, {"port", port_},
            {"success", false}, {"error", ec.message()}, {"stage", "resolve"}
        };
    }

    // Timeout
    timer.expires_after(timeout_);
    timer.async_wait([&](const std::error_code& tec){
        if (!tec && !finished){
            // estourou o timeout
            ec = asio::error::timed_out;
            socket.close();
        }
    });

    asio::async_connect(socket, results,
        [&](const std::error_code& cec, const asio::ip::tcp::endpoint&){
            finished = true;
            ec = cec;
            timer.cancel();
        }
    );

    io.run();
    
    auto end = steady_clock::now();
    auto ms = duration_cast<milliseconds>(end - start).count();

    if (ec) {
        return json{
            {"probe", "tcp"}, {"host", host_}, {"port", port_},
            {"success", false}, {"error", ec.message()}, {"latency_ms", nullptr}
        };
    }

    return json{
        {"probe", "tcp"}, {"host", host_}, {"port", port_},
        {"success", true}, {"error", ""}, {"latency_ms", ms}
    };
}