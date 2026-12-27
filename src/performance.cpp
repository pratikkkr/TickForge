#include "tickforge/performance.hpp"

#include <algorithm>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <stdexcept>

namespace tickforge {
Performance PerformanceReporter::summarize(const BacktestResult& result) {
    const auto& ex = result.exchange;
    const Money net = ex.portfolio().equity() - result.initial_cash;
    const auto percent = result.initial_cash ? 100.0L * net / result.initial_cash : 0.0L;
    Money peak = result.initial_cash;
    Money drawdown = 0;
    long double drawdown_percent = 0;
    for (const auto& point : result.curve) {
        peak = std::max(peak, point.equity);
        const Money drop = peak - point.equity;
        drawdown = std::max(drawdown, drop);
        if (peak > 0) drawdown_percent = std::max(drawdown_percent, 100.0L * drop / peak);
    }
    return {net, percent, drawdown, drawdown_percent, ex.ledger().trades().size(),
            ex.orders().rejections().size()};
}

void PerformanceReporter::write_summary(const BacktestResult& result, std::ostream& out) {
    const auto stats = summarize(result);
    const auto& account = result.exchange.portfolio();
    std::ostringstream text;
    text << std::fixed << std::setprecision(2)
         << "Quotes              " << result.curve.size() << '\n'
         << "Fills               " << stats.fills << '\n'
         << "Rejected orders     " << stats.rejections << '\n'
         << "Initial cash        " << result.initial_cash << " ticks\n"
         << "Available cash      " << account.available_cash() << " ticks\n"
         << "Final equity        " << account.equity() << " ticks\n"
         << "Realized P&L        " << account.realized() << " ticks\n"
         << "Unrealized P&L      " << account.unrealized() << " ticks\n"
         << "Net P&L             " << stats.net_profit << " ticks\n"
         << "Total return        " << stats.return_percent << "%\n"
         << "Max drawdown        " << stats.max_drawdown << " ticks\n"
         << "Max drawdown (%)    " << stats.max_drawdown_percent << "%\n";
    out << text.str();
    if (!out) throw std::runtime_error("could not write summary");
}

void PerformanceReporter::write_equity_csv(const BacktestResult& result, std::ostream& out) {
    out << "timestamp,symbol,cash_ticks,equity_ticks,position,mark_ticks\n";
    for (const auto& p : result.curve) {
        out << p.timestamp << ',' << p.symbol << ',' << p.cash << ',' << p.equity << ','
            << p.quantity << ',' << p.mark << '\n';
    }
    if (!out) throw std::runtime_error("could not write equity");
}

void PerformanceReporter::write_rejections_csv(const BacktestResult& result, std::ostream& out) {
    out << "order_id,timestamp,symbol,reason\n";
    const auto& orders = result.exchange.orders();
    for (const auto& r : orders.rejections()) {
        out << r.id << ',' << r.timestamp << ',' << orders.at(r.id).request.symbol << ','
            << r.reason << '\n';
    }
    if (!out) throw std::runtime_error("could not write rejections");
}
} // namespace tickforge
