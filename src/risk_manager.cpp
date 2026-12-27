#include "tickforge/risk_manager.hpp"

#include <stdexcept>

namespace tickforge {
RiskManager::RiskManager(RiskLimits limits) : limits_(limits) {
    if (limits.max_order_quantity <= 0 || limits.max_position <= 0 ||
        limits.max_order_value <= 0 || limits.max_daily_loss <= 0)
        throw std::invalid_argument("risk limits must be positive");
}

void RiskManager::advance(Timestamp time, Money previous_equity) {
    constexpr Timestamp seconds_per_day = 86'400;
    const auto day = time / seconds_per_day;
    if (day != day_) {
        day_ = day;
        opening_equity_ = previous_equity;
        halted_ = false;
    }
}

bool RiskManager::trip(Money equity) {
    if (halted_ || opening_equity_ - equity < limits_.max_daily_loss) return false;
    halted_ = true;
    return true;
}

std::optional<std::string> RiskManager::check_order(const OrderRequest& r, const Portfolio& account) const {
    if (halted_) return "daily loss limit";
    if (r.quantity > limits_.max_order_quantity) return "maximum order quantity";
    const auto p = account.position(r.symbol);
    if (r.side == Side::Buy) {
        if (r.quantity > limits_.max_position - p.quantity - p.open_buys)
            return "maximum position";
    } else if (r.quantity > p.quantity - p.open_sells) {
        return "insufficient unreserved position";
    }
    if (r.type == OrderType::Limit) {
        const auto value = r.price * r.quantity; // OrderValidator checked the product.
        if (value > limits_.max_order_value) return "maximum order value";
        if (r.side == Side::Buy && value > account.available_cash())
            return "insufficient available cash";
    }
    return std::nullopt;
}

std::optional<std::string> RiskManager::check_plan(const Order& order, const ExecutionPlan& plan,
                                                   const Portfolio& account) const {
    if (plan.self_cross) return "self trade";
    if (plan.value > limits_.max_order_value) return "maximum order value";
    if (order.request.side == Side::Buy && plan.value > account.available_cash())
        return "insufficient available cash";
    return std::nullopt;
}
} // namespace tickforge
