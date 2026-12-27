#pragma once

#include "tickforge/portfolio.hpp"

namespace tickforge {
struct RiskLimits {
    Quantity max_order_quantity = 1'000;
    Quantity max_position = 5'000;
    Money max_order_value = 1'000'000;
    Money max_daily_loss = 100'000;
};

class RiskManager {
  public:
    explicit RiskManager(RiskLimits limits);
    bool halted() const noexcept { return halted_; }
  private:
    friend class Exchange;
    std::optional<std::string> check_order(const OrderRequest& r, const Portfolio& account) const;
    std::optional<std::string> check_plan(const Order& order, const ExecutionPlan& plan,
                                          const Portfolio& account) const;

    void advance(Timestamp time, Money previous_equity);
    bool trip(Money equity);
    RiskLimits limits_;
    Timestamp day_ = -1;
    Money opening_equity_ = 0;
    bool halted_ = false;
};
} // namespace tickforge
