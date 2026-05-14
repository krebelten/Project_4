#pragma once
#include <iostream>
#include <map>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>

#include "useraccount.hpp"
#include "utility.hpp"

class Exchange
{
  // WRITE YOUR CODE HERE

private:
  std::map<std::string, std::map<std::string, int>> portfolios;
  std::map<std::string, OrderBook> books; // string is asset type, orderbook is teh buy and sell side of said type
  std::map<std::string, std::vector<Order>> filled_orders;
  std::vector<Trade> trade_history;
  long long next_open_seq = 1;                           // global placement counter
  std::unordered_map<const Order *, long long> open_seq; // open order → placement seq

public:
  void MakeDeposit(std::string username, std::string asset,
                   int amount);
  void PrintUserPortfolios(std::ostream &os);
  bool MakeWithdrawal(std::string username, std::string asset,
                      int amount);
  bool AddOrder(Order order);

  void PrintUsersOrders(std::ostream &os);
  void PrintTradeHistory(std::ostream &os);
  void PrintBidAskSpread(std::ostream &os);
};