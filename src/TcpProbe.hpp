#pragma once
#include "Probes.hpp"
#include <string>
#include <chrono>

class TcpProbe final : public Probe {
public:
    TcpProbe(std::string host, uint16_t port, std::chrono::milliseconds timeout);
    nlohmann::json run_once() override;
private:
    std::string host_;
    uint16_t port_{};
    std::chrono::milliseconds timeout_{};
};
