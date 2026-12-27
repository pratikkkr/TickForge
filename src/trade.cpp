#include "tickforge/trade.hpp"

#include <ostream>
#include <stdexcept>

namespace tickforge {
void TradeLedger::record(const Order& incoming, OrderId resting, Price price, Quantity quantity) {
    const auto& r = incoming.request;
    const bool buy = r.side == Side::Buy;
    trades_.push_back({trades_.size() + 1, r.symbol, buy ? incoming.id : resting,
                       buy ? resting : incoming.id, price, quantity, r.timestamp});
}

void TradeLedger::write_csv(std::ostream& out) const {
    out << "trade_id,symbol,buyer_order_id,seller_order_id,price_ticks,quantity,timestamp\n";
    for (const auto& t : trades_) {
        out << t.id << ',' << t.symbol << ',' << t.buyer << ',' << t.seller << ',' << t.price
            << ',' << t.quantity << ',' << t.timestamp << '\n';
    }
    if (!out) throw std::runtime_error("could not write trade ledger");
}
} // namespace tickforge
