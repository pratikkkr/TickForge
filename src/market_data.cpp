#include "tickforge/market_data.hpp"

#include <array>
#include <charconv>
#include <stdexcept>
#include <string_view>

namespace tickforge {
namespace {
void strip_cr(std::string& line) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
}

std::int64_t positive_integer(std::string_view field, bool allow_zero = false) {
    std::int64_t n = 0;
    const auto end = field.data() + field.size();
    const auto result = std::from_chars(field.data(), end, n);
    if (result.ec != std::errc{} || result.ptr != end || n < 0 || (n == 0 && !allow_zero))
        throw std::invalid_argument("expected an integer in range");
    return n;
}

Quote parse(std::string_view row) {
    std::array<std::string_view, 6> fields;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const auto comma = row.find(',');
        if ((comma == row.npos) != (i == fields.size() - 1))
            throw std::invalid_argument("expected six fields");
        fields[i] = row.substr(0, comma);
        if (comma != row.npos) row.remove_prefix(comma + 1);
    }
    if (!OrderValidator::valid_symbol(fields[1])) throw std::invalid_argument("invalid symbol");
    Quote q{positive_integer(fields[0], true), std::string(fields[1]), positive_integer(fields[2]),
            positive_integer(fields[3]), positive_integer(fields[4]), positive_integer(fields[5])};
    if (q.ask <= q.bid) throw std::invalid_argument("ask must exceed bid");
    if (OrderValidator::check(OrderRequest::limit(q.symbol, Side::Buy, q.bid, q.bid_size, q.timestamp)) ||
        OrderValidator::check(OrderRequest::limit(q.symbol, Side::Sell, q.ask, q.ask_size, q.timestamp)))
        throw std::invalid_argument("quote value overflow");
    return q;
}
} // namespace

MarketDataFeed::MarketDataFeed(std::istream& input) : input_(input) {
    std::string header;
    std::getline(input_, header);
    strip_cr(header);
    if (header != "timestamp,symbol,bid,ask,bid_size,ask_size")
        throw std::invalid_argument("line 1: expected timestamp,symbol,bid,ask,bid_size,ask_size");
}

std::optional<Quote> MarketDataFeed::next() {
    std::string row;
    if (!std::getline(input_, row)) {
        if (input_.bad() || !input_.eof()) throw std::runtime_error("market data read failed");
        return std::nullopt;
    }
    ++line_;
    strip_cr(row);
    try {
        return parse(row);
    } catch (const std::invalid_argument& e) {
        throw std::invalid_argument("line " + std::to_string(line_) + ": " + e.what());
    }
}

void EventLoop::run(MarketDataFeed& feed, const Handler& on_quote) const {
    Timestamp last = -1;
    std::unordered_map<std::string, Timestamp> seen;
    while (auto q = feed.next()) {
        const auto it = seen.find(q->symbol);
        if (q->timestamp < last || (it != seen.end() && it->second == q->timestamp))
            throw std::invalid_argument("out-of-order or duplicate quote for " + q->symbol +
                                        " at " + std::to_string(q->timestamp));
        last = q->timestamp;
        seen[q->symbol] = last;
        on_quote(*q);
    }
    if (last < 0) throw std::invalid_argument("market data contains no quotes");
}
} // namespace tickforge
