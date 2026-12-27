#pragma once

#include "tickforge/order.hpp"

#include <functional>
#include <list>
#include <map>
#include <unordered_map>

namespace tickforge {
struct BookEntry {
    Side side;
    Price price;
};

struct Fill {
    OrderId resting;
    Price price;
    Quantity quantity;
};

struct ExecutionPlan {
    std::vector<Fill> fills;
    Money value = 0;
    Quantity remainder = 0;
    bool self_cross = false;
};

// One instrument. A list iterator is valid until its own node is erased.
class OrderBook {
  public:
    explicit OrderBook(std::string symbol);
    OrderBook(const OrderBook&) = delete;
    OrderBook& operator=(const OrderBook&) = delete;
    OrderBook(OrderBook&&) = default;
    OrderBook& operator=(OrderBook&&) = default;

    std::optional<Price> best_bid() const;
    std::optional<Price> best_ask() const;
    std::optional<Price> spread() const;
    std::optional<BookEntry> find(OrderId id) const;
    std::size_t size() const noexcept { return index_.size(); }
    void insert(const Order& order);
    bool remove(OrderId id);

  private:
    friend class Exchange;
    // Read-only preflight. No order, position or ledger changes during a sweep.
    ExecutionPlan preview(const Order& incoming, const OrderManager& orders) const;
    using Queue = std::list<OrderId>;
    struct Location {
        BookEntry entry;
        Queue::iterator node;
    };
    std::string symbol_;
    std::map<Price, Queue, std::greater<Price>> bids_;
    std::map<Price, Queue> asks_;
    std::unordered_map<OrderId, Location> index_;
};
} // namespace tickforge
