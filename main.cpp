#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <random>
#include <sstream>
#include <string>
#include <vector>

// ==================== 工具 ====================

static std::string fmtMoney(double v) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(1) << v;
    std::string s = os.str();
    if (s.size() > 2 && s.substr(s.size() - 2) == ".0")
        s.resize(s.size() - 2);
    return s;
}

// ==================== 数据结构 ====================

struct StockBatch {
    int qty;
    int expireDay;     // 最后可卖日（含当天）
    double unitCost;

    StockBatch() : qty(0), expireDay(0), unitCost(0) {}
    StockBatch(int q, int e, double c) : qty(q), expireDay(e), unitCost(c) {}
};

struct Item {
    std::string name;
    double cost;
    double basePrice;
    double price;
    int stock;
    double appeal;
    int shelfLifeDays;
    std::vector<StockBatch> batches;

    Item() : cost(0), basePrice(0), price(0), stock(0),
             appeal(1.0), shelfLifeDays(1) {}
    Item(const std::string& n, double c, double bp, double p,
         int st, double ap, int life)
        : name(n), cost(c), basePrice(bp), price(p),
          stock(st), appeal(ap), shelfLifeDays(life) {}
};

struct BasketLine {
    int itemIndex = -1;
    std::string itemName;
    double listedPrice = 0;
    int expireDay = 0;
    bool nearExpiry = false;
};

struct ItemDecision {
    int itemIndex = -1;
    std::string itemName;
    double listedPrice = 0;
    bool stocked = true;
    bool affordable = true;
    bool nearExpiry = false;
    bool putInBasket = false;
    bool wantsHaggle = false;
};

struct CustomerVisit {
    int customerId = 0;
    double initialBudget = 0;
    double spent = 0;
    std::vector<ItemDecision> decisions;
    std::vector<BasketLine> basket;
};

enum class CheckoutAction { Accept, Reject, Counter };

struct Event {
    enum class Type {
        None,
        CustomerArrived,
        CustomerBrowsed,
        CheckoutRequest,
        CheckoutResolved,
        CustomerLeft,
        DayEnded
    } type = Type::None;

    int customerId = 0;
    double customerInitialBudget = 0;
    double customerRemainingBudget = 0;

    std::string browsingSummary;

    std::vector<BasketLine> basket;
    double originalTotal = 0;
    double offeredTotal = 0;
    double finalTotal = 0;
    bool sold = false;

    double customerSpent = 0;
    int remainingCustomers = 0;
    std::string message;
};

struct WeeklyReport {
    int weekNumber = 0;
    int startDay = 0;
    int endDay = 0;
    double totalRevenue = 0;
    double totalRent = 0;
    double totalPurchaseCost = 0;
    int totalSold = 0;
    int totalCustomers = 0;
    double reputationBefore = 0;
    double reputationAfter = 0;
    int spoiledCount = 0;
    double spoiledCost = 0;
};

struct DaySummary {
    int day = 0;
    bool businessDay = true;
    std::string weatherName;
    double weatherFactor = 1.0;
    std::string eventDesc;
    double supplierDiscount = 1.0;
    std::vector<CustomerVisit> customers;
    double revenue = 0;
    double rent = 0;
    int totalSold = 0;
    double reputationBefore = 0;
    double reputationAfter = 0;
    int spoiledCount = 0;
    double spoiledCost = 0;
    bool hasWeeklyReport = false;
    WeeklyReport weeklyReport;
};

// ==================== 核心逻辑 ====================

class Shop {
public:
    Shop() {
        items_.push_back(Item("土鸡蛋",   0.8,  1.5,  1.8,  5, 1.00, 7));
        items_.push_back(Item("手工挂面", 2.0,  3.5,  4.0,  5, 0.95, 15));
        items_.push_back(Item("野生蜂蜜", 16.0, 30.0, 35.0, 2, 1.20, 90));
        items_.push_back(Item("农家腌菜", 3.0,  6.0,  7.0,  4, 0.90, 30));
        items_.push_back(Item("自酿米酒", 9.0,  16.0, 18.0, 3, 1.05, 20));
        items_.push_back(Item("时令蔬菜", 1.2,  2.5,  3.0,  5, 1.10, 3));

        for (size_t i = 0; i < items_.size(); ++i) {
            Item& it = items_[i];
            if (it.stock > 0) {
                int exp = day_ + it.shelfLifeDays - 1;
                it.batches.push_back(StockBatch(it.stock, exp, it.cost));
            }
        }
    }

    double money() const { return money_; }
    double reputation() const { return reputation_; }
    int day() const { return day_; }
    double rent() const { return rent_; }
    const std::vector<Item>& items() const { return items_; }
    double supplierDiscount() const { return supplierDiscount_; }
    std::string currentEvent() const { return eventDesc_; }
    std::string currentWeather() const { return weatherName_; }
    int todayCustomerCount() const { return totalCustomersToday_; }

    bool isBusinessDay() const {
        int dow = day_ % 7;
        return dow >= 1 && dow <= 5;
    }
    int dayOfWeek() const { int d = day_ % 7; return d == 0 ? 7 : d; }
    int weekNumber() const { return (day_ - 1) / 7 + 1; }
    const char* dayOfWeekName() const {
        static const char* names[] = {"", "周一","周二","周三","周四","周五","周六","周日"};
        return names[dayOfWeek()];
    }

    double unitCost(int index) const {
        if (index < 0 || index >= (int)items_.size()) return 0;
        return items_[index].cost * supplierDiscount_;
    }

    int nearestExpiryDays(int index) const {
        if (index < 0 || index >= (int)items_.size()) return -1;
        const Item& it = items_[index];
        int best = 999999;
        for (size_t i = 0; i < it.batches.size(); ++i) {
            if (it.batches[i].qty > 0 && it.batches[i].expireDay < best)
                best = it.batches[i].expireDay;
        }
        if (best == 999999) return -1;
        return best - day_;
    }

    bool buyItem(int index, int qty) {
        if (isBusinessDay()) return false;
        if (index < 0 || index >= (int)items_.size() || qty <= 0) return false;
        double total = unitCost(index) * qty;
        if (money_ < total) return false;

        money_ -= total;
        Item& it = items_[index];
        int exp = day_ + it.shelfLifeDays - 1;
        it.batches.push_back(StockBatch(qty, exp, unitCost(index)));
        it.stock += qty;
        weekPurchaseCost_ += total;
        return true;
    }

    bool setPrice(int index, double price) {
        if (index < 0 || index >= (int)items_.size() || price <= 0) return false;
        items_[index].price = price;
        return true;
    }

    // 跳至指定星期几（1=周一 ... 7=周日）。
    // 跳过期间照扣租金并处理过期；遇到周日会停下交给主循环出周报。
    int skipToDay(int targetDayOfWeek) {
        if (targetDayOfWeek < 1 || targetDayOfWeek > 7) return 0;
        if (dayOfWeek() == targetDayOfWeek) return 0;

        int skipped = 0;
        while (dayOfWeek() != targetDayOfWeek) {
            if (day_ % 7 == 0) break; // 到达周日，交给主循环自动周报
            money_ -= rent_;
            weekRent_ += rent_;
            processExpiryForDay(day_);
            day_++;
            skipped++;
        }
        return skipped;
    }

    void startDay();
    Event advance();
    Event respondCheckout(CheckoutAction action, double counterTotal = 0);
    DaySummary finishDay();

    std::string serialize() const;
    bool deserialize(const std::string& data);

private:
    std::vector<Item> items_;
    double money_ = 300.0;
    double reputation_ = 50.0;
    int day_ = 1;
    double rent_ = 5.0;

    std::string weatherName_ = "晴";
    double weatherFactor_ = 1.0;
    std::string eventDesc_;
    double supplierDiscount_ = 1.0;
    int boostItem_ = -1;
    double boostFactor_ = 1.0;

    enum class Phase {
        NotStarted,
        WaitingForCustomer,
        AwaitingCheckout,
        DayEnded
    };
    Phase phase_ = Phase::NotStarted;
    int customersRemaining_ = 0;
    int totalCustomersToday_ = 0;

    struct ActiveCustomer {
        int id = 0;
        double initialBudget = 0;
        double budget = 0;
        double spent = 0;
        std::vector<ItemDecision> decisions;
        std::vector<BasketLine> basket;
        double originalTotal = 0;
        double offeredTotal = 0;
        int pendingCheckoutDay = 0;
    };
    ActiveCustomer active_;

    std::vector<CustomerVisit> dayCustomers_;
    double dayRevenue_ = 0;
    int daySold_ = 0;
    double dayReputationBefore_ = 0;
    int daySpoiledCount_ = 0;
    double daySpoiledCost_ = 0;

    double weekRevenue_ = 0;
    double weekRent_ = 0;
    double weekPurchaseCost_ = 0;
    int weekSold_ = 0;
    int weekCustomers_ = 0;
    double weekReputationStart_ = 50.0;
    int weekSpoiledCount_ = 0;
    double weekSpoiledCost_ = 0;

    std::mt19937 rng_{std::random_device{}()};

    double rnd(double lo, double hi) {
        return std::uniform_real_distribution<double>(lo, hi)(rng_);
    }
    int rndInt(int lo, int hi) {
        return std::uniform_int_distribution<int>(lo, hi)(rng_);
    }

    int takeOneStock(int itemIndex);
    void returnOneStock(int itemIndex, int expireDay, double unitCost);
    void processExpiryForDay(int currentDay);
    std::vector<int> generateItemQueue();
    void recordSaleBatch(int itemIndex, int expireDay, double price);
    Event makeDayEndedEvent();
};

int Shop::takeOneStock(int itemIndex) {
    Item& it = items_[itemIndex];
    int best = -1;
    int bestExp = 999999;
    for (size_t i = 0; i < it.batches.size(); ++i) {
        if (it.batches[i].qty > 0 && it.batches[i].expireDay < bestExp) {
            bestExp = it.batches[i].expireDay;
            best = (int)i;
        }
    }
    if (best < 0) return -1;

    it.batches[best].qty--;
    it.stock--;
    int exp = it.batches[best].expireDay;
    if (it.batches[best].qty == 0)
        it.batches.erase(it.batches.begin() + best);
    return exp;
}

void Shop::returnOneStock(int itemIndex, int expireDay, double unitCost) {
    Item& it = items_[itemIndex];
    for (size_t i = 0; i < it.batches.size(); ++i) {
        if (it.batches[i].expireDay == expireDay
            && std::fabs(it.batches[i].unitCost - unitCost) < 1e-6) {
            it.batches[i].qty++;
            it.stock++;
            return;
        }
    }
    it.batches.push_back(StockBatch(1, expireDay, unitCost));
    it.stock++;
}

void Shop::processExpiryForDay(int currentDay) {
    for (size_t i = 0; i < items_.size(); ++i) {
        Item& it = items_[i];
        for (size_t b = 0; b < it.batches.size();) {
            if (it.batches[b].expireDay <= currentDay) {
                int lostQty = it.batches[b].qty;
                double lostCost = lostQty * it.batches[b].unitCost;
                it.stock -= lostQty;
                daySpoiledCount_ += lostQty;
                daySpoiledCost_ += lostCost;
                weekSpoiledCount_ += lostQty;
                weekSpoiledCost_ += lostCost;
                it.batches.erase(it.batches.begin() + b);
            } else {
                b++;
            }
        }
    }
}

void Shop::startDay() {
    phase_ = Phase::NotStarted;
    customersRemaining_ = 0;
    totalCustomersToday_ = 0;
    dayRevenue_ = 0;
    daySold_ = 0;
    daySpoiledCount_ = 0;
    daySpoiledCost_ = 0;
    dayCustomers_.clear();
    eventDesc_.clear();
    supplierDiscount_ = 1.0;
    boostItem_ = -1;
    boostFactor_ = 1.0;
    dayReputationBefore_ = reputation_;

    if (day_ % 7 == 1) weekReputationStart_ = reputation_;

    if (!isBusinessDay()) {
        weatherName_ = "休市";
        weatherFactor_ = 1.0;
        if (rndInt(0, 99) < 15) {
            supplierDiscount_ = 0.8;
            eventDesc_ = "供货商促销，今天进货八折";
        }
        return;
    }

    int w = rndInt(0, 99);
    if (w < 55) { weatherName_ = "晴"; weatherFactor_ = 1.10; }
    else if (w < 80) { weatherName_ = "多云"; weatherFactor_ = 1.00; }
    else if (w < 93) { weatherName_ = "小雨"; weatherFactor_ = 0.65; }
    else { weatherName_ = "大雨"; weatherFactor_ = 0.40; }

    int e = rndInt(0, 99);
    if (e < 8) {
        boostItem_ = rndInt(0, (int)items_.size() - 1);
        boostFactor_ = 2.0;
        eventDesc_ = "有人替「" + items_[boostItem_].name + "」做了宣传";
    } else if (e < 14) {
        weatherFactor_ *= 0.7;
        eventDesc_ = "邻村有庙会，客源被分走一些";
    }

    int base = (int)std::round(6 + reputation_ / 8.0);
    totalCustomersToday_ = std::max(1, (int)std::round(base * weatherFactor_));
    totalCustomersToday_ = std::max(1, totalCustomersToday_ + rndInt(-2, 2));
    customersRemaining_ = totalCustomersToday_;
    phase_ = Phase::WaitingForCustomer;
}

std::vector<int> Shop::generateItemQueue() {
    std::vector<int> avail;
    for (int i = 0; i < (int)items_.size(); ++i)
        if (items_[i].stock > 0) avail.push_back(i);
    std::shuffle(avail.begin(), avail.end(), rng_);
    int n = std::min<int>((int)avail.size(), rndInt(2, 4));
    avail.resize(n);
    return avail;
}

void Shop::recordSaleBatch(int itemIndex, int expireDay, double price) {
    (void)itemIndex;
    (void)expireDay;
    money_ += price;
    dayRevenue_ += price;
    daySold_++;
    weekSold_++;
}

Event Shop::makeDayEndedEvent() {
    Event ev;
    ev.type = Event::Type::DayEnded;
    ev.message = "今天的顾客都走了";
    return ev;
}

Event Shop::advance() {
    if (!isBusinessDay()) {
        phase_ = Phase::DayEnded;
        Event ev;
        ev.type = Event::Type::DayEnded;
        ev.message = "今天休市";
        return ev;
    }

    if (phase_ == Phase::NotStarted) startDay();
    if (phase_ == Phase::DayEnded) return makeDayEndedEvent();

    if (phase_ == Phase::WaitingForCustomer) {
        if (customersRemaining_ <= 0) {
            phase_ = Phase::DayEnded;
            return makeDayEndedEvent();
        }

        active_ = ActiveCustomer();
        active_.id = totalCustomersToday_ - customersRemaining_ + 1;
        active_.initialBudget = rnd(20.0, 90.0);
        active_.budget = active_.initialBudget;
        customersRemaining_--;
        weekCustomers_++;
        phase_ = Phase::AwaitingCheckout;

        Event ev;
        ev.type = Event::Type::CustomerArrived;
        ev.customerId = active_.id;
        ev.customerInitialBudget = active_.initialBudget;
        ev.customerRemainingBudget = active_.budget;
        ev.remainingCustomers = customersRemaining_;
        ev.message = "顾客#" + std::to_string(active_.id)
                     + " 进店了 (预算 " + fmtMoney(active_.initialBudget) + " 元)";
        return ev;
    }

    if (phase_ == Phase::AwaitingCheckout && active_.basket.empty()
        && active_.decisions.empty()) {
        std::vector<int> queue = generateItemQueue();

        for (size_t q = 0; q < queue.size(); ++q) {
            int itemIdx = queue[q];
            Item& it = items_[itemIdx];

            ItemDecision d;
            d.itemIndex = itemIdx;
            d.itemName = it.name;
            d.listedPrice = it.price;

            if (it.stock <= 0) {
                d.stocked = false;
                active_.decisions.push_back(d);
                continue;
            }
            d.stocked = true;

            int expDays = nearestExpiryDays(itemIdx);
            d.nearExpiry = (expDays <= 1);
            double freshnessFactor = d.nearExpiry ? 0.75 : 1.0;

            double maxAffordable = active_.budget - active_.originalTotal;
            if (it.price > maxAffordable) {
                d.affordable = false;
                active_.decisions.push_back(d);
                continue;
            }
            d.affordable = true;

            double ratio = it.price / it.basePrice;
            double acceptRatio = 0.9 * freshnessFactor;
            double haggleRatio = 1.15 * freshnessFactor;

            if (ratio <= acceptRatio) {
                d.putInBasket = true;
            } else if (ratio <= haggleRatio) {
                d.putInBasket = true;
                d.wantsHaggle = true;
            } else {
                d.putInBasket = false;
            }

            if (d.putInBasket) {
                int expDay = takeOneStock(itemIdx);
                if (expDay < 0) {
                    d.putInBasket = false;
                    active_.decisions.push_back(d);
                    continue;
                }
                BasketLine line;
                line.itemIndex = itemIdx;
                line.itemName = it.name;
                line.listedPrice = it.price;
                line.expireDay = expDay;
                line.nearExpiry = d.nearExpiry;
                active_.basket.push_back(line);
                active_.originalTotal += it.price;
            }
            active_.decisions.push_back(d);
        }

        double haggleDiscount = 1.0;
        bool anyHaggle = false;
        for (size_t i = 0; i < active_.decisions.size(); ++i) {
            if (active_.decisions[i].wantsHaggle) anyHaggle = true;
        }
        if (anyHaggle) haggleDiscount = rnd(0.86, 0.94);
        else haggleDiscount = rnd(0.97, 1.0);

        active_.offeredTotal = std::min(active_.originalTotal,
                                        active_.originalTotal * haggleDiscount);
        active_.offeredTotal = std::min(active_.offeredTotal, active_.budget);
        active_.pendingCheckoutDay = day_;

        std::ostringstream os;
        int putCount = (int)active_.basket.size();
        int rejectCount = 0;
        for (size_t i = 0; i < active_.decisions.size(); ++i)
            if (!active_.decisions[i].putInBasket) rejectCount++;

        os << "顾客#" << active_.id << " 逛完货架：";
        if (putCount == 0) {
            os << "什么都没拿";
        } else {
            os << "拿了 " << putCount << " 件（";
            for (size_t i = 0; i < active_.basket.size(); ++i) {
                if (i) os << "、";
                os << active_.basket[i].itemName;
                if (active_.basket[i].nearExpiry) os << "[临期]";
            }
            os << "），原价 " << fmtMoney(active_.originalTotal) << " 元";
        }
        if (rejectCount > 0) os << "，放下 " << rejectCount << " 件";

        Event ev;
        ev.type = Event::Type::CustomerBrowsed;
        ev.customerId = active_.id;
        ev.customerInitialBudget = active_.initialBudget;
        ev.customerRemainingBudget = active_.budget;
        ev.browsingSummary = os.str();
        ev.basket = active_.basket;
        ev.originalTotal = active_.originalTotal;
        ev.offeredTotal = active_.offeredTotal;
        ev.message = os.str();
        return ev;
    }

    if (phase_ == Phase::AwaitingCheckout && !active_.basket.empty()) {
        Event ev;
        ev.type = Event::Type::CheckoutRequest;
        ev.customerId = active_.id;
        ev.customerInitialBudget = active_.initialBudget;
        ev.customerRemainingBudget = active_.budget;
        ev.basket = active_.basket;
        ev.originalTotal = active_.originalTotal;
        ev.offeredTotal = active_.offeredTotal;
        ev.message = "顾客到柜台结账：原价 " + fmtMoney(active_.originalTotal)
                     + " 元，愿意出 " + fmtMoney(active_.offeredTotal) + " 元";
        return ev;
    }

    CustomerVisit cv;
    cv.customerId = active_.id;
    cv.initialBudget = active_.initialBudget;
    cv.spent = 0;
    cv.decisions = active_.decisions;

    Event ev;
    ev.type = Event::Type::CustomerLeft;
    ev.customerId = active_.id;
    ev.customerSpent = 0;
    ev.remainingCustomers = customersRemaining_;
    ev.message = "顾客#" + std::to_string(active_.id) + " 空手离开了";
    phase_ = Phase::WaitingForCustomer;
    return ev;
}

Event Shop::respondCheckout(CheckoutAction action, double counterTotal) {
    if (phase_ != Phase::AwaitingCheckout || active_.basket.empty())
        return Event();

    double original = active_.originalTotal;
    double offered = active_.offeredTotal;
    double finalTotal = 0;
    bool sold = false;

    switch (action) {
        case CheckoutAction::Accept:
            finalTotal = offered;
            sold = true;
            break;
        case CheckoutAction::Reject:
            if (rnd(0.0, 1.0) < 0.25) {
                finalTotal = original;
                sold = true;
            }
            break;
        case CheckoutAction::Counter:
            if (counterTotal > 0
                && counterTotal >= offered
                && counterTotal <= original
                && counterTotal <= active_.budget) {
                finalTotal = counterTotal;
                sold = true;
            }
            break;
    }

    if (sold) {
        for (size_t i = 0; i < active_.basket.size(); ++i) {
            const BasketLine& line = active_.basket[i];
            double unitPrice = finalTotal / active_.basket.size();
            recordSaleBatch(line.itemIndex, line.expireDay, unitPrice);
        }
        active_.spent += finalTotal;
        active_.budget -= finalTotal;
    } else {
        for (size_t i = 0; i < active_.basket.size(); ++i) {
            const BasketLine& line = active_.basket[i];
            returnOneStock(line.itemIndex, line.expireDay,
                           items_[line.itemIndex].cost);
        }
        finalTotal = 0;
    }

    CustomerVisit cv;
    cv.customerId = active_.id;
    cv.initialBudget = active_.initialBudget;
    cv.spent = sold ? finalTotal : 0;
    cv.decisions = active_.decisions;
    cv.basket = active_.basket;
    dayCustomers_.push_back(cv);

    Event ev;
    ev.type = Event::Type::CheckoutResolved;
    ev.customerId = active_.id;
    ev.originalTotal = original;
    ev.offeredTotal = offered;
    ev.finalTotal = finalTotal;
    ev.sold = sold;
    ev.customerSpent = sold ? finalTotal : 0;
    ev.remainingCustomers = customersRemaining_;
    ev.message = sold
        ? ("整单成交！实收 " + fmtMoney(finalTotal) + " 元")
        : "顾客没接受这个价，整单不买了";

    phase_ = Phase::WaitingForCustomer;
    return ev;
}

DaySummary Shop::finishDay() {
    DaySummary s;
    s.day = day_;
    s.businessDay = isBusinessDay();
    s.weatherName = weatherName_;
    s.weatherFactor = weatherFactor_;
    s.eventDesc = eventDesc_;
    s.supplierDiscount = supplierDiscount_;
    s.customers = dayCustomers_;
    s.revenue = dayRevenue_;
    s.rent = rent_;
    s.totalSold = daySold_;
    s.reputationBefore = dayReputationBefore_;

    money_ -= rent_;
    weekRent_ += rent_;
    weekRevenue_ += dayRevenue_;

    if (isBusinessDay() && !dayCustomers_.empty()) {
        double soldRatio = (double)daySold_ / (dayCustomers_.size() * 1.5);
        reputation_ += (soldRatio - 0.35) * 6.0;
        int out = 0;
        for (const auto& it : items_) if (it.stock == 0) out++;
        reputation_ -= out * 0.8;
        reputation_ = std::max(0.0, std::min(100.0, reputation_));
    }
    s.reputationAfter = reputation_;

    processExpiryForDay(day_);
    s.spoiledCount = daySpoiledCount_;
    s.spoiledCost = daySpoiledCost_;

    if (day_ % 7 == 0) {
        s.hasWeeklyReport = true;
        s.weeklyReport.weekNumber = weekNumber();
        s.weeklyReport.startDay = day_ - 6;
        s.weeklyReport.endDay = day_;
        s.weeklyReport.totalRevenue = weekRevenue_;
        s.weeklyReport.totalRent = weekRent_;
        s.weeklyReport.totalPurchaseCost = weekPurchaseCost_;
        s.weeklyReport.totalSold = weekSold_;
        s.weeklyReport.totalCustomers = weekCustomers_;
        s.weeklyReport.reputationBefore = weekReputationStart_;
        s.weeklyReport.reputationAfter = reputation_;
        s.weeklyReport.spoiledCount = weekSpoiledCount_;
        s.weeklyReport.spoiledCost = weekSpoiledCost_;

        weekRevenue_ = 0;
        weekRent_ = 0;
        weekPurchaseCost_ = 0;
        weekSold_ = 0;
        weekCustomers_ = 0;
        weekSpoiledCount_ = 0;
        weekSpoiledCost_ = 0;
    }

    day_++;
    phase_ = Phase::NotStarted;
    return s;
}

std::string Shop::serialize() const {
    std::ostringstream os;
    os << money_ << " " << reputation_ << " " << day_ << " " << rent_ << "\n";
    os << items_.size() << "\n";
    for (const auto& it : items_) {
        os << it.name << " " << it.cost << " " << it.basePrice << " "
           << it.price << " " << it.stock << " " << it.appeal << " "
           << it.shelfLifeDays << " " << it.batches.size();
        for (size_t b = 0; b < it.batches.size(); ++b) {
            os << " " << it.batches[b].qty << " "
               << it.batches[b].expireDay << " "
               << it.batches[b].unitCost;
        }
        os << "\n";
    }
    os << weekRevenue_ << " " << weekRent_ << " " << weekPurchaseCost_ << " "
       << weekSold_ << " " << weekCustomers_ << " " << weekReputationStart_ << " "
       << weekSpoiledCount_ << " " << weekSpoiledCost_ << "\n";
    return os.str();
}

bool Shop::deserialize(const std::string& data) {
    std::istringstream is(data);
    Shop tmp;
    if (!(is >> tmp.money_ >> tmp.reputation_ >> tmp.day_ >> tmp.rent_))
        return false;
    size_t n;
    if (!(is >> n)) return false;
    tmp.items_.clear();
    for (size_t i = 0; i < n; ++i) {
        Item it;
        size_t bn;
        if (!(is >> it.name >> it.cost >> it.basePrice >> it.price
              >> it.stock >> it.appeal >> it.shelfLifeDays >> bn))
            return false;
        for (size_t b = 0; b < bn; ++b) {
            StockBatch sb;
            if (!(is >> sb.qty >> sb.expireDay >> sb.unitCost)) return false;
            it.batches.push_back(sb);
        }
        tmp.items_.push_back(it);
    }
    if (!(is >> tmp.weekRevenue_ >> tmp.weekRent_ >> tmp.weekPurchaseCost_
          >> tmp.weekSold_ >> tmp.weekCustomers_ >> tmp.weekReputationStart_
          >> tmp.weekSpoiledCount_ >> tmp.weekSpoiledCost_))
        return false;
    *this = tmp;
    return true;
}

// ==================== 控制台展示层 ====================

namespace console {

static void printShop(const Shop& s) {
    std::cout << "\n==================================================\n";
    std::cout << "  第 " << s.day() << " 天 (" << s.dayOfWeekName()
              << ")   现金 " << std::fixed << std::setprecision(1) << s.money()
              << " 元   口碑 " << std::setprecision(0) << s.reputation() << "/100\n";
    std::cout << "  天气: " << s.currentWeather();
    if (s.isBusinessDay())
        std::cout << "   今日预计顾客: " << s.todayCustomerCount() << " 人";
    if (!s.currentEvent().empty())
        std::cout << "   [" << s.currentEvent() << "]";
    std::cout << "\n--------------------------------------------------\n";
    std::cout << "  #  商品        进价   售价   库存  心理价  临期\n";
    for (size_t i = 0; i < s.items().size(); ++i) {
        const auto& it = s.items()[i];
        std::cout << "  " << (i + 1) << "  " << std::left << std::setw(10)
                  << it.name << std::right << std::setw(5)
                  << std::setprecision(1) << s.unitCost((int)i)
                  << std::setw(7) << it.price << std::setw(7) << it.stock
                  << std::setw(7) << it.basePrice;
        int ed = s.nearestExpiryDays((int)i);
        if (ed >= 0) std::cout << std::setw(6) << ed << "天";
        if (it.stock == 0) std::cout << " [缺货]";
        else if (ed >= 0 && ed <= 1) std::cout << " [临期]";
        std::cout << "\n";
    }
    std::cout << "==================================================\n";
}

static void printEvent(const Event& ev) {
    std::cout << "  >> " << ev.message << "\n";
    if (ev.type == Event::Type::CheckoutRequest) {
        std::cout << "  结账清单：\n";
        for (size_t i = 0; i < ev.basket.size(); ++i) {
            const auto& b = ev.basket[i];
            std::cout << "    - " << b.itemName << "  " << fmtMoney(b.listedPrice)
                      << " 元";
            if (b.nearExpiry) std::cout << " [临期]";
            std::cout << "\n";
        }
        std::cout << "    原价合计: " << fmtMoney(ev.originalTotal) << " 元\n";
        std::cout << "    顾客出价: " << fmtMoney(ev.offeredTotal) << " 元\n";
    }
}

static void printWeeklyReport(const WeeklyReport& w) {
    std::cout << "\n********** 第 " << w.weekNumber << " 周结算 **********\n";
    std::cout << "  时间: 第 " << w.startDay << " 天 ~ 第 " << w.endDay << " 天\n";
    std::cout << "  总营业额:   " << std::fixed << std::setprecision(1) << w.totalRevenue << " 元\n";
    std::cout << "  总进货成本: " << w.totalPurchaseCost << " 元\n";
    std::cout << "  总租金:     " << w.totalRent << " 元\n";
    std::cout << "  过期损耗:   " << w.spoiledCount << " 件，成本 "
              << w.spoiledCost << " 元\n";
    std::cout << "  净利润:     " << (w.totalRevenue - w.totalPurchaseCost - w.totalRent - w.spoiledCost) << " 元\n";
    std::cout << "  总销量: " << w.totalSold << " 件   总客流: "
              << w.totalCustomers << " 人\n";
    std::cout << "  口碑: " << std::setprecision(0) << w.reputationBefore
              << " → " << w.reputationAfter << "\n";
    std::cout << "*********************************************\n";
}

static void printDaySummary(const DaySummary& s) {
    std::cout << "\n\n========== 第 " << s.day << " 天结算 ==========\n";
    if (!s.businessDay) {
        std::cout << "  休市日\n";
    } else {
        std::cout << "  顾客: " << s.customers.size()
                  << "   卖出: " << s.totalSold << " 件   营业额: "
                  << std::fixed << std::setprecision(1) << s.revenue << " 元\n";
    }
    std::cout << "  租金: -" << s.rent << " 元\n";
    if (s.spoiledCount > 0)
        std::cout << "  过期损耗: " << s.spoiledCount << " 件，成本 "
                  << s.spoiledCost << " 元\n";
    std::cout << "  口碑: " << std::setprecision(0) << s.reputationBefore
              << " → " << s.reputationAfter << "\n";
    std::cout << "==================================================\n";
}

static int readInt(const std::string& prompt) {
    while (true) {
        std::cout << prompt;
        int v;
        if (std::cin >> v) {
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            return v;
        }
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "  输入无效。\n";
    }
}

static double readDouble(const std::string& prompt) {
    while (true) {
        std::cout << prompt;
        double v;
        if (std::cin >> v) {
            std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
            return v;
        }
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        std::cout << "  输入无效。\n";
    }
}

} // namespace console

// ==================== 主循环 ====================

int main() {
    std::cout << "========== 乡下小店 · 模拟经营 ==========\n";
    std::cout << "周一~周五营业，周六进货，周日自动周报；商品有保质期。\n";

    Shop shop;

    {
        std::ifstream f("shop_save.txt");
        if (f.good()) {
            std::ostringstream ss;
            ss << f.rdbuf();
            std::cout << "发现存档，读取？(1=读取 0=新游戏): ";
            int c = console::readInt("");
            if (c == 1 && shop.deserialize(ss.str()))
                std::cout << "  已读取存档。\n";
        }
    }

    bool running = true;
    while (running) {
        if (shop.day() % 7 == 0) {
            DaySummary summary = shop.finishDay();
            if (summary.hasWeeklyReport)
                console::printWeeklyReport(summary.weeklyReport);
            if (shop.money() < 0) {
                std::cout << "\n  现金为负，生意做不下去了……\n";
                running = false;
                break;
            }
            std::cout << "\n  [周日已自动跳过，回车进入下一周]";
            std::cin.get();
            continue;
        }

        shop.startDay();
        console::printShop(shop);

        bool dayOver = false;
        bool businessMenuDone = false;
        bool jumpedToSunday = false;

        while (!dayOver && running) {
            if (shop.isBusinessDay()) {
                if (!businessMenuDone) {
                    std::cout << "\n  今日安排：\n";
                    std::cout << "  1) 开门营业\n";
                    std::cout << "  2) 跳至指定星期几（跳过期间照交租金、处理过期）\n";
                    std::cout << "  3) 存档\n";
                    std::cout << "  4) 退出\n";
                    int c = console::readInt("  选择: ");
                    if (c == 1) {
                        businessMenuDone = true;
                    } else if (c == 2) {
                        int target = console::readInt("  跳至星期几 (1=周一 ... 7=周日, 0取消): ");
                        if (target >= 1 && target <= 7) {
                            int skipped = shop.skipToDay(target);
                            double rentTotal = skipped * shop.rent();
                            std::cout << "  跳过了 " << skipped << " 天，照交租金 "
                                      << fmtMoney(rentTotal) << " 元。\n";
                            if (shop.day() % 7 == 0) {
                                jumpedToSunday = true;
                                dayOver = true;
                                break;
                            }
                            shop.startDay();
                            console::printShop(shop);
                        }
                        continue;
                    } else if (c == 3) {
                        std::ofstream f("shop_save.txt");
                        f << shop.serialize();
                        std::cout << "  已存档。\n";
                        continue;
                    } else if (c == 4) {
                        running = false;
                        dayOver = true;
                        break;
                    } else {
                        std::cout << "  无效选项。\n";
                        continue;
                    }
                }

                Event ev = shop.advance();
                if (ev.type == Event::Type::DayEnded) {
                    console::printEvent(ev);
                    dayOver = true;
                    break;
                }
                console::printEvent(ev);

                if (ev.type == Event::Type::CheckoutRequest) {
                    std::cout << "  1) 接受整单价 " << fmtMoney(ev.offeredTotal) << " 元\n";
                    std::cout << "  2) 拒绝，坚持原价 " << fmtMoney(ev.originalTotal) << " 元\n";
                    std::cout << "  3) 反报整单总价\n";
                    int c = console::readInt("  选择: ");
                    if (c == 1) {
                        Event r = shop.respondCheckout(CheckoutAction::Accept);
                        console::printEvent(r);
                    } else if (c == 2) {
                        Event r = shop.respondCheckout(CheckoutAction::Reject);
                        console::printEvent(r);
                    } else {
                        double p = console::readDouble("  你的报价: ");
                        Event r = shop.respondCheckout(CheckoutAction::Counter, p);
                        console::printEvent(r);
                    }
                    std::cout << "  [回车继续]";
                    std::cin.get();
                } else if (ev.type == Event::Type::CustomerBrowsed
                           || ev.type == Event::Type::CustomerLeft) {
                    std::cout << "  [回车继续]";
                    std::cin.get();
                }
            } else {
                std::cout << "\n  周六休市，可以进货/调价\n";
                std::cout << "  1) 进货   2) 调整价格   3) 结束今天   4) 存档   5) 退出\n";
                int c = console::readInt("  选择: ");
                switch (c) {
                    case 1: {
                        int id = console::readInt("  商品编号(0返回): ");
                        if (id >= 1 && id <= (int)shop.items().size()) {
                            double uc = shop.unitCost(id - 1);
                            int maxBuy = (int)(shop.money() / uc);
                            std::cout << "  单价 " << fmtMoney(uc)
                                      << " 元，保质期 "
                                      << shop.items()[id - 1].shelfLifeDays
                                      << " 天，最多可进 " << maxBuy << " 个\n";
                            int qty = console::readInt("  数量: ");
                            if (shop.buyItem(id - 1, qty))
                                std::cout << "  已进货 " << qty << " 个。\n";
                            else
                                std::cout << "  钱不够或数量无效。\n";
                        }
                        break;
                    }
                    case 2: {
                        int id = console::readInt("  商品编号(0返回): ");
                        if (id >= 1 && id <= (int)shop.items().size()) {
                            const auto& it = shop.items()[id - 1];
                            std::cout << "  " << it.name
                                      << " 进价 " << fmtMoney(shop.unitCost(id - 1))
                                      << "，心理价 " << fmtMoney(it.basePrice)
                                      << "，当前售价 " << fmtMoney(it.price) << "\n";
                            double p = console::readDouble("  新售价: ");
                            if (shop.setPrice(id - 1, p))
                                std::cout << "  已改价为 " << fmtMoney(p) << " 元。\n";
                            else
                                std::cout << "  价格无效。\n";
                        }
                        break;
                    }
                    case 3: dayOver = true; break;
                    case 4: {
                        std::ofstream f("shop_save.txt");
                        f << shop.serialize();
                        std::cout << "  已存档。\n";
                        break;
                    }
                    case 5: running = false; dayOver = true; break;
                    default: std::cout << "  无效。\n";
                }
            }

            if (shop.money() < 0) {
                std::cout << "\n  现金为负，生意做不下去了……\n";
                running = false;
                dayOver = true;
            }
        }

        if (!running) break;
        if (jumpedToSunday) continue;

        DaySummary summary = shop.finishDay();
        console::printDaySummary(summary);

        if (running) {
            std::cout << "\n  [回车继续下一天]";
            std::cin.get();
        }
    }

    std::cout << "\n  结束于第 " << shop.day() << " 天，现金 "
              << std::fixed << std::setprecision(1) << shop.money() << " 元。\n";
    return 0;
}
