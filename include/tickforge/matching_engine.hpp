#pragma once

#include "tickforge/order_book.hpp"
#include "tickforge/trade.hpp"

namespace tickforge {
// Only Exchange can commit a plan, immediately after risk approval.
class MatchingEngine {
    friend class Exchange;
    static void execute(Order& incoming, const ExecutionPlan& plan, OrderBook& book,
                        OrderManager& orders, TradeLedger& ledger);
};
} // namespace tickforge
