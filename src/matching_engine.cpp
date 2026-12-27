#include "tickforge/matching_engine.hpp"

namespace tickforge {
void MatchingEngine::execute(Order& incoming, const ExecutionPlan& plan, OrderBook& book,
                             OrderManager& orders, TradeLedger& ledger) {
    for (const Fill& fill : plan.fills) {
        ledger.record(incoming, fill.resting, fill.price, fill.quantity);
        orders.fill(incoming.id, fill.quantity);
        orders.fill(fill.resting, fill.quantity);
        if (!orders.at(fill.resting).active()) book.remove(fill.resting);
    }
    if (incoming.remaining == 0) return;
    if (incoming.request.type == OrderType::Limit) book.insert(incoming);
    else incoming.status = Status::Cancelled; // Market orders are immediate-or-cancel.
}
} // namespace tickforge
