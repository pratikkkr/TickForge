#pragma once

#include "tickforge/order_book.hpp"

namespace tickforge {
struct Position {
    Quantity quantity = 0;
    Quantity open_buys = 0;
    Quantity open_sells = 0;
    Price mark = 0;
    long double average_cost = 0;
    long double realized = 0;

    Money market_value() const;
    long double unrealized() const noexcept;
};

class Portfolio {
  public:
    explicit Portfolio(Money initial_cash);
    Money cash() const noexcept { return cash_; }
    Money available_cash() const noexcept { return cash_ - reserved_; }
    Money equity() const noexcept { return cash_ + market_value_; }
    Position position(const std::string& symbol) const;
    long double realized() const;
    long double unrealized() const;

  private:
    friend class Exchange;
    void mark(const std::string& symbol, Price price);
    void settle(const Order& incoming, const ExecutionPlan& plan, const OrderManager& orders);
    void release(const Order& order);
    void commit(const std::string& symbol, const Position& next, Money cash, Money reserved);

    Money cash_;
    Money reserved_ = 0;
    Money market_value_ = 0;
    std::unordered_map<std::string, Position> positions_;
};
} // namespace tickforge
