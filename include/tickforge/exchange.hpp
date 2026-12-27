#pragma once

#include "tickforge/matching_engine.hpp"
#include "tickforge/risk_manager.hpp"

#include <unordered_set>

namespace tickforge {
// Single writer. Submit orders in simulation time order, including the liquidity feed.
class Exchange {
  public:
    explicit Exchange(Money initial_cash, RiskLimits limits = {});
    OrderId submit(OrderRequest request);
    OrderId submit_external(OrderRequest request);
    bool cancel(OrderId id);
    void mark(const std::string& symbol, Price price, Timestamp time);

    const OrderManager& orders() const noexcept { return orders_; }
    const TradeLedger& ledger() const noexcept { return ledger_; }
    const Portfolio& portfolio() const noexcept { return portfolio_; }
    const OrderBook* book(const std::string& symbol) const;
    bool halted() const noexcept { return risk_.halted(); }

  private:
    OrderId process(OrderRequest request, Participant owner);
    void advance(Timestamp time);
    void check_daily_loss();

    Timestamp now_ = 0;
    OrderManager orders_;
    std::unordered_map<std::string, OrderBook> books_;
    TradeLedger ledger_;
    Portfolio portfolio_;
    RiskManager risk_;
    std::unordered_set<OrderId> open_account_orders_;
};
} // namespace tickforge
