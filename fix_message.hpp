#pragma once
#include <string>
#include <sstream>
#include <iostream>
#include <iomanip>
#include <unordered_map>
using namespace std;


// SOH Character - FIX Field Separator (ASCII 01) -> Used for readability
static const char SOH = '|';


// FIX Message Builder
class FIXBuilder{

    // Wrap body with header (8, 9) and trailer (10)
    static string wrap(const string& body){

        // tag 8 - FIX Version
        string header = field(8, "FIX.4.2");

        // tag 9 - Body length
        header += field(9, to_string(body.size()));

        string msg = header + body;

        // tag 10 - checkSum
        int cs = checkSum(msg);
        char buf[4];
        snprintf(buf, sizeof(buf), "%03d", cs);
        msg += field(10, string(buf));

        return msg;
    }

    // Format one tag=value field
    static string field(int tag, const string& value){
        return to_string(tag) + "=" + value + SOH;
    }

    // CheckSum - Sum of all ASCII values mod 256
    static int checkSum(const string& msg){
        int sum = 0;
        for (unsigned char c : msg){
            sum += c;
        }
        return sum % 256;
    }

    // Timestamp in FIX format
    static string timestamp(){
        return "20260318-09:15:00.000";  // real impl uses gettimeofday
    }

    // Format price to 2 decimal places
    static string priceStr(double price){
        char buf[32];
        snprintf(buf, sizeof(buf), "%.2f", price);
        return string(buf);
    }


    public:

    // Build New Order Single (35=D)
    static string newOrder(
        int seqNum,
        const string& clOrdId,
        const string& symbol,
        char side,                              // '1' = BUY and '2' = SELL
        int qty,
        double price,
        const string& sender = "CLIENT",
        const string& target = "EXCHANGE")
    {
        string body;

        // Header (excluding 8, 9, 10)
        body += field(35, "D");                 // New Order Single
        body += field(49, sender);              // sender
        body += field(56, target);              // target
        body += field(34, to_string(seqNum));   // sequence number
        body += field(52, timestamp());         // sending time - gettimeofday()

        // Body
        body += field(11, clOrdId);             // client order id
        body += field(21, "1");                 // automated execution — no human intervention
        body += field(55, symbol);              // symbol (stock)
        body += field(54, string(1, side));     // side
        body += field(38, to_string(qty));      // quantity (No. of shares)
        body += field(40, "2");                 // limit order - execute only at price or better
        body += field(44, priceStr(price));     // price
        body += field(60, timestamp());         // transaction time

        return wrap(body);


        /*

        FINAL MESSAGE: "8=FIX.4.2|9=133|35=D|49=CLIENT|56=EXCHANGE|34=1|52=20240101-09:15:00.000|
        11=ORD001|21=1|55=RELIANCE|54=1|38=100|40=2|44=2500.00|60=20240101-09:15:00.000|10=178|"

        */
    }


    // Build Order Cancel Request (35=F)
    static string orderCancel(
        int seqNum,
        const string& clOrdId,                  // New unique id
        const string& origClOrdId,              // Original order id
        const string& symbol,
        char side,
        int qty,
        const string& sender = "CLIENT",
        const string& target = "EXCHANGE")
    {
        string body;

        body += field(35, "F");
        body += field(49, sender);
        body += field(56, target);
        body += field(34, to_string(seqNum));
        body += field(52, timestamp());
        body += field(11, clOrdId);
        body += field(41, origClOrdId);
        body += field(55, symbol);
        body += field(54, string(1, side));
        body += field(38, to_string(qty));

        return wrap(body);
    }


    // Build Heartbeat (35=0) - keep connection alive
    static string heartbeat(
        int seqNum,
        const string& sender = "CLIENT",
        const string& target = "EXCHANGE")
    {
        string body;

        body += field(35, "0");
        body += field(49, sender);
        body += field(56, target);
        body += field(34, to_string(seqNum));
        body += field(52, timestamp());

        return wrap(body);
    }
};


// FIX Message Parser
class FIXParser{

    public:
    
    // Parse FIX Message into tag->value map
    static unordered_map<int, string> parse(const string& msg){
        unordered_map<int, string> fields;
        stringstream ss(msg);
        string token;

        while(getline(ss, token, SOH)){
            if(token.empty()) continue;

            size_t eq = token.find('=');
            if (eq == string::npos) continue;

            int tag = stoi(token.substr(0, eq));
            string val = token.substr(eq + 1);
            fields[tag] = val;
        }

        return fields;

        /*
        
        After all iterations:
        fields = {
            8:  "FIX.4.2",
            9:  "133",
            35: "D",
            49: "CLIENT",
            56: "EXCHANGE",
            34: "1",
            52: "20240101-09:15:00.000",
            11: "ORD001",
            21: "1",
            55: "RELIANCE",
            54: "1",
            38: "100",
            40: "2",
            44: "2500.00",
            60: "20240101-09:15:00.000",
            10: "178"
        }

        */
    }

    // Validate checkSum
    static bool validateCheckSum(const string& msg){
        // Find last occurrence of "10="
        size_t pos = msg.rfind(string("10=") + SOH);
        if (pos == string::npos) {
            pos = msg.rfind("10=");
        }
        if (pos == string::npos) return false;

        // Body = everything before "10="
        string body = msg.substr(0, pos);
        int expected = 0;
        for (unsigned char c : body) expected += c;
        expected %= 256;

        // Extract checksum from message
        string csField = msg.substr(pos + 3, 3);
        int actual = stoi(csField);

        return expected == actual;  // (If checksum is valid -> message not corrupted, else message is corrupted)
    }

    // Pretty print parsed message
    static void print(const unordered_map<int, string>& fields){
        static unordered_map<int, string> tagNames = {
            {8,"Version"}, {9,"Length"}, {35,"MsgType"},
            {49,"Sender"}, {56,"Target"}, {34,"SeqNum"},
            {11,"ClOrdId"}, {41,"OrigClOrdId"},
            {55,"Symbol"}, {54,"Side"}, {38,"Qty"},
            {40,"OrdType"}, {44,"Price"}, {39,"OrdStatus"},
            {14,"CumQty"}, {6,"AvgPx"}, {10,"Checksum"}
        };

        static unordered_map<string, string> msgTypes = {
            {"D","New Order"}, {"F","Cancel"},
            {"8","Execution Report"}, {"9","Cancel Reject"},
            {"0","Heartbeat"}
        };

        cout << "═══ FIX Message ═══════════════════\n";

        for(auto& [tag, val] : fields){
            string name = tagNames.count(tag)? tagNames[tag] : "Tag" + to_string(tag);

            string display = val;
            if (tag == 35 && msgTypes.count(val))
                display += " (" + msgTypes[val] + ")";
            if (tag == 54)
                display += (val=="1" ? " (Buy)" : " (Sell)");
            if (tag == 39) {
                if (val=="0") display += " (New)";
                else if (val=="1") display += " (PartialFill)";
                else if (val=="2") display += " (Filled)";
                else if (val=="4") display += " (Cancelled)";
            }

            cout << " Tag " << std::setw(3) << tag << " " << std::left << std::setw(15) << name << " = " << display << "\n";
        }

        cout << "════════════════════════════════════\n";
    }
};



/*

## Complete Pseudo Run

INPUT:
FIXBuilder::newOrder(1, "ORD001", "RELIANCE", '1', 100, 2500.00)

STEP 1 — Build body field by field:
field(35,"D")          → "35=D|"
field(49,"CLIENT")     → "49=CLIENT|"
field(56,"EXCHANGE")   → "56=EXCHANGE|"
field(34,"1")          → "34=1|"
field(52,timestamp())  → "52=20240101-09:15:00.000|"
field(11,"ORD001")     → "11=ORD001|"
field(21,"1")          → "21=1|"
field(55,"RELIANCE")   → "55=RELIANCE|"
field(54,"1")          → "54=1|"
field(38,"100")        → "38=100|"
field(40,"2")          → "40=2|"
field(44,"2500.00")    → "44=2500.00|"
field(60,timestamp())  → "60=20240101-09:15:00.000|"

body = "35=D|49=CLIENT|56=EXCHANGE|34=1|52=20240101-09:15:00.000|
        11=ORD001|21=1|55=RELIANCE|54=1|38=100|40=2|44=2500.00|
        60=20240101-09:15:00.000|"
body.size() = 133

STEP 2 — wrap(body):
header = "8=FIX.4.2|"
header += "9=133|"
msg = "8=FIX.4.2|9=133|" + body
checksum(msg) = 178
msg += "10=178|"

FINAL OUTPUT:
"8=FIX.4.2|9=133|35=D|49=CLIENT|56=EXCHANGE|34=1|
 52=20240101-09:15:00.000|11=ORD001|21=1|55=RELIANCE|
 54=1|38=100|40=2|44=2500.00|60=20240101-09:15:00.000|
 10=178|"

STEP 3 — parse() on this string:
Split by '|' → 16 tokens
Parse each "tag=value" → 16 map entries
fields = {8:"FIX.4.2", 9:"133", 35:"D", 49:"CLIENT",
          56:"EXCHANGE", 34:"1", 52:"20240101...",
          11:"ORD001", 21:"1", 55:"RELIANCE",
          54:"1", 38:"100", 40:"2", 44:"2500.00",
          60:"20240101...", 10:"178"}

STEP 4 — validateChecksum():
Find "10=" at end of message
body = everything before "10="
recalculate sum of ASCII values mod 256 = 178
extract "178" from message → 178
178 == 178 → true ← valid

STEP 5 — print():
═══ FIX Message ═════════════════════
  Tag   8 Version         = FIX.4.2
  Tag   9 Length          = 133
  Tag  11 ClOrdId         = ORD001
  Tag  21 Tag21           = 1
  Tag  34 SeqNum          = 1
  Tag  35 MsgType         = D (New Order)
  Tag  38 Qty             = 100
  Tag  40 OrdType         = 2
  Tag  44 Price           = 2500.00
  Tag  49 Sender          = CLIENT
  Tag  52 Tag52           = 20240101-09:15:00.000
  Tag  54 Side            = 1 (Buy)
  Tag  55 Symbol          = RELIANCE
  Tag  56 Target          = EXCHANGE
  Tag  60 Tag60           = 20240101-09:15:00.000
  Tag  10 Checksum        = 178
════════════════════════════════════

*/