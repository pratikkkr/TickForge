#include "tickforge/exchange.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <sstream>

namespace tickforge {
namespace {
using Request = OrderRequest;
constexpr auto buy = Side::Buy;
constexpr auto sell = Side::Sell;

TEST(Orders, EveryAttemptHasAnIdAndInvalidRequestsCannotRest) {
    Exchange ex(500);
    const std::vector<OrderRequest> invalid{
        Request::limit("", buy, 20, 1, 1),
        Request::market("A,B", buy, 2, 1),
        Request::limit("X", buy, 0, 1, 1),
        Request::market("X", sell, -1, 1),
        Request::market("X", buy, 0, 1),
        Request::market("X", buy, 1, -1),
        {"X", buy, OrderType::Market, 1, 1, 1},
        Request::limit("X", buy, std::numeric_limits<Price>::max(), 2, 1),
        Request::market("X", static_cast<Side>(42), 1, 1),
        {"X", buy, static_cast<OrderType>(42), 1, 1, 1}};
    for (const auto& request : invalid) {
        const auto id = ex.submit(request);
        EXPECT_EQ(id, ex.orders().size());
        EXPECT_EQ(ex.orders().at(id).status, Status::Rejected);
        EXPECT_EQ(ex.orders().rejections().back().id, id);
        EXPECT_FALSE(ex.orders().rejections().back().reason.empty());
        EXPECT_FALSE(ex.cancel(id));
    }
    EXPECT_EQ(ex.orders().rejections().size(), invalid.size());
    EXPECT_EQ(ex.book("X"), nullptr);
    EXPECT_EQ(ex.orders().find(0), nullptr);
    EXPECT_EQ(ex.portfolio().cash(), 500);
}

TEST(Orders, TimeCannotGoBackwardsButEqualTimestampsAreValid) {
    Exchange ex(500);
    ex.mark("X", 10, 4);
    const auto rejected = ex.submit(Request::limit("X", buy, 10, 1, 3));
    EXPECT_EQ(ex.orders().at(rejected).status, Status::Rejected);
    EXPECT_THROW(ex.mark("X", 10, 3), std::invalid_argument);
    const auto accepted = ex.submit(Request::limit("X", buy, 10, 1, 4));
    EXPECT_EQ(ex.orders().at(accepted).status, Status::New);
}

TEST(OrderBook, QuotesFollowInsertionCancellationAndLastRemoval) {
    Exchange ex(0);
    auto add = [&](Side side, Price price) {
        return ex.submit_external(Request::limit("X", side, price, 2, 0));
    };
    const auto first = add(buy, 97);
    const auto& book = *ex.book("X");
    EXPECT_FALSE(book.spread());
    EXPECT_FALSE(book.best_ask());
    const auto best = add(buy, 100);
    const auto far = add(sell, 106);
    const auto near = add(sell, 104);
    EXPECT_EQ(book.best_bid(), 100);
    EXPECT_EQ(book.best_ask(), 104);
    EXPECT_EQ(book.spread(), 4);
    ASSERT_TRUE(book.find(near));
    EXPECT_EQ(book.find(near)->side, sell);
    EXPECT_EQ(book.find(near)->price, 104);
    EXPECT_TRUE(ex.cancel(near));
    EXPECT_FALSE(ex.cancel(near));
    EXPECT_FALSE(ex.cancel(123456));
    EXPECT_FALSE(book.find(near));
    EXPECT_EQ(ex.orders().at(near).status, Status::Cancelled);
    EXPECT_TRUE(ex.cancel(best));
    EXPECT_EQ(book.spread(), 9);
    EXPECT_TRUE(ex.cancel(far));
    EXPECT_TRUE(ex.cancel(first));
    EXPECT_EQ(book.size(), 0u);
    EXPECT_FALSE(book.best_bid());
}

TEST(OrderBook, InvalidDirectInsertionsAreRefused) {
    OrderBook book("X");
    const Order o{1, Request::limit("X", sell, 10, 2, 1), Participant::Market, 2};
    book.insert(o);
    EXPECT_THROW(book.insert(o), std::invalid_argument);
    auto other = o;
    other.id = 2;
    other.request.side = buy;
    EXPECT_THROW(book.insert(other), std::invalid_argument);
    other.request.symbol = "Y";
    EXPECT_THROW(book.insert(other), std::invalid_argument);
    EXPECT_EQ(book.size(), 1u);
}

TEST(Matching, BuySweepsBestPricesThenFifoAndLeavesPartialMakerInPlace) {
    Exchange ex(0);
    const auto high = ex.submit_external(Request::limit("X", sell, 103, 8, 1));
    const auto first = ex.submit_external(Request::limit("X", sell, 101, 3, 2));
    const auto removed = ex.submit_external(Request::limit("X", sell, 101, 3, 2));
    const auto last = ex.submit_external(Request::limit("X", sell, 101, 5, 2));
    ASSERT_TRUE(ex.cancel(removed));
    const auto taker = ex.submit_external(Request::market("X", buy, 4, 3));
    const auto& trades = ex.ledger().trades();
    ASSERT_EQ(trades.size(), 2u);
    EXPECT_EQ(trades[0].seller, first);
    EXPECT_EQ(trades[0].buyer, taker);
    EXPECT_EQ(trades[0].quantity, 3);
    EXPECT_EQ(trades[1].seller, last);
    EXPECT_EQ(trades[1].quantity, 1);
    EXPECT_EQ(ex.orders().at(last).remaining, 4);
    EXPECT_EQ(ex.orders().at(last).status, Status::PartiallyFilled);
    EXPECT_EQ(ex.orders().at(taker).status, Status::Filled);
    EXPECT_FALSE(ex.cancel(first));
    ex.submit_external(Request::limit("X", buy, 109, 6, 4));
    ASSERT_EQ(trades.size(), 4u);
    EXPECT_EQ(trades[2].seller, last);
    EXPECT_EQ(trades[2].price, 101);
    EXPECT_EQ(trades[2].quantity, 4);
    EXPECT_EQ(trades[3].seller, high);
    EXPECT_EQ(trades[3].price, 103);
    EXPECT_EQ(trades[3].quantity, 2);
    EXPECT_EQ(ex.orders().at(high).remaining, 6);
    EXPECT_EQ(ex.book("X")->best_ask(), 103);
}

TEST(Matching, SellLimitStopsAtItsPriceAndRemainderRests) {
    Exchange ex(0);
    ex.submit_external(Request::limit("X", buy, 99, 5, 1));
    const auto best = ex.submit_external(Request::limit("X", buy, 104, 2, 2));
    const auto equal = ex.submit_external(Request::limit("X", buy, 102, 2, 2));
    const auto sell_id = ex.submit_external(Request::limit("X", sell, 102, 10, 3));
    const auto& trades = ex.ledger().trades();
    ASSERT_EQ(trades.size(), 2u);
    EXPECT_EQ(trades[0].buyer, best);
    EXPECT_EQ(trades[0].price, 104);
    EXPECT_EQ(trades[1].buyer, equal);
    EXPECT_EQ(trades[1].price, 102);
    EXPECT_EQ(ex.orders().at(sell_id).remaining, 6);
    EXPECT_EQ(ex.orders().at(sell_id).status, Status::PartiallyFilled);
    EXPECT_EQ(ex.book("X")->spread(), 3);
    EXPECT_TRUE(ex.cancel(sell_id));
    EXPECT_EQ(ex.orders().at(sell_id).remaining, 6);
}

TEST(Matching, MarketRemaindersNeverRestAndBooksAreIsolated) {
    Exchange ex(0);
    ex.submit_external(Request::limit("X", buy, 101, 2, 1));
    const auto empty = ex.submit_external(Request::market("Y", sell, 4, 1));
    EXPECT_EQ(ex.orders().at(empty).remaining, 4);
    EXPECT_EQ(ex.orders().at(empty).status, Status::Cancelled);
    const auto partial = ex.submit_external(Request::market("X", sell, 4, 1));
    EXPECT_EQ(ex.orders().at(partial).remaining, 2);
    EXPECT_EQ(ex.orders().at(partial).status, Status::Cancelled);
    EXPECT_EQ(ex.book("X")->size(), 0u);
    EXPECT_EQ(ex.book("Y")->size(), 0u);
    EXPECT_EQ(ex.ledger().trades().size(), 1u);
}

TEST(Ledger, CsvContainsMakerPricesAndTakerTimestampsInOrder) {
    Exchange ex(1000);
    ex.submit_external(Request::limit("XY", sell, 101, 2, 1));
    ex.submit_external(Request::limit("XY", sell, 102, 1, 2));
    ex.submit(Request::limit("XY", buy, 110, 3, 9));
    std::ostringstream out;
    ex.ledger().write_csv(out);
    EXPECT_EQ(out.str(), "trade_id,symbol,buyer_order_id,seller_order_id,price_ticks,quantity,timestamp\n"
                         "1,XY,3,1,101,2,9\n2,XY,3,2,102,1,9\n");
    out.setstate(std::ios::badbit);
    EXPECT_THROW(ex.ledger().write_csv(out), std::runtime_error);
}
} // namespace
} // namespace tickforge
