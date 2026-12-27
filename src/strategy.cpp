#include "tickforge/strategy.hpp"

#include <stdexcept>

namespace tickforge {
RollingMean::RollingMean(std::size_t window) : window_(window) {
    if (window_ == 0) throw std::invalid_argument("window must be positive");
}

std::optional<long double> RollingMean::push(Price price) {
    prices_.push_back(price);
    sum_ += price;
    if (prices_.size() > window_) {
        sum_ -= prices_.front();
        prices_.pop_front();
    }
    if (prices_.size() < window_) return std::nullopt;
    return sum_ / window_;
}

MovingAverageStrategy::MovingAverageStrategy(std::size_t fast, std::size_t slow, Quantity size)
    : fast_(fast), slow_(slow), size_(size) {
    if (fast == 0 || fast >= slow || size <= 0)
        throw std::invalid_argument("require 0 < fast < slow and positive size");
}

std::optional<Quantity> MovingAverageStrategy::on_quote(const Quote& q, const Position& p) {
    auto& [fast, slow] = windows_.try_emplace(q.symbol, fast_, slow_).first->second;
    const auto f = fast.push(q.midpoint());
    const auto s = slow.push(q.midpoint());
    if (!s || !f) return std::nullopt;
    const Quantity target = *f > *s ? size_ : 0;
    if (target == p.quantity) return std::nullopt;
    return target;
}

MeanReversionStrategy::MeanReversionStrategy(std::size_t window, unsigned entry_bps, Quantity size)
    : window_(window), entry_bps_(entry_bps), size_(size) {
    if (window < 2 || entry_bps == 0 || entry_bps >= 10'000 || size <= 0)
        throw std::invalid_argument("require window >= 2, entry 1..9999 bps and positive size");
}

std::optional<Quantity> MeanReversionStrategy::on_quote(const Quote& q, const Position& p) {
    auto& window = windows_.try_emplace(q.symbol, window_).first->second;
    const auto mean = window.push(q.midpoint());
    if (!mean) return std::nullopt;
    const auto price = q.midpoint();
    if (p.quantity > 0 && price >= *mean) return 0;
    if (p.quantity < size_ && price * 10'000.0L <= *mean * (10'000 - entry_bps_)) return size_;
    return std::nullopt;
}
} // namespace tickforge
