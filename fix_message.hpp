#pragma once
#include <string>
#include <sstream>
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
        char side,              // '1' = BUY and '2' = SELL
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
        body += field(52, timestamp());         // sending time

        // Body
        body += field(11, clOrdId);             // client order id
        body += field(21, "1");                 // automated
        body += field(55, symbol);              // symbol
        body += field(54, string(1, side));     // side
        body += field(38, to_string(qty));      // quantity
        body += field(40, "2");                 // limit order
        body += field(44, priceStr(price));     // price
        body += field(60, timestamp());         // transaction time

        return wrap(body);
    }


    // Build Order Cancel Request (35=F)
    
};