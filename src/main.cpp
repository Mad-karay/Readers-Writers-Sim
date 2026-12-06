#include <atomic>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "rang.hpp"

const int STEP_DELAY_MS = 1100;
const int THINK_MIN = 2000, THINK_MAX = 5000;
const int ACCESS_MIN = 10000, ACCESS_MAX = 15000;

std::mutex lock;
std::condition_variable okToRead;
std::condition_variable okToWrite;

std::atomic<int> AR{0}, WR{0}, AW{0}, WW{0};

int database = 0;

using Clock = std::chrono::steady_clock;
const Clock::time_point t0 = Clock::now();
std::atomic<bool> running{true};
std::mutex printMutex;

struct Me { std::string name; bool writer; };
enum Kind { Plain, Wait, Access };

void sleepFor(int ms) {
    while (ms > 0 && running) {
        int s = ms < 50 ? ms : 50;
        std::this_thread::sleep_for(std::chrono::milliseconds(s));
        ms -= s;
    }
}

int randInt(int lo, int hi) {
    thread_local std::mt19937 rng{std::random_device{}()};
    return std::uniform_int_distribution<int>(lo, hi)(rng);
}

void say(const Me& me, Kind kind, const std::string& msg) {
    {
        std::lock_guard<std::mutex> g(printMutex);
        double t = std::chrono::duration<double>(Clock::now() - t0).count();

        std::cout << std::fixed << std::setprecision(2) << std::right << "[" << std::setw(6) << t << "s] "
                  << (me.writer ? rang::fg::red : rang::fg::green) << std::left
                  << std::setw(3) << me.name << rang::style::reset << " | ";

        if (kind == Wait)        std::cout << rang::fg::yellow;
        else if (kind == Access) std::cout << rang::style::bold << (me.writer ? rang::fg::red : rang::fg::green);
        std::cout << std::setw(66) << msg << rang::style::reset;

        std::cout << " | AR=" << AR << " WR=" << WR << " AW=" << AW << " WW=" << WW << "\n";
        std::cout.flush();
    }
    sleepFor(STEP_DELAY_MS);
}

void Reader(const Me& me) {
    std::unique_lock<std::mutex> l(lock, std::defer_lock);

    l.lock();
    say(me, Plain, "lock.Acquire()");
    while ((AW + WW) > 0) {
        WR++;
        say(me, Wait, "(AW + WW) = " + std::to_string(AW + WW) +
                      " > 0, not safe.  WR++, okToRead.wait(&lock)  ZZZ");
        okToRead.wait(l);
        WR--;
        say(me, Wait, "woke up, lock re-acquired.  WR--, re-check (AW + WW) > 0");
    }
    AR++;
    say(me, Plain, "(AW + WW) == 0, safe to read.  AR++");
    l.unlock();
    say(me, Plain, "lock.Release()");

    say(me, Access, ">>> AccessDatabase(ReadOnly) START, reading database = " + std::to_string(database));
    sleepFor(randInt(ACCESS_MIN, ACCESS_MAX));
    say(me, Access, "<<< AccessDatabase(ReadOnly) DONE");

    l.lock();
    say(me, Plain, "lock.Acquire()");
    AR--;
    say(me, Plain, "AR--");
    if (AR == 0 && WW > 0) {
        say(me, Plain, "AR == 0 && WW > 0  ->  okToWrite.signal()");
        okToWrite.notify_one();
    } else {
        say(me, Plain, "no signal (AR=" + std::to_string(AR) + ", WW=" + std::to_string(WW) + ")");
    }
    l.unlock();
    say(me, Plain, "lock.Release()");
}

void Writer(const Me& me) {
    std::unique_lock<std::mutex> l(lock, std::defer_lock);

    l.lock();
    say(me, Plain, "lock.Acquire()");
    while ((AW + AR) > 0) {
        WW++;
        say(me, Wait, "(AW + AR) = " + std::to_string(AW + AR) +
                      " > 0, not safe.  WW++, okToWrite.wait(&lock)  ZZZ");
        okToWrite.wait(l);
        WW--;
        say(me, Wait, "woke up, lock re-acquired.  WW--, re-check (AW + AR) > 0");
    }
    AW++;
    say(me, Plain, "(AW + AR) == 0, safe to write.  AW++");
    l.unlock();
    say(me, Plain, "lock.Release()");

    say(me, Access, ">>> AccessDatabase(ReadWrite) START, database = " + std::to_string(database));
    sleepFor(randInt(ACCESS_MIN, ACCESS_MAX));
    database++;
    say(me, Access, "<<< AccessDatabase(ReadWrite) DONE, database = " + std::to_string(database));

    l.lock();
    say(me, Plain, "lock.Acquire()");
    AW--;
    say(me, Plain, "AW--");
    if (WW > 0) {
        say(me, Plain, "WW > 0  ->  okToWrite.signal()   (writers first)");
        okToWrite.notify_one();
    } else if (WR > 0) {
        say(me, Plain, "WW == 0, WR > 0  ->  okToRead.broadcast()");
        okToRead.notify_all();
    } else {
        say(me, Plain, "nobody is waiting, nothing to wake");
    }
    l.unlock();
    say(me, Plain, "lock.Release()");
}

void loop(Me me) {
    while (running) {
        sleepFor(randInt(THINK_MIN, THINK_MAX));
        if (!running) break;
        say(me, Plain, me.writer ? "--- wants to WRITE ---" : "--- wants to READ ---");
        if (me.writer) Writer(me); else Reader(me);
    }
}

int main(int argc, char** argv) {
    int nReaders = argc > 1 ? std::max(0, std::atoi(argv[1])) : 3;
    int nWriters = argc > 2 ? std::max(0, std::atoi(argv[2])) : 2;
    int seconds  = argc > 3 ? std::max(1, std::atoi(argv[3])) : 40;

    std::signal(SIGINT, [](int) { running = false; });

    std::cout << "Readers-Writers monitor demo  (" << nReaders << " readers, " << nWriters
              << " writers, runs " << seconds << "s, Ctrl+C to stop)\n"
              << "AR/WR = active/waiting readers    AW/WW = active/waiting writers\n"
              << "Yellow = blocked on a condition variable   Bold = inside AccessDatabase()\n\n";

    std::vector<std::thread> threads;
    for (int i = 1; i <= nReaders; ++i) threads.emplace_back(loop, Me{"R" + std::to_string(i), false});
    for (int i = 1; i <= nWriters; ++i) threads.emplace_back(loop, Me{"W" + std::to_string(i), true});

    for (int i = 0; i < seconds * 10 && running; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    running = false;

    for (auto& t : threads) t.join();
    std::cout << "\nDone.\n";
    return 0;
}
