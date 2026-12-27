#include "tickforge/exchange.hpp"

#include <stdexcept>
#include <utility>

namespace tickforge {
Exchange::Exchange(Money initial_cash, RiskLimits limits) : portfolio_(initial_cash), risk_(limits) {}

const OrderBook* Exchange::book(const std::string& symbol) const {
    const auto it = books_.find(symbol);
    return it == books_.end() ? nullptr : &it->second;
}

void Exchange::advance(Timestamp time) {
    if (time < now_) throw std::invalid_argument("timestamp went backwards");
    risk_.advance(time, portfolio_.equity());
    now_ = time;
}

void Exchange::check_daily_loss() {
    if (!risk_.trip(portfolio_.equity())) return;
    while (!open_account_orders_.empty()) cancel(*open_account_orders_.begin());
}

void Exchange::mark(const std::string& symbol, Price price, Timestamp time) {
    if (!OrderValidator::valid_symbol(symbol) || price <= 0)
        throw std::invalid_argument("invalid mark");
    advance(time);
    portfolio_.mark(symbol, price);
    check_daily_loss();
}

OrderId Exchange::submit(OrderRequest request) {
    return process(std::move(request), Participant::Account);
}

OrderId Exchange::submit_external(OrderRequest request) {
    return process(std::move(request), Participant::Market);
}

OrderId Exchange::process(OrderRequest request, Participant owner) {
    auto& order = orders_.create(std::move(request), owner);
    const auto& r = order.request;
    const auto reject = [&](std::string reason) {
        orders_.reject(order, std::move(reason));
        return order.id;
    };
    if (auto error = OrderValidator::check(r)) return reject(*error);
    if (r.timestamp < now_) return reject("timestamp went backwards");
    advance(r.timestamp);
    if (owner == Participant::Account) {
        if (auto error = risk_.check_order(r, portfolio_)) return reject(*error);
    }

    auto& book = books_.try_emplace(r.symbol, r.symbol).first->second;
    ExecutionPlan plan;
    try {
        plan = book.preview(order, orders_);
        if (owner == Participant::Account) {
            if (auto error = risk_.check_plan(order, plan, portfolio_)) return reject(*error);
        }
        portfolio_.settle(order, plan, orders_);
    } catch (const std::overflow_error& e) {
        return reject(e.what());
    }

    MatchingEngine::execute(order, plan, book, orders_, ledger_);
    if (owner == Participant::Account && order.active()) open_account_orders_.insert(order.id);
    for (const auto& fill : plan.fills) {
        if (!orders_.at(fill.resting).active()) open_account_orders_.erase(fill.resting);
    }
    check_daily_loss();
    return order.id;
}

bool Exchange::cancel(OrderId id) {
    const auto it = orders_.orders_.find(id);
    if (it == orders_.orders_.end() || !it->second.active()) return false;
    auto& order = it->second;
    if (!books_.at(order.request.symbol).remove(id)) throw std::logic_error("missing active order");
    if (order.owner == Participant::Account) {
        portfolio_.release(order);
        open_account_orders_.erase(id);
    }
    order.status = Status::Cancelled;
    return true;
}
} // namespace tickforge
