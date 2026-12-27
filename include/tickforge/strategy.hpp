#pragma once

#include "tickforge/market_data.hpp"
#include "tickforge/portfolio.hpp"

#include <deque>
#include <utility>

namespace tickforge {
class TradingStrategy {
  public:
    virtual ~TradingStrategy() = default;
    virtual void reset() = 0;
    // Desired long position at the NEXT quote. No target means hold.
    virtual std::optional<Quantity> on_quote(const Quote& quote, const Position& position) = 0;
};

class RollingMean {
  public:
    explicit RollingMean(std::size_t window);
    std::optional<long double> push(Price price);

  private:
    std::size_t window_;
    std::deque<Price> prices_;
    long double sum_ = 0;
};

class MovingAverageStrategy final : public TradingStrategy {
  public:
    MovingAverageStrategy(std::size_t fast, std::size_t slow, Quantity size);
    void reset() override { windows_.clear(); }
    std::optional<Quantity> on_quote(const Quote& quote, const Position& position) override;

  private:
    std::size_t fast_;
    std::size_t slow_;
    Quantity size_;
    std::unordered_map<std::string, std::pair<RollingMean, RollingMean>> windows_;
};

class MeanReversionStrategy final : public TradingStrategy {
  public:
    MeanReversionStrategy(std::size_t window, unsigned entry_bps, Quantity size);
    void reset() override { windows_.clear(); }
    std::optional<Quantity> on_quote(const Quote& quote, const Position& position) override;

  private:
    std::size_t window_;
    unsigned entry_bps_;
    Quantity size_;
    std::unordered_map<std::string, RollingMean> windows_;
};
} // namespace tickforge
