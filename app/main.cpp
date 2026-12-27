#include "tickforge/performance.hpp"

#include <charconv>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace {
namespace tf = tickforge;
namespace fs = std::filesystem;
constexpr auto usage =
    "Usage: tickforge_cli QUOTES.csv ma|reversion OUT_DIR [options]\n"
    "  --cash N         Starting cash in ticks (1000000)\n"
    "  --size N         Target shares (10)\n"
    "  --max-qty N      Order quantity limit (1000)\n"
    "  --max-position N Per-symbol position limit (5000)\n"
    "  --max-value N    Order value limit in ticks (1000000)\n"
    "  --max-loss N     Daily loss limit in ticks (100000)\n";

struct Options {
    tf::Money cash = 1'000'000;
    tf::Quantity size = 10;
    tf::RiskLimits limits;
};

Options parse_options(int argc, char** argv) {
    Options opt;
    for (int i = 4; i < argc; i += 2) {
        const std::string_view key = argv[i];
        if (i + 1 == argc) throw std::invalid_argument("missing option value");
        const std::string_view arg = argv[i + 1];
        std::int64_t value = 0;
        const auto end = arg.data() + arg.size();
        const auto number = std::from_chars(arg.data(), end, value);
        if (number.ec != std::errc{} || number.ptr != end || value <= 0)
            throw std::invalid_argument("expected a positive integer for " + std::string(key));
        if (key == "--cash") opt.cash = value;
        else if (key == "--size") opt.size = value;
        else if (key == "--max-qty") opt.limits.max_order_quantity = value;
        else if (key == "--max-position") opt.limits.max_position = value;
        else if (key == "--max-value") opt.limits.max_order_value = value;
        else if (key == "--max-loss") opt.limits.max_daily_loss = value;
        else throw std::invalid_argument("unknown option " + std::string(key));
    }
    return opt;
}

std::unique_ptr<tf::TradingStrategy> make_strategy(std::string_view name, tf::Quantity size) {
    if (name == "ma") return std::make_unique<tf::MovingAverageStrategy>(3, 5, size);
    if (name == "reversion") return std::make_unique<tf::MeanReversionStrategy>(5, 100, size);
    throw std::invalid_argument("strategy must be ma or reversion");
}

template <class Writer>
void write_file(const fs::path& path, Writer writer) {
    std::ofstream out(path);
    if (!out) throw std::runtime_error("cannot open " + path.string());
    writer(out);
    out.close();
    if (!out) throw std::runtime_error("cannot finish writing " + path.string());
}

void save(const tf::BacktestResult& result, const fs::path& source, const fs::path& dir) {
    using Reporter = tf::PerformanceReporter;
    fs::create_directories(dir);
    for (auto name : {"trades.csv", "equity.csv", "rejections.csv", "summary.txt"}) {
        if (fs::exists(dir / name) && fs::equivalent(source, dir / name))
            throw std::invalid_argument("report would overwrite input file");
    }
    write_file(dir / "trades.csv", [&](auto& out) { result.exchange.ledger().write_csv(out); });
    write_file(dir / "equity.csv", [&](auto& out) { Reporter::write_equity_csv(result, out); });
    write_file(dir / "rejections.csv", [&](auto& out) { Reporter::write_rejections_csv(result, out); });
    write_file(dir / "summary.txt", [&](auto& out) { Reporter::write_summary(result, out); });
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << usage;
        return 0;
    }
    if (argc < 4) {
        std::cerr << usage;
        return 2;
    }
    try {
        const auto opt = parse_options(argc, argv);
        auto strategy = make_strategy(argv[2], opt.size);
        std::ifstream input(argv[1]);
        if (!input) throw std::runtime_error("cannot open market data");
        const auto result = tf::BacktestingEngine(opt.cash, opt.limits).run(input, *strategy);
        save(result, argv[1], argv[3]);
        tf::PerformanceReporter::write_summary(result, std::cout);
    } catch (const std::exception& e) {
        std::cerr << "TickForge: " << e.what() << '\n';
        return 1;
    }
}
