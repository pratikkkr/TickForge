#include "tickforge/order_book.hpp"

#include <algorithm>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <utility>

namespace tickforge {
OrderBook::OrderBook(std::string symbol) : symbol_(std::move(symbol)) {
    if (!OrderValidator::valid_symbol(symbol_)) throw std::invalid_argument("invalid book symbol");
}

std::optional<Price> OrderBook::best_bid() const {
    if (bids_.empty()) return std::nullopt;
    return bids_.begin()->first;
}
std::optional<Price> OrderBook::best_ask() const {
    if (asks_.empty()) return std::nullopt;
    return asks_.begin()->first;
}
std::optional<Price> OrderBook::spread() const {
    if (bids_.empty() || asks_.empty()) return std::nullopt;
    return *best_ask() - *best_bid();
}
std::optional<BookEntry> OrderBook::find(OrderId id) const {
    const auto it = index_.find(id);
    if (it == index_.end()) return std::nullopt;
    return it->second.entry;
}

void OrderBook::insert(const Order& order) {
    const auto& r = order.request;
    if (r.symbol != symbol_ || r.type != OrderType::Limit || !order.active() ||
        order.remaining <= 0 || order.remaining > r.quantity || OrderValidator::check(r) ||
        index_.count(order.id))
        throw std::invalid_argument("invalid or duplicate resting order");
    if ((r.side == Side::Buy && best_ask() && r.price >= *best_ask()) ||
        (r.side == Side::Sell && best_bid() && r.price <= *best_bid()))
        throw std::invalid_argument("crossing order cannot rest");

    auto& queue = r.side == Side::Buy ? bids_[r.price] : asks_[r.price];
    queue.push_back(order.id);
    index_.emplace(order.id, Location{{r.side, r.price}, std::prev(queue.end())});
}

bool OrderBook::remove(OrderId id) {
    const auto it = index_.find(id);
    if (it == index_.end()) return false;
    const auto& location = it->second;
    const auto erase_node = [&](auto& levels) {
        auto level = levels.find(location.entry.price);
        level->second.erase(location.node);
        if (level->second.empty()) levels.erase(level);
    };
    if (location.entry.side == Side::Buy) erase_node(bids_);
    else erase_node(asks_);
    index_.erase(it);
    return true;
}

ExecutionPlan OrderBook::preview(const Order& incoming, const OrderManager& orders) const {
    const auto& r = incoming.request;
    ExecutionPlan plan;
    plan.remainder = incoming.remaining;
    const auto sweep = [&](const auto& levels) {
        for (const auto& [price, queue] : levels) {
            if (r.type == OrderType::Limit &&
                (r.side == Side::Buy ? price > r.price : price < r.price))
                break; // Every subsequent price is worse.
            for (OrderId id : queue) {
                const auto& maker = orders.at(id);
                if (incoming.owner == Participant::Account && maker.owner == Participant::Account) {
                    plan.self_cross = true;
                    return;
                }
                const Quantity qty = std::min(maker.remaining, plan.remainder);
                if (price > (std::numeric_limits<Money>::max() - plan.value) / qty)
                    throw std::overflow_error("execution value overflow");
                plan.fills.push_back({id, price, qty});
                plan.value += price * qty;
                plan.remainder -= qty;
                if (plan.remainder == 0) return;
            }
        }
    };
    if (r.side == Side::Buy) sweep(asks_);
    else sweep(bids_);
    return plan;
}
} // namespace tickforge
