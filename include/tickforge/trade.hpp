#pragma once

#include "tickforge/order.hpp"

#include <iosfwd>

namespace tickforge {
struct Trade {
    TradeId id;
    std::string symbol;
    OrderId buyer;
    OrderId seller;
    Price price;
    Quantity quantity;
    Timestamp timestamp;
};

class TradeLedger {
  public:
    const std::vector<Trade>& trades() const noexcept { return trades_; }
    void write_csv(std::ostream& out) const;

  private:
    friend class MatchingEngine;
    void record(const Order& incoming, OrderId resting, Price price, Quantity quantity);
    std::vector<Trade> trades_;
};
} // namespace tickforge
