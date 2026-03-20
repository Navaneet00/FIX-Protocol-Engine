#include <iostream>
#include <thread>
#include <chrono>
#include <atomic>
#include "fix_message.hpp"
#include "latency_bench.hpp"
#include "tcp_client.hpp"
using namespace std;

// Server Thread - Simulates Exchange (Receives orders, sends execution reports back)
void serverThread(int port, atomic<bool>& ready){
    TCPServer server(port);
    server.start(ready);

    int execId = 1;
    while(true){
        string msg = server.recvMsg();
        if(msg.empty()) break;

        // Parse incoming order
        auto fields = FIXParser::parse(msg);
        string msgType = fields.count(35) ? fields[35] : "?";

        if (msgType == "D") {
            // New order received — build execution report
            string execReport =
                "8=FIX.4.2|35=8|49=EXCHANGE|56=CLIENT|"
                "11=" + fields[11] + "|"
                "17=EXEC" + to_string(execId++) + "|"
                "39=2|"
                "54=" + fields[54] + "|"
                "38=" + fields[38] + "|"
                "44=" + fields[44] + "|"
                "14=" + fields[38] + "|"
                "6="  + fields[44] + "|"
                "10=000|";
            server.sendMsg(execReport);
        }
        else if (msgType == "F") {
            // Cancel received
            string execReport =
                "8=FIX.4.2|35=8|49=EXCHANGE|56=CLIENT|"
                "11=" + fields[11] + "|"
                "41=" + fields[41] + "|"
                "17=EXEC" + to_string(execId++) + "|"
                "39=4|"
                "10=000|";
            server.sendMsg(execReport);
        }
        else if (msgType == "0") {
            // Heartbeat — echo back
            server.sendMsg(msg);
        }
    }
}


// BENCHMARK: measure round-trip latency
void benchmarkNodelay(const string& host, int port, bool nodelay, int iterations) {
    string label = nodelay ? "TCP_NODELAY ON " : "TCP_NODELAY OFF";
    LatencyStats stats(label);

    TCPClient client(nodelay);
    client.connect(host, port);

    for (int i = 0; i < iterations; i++) {
        string order = FIXBuilder::newOrder(
            i + 1,
            "ORD" + to_string(i),
            "RELIANCE",
            '1',
            100,
            2500.00 + i * 0.05
        );

        uint64_t start = rdtsc();
        client.sendMsg(order);
        string response = client.recvMsg();
        uint64_t end = rdtsc();

        if (!response.empty())
            stats.record(start, end);
    }

    stats.report();
}


// DEMO: Build, parse, validate FIX messages
void demoFIX() {
    cout << "\n═══ FIX MESSAGE DEMO ═══════════════\n";

    // Build New Order
    string order = FIXBuilder::newOrder(1, "ORD001", "RELIANCE", '1', 100, 2500.00);
    cout << "\nRaw FIX message:\n" << order << "\n";

    // Parse it back
    auto fields = FIXParser::parse(order);
    cout << "\nParsed:\n";
    FIXParser::print(fields);

    // Validate checksum
    cout << "Checksum valid: "
         << (FIXParser::validateCheckSum(order) ? "YES" : "NO")
         << "\n";

    // Build and show Cancel
    string cancel = FIXBuilder::orderCancel(2, "ORD002", "ORD001", "RELIANCE", '1', 100);
    auto cancelFields = FIXParser::parse(cancel);
    cout << "\nCancel order:\n";
    FIXParser::print(cancelFields);

    // Build and show Heartbeat
    string hb = FIXBuilder::heartbeat(3);
    cout << "\nHeartbeat: " << hb << "\n";
}


int main(){
    SetConsoleOutputCP(CP_UTF8);
    WinsockInit winsock;

    demoFIX();

    // Start server thread for benchmark
    cout << "\nSTARTING TCP SERVER (port 9090)\n";

    atomic<bool> serverReady{false};
    thread serverA(serverThread, 9090, ref(serverReady));

    // Wait until server signals it is ready
    while (!serverReady.load()) this_thread::sleep_for(chrono::milliseconds(1));


    // ── Benchmark WITH TCP_NODELAY ── 
    cout << "\nBENCHMARK: TCP_NODELAY ON\n";
    cout << "Sending 1000 orders...\n";
    benchmarkNodelay("127.0.0.1", 9090, true, 1000);

    // Server thread exits when client disconnects
    serverA.join();


    // ── Benchmark WITHOUT TCP_NODELAY ──
    cout << "\nBENCHMARK: TCP_NODELAY OFF\n";
    cout << "Sending 1000 orders...\n";

    atomic<bool> serverReady2{false};
    thread serverB(serverThread, 9090, ref(serverReady2));

    while (!serverReady2.load()) this_thread::sleep_for(chrono::milliseconds(1));

    benchmarkNodelay("127.0.0.1", 9090, false, 1000);
    serverB.join();


    cout << "\nSAMPLE ORDER FLOW\n";
    atomic<bool> serverReady3{false};
    thread serverC(serverThread, 9090, ref(serverReady3));

    while (!serverReady3.load()) this_thread::sleep_for(chrono::milliseconds(1));

    {
        TCPClient client(true);
        client.connect("127.0.0.1", 9090);

        // Send 3 orders — alternate buy/sell
        for (int i = 1; i <= 3; i++) {
            string order = FIXBuilder::newOrder(
                i,
                "ORD00" + to_string(i),
                "RELIANCE",
                i % 2 == 0 ? '2' : '1',
                100 * i,
                2500.00 + i * 0.50
            );

            cout << "\nSending Order " << i << " \n";

            uint64_t t1 = rdtsc();
            client.sendMsg(order);
            string response = client.recvMsg();
            uint64_t t2 = rdtsc();

            if (!response.empty()) {
                auto respFields = FIXParser::parse(response);
                cout << "Execution Report:\n";
                FIXParser::print(respFields);
                cout << fixed << setprecision(1) << "Round-trip latency: " << cyclesToNs(t2 - t1) << " ns" << endl;
            }
        }
    }

    serverC.join();
    cout << "\nDONE\n";

    return 0;
}



/*

Output:

PS C:\Users\Navaneet\Desktop\Imp_Doc\Other Projects\Cpp\FIX-Protocol-Engine> g++ -O3 -std=c++17 -pthread main.cpp -o fix_engine -lws2_32
PS C:\Users\Navaneet\Desktop\Imp_Doc\Other Projects\Cpp\FIX-Protocol-Engine> ./fix_engine                              

═══ FIX MESSAGE DEMO ═══════════════

Raw FIX message:
8=FIX.4.2|9=137|35=D|49=CLIENT|56=EXCHANGE|34=1|52=20260318-09:15:00.000|11=ORD001|21=1|55=RELIANCE|54=1|38=100|40=2|44=2500.00|60=20260318-09:15:00.000|10=193|

Parsed:
═══ FIX Message ═══════════════════
 Tag 10 Checksum         = 193
 Tag 60  Tag60           = 20260318-09:15:00.000
 Tag 44  Price           = 2500.00
 Tag 8   Version         = FIX.4.2
 Tag 34  SeqNum          = 1
 Tag 21  Tag21           = 1
 Tag 35  MsgType         = D (New Order)
 Tag 49  Sender          = CLIENT
 Tag 56  Target          = EXCHANGE
 Tag 52  Tag52           = 20260318-09:15:00.000
 Tag 55  Symbol          = RELIANCE
 Tag 54  Side            = 1 (Buy)
 Tag 9   Length          = 137
 Tag 38  Qty             = 100
 Tag 11  ClOrdId         = ORD001
 Tag 40  OrdType         = 2
════════════════════════════════════
Checksum valid: YES

Cancel order:
═══ FIX Message ═══════════════════
 Tag 38  Qty             = 100
 Tag 55  Symbol          = RELIANCE
 Tag 54  Side            = 1 (Buy)
 Tag 41  OrigClOrdId     = ORD001
 Tag 11  ClOrdId         = ORD002
 Tag 52  Tag52           = 20260318-09:15:00.000
 Tag 56  Target          = EXCHANGE
 Tag 10  Checksum        = 251
 Tag 49  Sender          = CLIENT
 Tag 35  MsgType         = F (Cancel)
 Tag 9   Length          = 101
 Tag 34  SeqNum          = 2
 Tag 8   Version         = FIX.4.2
════════════════════════════════════

Heartbeat: 8=FIX.4.2|9=57|35=0|49=CLIENT|56=EXCHANGE|34=3|52=20260318-09:15:00.000|10=044|

STARTING TCP SERVER (port 9090)
[TCPServer] Listening on port 9090

BENCHMARK: TCP_NODELAY ON
Sending 1000 orders...
[TCPClient] TCP_NODELAY enabled
[TCPClient] Connected to 127.0.0.1:9090
[TCPServer] Client connected

Latency Report: TCP_NODELAY ON  
  Samples:  1000
  Min:      25772.1 ns
  p50:      38228.4 ns
  p95:      237824.7 ns
  p99:      441026.4 ns
  p999:     539060.1 ns
  Max:      539060.1 ns


BENCHMARK: TCP_NODELAY OFF
Sending 1000 orders...
[TCPServer] Listening on port 9090
[TCPClient] Connected to [TCPServer] Client connected
127.0.0.1:9090

Latency Report: TCP_NODELAY OFF 
  Samples:  1000
  Min:      26859.3 ns
  p50:      52125.4 ns
  p95:      284669.2 ns
  p99:      490961.7 ns
  p999:     764650.1 ns
  Max:      764650.1 ns


SAMPLE ORDER FLOW
[TCPServer] Listening on port 9090
[TCPClient] TCP_NODELAY enabled
[TCPClient] Connected to 127.0.0.1:9090
[TCPServer] Client connected

Sending Order 1
Execution Report:
═══ FIX Message ═══════════════════
 Tag 6   AvgPx           = 2500.50
 Tag 14  CumQty          = 100
 Tag 44  Price           = 2500.50
 Tag 38  Qty             = 100
 Tag 54  Side            = 1 (Buy)
 Tag 39  OrdStatus       = 2 (Filled)
 Tag 11  ClOrdId         = ORD001
 Tag 17  Tag17           = EXEC1
 Tag 56  Target          = CLIENT
 Tag 10  Checksum        = 000
 Tag 49  Sender          = EXCHANGE
 Tag 35  MsgType         = 8 (Execution Report)
 Tag 8   Version         = FIX.4.2
════════════════════════════════════
Round-trip latency: 352343.8 ns

Sending Order 2
Execution Report:
═══ FIX Message ═══════════════════
 Tag 6   AvgPx           = 2501.00
 Tag 14  CumQty          = 200
 Tag 44  Price           = 2501.00
 Tag 38  Qty             = 200
 Tag 54  Side            = 2 (Sell)
 Tag 39  OrdStatus       = 2 (Filled)
 Tag 11  ClOrdId         = ORD002
 Tag 17  Tag17           = EXEC2
 Tag 56  Target          = CLIENT
 Tag 10  Checksum        = 000
 Tag 49  Sender          = EXCHANGE
 Tag 35  MsgType         = 8 (Execution Report)
 Tag 8   Version         = FIX.4.2
════════════════════════════════════
Round-trip latency: 210035.0 ns

Sending Order 3
Execution Report:
═══ FIX Message ═══════════════════
 Tag 6   AvgPx           = 2501.50
 Tag 14  CumQty          = 300
 Tag 44  Price           = 2501.50
 Tag 38  Qty             = 300
 Tag 54  Side            = 1 (Buy)
 Tag 39  OrdStatus       = 2 (Filled)
 Tag 11  ClOrdId         = ORD003
 Tag 17  Tag17           = EXEC3
 Tag 56  Target          = CLIENT
 Tag 10  Checksum        = 000
 Tag 49  Sender          = EXCHANGE
 Tag 35  MsgType         = 8 (Execution Report)
 Tag 8   Version         = FIX.4.2
════════════════════════════════════
Round-trip latency: 148068.1 ns

DONE

*/