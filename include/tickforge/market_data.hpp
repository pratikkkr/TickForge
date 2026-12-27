#pragma once

#include "tickforge/order.hpp"

#include <functional>
#include <istream>

namespace tickforge {
struct Quote {
    Timestamp timestamp;
    std::string symbol;
    Price bid;
    Price ask;
    Quantity bid_size;
    Quantity ask_size;

    Price midpoint() const noexcept { return bid + (ask - bid) / 2; }
};

class MarketDataFeed {
  public:
    explicit MarketDataFeed(std::istream& input);
    std::optional<Quote> next();

  private:
    std::istream& input_;
    std::size_t line_ = 1;
};

// A pull-based event loop keeps the input streaming and preserves file order on ties.
class EventLoop {
  public:
    using Handler = std::function<void(const Quote&)>;
    void run(MarketDataFeed& feed, const Handler& on_quote) const;
};
} // namespace tickforge
