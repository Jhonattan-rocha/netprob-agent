#include <cxxopts.hpp>
#include <nlohmann/json.hpp>
#include <spdlog/spdlog.h>
#include <fstream>
#include <iostream>
#include <csignal>
#include <thread>
#include <vector>
#include <mutex>
#include <atomic>
#include <chrono>
#include <stop_token>

#include "Probes.hpp"
#include "TcpProbe.hpp"

using json = nlohmann::json;
using namespace std::chrono_literals;

static std::atomic_bool g_stop{false};

static void handle_signal(int s){
    spdlog::warn("Sinal {} recebido, finalizando...", s);
    g_stop.store(true);
};

ProbePtr make_probe(const ProbeSpec& spec) {
    if (spec.type == "tcp") {
        auto host = spec.params.value<std::string>("host", "127.0.0.1");
        auto port = static_cast<uint16_t>(spec.params.value<int>("port", 80));
        auto timeout_ms = spec.params.value<int>("timeout_ms", 1000);
        return std::make_shared<TcpProbe>(host, port, std::chrono::milliseconds{timeout_ms});
    }
    throw std::runtime_error("Tipo de probe não suportada: " + spec.type);
};

struct RunnerOpts {
    std::string config_path{"configs/sample.json"};
    std::string jsonl_path{};
    bool log_stdout{true};
    bool once{false};
    bool validate{false};
};

struct Task {
    ProbeSpec spec;
    ProbePtr probe;
    std::jthread worker;
};

int main(int argc, char** argv) {
    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    cxxopts::Options opts("netprobe-agent", "Agente CLI de diagnósticos de rede");
    opts.add_options()
        ("c,config", "Arquivo de configuração JSON", cxxopts::value<std::string>())
        ("jsonl", "Caminho para saída JSONL (append)", cxxopts::value<std::string>())
        ("no-stdout", "Desativa impressão no stdout")
        ("once", "Executa todas as tarefas uma vez e sai")
        ("validate", "Valida a config e sai")
        ("h,help", "Mostra ajuda");

    auto result = opts.parse(argc, argv);

    RunnerOpts ro;
    if (result.count("config")) ro.config_path = result["config"].as<std::string>();
    if (result.count("jsonl")) ro.jsonl_path = result["jsonl"].as<std::string>();
    if (result.count("no-stdout")) ro.log_stdout = false;
    if (result.count("once")) ro.once = true;
    if (result.count("validate")) ro.validate = true;
    if (result.count("help")) { std::cout << opts.help() << "\n"; return 0; }

    // Carrega config
    std::ifstream ifs(ro.config_path);
    if (!ifs) { spdlog::error("Não consegui abrir {}", ro.config_path); return 2; }
    json cfg; ifs >> cfg;

    // Validação mínima
    if (!cfg.contains("tasks") || !cfg["tasks"].is_array()) {
        spdlog::error("Config inválida: falta array 'tasks'");
        return 2;
    }

    if (ro.validate) {
        spdlog::info("Config OK: {} tarefas", cfg["tasks"].size());
        return 0;
    }

    std::mutex out_mx;
    std::ofstream jsonl;
    if (!ro.jsonl_path.empty()) {
        jsonl.open(ro.jsonl_path, std::ios::app);
        if (!jsonl) { spdlog::error("Falha ao abrir JSONL em {}", ro.jsonl_path); return 2; }
    }

    // Constrói tarefas
    std::vector<Task> tasks;
    for (auto& t : cfg["tasks"]) {
        ProbeSpec spec;
        spec.id = t.value<std::string>("id", "");
        spec.type = t.value<std::string>("type", "");
        spec.params = t.value<json>("params", json::object());
        int interval_s = t.value<int>("interval_s", 30);
        spec.interval = std::chrono::milliseconds{interval_s * 1000};

        if (spec.id.empty() || spec.type.empty()) {
            spdlog::warn("Ignorando tarefa sem id/type");
            continue;
        }
        auto probe = make_probe(spec);
        tasks.push_back(Task{spec, probe});
    }

    if (ro.once) {
        for (auto& task : tasks) {
            auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            auto j = task.probe->run_once();
            j["id"] = task.spec.id;
            j["ts_unix_ms"] = now_ms;
            if (ro.log_stdout) std::cout << j.dump() << "\n";
            if (jsonl) { std::scoped_lock lk(out_mx); jsonl << j.dump() << "\n"; jsonl.flush(); }
        }
        return 0;
    }

    // Execução contínua: um jthread por tarefa
    for (auto& task : tasks) {
        task.worker = std::jthread([&out_mx, &jsonl, ro, spec = task.spec, probe = task.probe](std::stop_token st){
            while (!st.stop_requested() && !g_stop.load()) {
                auto start = std::chrono::system_clock::now();
                auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(start.time_since_epoch()).count();
                auto j = probe->run_once();
                j["id"] = spec.id;
                j["ts_unix_ms"] = now_ms;
                if (ro.log_stdout) {
                    std::cout << j.dump() << "\n";
                }
                if (jsonl) { std::scoped_lock lk(out_mx); jsonl << j.dump() << "\n"; jsonl.flush(); }

                // espera até o próximo intervalo (simples)
                auto end = std::chrono::system_clock::now();
                auto elapsed = end - start;
                auto delay = spec.interval - std::chrono::duration_cast<std::chrono::milliseconds>(elapsed);
                if (delay.count() < 0) delay = std::chrono::milliseconds{0};

                // sleep em passos pequenos para checar stop
                auto slept = std::chrono::milliseconds{0};
                while (slept < delay && !st.stop_requested() && !g_stop.load()) {
                    auto chunk = std::min(std::chrono::milliseconds{200}, delay - slept);
                    std::this_thread::sleep_for(chunk);
                    slept += chunk;
                }
            }
        });
    }

    // Aguarda Ctrl+C
    while (!g_stop.load()) std::this_thread::sleep_for(200ms);
    spdlog::info("Encerrando... aguardando threads");
    tasks.clear(); // destrói jthreads (request_stop + join)
    return 0;
}