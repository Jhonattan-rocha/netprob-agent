#pragma once
#include <nlohmann/json.hpp>
#include <memory>
#include <string>
#include <chrono>

struct ProbeSpec
{
    std::string id;
    std::string type;
    nlohmann::json params;
    std::chrono::milliseconds interval{1000};
};

class Probe {
public:
    virtual ~Probe() = default;
    virtual nlohmann::json run_once() = 0;
};

using ProbePtr = std::shared_ptr<Probe>;

ProbePtr make_probe(const ProbeSpec& spec);
