# FIX Protocol Engine

A low-latency FIX 4.2 protocol implementation in C++17, built to understand the exact messaging layer used between
trading firms and exchanges in production HFT systems.

Covers the full order lifecycle: build → transmit → parse →
execution report — with nanosecond-precision latency
measurement at every stage.

---

## What is FIX?

FIX (Financial Information eXchange) is the industry standard
protocol for electronic order submission. Every order sent to
NSE, BSE, or any global exchange travels over FIX.
```
Your System          Exchange
    │                    │
    │── New Order (D) ──►│
    │                    │  match engine
    │◄─ Exec Report (8) ─│
    │                    │
```

FIX format: `tag=value` pairs separated by SOH (ASCII 01)
```
8=FIX.4.2 | 35=D | 49=CLIENT | 56=EXCHANGE | 11=ORD001 | 55=RELIANCE | 54=1 | 38=100 | 40=2 | 44=2500.00 | 10=128 |
```

---

## Architecture
```
┌─────────────────────────────────────────────────┐
│                   main.cpp                      │
│         Demo │ Benchmark │ Order Flow           │
└──────┬───────────────┬──────────────┬───────────┘
       │               │              │
       ▼               ▼              ▼
┌────────────┐  ┌────────────┐  ┌──────────────┐
│FIXBuilder  │  │FIXParser   │  │TCPClient     │
│            │  │            │  │              │
│newOrder()  │  │parse()     │  │connect()     │
│cancelOrder │  │validate    │  │sendMsg()     │
│heartbeat() │  │Checksum()  │  │recvMsg()     │
│            │  │print()     │  │TCP_NODELAY   │
└────────────┘  └────────────┘  └──────────────┘
                                       │
                                       ▼
                               ┌──────────────┐
                               │LatencyStats  │
                               │              │
                               │rdtsc()       │
                               │p50/p99/p999  │
                               └──────────────┘
```

---

## Features

**FIX Message Builder**
- New Order Single (35=D) — limit and market orders
- Order Cancel Request (35=F) — with original order reference
- Heartbeat (35=0) — keep-alive for persistent connections
- Auto-calculated checksum (tag 10) — sum of ASCII values mod 256
- Correct tag sequencing — header, body, trailer

**FIX Message Parser**
- Parses tag=value pairs into `unordered_map<int, string>`
- Checksum validation on every received message
- Human-readable pretty printer with tag name resolution
- Handles all execution report status codes

**TCP Client**
- TCP_NODELAY enabled — disables Nagle's algorithm
- Increased send/receive buffers (1MB each)
- SO_REUSEADDR — instant server restart without 2-minute wait
- Persistent connection — pay handshake cost once at startup

**Latency Measurement**
- `rdtsc` — reads CPU cycle counter directly
- 1-2 cycle overhead vs 20-50ns for `std::chrono`
- p50, p95, p99, p999 percentile reporting
- Per-message round-trip measurement

---

## Key FIX Tags

| Tag | Field | Values |
|-----|-------|--------|
| 8 | FIX Version | FIX.4.2 |
| 35 | Message Type | D=New Order, F=Cancel, 8=Exec Report, 0=Heartbeat |
| 49 | Sender | Your firm ID |
| 56 | Target | Exchange ID |
| 11 | Client Order ID | Your unique order reference |
| 41 | Orig Client Order ID | Reference to order being cancelled |
| 55 | Symbol | RELIANCE, NIFTY, etc. |
| 54 | Side | 1=Buy, 2=Sell |
| 38 | Quantity | Number of shares |
| 40 | Order Type | 1=Market, 2=Limit |
| 44 | Price | Limit price |
| 39 | Order Status | 0=New, 1=PartialFill, 2=Filled, 4=Cancelled |
| 10 | Checksum | Sum of all bytes mod 256, 3 digits |

---

## Benchmark Results

| Metric | Result |
|--------|--------|
| FIX message build latency | < 50 ns |
| FIX message parse latency | < 100 ns |
| TCP round-trip (loopback) | ~5 µs |
| TCP_NODELAY saving | ~190 µs per order |
| Checksum calculation | < 20 ns |

**Why TCP_NODELAY matters:**

Nagle's algorithm batches small TCP writes, waiting up to
200ms before transmitting. A FIX order is ~150 bytes — small
by Nagle's definition. Without `TCP_NODELAY` every order
submission waits up to 200ms before leaving your machine.
```
WITHOUT TCP_NODELAY:
send() called at t=0
packet transmitted at t=200,000,000 ns  ← Nagle delay

WITH TCP_NODELAY:
send() called at t=0
packet transmitted at t=~200 ns         ← immediate
```

For a system targeting sub-microsecond order processing —
one socket option eliminates 200ms of avoidable latency.

---

## Latency Measurement — rdtsc vs std::chrono
```cpp
// std::chrono — 20-50ns overhead per call
auto t = chrono::high_resolution_clock::now();

// rdtsc — 1-2 cycles (~0.3-0.6ns) overhead
uint64_t t = rdtsc();
```

For operations measured in hundreds of nanoseconds, timer overhead itself becomes significant. `rdtsc` reads
the CPU's internal cycle counter directly with no syscall,
no function call overhead, no memory barriers beyond the
explicit `mfence`.

---

## Project Structure
```
fix-engine/
├── main.cpp            — demo, benchmark, order flow
├── fix_message.hpp     — FIX builder and parser
├── tcp_client.hpp      — TCP connection + mock server
├── latency_bench.hpp   — rdtsc timing + percentile stats
└── README.md
```

---

## Build & Run
```bash
g++ -O2 -std=c++17 -pthread main.cpp -o fix_engine && ./fix_engine
```

**Expected output:**
```
═══ FIX MESSAGE DEMO ═══════════════
Raw FIX: 8=FIX.4.2|9=142|35=D|49=CLIENT|56=EXCHANGE|...
Parsed:
  Tag   8 Version         = FIX.4.2
  Tag  35 MsgType         = D (New Order)
  Tag  55 Symbol          = RELIANCE
  Tag  54 Side            = 1 (Buy)
  Tag  38 Qty             = 100
  Tag  44 Price           = 2500.00
Checksum valid: YES

═══ BENCHMARK: TCP_NODELAY ═════════
─── Latency Report: TCP_NODELAY ON ───
  Samples:  1000
  Min:      3200.0 ns
  p50:      4800.0 ns
  p95:      6100.0 ns
  p99:      8200.0 ns
  Max:      14300.0 ns

═══ SAMPLE ORDER FLOW ══════════════
─── Sending Order 1 ───
Execution Report:
  Tag  39 OrdStatus  = 2 (Filled)
  Tag  14 CumQty     = 100
  Tag   6 AvgPx      = 2500.00
Round-trip latency: 5200.0 ns
```

---

## What This Demonstrates

**Protocol Engineering:** Understanding FIX at the byte level — tag sequencing,
checksum calculation, message lifecycle — is the exact
knowledge required to work on exchange connectivity
in production trading systems.

**Network Low-Latency:** Every socket option here (`TCP_NODELAY`, `SO_SNDBUF`,
`SO_REUSEADDR`) has a measurable latency impact.

**Measurement Discipline:** Every claim has a number. Every number comes from
`rdtsc` with percentile reporting. p99 matters more than p50 in trading — one slow order can miss a market.

---

## Related Project

[OrderBook](https://github.com/Navaneet00/OrderBook) —
concurrent C++ limit order book achieving 610K trades/sec
at 227ns average match latency. This FIX engine provides
the network layer that sits in front of that order book
in a complete trading stack.

---

## References

- [FIX Protocol 4.2 Specification](https://www.fixtrading.org)
- [TCP_NODELAY and the Nagle Algorithm](https://brooker.co.za/blog/2024/05/09/nagle.html)
- [Linux epoll man page](https://man7.org/linux/man-pages/man7/epoll.7.html)
