// Rental Property Occupancy and Cash Flow Manager
// EECE 7205 Mini Project - Iteration 4 (final)
// Author: Dhanush Karthik Ravichandran
//
// Build: g++ -std=c++17 -Wall -Wextra -O2 -o rental_manager src/main.cpp
// Run:   ./rental_manager                    (uses ./data)
//        ./rental_manager <dataDir>          (another folder with the same 3 CSV files)
//        ./rental_manager --benchmark        (algorithm comparison, writes benchmark_results.csv)
//        ./rental_manager --benchmark quick  (small, fast version used by CI)

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace std;

// ----------------------------------------------------------------------------
// Data structures
// ----------------------------------------------------------------------------
struct Property {
    string id;        // "P1" .. "P6"
    string name;
    string location;
};

struct Room {
    string id;              // "P1-007"
    string propertyId;
    long long monthlyRent;  // whole USD, 310 - 365
    string status;          // "Occupied", "Vacant", "Maintenance"
    string tenantName;      // empty when not occupied
    string moveInDate;      // YYYY-MM-DD, empty when not occupied
};

struct Transaction {
    int id;
    string date;        // YYYY-MM-DD
    string propertyId;
    string roomId;      // empty for property-level expenses
    string type;        // "RENT" or "EXPENSE"
    string category;
    long long amount;   // whole USD, > 0
    string note;
};

const long long MIN_RENT = 310;
const long long MAX_RENT = 365;
const long long MAX_AMOUNT = 1000000;  // sanity limit for a single transaction

// ----------------------------------------------------------------------------
// Small string helpers
// ----------------------------------------------------------------------------
string trim(const string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

string toLower(string s) {
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}

string toUpper(string s) {
    for (char& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}

// Splits one CSV line on commas and trims each field.
// (Fields in this project never contain commas; quoted fields are not supported.)
vector<string> splitCSVLine(const string& line) {
    vector<string> fields;
    string field;
    stringstream ss(line);
    while (getline(ss, field, ',')) fields.push_back(trim(field));
    if (!line.empty() && line.back() == ',') fields.push_back("");  // trailing empty field
    return fields;
}

// Parses a whole-number string. Returns false instead of throwing.
bool parseLongLong(const string& s, long long& out) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[0] == '-' || s[0] == '+') i = 1;
    if (i == s.size()) return false;
    for (size_t j = i; j < s.size(); j++)
        if (!isdigit(static_cast<unsigned char>(s[j]))) return false;
    if (s.size() > 15) return false;  // avoid overflow
    out = stoll(s);
    return true;
}

bool isLeapYear(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

// YYYY-MM-DD with a real calendar day.
bool isValidDate(const string& d) {
    if (d.size() != 10 || d[4] != '-' || d[7] != '-') return false;
    for (int i : {0, 1, 2, 3, 5, 6, 8, 9})
        if (!isdigit(static_cast<unsigned char>(d[i]))) return false;
    int y = stoi(d.substr(0, 4)), m = stoi(d.substr(5, 2)), day = stoi(d.substr(8, 2));
    if (y < 2000 || y > 2100 || m < 1 || m > 12 || day < 1) return false;
    int daysIn[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int maxDay = daysIn[m - 1] + ((m == 2 && isLeapYear(y)) ? 1 : 0);
    return day <= maxDay;
}

// YYYY-MM
bool isValidMonth(const string& m) {
    if (m.size() != 7 || m[4] != '-') return false;
    return isValidDate(m + "-01");
}

string formatUSD(long long amount) {
    string digits = to_string(amount < 0 ? -amount : amount);
    string out;
    int count = 0;
    for (int i = static_cast<int>(digits.size()) - 1; i >= 0; i--) {
        out.insert(out.begin(), digits[i]);
        if (++count % 3 == 0 && i > 0) out.insert(out.begin(), ',');
    }
    return (amount < 0 ? "-$" : "$") + out;
}

// ----------------------------------------------------------------------------
// Input helpers (all input is read line by line so bad input never jams cin)
// ----------------------------------------------------------------------------
bool inputClosed = false;

// Reads one line. On end of input, sets inputClosed and returns "".
string readLine(const string& prompt) {
    cout << prompt;
    string line;
    if (!getline(cin, line)) {
        inputClosed = true;
        cout << "\n";
        return "";
    }
    return trim(line);
}

// Re-prompts until an integer in [lo, hi] is entered. Returns lo-1 if input ends.
long long getValidInt(const string& prompt, long long lo, long long hi) {
    while (true) {
        string s = readLine(prompt);
        if (inputClosed) return lo - 1;
        long long value;
        if (parseLongLong(s, value) && value >= lo && value <= hi) return value;
        cout << "  Invalid input. Enter a whole number from " << lo << " to " << hi << ".\n";
    }
}

string getValidDate(const string& prompt) {
    while (true) {
        string s = readLine(prompt);
        if (inputClosed) return "";
        if (isValidDate(s)) return s;
        cout << "  Invalid date. Use YYYY-MM-DD (for example 2026-11-05).\n";
    }
}

string getValidMonth(const string& prompt) {
    while (true) {
        string s = readLine(prompt);
        if (inputClosed) return "";
        if (isValidMonth(s)) return s;
        cout << "  Invalid month. Use YYYY-MM (for example 2026-10).\n";
    }
}

string getNonEmpty(const string& prompt) {
    while (true) {
        string s = readLine(prompt);
        if (inputClosed) return "";
        if (!s.empty() && s.find(',') == string::npos) return s;
        cout << "  Value cannot be empty or contain commas.\n";
    }
}

// ----------------------------------------------------------------------------
// Searching
// ----------------------------------------------------------------------------
// Linear search over the (small) property list. O(P).
int findPropertyIndex(const vector<Property>& properties, const string& id) {
    for (size_t i = 0; i < properties.size(); i++)
        if (properties[i].id == id) return static_cast<int>(i);
    return -1;
}

// Binary search; rooms must be sorted by id. O(log R).
int findRoomById(const vector<Room>& rooms, const string& id) {
    int low = 0, high = static_cast<int>(rooms.size()) - 1;
    while (low <= high) {
        int mid = low + (high - low) / 2;
        if (rooms[mid].id == id) return mid;
        if (rooms[mid].id < id) low = mid + 1;
        else high = mid - 1;
    }
    return -1;
}

// Case-insensitive partial match on tenant name. O(R).
vector<int> searchByTenant(const vector<Room>& rooms, const string& text) {
    vector<int> result;
    string key = toLower(text);
    for (size_t i = 0; i < rooms.size(); i++)
        if (!rooms[i].tenantName.empty() && toLower(rooms[i].tenantName).find(key) != string::npos)
            result.push_back(static_cast<int>(i));
    return result;
}

// ----------------------------------------------------------------------------
// File loading
// ----------------------------------------------------------------------------
// Each loader returns false only if the file cannot be opened.
// Malformed lines are skipped with a warning that names the line number.

bool loadProperties(const string& filename, vector<Property>& properties) {
    ifstream in(filename);
    if (!in) return false;
    string line;
    int lineNo = 0;
    getline(in, line);  // header
    lineNo++;
    while (getline(in, line)) {
        lineNo++;
        if (trim(line).empty()) continue;
        vector<string> f = splitCSVLine(line);
        if (f.size() != 3 || f[0].empty() || f[1].empty()) {
            cout << "  Warning: " << filename << " line " << lineNo << " skipped (expected 3 fields).\n";
            continue;
        }
        if (findPropertyIndex(properties, f[0]) != -1) {
            cout << "  Warning: " << filename << " line " << lineNo << " skipped (duplicate property " << f[0] << ").\n";
            continue;
        }
        properties.push_back({f[0], f[1], f[2]});
    }
    return true;
}

bool loadRooms(const string& filename, vector<Room>& rooms, const vector<Property>& properties) {
    ifstream in(filename);
    if (!in) return false;
    string line;
    int lineNo = 0;
    getline(in, line);
    lineNo++;
    while (getline(in, line)) {
        lineNo++;
        if (trim(line).empty()) continue;
        vector<string> f = splitCSVLine(line);
        string where = "  Warning: " + filename + " line " + to_string(lineNo) + " skipped ";
        if (f.size() != 6) { cout << where << "(expected 6 fields, found " << f.size() << ").\n"; continue; }
        Room r;
        r.id = f[0];
        r.propertyId = f[1];
        r.status = f[3];
        r.tenantName = f[4];
        r.moveInDate = f[5];
        if (r.id.empty()) { cout << where << "(missing room ID).\n"; continue; }
        if (findPropertyIndex(properties, r.propertyId) == -1) { cout << where << "(unknown property " << r.propertyId << ").\n"; continue; }
        if (!parseLongLong(f[2], r.monthlyRent) || r.monthlyRent < MIN_RENT || r.monthlyRent > MAX_RENT) {
            cout << where << "(rent '" << f[2] << "' is not a number from " << MIN_RENT << " to " << MAX_RENT << ").\n";
            continue;
        }
        if (r.status != "Occupied" && r.status != "Vacant" && r.status != "Maintenance") { cout << where << "(unknown status '" << r.status << "').\n"; continue; }
        if (r.status == "Occupied" && (r.tenantName.empty() || !isValidDate(r.moveInDate))) { cout << where << "(occupied room needs a tenant and move-in date).\n"; continue; }
        rooms.push_back(r);
    }
    // Keep rooms sorted by id so findRoomById can use binary search.
    sort(rooms.begin(), rooms.end(), [](const Room& a, const Room& b) { return a.id < b.id; });
    // Remove duplicate IDs (keep the first one after sorting).
    for (size_t i = 1; i < rooms.size();) {
        if (rooms[i].id == rooms[i - 1].id) {
            cout << "  Warning: duplicate room " << rooms[i].id << " ignored.\n";
            rooms.erase(rooms.begin() + i);
        } else {
            i++;
        }
    }
    return true;
}

bool loadTransactions(const string& filename, vector<Transaction>& transactions,
                      const vector<Property>& properties, const vector<Room>& rooms) {
    ifstream in(filename);
    if (!in) return false;
    string line;
    int lineNo = 0;
    set<int> seenIds;  // Iteration 4 bug fix: duplicate transaction IDs were accepted and double-counted
    getline(in, line);
    lineNo++;
    while (getline(in, line)) {
        lineNo++;
        if (trim(line).empty()) continue;
        vector<string> f = splitCSVLine(line);
        string where = "  Warning: " + filename + " line " + to_string(lineNo) + " skipped ";
        if (f.size() != 8) { cout << where << "(expected 8 fields, found " << f.size() << ").\n"; continue; }
        Transaction t;
        long long idValue;
        if (!parseLongLong(f[0], idValue) || idValue <= 0) { cout << where << "(bad transaction ID).\n"; continue; }
        t.id = static_cast<int>(idValue);
        t.date = f[1];
        t.propertyId = f[2];
        t.roomId = f[3];
        t.type = f[4];
        t.category = f[5];
        t.note = f[7];
        if (!isValidDate(t.date)) { cout << where << "(bad date '" << t.date << "').\n"; continue; }
        if (findPropertyIndex(properties, t.propertyId) == -1) { cout << where << "(unknown property " << t.propertyId << ").\n"; continue; }
        if (t.type != "RENT" && t.type != "EXPENSE") { cout << where << "(type must be RENT or EXPENSE).\n"; continue; }
        if (t.type == "RENT" && findRoomById(rooms, t.roomId) == -1) { cout << where << "(rent for unknown room '" << t.roomId << "').\n"; continue; }
        if (!parseLongLong(f[6], t.amount) || t.amount <= 0 || t.amount > MAX_AMOUNT) { cout << where << "(amount '" << f[6] << "' is not a positive whole number).\n"; continue; }
        if (!seenIds.insert(t.id).second) { cout << where << "(duplicate transaction ID " << t.id << ").\n"; continue; }
        transactions.push_back(t);
    }
    return true;
}

// ----------------------------------------------------------------------------
// File saving
// ----------------------------------------------------------------------------
bool saveAll(const string& dir, const vector<Property>& properties, const vector<Room>& rooms,
             const vector<Transaction>& transactions) {
    ofstream p(dir + "/properties.csv"), r(dir + "/rooms.csv"), t(dir + "/transactions.csv");
    if (!p || !r || !t) return false;
    p << "propertyId,name,location\n";
    for (const Property& x : properties) p << x.id << ',' << x.name << ',' << x.location << '\n';
    r << "roomId,propertyId,monthlyRent,status,tenantName,moveInDate\n";
    for (const Room& x : rooms)
        r << x.id << ',' << x.propertyId << ',' << x.monthlyRent << ',' << x.status << ',' << x.tenantName << ',' << x.moveInDate << '\n';
    t << "txnId,date,propertyId,roomId,type,category,amount,note\n";
    for (const Transaction& x : transactions)
        t << x.id << ',' << x.date << ',' << x.propertyId << ',' << x.roomId << ',' << x.type << ','
          << x.category << ',' << x.amount << ',' << x.note << '\n';
    return true;
}

// ----------------------------------------------------------------------------
// Display
// ----------------------------------------------------------------------------
void displayRooms(const vector<Room>& list) {
    cout << "  " << left << setw(9) << "Room" << setw(6) << "Prop" << right << setw(6) << "Rent" << "  "
         << left << setw(12) << "Status" << setw(20) << "Tenant" << "Move-in\n";
    cout << "  " << string(63, '-') << "\n";
    for (const Room& r : list)
        cout << "  " << left << setw(9) << r.id << setw(6) << r.propertyId << right << setw(6) << formatUSD(r.monthlyRent)
             << "  " << left << setw(12) << r.status << setw(20) << (r.tenantName.empty() ? "-" : r.tenantName)
             << (r.moveInDate.empty() ? "-" : r.moveInDate) << "\n";
}

void showMenu() {
    cout << "\n===== Rental Property Manager =====\n"
         << "  1. Occupancy dashboard\n"
         << "  2. Available rooms\n"
         << "  3. Search (room ID or tenant name)\n"
         << "  4. Move in tenant\n"
         << "  5. Move out tenant\n"
         << "  6. Record rent payment\n"
         << "  7. Record expense\n"
         << "  8. Monthly cash flow report\n"
         << "  9. Pending rent report\n"
         << " 10. Update room (rent or maintenance)\n"
         << " 11. Save\n"
         << " 12. Compare pending-rent algorithms\n"
         << "  0. Exit\n";
}

// ----------------------------------------------------------------------------
// Features
// ----------------------------------------------------------------------------
// Counts statuses per property in one pass over the rooms. O(R * P) with P = 6.
void showOccupancyDashboard(const vector<Property>& properties, const vector<Room>& rooms) {
    size_t n = properties.size();
    vector<int> occ(n, 0), vac(n, 0), maint(n, 0);
    for (const Room& r : rooms) {
        int p = findPropertyIndex(properties, r.propertyId);
        if (p == -1) continue;
        if (r.status == "Occupied") occ[p]++;
        else if (r.status == "Vacant") vac[p]++;
        else maint[p]++;
    }
    cout << "\n  OCCUPANCY DASHBOARD\n";
    cout << "  " << left << setw(5) << "ID" << setw(22) << "Property" << right << setw(6) << "Rooms" << setw(6) << "Occ"
         << setw(6) << "Vac" << setw(7) << "Maint" << setw(8) << "Occ %" << "\n";
    cout << "  " << string(60, '-') << "\n";
    int tOcc = 0, tVac = 0, tMaint = 0;
    for (size_t i = 0; i < n; i++) {
        int total = occ[i] + vac[i] + maint[i];
        double pct = total ? 100.0 * occ[i] / total : 0.0;
        cout << "  " << left << setw(5) << properties[i].id << setw(22) << properties[i].name << right << setw(6) << total
             << setw(6) << occ[i] << setw(6) << vac[i] << setw(7) << maint[i] << setw(7) << fixed << setprecision(1) << pct << "%\n";
        tOcc += occ[i]; tVac += vac[i]; tMaint += maint[i];
    }
    int all = tOcc + tVac + tMaint;
    cout << "  " << string(60, '-') << "\n";
    cout << "  " << left << setw(27) << "ALL PROPERTIES" << right << setw(6) << all << setw(6) << tOcc << setw(6) << tVac
         << setw(7) << tMaint << setw(7) << fixed << setprecision(1) << (all ? 100.0 * tOcc / all : 0.0) << "%\n";
}

// Filters vacant rooms, then sorts a COPY by rent so the main list stays sorted by id.
void listAvailableRooms(const vector<Room>& rooms, const vector<Property>& properties) {
    string prop = toUpper(readLine("  Property ID (blank = all): "));
    if (inputClosed) return;
    if (!prop.empty() && findPropertyIndex(properties, prop) == -1) {
        cout << "  No property with ID " << prop << ".\n";
        return;
    }
    long long maxRent = getValidInt("  Maximum rent (0 = no limit): ", 0, MAX_AMOUNT);
    if (inputClosed) return;
    vector<Room> result;
    for (const Room& r : rooms)
        if (r.status == "Vacant" && (prop.empty() || r.propertyId == prop) && (maxRent == 0 || r.monthlyRent <= maxRent))
            result.push_back(r);
    sort(result.begin(), result.end(), [](const Room& a, const Room& b) {
        if (a.monthlyRent != b.monthlyRent) return a.monthlyRent < b.monthlyRent;
        return a.id < b.id;
    });
    if (result.empty()) { cout << "  No vacant rooms match.\n"; return; }
    cout << "\n  " << result.size() << " vacant room(s), cheapest first:\n";
    displayRooms(result);
}

void searchMenu(const vector<Room>& rooms) {
    string key = readLine("  Enter room ID (e.g. P3-010) or part of a tenant name: ");
    if (inputClosed || key.empty()) return;
    int idx = findRoomById(rooms, toUpper(key));
    if (idx != -1) { displayRooms({rooms[idx]}); return; }
    vector<int> hits = searchByTenant(rooms, key);
    if (hits.empty()) { cout << "  Room not found and no tenant matches '" << key << "'.\n"; return; }
    vector<Room> list;
    for (int i : hits) list.push_back(rooms[i]);
    cout << "  " << list.size() << " tenant match(es):\n";
    displayRooms(list);
}

bool moveInTenant(vector<Room>& rooms) {
    string id = toUpper(readLine("  Room ID: "));
    if (inputClosed) return false;
    int idx = findRoomById(rooms, id);
    if (idx == -1) { cout << "  Room not found.\n"; return false; }
    if (rooms[idx].status != "Vacant") { cout << "  Room " << id << " is " << rooms[idx].status << ", not Vacant.\n"; return false; }
    string name = getNonEmpty("  Tenant name: ");
    if (inputClosed) return false;
    string date = getValidDate("  Move-in date (YYYY-MM-DD): ");
    if (inputClosed) return false;
    rooms[idx].status = "Occupied";
    rooms[idx].tenantName = name;
    rooms[idx].moveInDate = date;
    cout << "  " << name << " moved in to " << id << " (rent " << formatUSD(rooms[idx].monthlyRent) << "/month).\n";
    return true;
}

bool moveOutTenant(vector<Room>& rooms) {
    string id = toUpper(readLine("  Room ID: "));
    if (inputClosed) return false;
    int idx = findRoomById(rooms, id);
    if (idx == -1) { cout << "  Room not found.\n"; return false; }
    if (rooms[idx].status != "Occupied") { cout << "  Room " << id << " is not occupied.\n"; return false; }
    cout << "  " << rooms[idx].tenantName << " moved out of " << id << ". Room is now Vacant.\n";
    rooms[idx].status = "Vacant";
    rooms[idx].tenantName = "";
    rooms[idx].moveInDate = "";
    return true;
}

int nextTransactionId(const vector<Transaction>& transactions) {
    int maxId = 5000;
    for (const Transaction& t : transactions) maxId = max(maxId, t.id);
    return maxId + 1;
}

bool recordRentPayment(const vector<Room>& rooms, vector<Transaction>& transactions) {
    string id = toUpper(readLine("  Room ID: "));
    if (inputClosed) return false;
    int idx = findRoomById(rooms, id);
    if (idx == -1) { cout << "  Room not found.\n"; return false; }
    if (rooms[idx].status != "Occupied") { cout << "  Room " << id << " is not occupied; rent cannot be recorded.\n"; return false; }
    long long amount = getValidInt("  Amount paid (USD): ", 1, MAX_AMOUNT);
    if (inputClosed) return false;
    string date = getValidDate("  Payment date (YYYY-MM-DD): ");
    if (inputClosed) return false;
    // Iteration 4 bug fix: a payment dated before the move-in was accepted but never counted.
    if (date < rooms[idx].moveInDate) {
        cout << "  Payment date " << date << " is before " << rooms[idx].tenantName << "'s move-in date ("
             << rooms[idx].moveInDate << "). Not recorded.\n";
        return false;
    }
    Transaction t{nextTransactionId(transactions), date, rooms[idx].propertyId, id, "RENT", "Rent", amount, "Rent payment"};
    transactions.push_back(t);
    cout << "  Recorded " << formatUSD(amount) << " from " << rooms[idx].tenantName << " (" << id << "), txn " << t.id << ".\n";
    return true;
}

// CORE OPERATION 1: monthly cash flow per property.
// One pass over transactions; property lookup is linear over P = 6. O(T * P) time, O(P) space.
void monthlyCashFlowReport(const vector<Property>& properties, const vector<Transaction>& transactions, const string& month) {
    size_t n = properties.size();
    vector<long long> income(n, 0), expense(n, 0);
    int matched = 0;
    for (const Transaction& t : transactions) {
        if (t.date.substr(0, 7) != month) continue;
        int p = findPropertyIndex(properties, t.propertyId);
        if (p == -1) continue;
        matched++;
        if (t.type == "RENT") income[p] += t.amount;
        else expense[p] += t.amount;
    }
    cout << "\n  CASH FLOW REPORT FOR " << month << "\n";
    cout << "  " << left << setw(5) << "ID" << setw(22) << "Property" << right << setw(11) << "Income" << setw(11) << "Expenses"
         << setw(11) << "Net" << "\n";
    cout << "  " << string(60, '-') << "\n";
    long long tIn = 0, tOut = 0;
    for (size_t i = 0; i < n; i++) {
        cout << "  " << left << setw(5) << properties[i].id << setw(22) << properties[i].name << right << setw(11) << formatUSD(income[i])
             << setw(11) << formatUSD(expense[i]) << setw(11) << formatUSD(income[i] - expense[i]) << "\n";
        tIn += income[i];
        tOut += expense[i];
    }
    cout << "  " << string(60, '-') << "\n";
    cout << "  " << left << setw(27) << "TOTAL" << right << setw(11) << formatUSD(tIn) << setw(11) << formatUSD(tOut)
         << setw(11) << formatUSD(tIn - tOut) << "\n";
    if (matched == 0) cout << "  No transactions recorded for " << month << ".\n";
}

// ----------------------------------------------------------------------------
// Record expense (menu 7) and update room (menu 10) - completed in Iteration 4
// ----------------------------------------------------------------------------
const vector<string> EXPENSE_CATEGORIES = {"Maintenance", "Utilities", "Cleaning", "Repairs", "Other"};

bool recordExpense(const vector<Property>& properties, vector<Transaction>& transactions) {
    string prop = toUpper(readLine("  Property ID (P1-P6): "));
    if (inputClosed) return false;
    if (findPropertyIndex(properties, prop) == -1) { cout << "  No property with ID " << prop << ".\n"; return false; }
    string category;
    while (category.empty()) {
        string entered = toLower(readLine("  Category (Maintenance, Utilities, Cleaning, Repairs, Other): "));
        if (inputClosed) return false;
        for (const string& c : EXPENSE_CATEGORIES)
            if (toLower(c) == entered) category = c;
        if (category.empty()) cout << "  Unknown category. Choose one of the five listed.\n";
    }
    long long amount = getValidInt("  Amount (USD): ", 1, MAX_AMOUNT);
    if (inputClosed) return false;
    string date = getValidDate("  Date (YYYY-MM-DD): ");
    if (inputClosed) return false;
    string note = readLine("  Note (optional): ");
    if (inputClosed) return false;
    if (note.find(',') != string::npos) { cout << "  Note cannot contain commas. Not recorded.\n"; return false; }
    Transaction t{nextTransactionId(transactions), date, prop, "", "EXPENSE", category, amount, note.empty() ? category : note};
    transactions.push_back(t);
    cout << "  Recorded " << category << " expense of " << formatUSD(amount) << " for " << prop << " on " << date
         << ", txn " << t.id << ".\n";
    return true;
}

bool updateRoom(vector<Room>& rooms) {
    string id = toUpper(readLine("  Room ID: "));
    if (inputClosed) return false;
    int idx = findRoomById(rooms, id);
    if (idx == -1) { cout << "  Room not found.\n"; return false; }
    Room& r = rooms[idx];
    cout << "  " << r.id << ": rent " << formatUSD(r.monthlyRent) << ", status " << r.status << ".\n"
         << "  1. Change monthly rent   2. Mark under maintenance   3. Maintenance finished   0. Cancel\n";
    long long choice = getValidInt("  Choice: ", 0, 3);
    if (inputClosed || choice == 0) return false;
    if (choice == 1) {
        long long rent = getValidInt("  New monthly rent (USD): ", MIN_RENT, MAX_RENT);
        if (inputClosed) return false;
        if (rent == r.monthlyRent) { cout << "  Rent is already " << formatUSD(rent) << ". No change.\n"; return false; }
        cout << "  Rent for " << r.id << " changed from " << formatUSD(r.monthlyRent) << " to " << formatUSD(rent) << ".\n";
        r.monthlyRent = rent;
        return true;
    }
    if (choice == 2) {
        if (r.status != "Vacant") { cout << "  Only a vacant room can be marked under maintenance (" << r.id << " is " << r.status << ").\n"; return false; }
        r.status = "Maintenance";
        cout << "  " << r.id << " is now under maintenance.\n";
        return true;
    }
    if (r.status != "Maintenance") { cout << "  " << r.id << " is not under maintenance.\n"; return false; }
    r.status = "Vacant";
    cout << "  " << r.id << " is now Vacant and available.\n";
    return true;
}

// ----------------------------------------------------------------------------
// CORE PROBLEM: pending rent for a month.
// For every room that was occupied during the month, find the rent paid in that
// month and report rooms that paid less than their monthly rent.
// Both approaches return the same rows in room-ID order.
// ----------------------------------------------------------------------------
struct PendingRow {
    int room;        // index into rooms
    long long paid;  // rent paid in the month
};

struct AlgoStats {
    long long steps = 0;       // records examined + binary-search probes
    size_t auxBytes = 0;       // extra working memory, not counting the output rows
};

// A room is checked if it is occupied and the tenant moved in on or before the month.
bool isChecked(const Room& r, const string& month) {
    return r.status == "Occupied" && r.moveInDate.substr(0, 7) <= month;
}

// APPROACH 1 - nested loops. For each checked room, scan every transaction.
// Time O(R + C*T), C = checked rooms; auxiliary space O(1).
vector<PendingRow> pendingNested(const vector<Room>& rooms, const vector<Transaction>& transactions,
                                 const string& month, AlgoStats& st) {
    st = AlgoStats();
    vector<PendingRow> rows;
    for (size_t i = 0; i < rooms.size(); i++) {
        const Room& r = rooms[i];
        st.steps++;
        if (!isChecked(r, month)) continue;
        long long paid = 0;
        for (const Transaction& t : transactions) {
            st.steps++;
            if (t.type == "RENT" && t.roomId == r.id && t.date.compare(0, 7, month) == 0) paid += t.amount;
        }
        if (paid < r.monthlyRent) rows.push_back({static_cast<int>(i), paid});
    }
    return rows;
}

// Binary search that also counts its probes.
int findRoomByIdCounted(const vector<Room>& rooms, const string& id, long long& probes) {
    int low = 0, high = static_cast<int>(rooms.size()) - 1;
    while (low <= high) {
        int mid = low + (high - low) / 2;
        probes++;
        if (rooms[mid].id == id) return mid;
        if (rooms[mid].id < id) low = mid + 1;
        else high = mid - 1;
    }
    return -1;
}

// APPROACH 2 - single pass + binary search. One pass over the transactions sends
// each payment to its room's slot in paid[]; one pass over the rooms reports shortfalls.
// Precondition: rooms sorted by ID (kept by loadRooms). Time O(T log R + R); auxiliary space O(R).
vector<PendingRow> pendingIndexed(const vector<Room>& rooms, const vector<Transaction>& transactions,
                                  const string& month, AlgoStats& st) {
    st = AlgoStats();
    vector<long long> paid(rooms.size(), 0);
    st.auxBytes = paid.capacity() * sizeof(long long);
    for (const Transaction& t : transactions) {
        st.steps++;
        if (t.type != "RENT" || t.date.compare(0, 7, month) != 0) continue;
        int i = findRoomByIdCounted(rooms, t.roomId, st.steps);
        if (i != -1) paid[i] += t.amount;
    }
    vector<PendingRow> rows;
    for (size_t i = 0; i < rooms.size(); i++) {
        st.steps++;
        if (isChecked(rooms[i], month) && paid[i] < rooms[i].monthlyRent) rows.push_back({static_cast<int>(i), paid[i]});
    }
    return rows;
}

bool sameRows(const vector<PendingRow>& a, const vector<PendingRow>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
        if (a[i].room != b[i].room || a[i].paid != b[i].paid) return false;
    return true;
}

void pendingRentReport(const vector<Room>& rooms, const vector<Transaction>& transactions, const string& month) {
    AlgoStats st;
    vector<PendingRow> rows = pendingIndexed(rooms, transactions, month, st);   // the faster approach
    cout << "\n  PENDING RENT FOR " << month << "\n";
    cout << "  " << left << setw(9) << "Room" << setw(20) << "Tenant" << right << setw(8) << "Rent" << setw(9) << "Paid"
         << setw(9) << "Due" << "  Status\n";
    cout << "  " << string(64, '-') << "\n";
    int unpaid = 0, partial = 0, checked = 0;
    long long totalDue = 0;
    for (const Room& r : rooms)
        if (isChecked(r, month)) checked++;
    for (const PendingRow& row : rows) {
        const Room& r = rooms[row.room];
        long long due = r.monthlyRent - row.paid;
        if (row.paid == 0) unpaid++; else partial++;
        totalDue += due;
        cout << "  " << left << setw(9) << r.id << setw(20) << r.tenantName << right << setw(8) << formatUSD(r.monthlyRent)
             << setw(9) << formatUSD(row.paid) << setw(9) << formatUSD(due) << "  " << (row.paid == 0 ? "UNPAID" : "PARTIAL") << "\n";
    }
    cout << "  " << string(64, '-') << "\n";
    if (checked == 0) cout << "  No occupied rooms to check for " << month << ".\n";
    else if (unpaid + partial == 0) cout << "  All " << checked << " occupied rooms are fully paid for " << month << ".\n";
    else cout << "  " << unpaid << " unpaid, " << partial << " partial. Total outstanding: " << formatUSD(totalDue) << "\n";
}

// ----------------------------------------------------------------------------
// Timing helpers
// ----------------------------------------------------------------------------
struct Timing {
    double meanMs = 0, minMs = 0, sdMs = 0;
    int reps = 0, trials = 0;
};

// Runs fn in 'trials' trials. Each trial repeats fn enough times to last >= minTrialMs,
// so short runs are still measured reliably. Reports time per call.
template <typename Fn>
Timing timeIt(Fn fn, int trials, double minTrialMs) {
    using clock = chrono::steady_clock;
    auto t0 = clock::now();
    fn();  // warm-up, also used to choose the repeat count
    double once = chrono::duration<double, milli>(clock::now() - t0).count();
    int reps = once >= minTrialMs ? 1 : static_cast<int>(ceil(minTrialMs / max(once, 1e-4)));
    vector<double> perCall;
    for (int k = 0; k < trials; k++) {
        auto a = clock::now();
        for (int i = 0; i < reps; i++) fn();
        perCall.push_back(chrono::duration<double, milli>(clock::now() - a).count() / reps);
    }
    Timing tm;
    tm.reps = reps;
    tm.trials = trials;
    for (double x : perCall) tm.meanMs += x;
    tm.meanMs /= trials;
    tm.minMs = *min_element(perCall.begin(), perCall.end());
    for (double x : perCall) tm.sdMs += (x - tm.meanMs) * (x - tm.meanMs);
    tm.sdMs = trials > 1 ? sqrt(tm.sdMs / (trials - 1)) : 0.0;
    return tm;
}

volatile size_t benchSink = 0;   // keeps the optimizer from removing timed calls

// Menu 12: runs both approaches on the loaded data, checks they agree, and times them.
void compareAlgorithms(const vector<Room>& rooms, const vector<Transaction>& transactions) {
    string month = getValidMonth("  Month (YYYY-MM): ");
    if (inputClosed) return;
    AlgoStats s1, s2;
    vector<PendingRow> a = pendingNested(rooms, transactions, month, s1);
    vector<PendingRow> b = pendingIndexed(rooms, transactions, month, s2);
    Timing t1 = timeIt([&] { AlgoStats s; benchSink += pendingNested(rooms, transactions, month, s).size(); }, 5, 20.0);
    Timing t2 = timeIt([&] { AlgoStats s; benchSink += pendingIndexed(rooms, transactions, month, s).size(); }, 5, 20.0);
    cout << "\n  PENDING-RENT ALGORITHMS, " << rooms.size() << " rooms, " << transactions.size() << " transactions, " << month << "\n";
    cout << "  " << left << setw(30) << "Approach" << right << setw(12) << "ms / run" << setw(12) << "steps" << setw(12) << "aux bytes"
         << setw(8) << "rows\n";
    cout << "  " << string(73, '-') << "\n" << fixed << setprecision(4);
    cout << "  " << left << setw(30) << "1. Nested loops" << right << setw(12) << t1.meanMs << setw(12) << s1.steps << setw(12)
         << s1.auxBytes << setw(7) << a.size() << "\n";
    cout << "  " << left << setw(30) << "2. Single pass + binary search" << right << setw(12) << t2.meanMs << setw(12) << s2.steps
         << setw(12) << s2.auxBytes << setw(7) << b.size() << "\n";
    cout << setprecision(1);
    cout << "  Same result: " << (sameRows(a, b) ? "YES" : "NO - MISMATCH") << ".  ";
    if (rooms.empty() || transactions.empty()) cout << "Speed-up: n/a (no rooms or transactions to process)\n";
    else cout << "Speed-up: " << t1.meanMs / t2.meanMs << "x  (mean of 5 trials, " << t1.reps << " / " << t2.reps
              << " calls per trial)\n";
    cout.unsetf(ios::floatfield);
}

// ----------------------------------------------------------------------------
// Benchmark mode: synthetic datasets of increasing size
// ----------------------------------------------------------------------------
// Portable generator: xorshift64* gives identical numbers on every compiler
// (std::uniform_int_distribution and std::shuffle do not).
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed ? seed : 1) {}
    uint64_t next() { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return s * 2685821657736338717ULL; }
    int below(int n) { return static_cast<int>(next() % static_cast<uint64_t>(n)); }
};

struct Dataset {
    vector<Property> properties;
    vector<Room> rooms;
    vector<Transaction> transactions;
    string lastMonth;
};

// 6 properties x roomsPerProperty rooms; 'months' months of history starting 2024-01.
// Rooms: 90% occupied, 8% vacant, 2% maintenance; rent 310-365 in steps of 5.
// Each month every occupied room pays in full (94%), half (3%) or nothing (3%),
// and each property records 4 expenses. Payments inside a month are shuffled.
Dataset generateDataset(int roomsPerProperty, int months, uint64_t seed) {
    Rng rng(seed);
    Dataset d;
    for (int p = 1; p <= 6; p++) d.properties.push_back({"P" + to_string(p), "Property " + to_string(p), "Area " + to_string(p)});
    for (int p = 1; p <= 6; p++)
        for (int n = 1; n <= roomsPerProperty; n++) {
            ostringstream id;
            id << "P" << p << "-" << setw(3) << setfill('0') << n;
            Room r{id.str(), "P" + to_string(p), 310 + 5 * rng.below(12), "Vacant", "", ""};
            int roll = rng.below(100);
            if (roll < 90) { r.status = "Occupied"; r.tenantName = "Tenant " + r.id; r.moveInDate = "2023-12-01"; }
            else if (roll < 92) r.status = "Maintenance";
            d.rooms.push_back(r);
        }
    int txnId = 1;
    const char* cats[] = {"Maintenance", "Utilities", "Cleaning", "Repairs"};
    for (int m = 0; m < months; m++) {
        ostringstream ym;
        ym << 2024 + m / 12 << "-" << setw(2) << setfill('0') << (m % 12) + 1;
        d.lastMonth = ym.str();
        vector<Transaction> month;
        for (const Room& r : d.rooms) {
            if (r.status != "Occupied") continue;
            int roll = rng.below(100);
            if (roll >= 97) continue;                                      // unpaid
            long long amt = roll >= 94 ? r.monthlyRent / 2 : r.monthlyRent;  // partial or full
            month.push_back({0, ym.str() + "-0" + to_string(1 + rng.below(9)), r.propertyId, r.id, "RENT", "Rent", amt, "rent"});
        }
        for (const Property& p : d.properties)
            for (int k = 0; k < 4; k++)
                month.push_back({0, ym.str() + "-2" + to_string(rng.below(9)), p.id, "", "EXPENSE", cats[k], 100 + rng.below(900), "exp"});
        for (int i = static_cast<int>(month.size()) - 1; i > 0; i--) swap(month[i], month[rng.below(i + 1)]);  // Fisher-Yates
        for (Transaction& t : month) { t.id = txnId++; d.transactions.push_back(t); }
    }
    return d;
}

int runBenchmark(bool quick) {
    struct Case { string experiment; int roomsPerProperty; int months; };
    vector<Case> cases;
    if (quick) {
        cases = {{"A", 21, 12}, {"A", 105, 12}, {"A", 210, 12}};
    } else {
        for (int rpp : {21, 105, 210, 420, 840}) cases.push_back({"A", rpp, 12});   // grow rooms, 12 months
        for (int m : {3, 24, 48}) cases.push_back({"B", 210, m});                  // 1,260 rooms, grow history
    }
    const int trials = quick ? 1 : 5;
    const double minTrialMs = quick ? 1.0 : 100.0;
    ofstream csv("benchmark_results.csv");
    csv << "experiment,rooms,months,transactions,checked_rooms,pending_rows,algorithm,mean_ms,min_ms,sd_ms,trials,calls_per_trial,steps,aux_bytes,same_result\n";
    cout << "Pending-rent benchmark (" << (quick ? "quick" : "full") << "), " << trials << " trial(s) per point\n";
    cout << left << setw(4) << "Exp" << right << setw(7) << "Rooms" << setw(8) << "Months" << setw(9) << "Txns" << setw(13) << "A1 ms"
         << setw(13) << "A2 ms" << setw(10) << "Speedup" << setw(14) << "A1 steps" << setw(12) << "A2 steps" << setw(11) << "A2 aux B"
         << setw(7) << "Same" << "\n";
    bool allSame = true;
    for (const Case& c : cases) {
        Dataset d = generateDataset(c.roomsPerProperty, c.months, 7205);
        int checked = 0;
        for (const Room& r : d.rooms) if (isChecked(r, d.lastMonth)) checked++;
        AlgoStats s1, s2;
        vector<PendingRow> a = pendingNested(d.rooms, d.transactions, d.lastMonth, s1);
        vector<PendingRow> b = pendingIndexed(d.rooms, d.transactions, d.lastMonth, s2);
        bool same = sameRows(a, b);
        allSame = allSame && same;
        Timing t1 = timeIt([&] { AlgoStats s; benchSink += pendingNested(d.rooms, d.transactions, d.lastMonth, s).size(); }, trials, minTrialMs);
        Timing t2 = timeIt([&] { AlgoStats s; benchSink += pendingIndexed(d.rooms, d.transactions, d.lastMonth, s).size(); }, trials, minTrialMs);
        cout << left << setw(4) << c.experiment << right << setw(7) << d.rooms.size() << setw(8) << c.months << setw(9)
             << d.transactions.size() << fixed << setprecision(3) << setw(13) << t1.meanMs << setw(13) << t2.meanMs
             << setprecision(0) << setw(9) << t1.meanMs / t2.meanMs << "x" << setw(14) << s1.steps << setw(12) << s2.steps
             << setw(11) << s2.auxBytes << setw(7) << (same ? "yes" : "NO") << "\n";
        cout.unsetf(ios::floatfield);
        const Timing* tt[2] = {&t1, &t2};
        const AlgoStats* ss[2] = {&s1, &s2};
        for (int k = 0; k < 2; k++)
            csv << c.experiment << ',' << d.rooms.size() << ',' << c.months << ',' << d.transactions.size() << ',' << checked
                << ',' << a.size() << ',' << (k == 0 ? "nested" : "single_pass_binary") << ',' << setprecision(6) << tt[k]->meanMs
                << ',' << tt[k]->minMs << ',' << tt[k]->sdMs << ',' << tt[k]->trials << ',' << tt[k]->reps << ','
                << ss[k]->steps << ',' << ss[k]->auxBytes << ',' << (same ? "yes" : "no") << '\n';
    }
    cout << "Results written to benchmark_results.csv. Both approaches agree on every dataset: " << (allSame ? "YES" : "NO") << "\n";
    return allSame ? 0 : 1;
}

// ----------------------------------------------------------------------------
// Main program flow
// ----------------------------------------------------------------------------
int main(int argc, char* argv[]) {
    if (argc > 1 && string(argv[1]) == "--benchmark") return runBenchmark(argc > 2 && string(argv[2]) == "quick");
    string dataDir = argc > 1 ? argv[1] : "data";
    vector<Property> properties;
    vector<Room> rooms;
    vector<Transaction> transactions;

    cout << "Loading data from " << dataDir << "/ ...\n";
    if (!loadProperties(dataDir + "/properties.csv", properties))
        cout << "  Warning: could not open " << dataDir << "/properties.csv. Starting with no properties.\n";
    if (!loadRooms(dataDir + "/rooms.csv", rooms, properties))
        cout << "  Warning: could not open " << dataDir << "/rooms.csv. Starting with no rooms.\n";
    if (!loadTransactions(dataDir + "/transactions.csv", transactions, properties, rooms))
        cout << "  Warning: could not open " << dataDir << "/transactions.csv. Starting with no transactions.\n";
    cout << "Loaded " << properties.size() << " properties, " << rooms.size() << " rooms, "
         << transactions.size() << " transactions.\n";

    bool unsaved = false;
    while (true) {
        showMenu();
        long long choice = getValidInt("Choose an option: ", 0, 12);
        if (inputClosed) break;
        string month;
        switch (choice) {
            case 1: showOccupancyDashboard(properties, rooms); break;
            case 2: listAvailableRooms(rooms, properties); break;
            case 3: searchMenu(rooms); break;
            case 4: if (moveInTenant(rooms)) unsaved = true; break;
            case 5: if (moveOutTenant(rooms)) unsaved = true; break;
            case 6: if (recordRentPayment(rooms, transactions)) unsaved = true; break;
            case 7: if (recordExpense(properties, transactions)) unsaved = true; break;
            case 10: if (updateRoom(rooms)) unsaved = true; break;
            case 12: compareAlgorithms(rooms, transactions); break;
            case 8:
                month = getValidMonth("  Month (YYYY-MM): ");
                if (!inputClosed) monthlyCashFlowReport(properties, transactions, month);
                break;
            case 9:
                month = getValidMonth("  Month (YYYY-MM): ");
                if (!inputClosed) pendingRentReport(rooms, transactions, month);
                break;
            case 11:
                if (saveAll(dataDir, properties, rooms, transactions)) { cout << "  Saved to " << dataDir << "/.\n"; unsaved = false; }
                else cout << "  Error: could not write files in " << dataDir << "/.\n";
                break;
            case 0:
                if (unsaved) {
                    string ans = toLower(readLine("  You have unsaved changes. Save before exiting? (y/n): "));
                    if (ans == "y" || ans == "yes") {
                        if (saveAll(dataDir, properties, rooms, transactions)) cout << "  Saved.\n";
                        else cout << "  Error: could not save.\n";
                    }
                }
                cout << "Goodbye.\n";
                return 0;
        }
        if (inputClosed) break;
    }
    if (unsaved) cout << "Input ended with unsaved changes; nothing was written.\n";
    return 0;
}
