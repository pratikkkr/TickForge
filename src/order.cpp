#include "tickforge/order.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace tickforge {
OrderRequest OrderRequest::limit(std::string symbol, Side side, Price price, Quantity quantity,
                                 Timestamp time) {
    return {std::move(symbol), side, OrderType::Limit, price, quantity, time};
}

OrderRequest OrderRequest::market(std::string symbol, Side side, Quantity quantity, Timestamp time) {
    return {std::move(symbol), side, OrderType::Market, 0, quantity, time};
}

bool Order::active() const noexcept {
    return status == Status::New || status == Status::PartiallyFilled;
}

bool OrderValidator::valid_symbol(std::string_view symbol) noexcept {
    const auto alnum = [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    };
    return !symbol.empty() && symbol.size() <= 32 && alnum(symbol.front()) &&
           std::all_of(symbol.begin(), symbol.end(), [alnum](char c) {
               return alnum(c) || c == '.' || c == '_' || c == '-';
           });
}

std::optional<std::string> OrderValidator::check(const OrderRequest& r) {
    if (!valid_symbol(r.symbol)) return "invalid symbol";
    if (r.timestamp < 0) return "negative timestamp";
    if (r.side != Side::Buy && r.side != Side::Sell) return "invalid side";
    if (r.quantity <= 0) return "quantity must be positive";
    if (r.type == OrderType::Market) {
        if (r.price != 0) return "market price must be zero";
    } else if (r.type == OrderType::Limit) {
        if (r.price <= 0) return "limit price must be positive";
        if (r.price > std::numeric_limits<Money>::max() / r.quantity)
            return "order value overflow";
    } else {
        return "invalid order type";
    }
    return std::nullopt;
}

const Order* OrderManager::find(OrderId id) const {
    const auto it = orders_.find(id);
    return it == orders_.end() ? nullptr : &it->second;
}

Order& OrderManager::create(OrderRequest request, Participant owner) {
    const auto id = static_cast<OrderId>(orders_.size()) + 1;
    const auto quantity = request.quantity;
    return orders_.emplace(id, Order{id, std::move(request), owner, quantity}).first->second;
}

void OrderManager::reject(Order& order, std::string reason) {
    rejections_.push_back({order.id, order.request.timestamp, std::move(reason)});
    order.status = Status::Rejected;
}

void OrderManager::fill(OrderId id, Quantity quantity) {
    auto& order = orders_.at(id);
    if (!order.active() || quantity <= 0 || quantity > order.remaining)
        throw std::logic_error("invalid fill");
    order.remaining -= quantity;
    order.status = order.remaining == 0 ? Status::Filled : Status::PartiallyFilled;
}
} // namespace tickforge
