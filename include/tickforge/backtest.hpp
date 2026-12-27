#pragma once

#include "tickforge/exchange.hpp"
#include "tickforge/strategy.hpp"

namespace tickforge {
struct EquitySample {
    Timestamp timestamp;
    std::string symbol;
    Money cash;
    Money equity;
    Quantity quantity;
    Price mark;
};

struct BacktestResult {
    Money initial_cash;
    Exchange exchange;
    std::vector<EquitySample> curve;
};

class BacktestingEngine {
  public:
    explicit BacktestingEngine(Money initial_cash, RiskLimits limits = {})
        : initial_cash_(initial_cash), limits_(limits) {}
    BacktestResult run(std::istream& input, TradingStrategy& strategy) const;

  private:
    Money initial_cash_;
    RiskLimits limits_;
};
} // namespace tickforge
