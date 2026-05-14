#include "exchange.hpp"

void Exchange::MakeDeposit(std::string username, std::string asset, int amount)
{
    portfolios[username][asset] += amount;
}
void Exchange::PrintUserPortfolios(std::ostream &os)
{

    os << "User Portfolios (in alphabetical order):";
    for (const auto &userPair : portfolios)
    {
        const std::string &user = userPair.first;
        os << "\n"
           << user << "'s Portfolio: ";
        for (const auto &assetPair : userPair.second)
        {

            os << assetPair.second << " " << assetPair.first << ", ";
        }
    }
    os << "\n";
    "User Portfolios (in alphabetical order):\nDolson's Portfolio: 70 ETH, 600 USD, \nNahum's Portfolio: 10 BTC, 4 ETH, 9000 USD, \nOfria's Portfolio: 100 BTC, \n";
}
bool Exchange::MakeWithdrawal(std::string username, std::string asset, int amount)
{
    // MakeWithdrawl: this function has the same parameters as MakeDeposit,
    // but instead of depositing funds in the exchange, the user is removing previously deposited funds.
    // The function returns true if and only if the withdrawal was successful.
    // A withdrawal can only be unsuccessful if there are insufficient assets in a user’s portfolio.

    if (amount <= 0)
        return false;

    // Find user without creating them
    auto uIt = portfolios.find(username);
    if (uIt == portfolios.end())
        return false; // no such user => zero balance

    auto &wallet = uIt->second;

    // Find asset without creating it
    auto aIt = wallet.find(asset);
    if (aIt == wallet.end())
        return false; // no such asset => zero balance

    // Check funds
    if (aIt->second < amount)
        return false; // insufficient

    // Perform withdrawal
    aIt->second -= amount;

    // Remove asset if now zero
    if (aIt->second == 0)
    {
        wallet.erase(aIt);
    }

    // Do NOT erase user if wallet empty (tests expect user line to remain)
    return true;
}
bool Exchange::AddOrder(Order order)
{
    // Basic validation
    if (order.amount <= 0 || order.price <= 0)
        return false;
    if (order.asset == "USD")
        return false;

    // Find user (no phantom creation)
    auto uIt = portfolios.find(order.username);
    if (uIt == portfolios.end())
        return false;
    auto &wallet = uIt->second;

    // ===================== BUY (taker) =====================
    if (order.side == "Buy")
    {
        // Check USD balance without creating keys
        int total_cost = order.price * order.amount;
        auto usdIt = wallet.find("USD");
        int usdBal = (usdIt == wallet.end()) ? 0 : usdIt->second;
        if (usdBal < total_cost)
            return false;

        // Lock full USD up front (any remainder stays locked if we enqueue)
        usdIt->second = usdBal - total_cost;
        if (usdIt->second == 0)
            wallet.erase("USD");

        int remaining = order.amount;
        auto &sellSide = books[order.asset].sell; // lowest price first

        // Match against best sells: lowest ask while ask <= buy price
        while (remaining > 0 && !sellSide.empty())
        {
            auto lvlIt = sellSide.begin(); // best (lowest) ask level
            int bestAsk = lvlIt->first;
            if (bestAsk > order.price)
                break; // too expensive

            auto &queue = lvlIt->second; // std::deque<Order> at this price
            if (queue.empty())
            {
                sellSide.erase(lvlIt);
                continue;
            }

            Order &maker = queue.front(); // FIFO maker
            const Order *key = &maker;    // pointer BEFORE any pop for open_seq erase

            int tradeQty = std::min(remaining, maker.amount);
            int tradePrice = order.price; // taker price rule
            int tradeUSD = tradeQty * tradePrice;

            // Capture names BEFORE modifying/popping maker
            const std::string buyerName = order.username;
            const std::string sellerName = maker.username;

            // Settle
            portfolios[buyerName][order.asset] += tradeQty;
            portfolios[sellerName]["USD"] += tradeUSD;

            // Record filled_orders (taker BUY vs maker SELL)
            Order recBuy = order;
            recBuy.amount = tradeQty;
            recBuy.price = tradePrice;
            Order recSell = maker;
            recSell.amount = tradeQty;
            recSell.price = tradePrice;
            if (buyerName == sellerName)
            {
                // Self-trade: ensure Buy appears before Sell for this user
                auto &vec = filled_orders[buyerName];
                vec.push_back(recBuy);
                vec.push_back(recSell);
            }
            else
            {
                filled_orders[buyerName].push_back(recBuy);
                filled_orders[sellerName].push_back(recSell);
            }

            // Trade history
            Trade trade;
            trade.buyer_username = buyerName;
            trade.seller_username = sellerName;
            trade.asset = order.asset;
            trade.amount = tradeQty;
            trade.price = tradePrice;
            trade_history.push_back(trade);

            // Reduce/open orders
            maker.amount -= tradeQty;
            remaining -= tradeQty;

            // Clean up if maker consumed (also drop its open-seq)
            if (maker.amount == 0)
            {
                queue.pop_front();
                open_seq.erase(key); // remove this OPEN order’s seq
                if (queue.empty())
                    sellSide.erase(lvlIt);
            }
        }

        // Any remainder becomes a maker @ taker price
        if (remaining > 0)
        {
            order.amount = remaining;
            auto &dq = books[order.asset].buy[order.price];
            dq.push_back(order);
            open_seq[&dq.back()] = next_open_seq++; // stamp placement sequence
            // Remaining USD stays locked from the up-front deduction
        }

        return true;
    }

    // ===================== SELL (taker) =====================
    if (order.side == "Sell")
    {
        // Check asset balance without creating keys
        auto aIt = wallet.find(order.asset);
        int have = (aIt == wallet.end()) ? 0 : aIt->second;
        if (have < order.amount)
            return false;

        // Lock full asset up front
        aIt->second = have - order.amount;
        if (aIt->second == 0)
            wallet.erase(order.asset);

        int remaining = order.amount;
        auto &buySide = books[order.asset].buy; // highest price first (greater<>)

        // Match against best buys: highest bid while bid >= sell price
        while (remaining > 0 && !buySide.empty())
        {
            auto lvlIt = buySide.begin(); // best (highest) bid level
            int bestBid = lvlIt->first;
            if (bestBid < order.price)
                break; // not willing to pay enough

            auto &queue = lvlIt->second; // std::deque<Order> at this price
            if (queue.empty())
            {
                buySide.erase(lvlIt);
                continue;
            }

            Order &maker = queue.front(); // FIFO maker
            const Order *key = &maker;    // pointer BEFORE any pop for open_seq erase

            int tradeQty = std::min(remaining, maker.amount);
            int tradePrice = order.price; // taker price rule
            int tradeUSD = tradeQty * tradePrice;

            // Capture names BEFORE modifying/popping maker
            const std::string buyerName = maker.username;
            const std::string sellerName = order.username;

            // Settle
            portfolios[buyerName][order.asset] += tradeQty;
            portfolios[sellerName]["USD"] += tradeUSD;

            // Record filled_orders (taker SELL vs maker BUY)
            Order recSell = order;
            recSell.amount = tradeQty;
            recSell.price = tradePrice;
            Order recBuy = maker;
            recBuy.amount = tradeQty;
            recBuy.price = tradePrice;
            if (buyerName == sellerName)
            {
                // Self-trade: ensure Buy appears before Sell for this user
                auto &vec = filled_orders[buyerName];
                vec.push_back(recBuy);
                vec.push_back(recSell);
            }
            else
            {
                filled_orders[sellerName].push_back(recSell);
                filled_orders[buyerName].push_back(recBuy);
            }

            // Trade history
            Trade trade;
            trade.buyer_username = buyerName;
            trade.seller_username = sellerName;
            trade.asset = order.asset;
            trade.amount = tradeQty;
            trade.price = tradePrice;
            trade_history.push_back(trade);

            // Reduce/open orders
            maker.amount -= tradeQty;
            remaining -= tradeQty;

            // Clean up if maker consumed (also drop its open-seq)
            if (maker.amount == 0)
            {
                queue.pop_front();
                open_seq.erase(key); // remove this OPEN order’s seq
                if (queue.empty())
                    buySide.erase(lvlIt);
            }
        }

        // Any remainder becomes a maker @ taker price
        if (remaining > 0)
        {
            order.amount = remaining;
            auto &dq = books[order.asset].sell[order.price];
            dq.push_back(order);
            open_seq[&dq.back()] = next_open_seq++; // stamp placement sequence
            // Remaining asset stays locked from the up-front deduction
        }

        return true;
    }

    return false; // unknown side
}

void Exchange::PrintUsersOrders(std::ostream &os)
{
    os << "Users Orders (in alphabetical order):\n";

    for (const auto &[username, _] : portfolios)
    {
        // collect pointers to this user's OPEN orders
        std::vector<const Order *> open;
        for (const auto &[asset, book] : books)
        {
            for (const auto &[price, q] : book.buy)
                for (const auto &o : q)
                    if (o.username == username)
                        open.push_back(&o);
            for (const auto &[price, q] : book.sell)
                for (const auto &o : q)
                    if (o.username == username)
                        open.push_back(&o);
        }

        // sort by placement sequence (chronological)
        std::sort(open.begin(), open.end(),
                  [&](const Order *a, const Order *b)
                  {
                      // smaller seq = earlier
                      return open_seq.at(a) < open_seq.at(b);
                  });

        os << username << "'s Open Orders (in chronological order):\n";
        for (const Order *o : open)
            os << *o << '\n';

        os << username << "'s Filled Orders (in chronological order):\n";
        auto fit = filled_orders.find(username);
        if (fit != filled_orders.end())
        {
            for (const auto &fo : fit->second)
                os << fo << '\n';
        }
    }
}

void Exchange::PrintTradeHistory(std::ostream &os)
{
    // Prints a record of each trade (chronologically)
    // that occurred to the provided reference to std::ostream.
    // See test cases for exact formatting.

    // in order to print trade history, i need:
    // buyer, amount of asset bought, asset, seller, price asset bought for in used

    // implement a maped vector, or just a vector of trades
    // that stores trade infor after each trade in addorder
    // maybe add a new class with a structure liek order, but for trades
    // and i can just push back trades into a vector
    os << "Trade History (in chronological order):\n";
    for (const auto &t : trade_history)
    {
        os << t.buyer_username << " Bought "
           << t.amount << " of " << t.asset
           << " From " << t.seller_username
           << " for " << t.price << " USD\n";
    }
}
void Exchange::PrintBidAskSpread(std::ostream &os)
{
    // For each asset (ordered alphabetically), prints the bid ask spread dictated by
    // the open orders to the reference to std::ostream.
    // See test cases for exact formatting.

    // for asset in books
    //
    os << "Asset Bid Ask Spread (in alphabetical order):\n";
    for (const auto &[asset, book] : books)
    {
        int bestBid = books[asset].buy.empty() ? -1 : books[asset].buy.begin()->first;
        int bestAsk = books[asset].sell.empty() ? -1 : books[asset].sell.begin()->first;
        os << asset << ": " << "Highest Open Buy = " << (bestBid == -1 ? "NA" : std::to_string(bestBid)) << " USD and Lowest Open Sell = " << (bestAsk == -1 ? "NA" : std::to_string(bestAsk)) << " USD\n";
    }
}