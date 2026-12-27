#include "tickforge/backtest.hpp"

#include <stdexcept>
#include <utility>

namespace tickforge {
namespace {
struct Instrument {
    OrderId bid = 0;
    OrderId ask = 0;
    std::optional<Quantity> target;
};

void refresh(Exchange& ex, Instrument& state, const Quote& q) {
    ex.cancel(state.bid);
    ex.cancel(state.ask);
    ex.mark(q.symbol, q.midpoint(), q.timestamp);
    state.bid = ex.submit_external(OrderRequest::limit(q.symbol, Side::Buy, q.bid, q.bid_size, q.timestamp));
    state.ask = ex.submit_external(OrderRequest::limit(q.symbol, Side::Sell, q.ask, q.ask_size, q.timestamp));
    if (!ex.orders().at(state.bid).active() || !ex.orders().at(state.ask).active())
        throw std::logic_error("failed to install quote");
}

void rebalance(Exchange& ex, const Quote& q, Quantity target) {
    const Quantity current = ex.portfolio().position(q.symbol).quantity;
    if (target == current) return;
    const bool buy = target > current;
    const auto size = buy ? target - current : current - target;
    ex.submit(OrderRequest::market(q.symbol, buy ? Side::Buy : Side::Sell, size, q.timestamp));
}
} // namespace

BacktestResult BacktestingEngine::run(std::istream& input, TradingStrategy& strategy) const {
    MarketDataFeed feed(input);
    BacktestResult result{initial_cash_, Exchange(initial_cash_, limits_), {}};
    auto& ex = result.exchange;
    std::unordered_map<std::string, Instrument> instruments;
    strategy.reset();
    EventLoop{}.run(feed, [&](const Quote& q) {
        auto& state = instruments[q.symbol];
        refresh(ex, state, q);
        // Only a decision made on an earlier event can execute here.
        if (state.target) rebalance(ex, q, *state.target);
        const auto& account = ex.portfolio();
        const auto position = account.position(q.symbol);
        result.curve.push_back({q.timestamp, q.symbol, account.cash(), account.equity(),
                                position.quantity, position.mark});
        state.target = strategy.on_quote(q, position);
        if (state.target && *state.target < 0) throw std::invalid_argument("negative strategy target");
    });
    return result; // Unfilled positions are marked to the final quote.
}
} // namespace tickforge
