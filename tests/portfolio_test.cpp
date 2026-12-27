#include "tickforge/exchange.hpp"

#include <gtest/gtest.h>

#include <limits>

namespace tickforge {
namespace {
using Request = OrderRequest;
constexpr auto buy = Side::Buy;
constexpr auto sell = Side::Sell;

void acquire(Exchange& ex, Price price, Quantity qty, Timestamp time = 1) {
    ex.submit_external(Request::limit("X", sell, price, qty, time));
    const auto id = ex.submit(Request::market("X", buy, qty, time));
    ASSERT_EQ(ex.orders().at(id).status, Status::Filled);
}

TEST(Portfolio, AverageCostSurvivesPartialSaleAndResetsAtFlat) {
    Exchange ex(10'000);
    const auto& account = ex.portfolio();
    acquire(ex, 100, 2);
    acquire(ex, 110, 1);
    ex.mark("X", 112, 1);
    EXPECT_NEAR(account.position("X").average_cost, 310.0L / 3, 1e-10L);
    EXPECT_EQ(account.cash(), 9690);
    EXPECT_EQ(account.equity(), 10026);
    ex.submit_external(Request::limit("X", buy, 115, 1, 2));
    ex.submit(Request::market("X", sell, 1, 2));
    EXPECT_NEAR(account.position("X").average_cost, 310.0L / 3, 1e-10L);
    EXPECT_NEAR(account.realized(), 35.0L / 3, 1e-10L);
    EXPECT_NEAR(account.unrealized(), 52.0L / 3, 1e-10L);
    EXPECT_NEAR(account.realized() + account.unrealized(), account.equity() - 10'000, 1e-10L);
    ex.submit_external(Request::limit("X", buy, 95, 2, 3));
    ex.submit(Request::limit("X", sell, 95, 2, 3));
    EXPECT_EQ(account.position("X").quantity, 0);
    EXPECT_EQ(account.position("X").average_cost, 0);
    EXPECT_NEAR(account.realized(), -5.0L, 1e-10L);
    EXPECT_EQ(account.unrealized(), 0);
    EXPECT_EQ(account.equity(), 9995);
    acquire(ex, 30, 1, 4);
    EXPECT_EQ(account.position("X").average_cost, 30);
}

TEST(Portfolio, ImprovedTakerPriceAndPartialMakerFillReleaseOnlyTheirOwnCash) {
    Exchange ex(1000);
    const auto& p = ex.portfolio();
    ex.submit_external(Request::limit("X", sell, 90, 2, 1));
    const auto id = ex.submit(Request::limit("X", buy, 100, 8, 1));
    EXPECT_EQ(p.cash(), 820);
    EXPECT_EQ(p.available_cash(), 220);
    EXPECT_EQ(p.position("X").open_buys, 6);
    ex.submit_external(Request::market("X", sell, 2, 2));
    EXPECT_EQ(p.cash(), 620);
    EXPECT_EQ(p.available_cash(), 220);
    EXPECT_EQ(p.position("X").quantity, 4);
    EXPECT_EQ(p.position("X").average_cost, 95);
    EXPECT_EQ(p.position("X").open_buys, 4);
    const auto rejected = ex.submit(Request::limit("Y", buy, 111, 2, 2));
    EXPECT_EQ(ex.orders().at(rejected).status, Status::Rejected);
    EXPECT_TRUE(ex.cancel(id));
    EXPECT_EQ(p.available_cash(), 620);
    EXPECT_EQ(p.position("X").open_buys, 0);
}

TEST(Portfolio, SellReservationsPreventOversellingAndReleaseOnCancel) {
    Exchange ex(2000);
    acquire(ex, 100, 10);
    const auto id = ex.submit(Request::limit("X", sell, 130, 7, 2));
    const auto bad = ex.submit(Request::market("X", sell, 4, 2));
    EXPECT_EQ(ex.orders().at(bad).status, Status::Rejected);
    ex.submit_external(Request::market("X", buy, 3, 3));
    EXPECT_EQ(ex.portfolio().position("X").quantity, 7);
    EXPECT_EQ(ex.portfolio().position("X").open_sells, 4);
    EXPECT_EQ(ex.portfolio().realized(), 90);
    EXPECT_TRUE(ex.cancel(id));
    EXPECT_EQ(ex.portfolio().position("X").open_sells, 0);
    EXPECT_EQ(ex.portfolio().available_cash(), 1390);
}

TEST(Risk, LimitsIncludeWorkingOrdersAndHaveInclusiveBoundaries) {
    Exchange ex(1000, {5, 7, 500, 100});
    const auto check = [&](Quantity qty, Price price, const char* reason) {
        const auto id = ex.submit(Request::limit("X", buy, price, qty, 1));
        ASSERT_EQ(ex.orders().at(id).status, Status::Rejected);
        EXPECT_EQ(ex.orders().rejections().back().reason, reason);
    };
    check(6, 10, "maximum order quantity");
    check(5, 101, "maximum order value");
    ex.submit(Request::limit("X", buy, 100, 5, 1));
    ex.submit_external(Request::market("X", sell, 2, 1));
    check(3, 1, "maximum position");
    const auto id = ex.submit(Request::limit("X", buy, 100, 2, 1));
    EXPECT_EQ(ex.orders().at(id).status, Status::New);
    EXPECT_EQ(ex.portfolio().position("X").open_buys, 5);
    EXPECT_EQ(ex.orders().rejections().size(), 3u);
}

TEST(Risk, MarketDepthIsPricedBeforeAnyCommit) {
    for (const auto cash : {250, 1000}) {
        Exchange ex(cash, {10, 10, cash == 250 ? 1000 : 250, 100});
        const auto maker = ex.submit_external(Request::limit("X", sell, 100, 1, 1));
        ex.submit_external(Request::limit("X", sell, 200, 1, 1));
        const auto id = ex.submit(Request::market("X", buy, 2, 1));
        EXPECT_EQ(ex.orders().at(id).status, Status::Rejected);
        EXPECT_EQ(ex.orders().rejections().back().reason,
                  cash == 250 ? "insufficient available cash" : "maximum order value");
        EXPECT_EQ(ex.orders().at(maker).remaining, 1);
        EXPECT_EQ(ex.portfolio().cash(), cash);
        EXPECT_TRUE(ex.ledger().trades().empty());
        EXPECT_EQ(ex.book("X")->size(), 2u);
    }
}

TEST(Risk, SelfCrossRejectsEntireSweep) {
    Exchange ex(1000);
    acquire(ex, 90, 1);
    ex.submit(Request::limit("X", sell, 100, 1, 1));
    ex.submit_external(Request::limit("X", sell, 99, 1, 1));
    const auto id = ex.submit(Request::market("X", buy, 2, 1));
    EXPECT_EQ(ex.orders().at(id).status, Status::Rejected);
    EXPECT_EQ(ex.orders().rejections().back().reason, "self trade");
    EXPECT_EQ(ex.ledger().trades().size(), 1u);
    EXPECT_EQ(ex.book("X")->best_ask(), 99);
}

TEST(Risk, MarkLossCancelsAllAccountOrdersAndLatchesUntilNextUtcDay) {
    Exchange ex(2000, {100, 100, 2000, 50});
    acquire(ex, 100, 10);
    const auto x = ex.submit(Request::limit("X", sell, 105, 2, 1));
    const auto y = ex.submit(Request::limit("Y", buy, 80, 2, 1));
    const auto other = ex.submit_external(Request::limit("Y", buy, 70, 2, 1));
    ex.mark("X", 95, 2);
    EXPECT_TRUE(ex.halted());
    EXPECT_EQ(ex.orders().at(x).status, Status::Cancelled);
    EXPECT_EQ(ex.orders().at(y).status, Status::Cancelled);
    EXPECT_EQ(ex.orders().at(other).status, Status::New);
    EXPECT_EQ(ex.portfolio().available_cash(), 1000);
    ex.mark("X", 100, 3);
    const auto rejected = ex.submit(Request::market("X", sell, 1, 86'399));
    EXPECT_EQ(ex.orders().at(rejected).status, Status::Rejected);
    EXPECT_EQ(ex.orders().rejections().back().reason, "daily loss limit");
    const auto accepted = ex.submit(Request::limit("X", sell, 110, 1, 86'400));
    EXPECT_FALSE(ex.halted());
    EXPECT_EQ(ex.orders().at(accepted).status, Status::New);
    ex.mark("X", 95, 172'800);
    EXPECT_TRUE(ex.halted()); // Overnight move is included.
}

TEST(Risk, RealizedLossCanTripHaltWithoutAnotherQuote) {
    Exchange ex(1000, {10, 10, 1000, 5});
    acquire(ex, 100, 2);
    ex.submit_external(Request::limit("X", buy, 97, 2, 2));
    ex.submit(Request::market("X", sell, 2, 2));
    EXPECT_TRUE(ex.halted());
    EXPECT_EQ(ex.portfolio().realized(), -6);
}

TEST(Risk, OverflowRejectionDoesNotDebitOrConsumeLiquidity) {
    constexpr Money max = std::numeric_limits<Money>::max();
    Exchange ex(max, {max, max, max, max});
    ex.submit_external(Request::limit("X", sell, max, 1, 1));
    ex.submit_external(Request::limit("X", sell, max, 1, 1));
    const auto id = ex.submit(Request::market("X", buy, 2, 1));
    EXPECT_EQ(ex.orders().at(id).status, Status::Rejected);
    EXPECT_EQ(ex.book("X")->size(), 2u);
    ex.mark("Y", 2, 2);
    ex.submit_external(Request::limit("Y", sell, 1, 1, 2));
    const auto over = ex.submit(Request::market("Y", buy, 1, 2));
    EXPECT_EQ(ex.orders().at(over).status, Status::Rejected);
    EXPECT_EQ(ex.portfolio().cash(), max);
    EXPECT_EQ(ex.portfolio().position("Y").quantity, 0);
    EXPECT_TRUE(ex.ledger().trades().empty());
}

TEST(Risk, InvalidSettingsFailAtConstruction) {
    EXPECT_THROW(Exchange(-1), std::invalid_argument);
    EXPECT_THROW(Exchange(10, {0, 1, 1, 1}), std::invalid_argument);
    EXPECT_THROW(Exchange(10, {1, 1, 1, 0}), std::invalid_argument);
}
} // namespace
} // namespace tickforge
