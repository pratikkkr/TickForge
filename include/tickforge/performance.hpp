#pragma once

#include "tickforge/backtest.hpp"

#include <iosfwd>

namespace tickforge {
struct Performance {
    Money net_profit;
    long double return_percent;
    Money max_drawdown;
    long double max_drawdown_percent;
    std::size_t fills;
    std::size_t rejections;
};

class PerformanceReporter {
  public:
    static Performance summarize(const BacktestResult& result);
    static void write_summary(const BacktestResult& result, std::ostream& out);
    static void write_equity_csv(const BacktestResult& result, std::ostream& out);
    static void write_rejections_csv(const BacktestResult& result, std::ostream& out);
};
} // namespace tickforge
