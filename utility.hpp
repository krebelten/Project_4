#pragma once
#include <iostream>
#include <string>
#include <map>
#include <deque>

class Order
{

public:
  std::string username;
  std::string side; // Can be "Buy" or "Sell"
  std::string asset;
  int amount;
  int price;

  bool operator==(const Order &other) const;
  // Allows for testing if two orders are equal
};

std::ostream &operator<<(std::ostream &os, const Order &order);
// Allows orders to be written to a stream

class Trade
{
public:
  std::string buyer_username;
  std::string seller_username;
  std::string asset;
  int amount;
  int price;
};

struct OrderBook
{
  std::map<int, std::deque<Order>, std::greater<int>> buy; // BUY side (high→low)
  std::map<int, std::deque<Order>> sell;                   // SELL side (low→high)
};