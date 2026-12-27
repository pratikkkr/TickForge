#include "tickforge/portfolio.hpp"

#include <limits>
#include <stdexcept>

namespace tickforge {
namespace {
// Inputs to these arithmetic operations are nonnegative after validation.
Money checked_add(Money a, Money b) {
    if (b > std::numeric_limits<Money>::max() - a)
        throw std::overflow_error("account value overflow");
    return a + b;
}

void apply_fill(Position& p, Money& cash, Side side, Price price, Quantity quantity) {
    const Money value = price * quantity; // Bounded by the book preview.
    if (side == Side::Buy) {
        const auto total = checked_add(p.quantity, quantity);
        p.average_cost = (p.average_cost * p.quantity + value) / total;
        p.quantity = total;
        cash -= value;
    } else {
        if (quantity > p.quantity) throw std::logic_error("short sale");
        p.realized += (price - p.average_cost) * quantity;
        p.quantity -= quantity;
        if (p.quantity == 0) p.average_cost = 0;
        cash = checked_add(cash, value);
    }
    if (p.mark == 0) p.mark = price;
}

// A negative delta releases the reservation of a filled or cancelled maker.
void reserve(Position& p, Money& reserved, const OrderRequest& r, Quantity delta) {
    if (r.side == Side::Buy) {
        p.open_buys += delta;
        reserved += r.price * delta;
    } else {
        p.open_sells += delta;
    }
}
} // namespace

Money Position::market_value() const {
    if (quantity > 0 && mark > std::numeric_limits<Money>::max() / quantity)
        throw std::overflow_error("position value overflow");
    return mark * quantity;
}
long double Position::unrealized() const noexcept { return (mark - average_cost) * quantity; }

Portfolio::Portfolio(Money initial_cash) : cash_(initial_cash) {
    if (initial_cash < 0) throw std::invalid_argument("negative initial cash");
}

Position Portfolio::position(const std::string& symbol) const {
    const auto it = positions_.find(symbol);
    return it == positions_.end() ? Position{} : it->second;
}

long double Portfolio::realized() const {
    long double result = 0;
    for (const auto& entry : positions_) result += entry.second.realized;
    return result;
}

long double Portfolio::unrealized() const {
    long double result = 0;
    for (const auto& entry : positions_) result += entry.second.unrealized();
    return result;
}

void Portfolio::commit(const std::string& symbol, const Position& next, Money cash, Money reserved) {
    if (reserved < 0 || cash < reserved || next.open_buys < 0 || next.open_sells < 0 ||
        next.open_sells > next.quantity)
        throw std::logic_error("invalid account reservation");
    const auto other = market_value_ - position(symbol).market_value();
    const auto value = checked_add(other, next.market_value());
    checked_add(cash, value); // Keep equity() safe, even for extreme input.
    positions_[symbol] = next;
    market_value_ = value;
    cash_ = cash;
    reserved_ = reserved;
}

void Portfolio::mark(const std::string& symbol, Price price) {
    auto next = position(symbol);
    next.mark = price;
    commit(symbol, next, cash_, reserved_);
}

void Portfolio::settle(const Order& incoming, const ExecutionPlan& plan, const OrderManager& orders) {
    // Stage one symbol and the shared balances. A failed sweep cannot leave a partial debit.
    const auto& r = incoming.request;
    auto next = position(r.symbol);
    Money cash = cash_;
    Money reserved = reserved_;
    for (const auto& fill : plan.fills) {
        const auto& maker = orders.at(fill.resting);
        if (incoming.owner == Participant::Account) {
            apply_fill(next, cash, r.side, fill.price, fill.quantity);
        } else if (maker.owner == Participant::Account) {
            reserve(next, reserved, maker.request, -fill.quantity);
            apply_fill(next, cash, maker.request.side, fill.price, fill.quantity);
        }
    }
    if (incoming.owner == Participant::Account && r.type == OrderType::Limit)
        reserve(next, reserved, r, plan.remainder);
    commit(r.symbol, next, cash, reserved);
}

void Portfolio::release(const Order& order) {
    reserve(positions_.at(order.request.symbol), reserved_, order.request, -order.remaining);
}
} // namespace tickforge
