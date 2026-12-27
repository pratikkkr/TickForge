#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace tickforge {
using OrderId = std::uint64_t;
using TradeId = std::uint64_t;
using Price = std::int64_t;     // Whole ticks per unit.
using Quantity = std::int64_t;
using Money = std::int64_t;     // Whole ticks.
using Timestamp = std::int64_t; // Unix seconds, UTC.

enum class Side { Buy, Sell };
enum class OrderType { Market, Limit };
enum class Status { New, PartiallyFilled, Filled, Cancelled, Rejected };
enum class Participant { Account, Market };

struct OrderRequest {
    std::string symbol;
    Side side;
    OrderType type;
    Price price; // Zero for a market order.
    Quantity quantity;
    Timestamp timestamp;

    static OrderRequest limit(std::string symbol, Side side, Price price, Quantity quantity,
                              Timestamp time);
    static OrderRequest market(std::string symbol, Side side, Quantity quantity, Timestamp time);
};

struct Order {
    OrderId id;
    OrderRequest request;
    Participant owner;
    Quantity remaining;
    Status status = Status::New;
    bool active() const noexcept;
};

struct Rejection {
    OrderId id;
    Timestamp timestamp;
    std::string reason;
};

class OrderValidator {
  public:
    static bool valid_symbol(std::string_view symbol) noexcept;
    static std::optional<std::string> check(const OrderRequest& request);
};

// History is append-only. The exchange is the sole writer.
class OrderManager {
  public:
    const Order& at(OrderId id) const { return orders_.at(id); }
    const Order* find(OrderId id) const;
    std::size_t size() const noexcept { return orders_.size(); }
    const std::vector<Rejection>& rejections() const noexcept { return rejections_; }

  private:
    friend class Exchange;
    friend class MatchingEngine;
    Order& create(OrderRequest request, Participant owner);
    void reject(Order& order, std::string reason);
    void fill(OrderId id, Quantity quantity);
    std::unordered_map<OrderId, Order> orders_;
    std::vector<Rejection> rejections_;
};
} // namespace tickforge
