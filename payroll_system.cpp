/*
 * ======================================================================
 *  AAT 1 - Integrated C++ Application Development (BCS24306B)
 *  Project 6 : Employee Payroll and Leave Management System
 *  Student   : SUMUKHA S KANDIKERE      USN : 1GA25CS235     Sem/Sec : III D
 * ======================================================================
 *  Console, menu-driven application that maintains permanent and contract
 *  employees, records leave, calculates gross salary / deductions / net
 *  salary, prints salary slips, summarises the payroll and persists data
 *  in text files.
 *
 *  OOP concepts and where they are used
 *  ------------------------------------
 *  Classes / objects        : Employee (abstract), PermanentEmployee,
 *                             ContractEmployee, PayrollSystem, Stats<T>
 *  Constructors/destructors : default, parameterised, copy ctor (deep copy of
 *                             the dynamic name), destructors release memory
 *  static member            : Employee::totalEmployees, getTotalEmployees()
 *  friend function          : operator<< for Employee
 *  inline function          : getters in Employee, isPermanent() etc.
 *  Arrays/pointers/dynamic  : Employee** list (array of base-class pointers,
 *                             grown with new/delete), char* name, double[]
 *  Function overloading     : applyLeave(int) / applyLeave(int, string),
 *                             search(int) / search(string)
 *  Operator overloading     : ==, >, +=, <<
 *  Inheritance/polymorphism : abstract Employee -> Permanent/Contract; virtual
 *                             functions called through Employee*; virtual dtor
 *  Templates                : getMax<T>() function template, Stats<T> class
 *  Exception handling       : custom exception hierarchy (try/throw/catch)
 *  File I/O                 : employees.txt, salary_report.txt (ofstream /
 *                             ifstream), file-open failure handled
 * ======================================================================
 */

#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <cstring>
#include <string>
using namespace std;

// ----------------------------------------------------------------------
//  Constants
// ----------------------------------------------------------------------
const int    PERM_WORKING_DAYS   = 30;      // days used to compute LOP
const int    CONTRACT_WORK_DAYS  = 26;      // working days for contract staff
const int    MAX_LEAVE_PER_MONTH = 30;
const int    ANNUAL_LEAVE_QUOTA  = 24;      // paid leave for permanent staff
const double MAX_BASIC           = 1000000.0;
const double MAX_DAILY_RATE      = 100000.0;
const double MAX_ALLOWANCE       = 500000.0;
const char*  EMP_FILE            = "employees.txt";
const char*  REPORT_FILE         = "salary_report.txt";

// ----------------------------------------------------------------------
//  Exception classes
// ----------------------------------------------------------------------
class PayrollException : public exception {
protected:
    string msg;
public:
    explicit PayrollException(const string& m) : msg(m) {}
    virtual ~PayrollException() noexcept {}
    const char* what() const noexcept override { return msg.c_str(); }
};
class InvalidLeaveException      : public PayrollException { public: explicit InvalidLeaveException(const string& m)      : PayrollException("Invalid leave: " + m) {} };
class InvalidSalaryException     : public PayrollException { public: explicit InvalidSalaryException(const string& m)     : PayrollException("Invalid salary: " + m) {} };
class InvalidEmployeeException   : public PayrollException { public: explicit InvalidEmployeeException(const string& m)   : PayrollException("Invalid employee record: " + m) {} };
class EmployeeNotFoundException : public PayrollException { public: explicit EmployeeNotFoundException(const string& m) : PayrollException("Not found: " + m) {} };
class DuplicateEmployeeException: public PayrollException { public: explicit DuplicateEmployeeException(const string& m)  : PayrollException("Duplicate: " + m) {} };
class FileException              : public PayrollException { public: explicit FileException(const string& m)              : PayrollException("File error: " + m) {} };
class InvalidInputException      : public PayrollException { public: explicit InvalidInputException(const string& m)      : PayrollException("Invalid input: " + m) {} };
class EndOfInputException        : public PayrollException { public: EndOfInputException()                                : PayrollException("End of input") {} };

// ----------------------------------------------------------------------
//  Function template: returns the greater of two values (uses operator>)
// ----------------------------------------------------------------------
template <typename T>
const T& getMax(const T& a, const T& b) { return (a > b) ? a : b; }

// ----------------------------------------------------------------------
//  Class template: simple statistics over a dynamically allocated array
// ----------------------------------------------------------------------
template <typename T>
class Stats {
    T*  data;
    int n;
public:
    Stats(const T* src, int count) : data(nullptr), n(count) {
        if (n > 0) {
            data = new T[n];
            for (int i = 0; i < n; i++) data[i] = src[i];
        }
    }
    Stats(const Stats&) = delete;
    Stats& operator=(const Stats&) = delete;
    ~Stats() { delete[] data; }

    T total() const   { T s = T(); for (int i = 0; i < n; i++) s += data[i]; return s; }
    T average() const { return n ? total() / n : T(); }
    T maximum() const { T m = data[0]; for (int i = 1; i < n; i++) m = getMax(m, data[i]); return m; }
    T minimum() const { T m = data[0]; for (int i = 1; i < n; i++) if (data[i] < m) m = data[i]; return m; }
};

// ----------------------------------------------------------------------
//  Abstract base class : Employee
// ----------------------------------------------------------------------
class Employee {
protected:
    int     id;
    char*   name;              // dynamically allocated -> needs deep copy
    string  department;
    double  baseAmount;        // basic salary (permanent) / daily rate (contract)
    double  allowance;
    int     leaveThisMonth;    // total leave days taken this month
    int     unpaidDays;        // days of this month's leave treated as unpaid

    static int  totalEmployees;   // number of Employee objects currently alive
    static bool trace;            // prints constructor/destructor messages

    void copyName(const char* src) {
        name = new char[strlen(src) + 1];
        strcpy(name, src);
    }
    static void validateName(const char* n) {
        if (n == nullptr || strlen(n) == 0)
            throw InvalidEmployeeException("name cannot be empty");
        if (strchr(n, '|') != nullptr)
            throw InvalidEmployeeException("name cannot contain '|'");
    }
    // each category decides how many of the requested days are paid leave
    virtual int consumeLeaveBalance(int days) = 0;

public:
    // ---- constructors / destructor ----
    Employee() : id(0), name(nullptr), department("NA"), baseAmount(0), allowance(0),
                 leaveThisMonth(0), unpaidDays(0) {
        copyName("Unknown");
        totalEmployees++;
        if (trace) cout << "   [Employee default ctor]\n";
    }
    Employee(int i, const char* n, const string& dept, double base, double allow)
        : id(i), name(nullptr), department(dept), baseAmount(base), allowance(allow),
          leaveThisMonth(0), unpaidDays(0) {
        if (id <= 0)          throw InvalidEmployeeException("ID must be a positive number");
        validateName(n);
        if (dept.empty())     throw InvalidEmployeeException("department cannot be empty");
        if (allow < 0 || allow > MAX_ALLOWANCE)
            throw InvalidSalaryException("allowance must be between 0 and 500000");
        copyName(n);
        totalEmployees++;
        if (trace) cout << "   [Employee parameterised ctor: " << name << "]\n";
    }
    Employee(const Employee& o)                         // deep-copy constructor
        : id(o.id), name(nullptr), department(o.department), baseAmount(o.baseAmount),
          allowance(o.allowance), leaveThisMonth(o.leaveThisMonth), unpaidDays(o.unpaidDays) {
        copyName(o.name);
        totalEmployees++;
        if (trace) cout << "   [Employee copy ctor: " << name << "]\n";
    }
    Employee& operator=(const Employee& o) {
        if (this != &o) {
            char* tmp = new char[strlen(o.name) + 1];
            strcpy(tmp, o.name);
            delete[] name;
            name = tmp;
            id = o.id; department = o.department; baseAmount = o.baseAmount;
            allowance = o.allowance; leaveThisMonth = o.leaveThisMonth; unpaidDays = o.unpaidDays;
        }
        return *this;
    }
    virtual ~Employee() {
        if (trace) cout << "   [Employee destructor: " << name << "]\n";
        delete[] name;
        totalEmployees--;
    }

    // ---- inline getters ----
    int           getId()         const { return id; }
    const char*   getName()       const { return name; }
    const string& getDepartment() const { return department; }
    double        getBase()       const { return baseAmount; }
    double        getAllowance()  const { return allowance; }
    int           getLeaveThisMonth() const { return leaveThisMonth; }
    int           getUnpaidDays() const { return unpaidDays; }
    static int    getTotalEmployees()   { return totalEmployees; }
    static void   setTrace(bool t)      { trace = t; }

    void setName(const char* n) {
        validateName(n);
        char* tmp = new char[strlen(n) + 1];
        strcpy(tmp, n);
        delete[] name;
        name = tmp;
    }

    // ---- leave handling (function overloading) ----
    void applyLeave(int days) {
        if (days <= 0)
            throw InvalidLeaveException("leave days must be greater than 0");
        if (days > MAX_LEAVE_PER_MONTH)
            throw InvalidLeaveException("a single request cannot exceed 30 days");
        if (leaveThisMonth + days > MAX_LEAVE_PER_MONTH)
            throw InvalidLeaveException("total leave in a month cannot exceed 30 days (already "
                                        + to_string(leaveThisMonth) + ")");
        int paid = consumeLeaveBalance(days);
        leaveThisMonth += days;
        unpaidDays     += days - paid;
    }
    void applyLeave(int days, const string& reason) {       // overloaded version
        applyLeave(days);
        cout << "   Leave reason recorded: " << reason << "\n";
    }
    void resetMonth() { leaveThisMonth = 0; unpaidDays = 0; }
    void restoreLeave(int month, int unpaid) {              // used while loading files
        if (month < 0 || month > MAX_LEAVE_PER_MONTH || unpaid < 0 || unpaid > month)
            throw InvalidLeaveException("stored leave values are inconsistent");
        leaveThisMonth = month;
        unpaidDays = unpaid;
    }

    // ---- polymorphic interface ----
    virtual double calculateGross()      const = 0;
    virtual double calculateDeductions() const = 0;
    virtual string getType()             const = 0;
    virtual string toRecord()            const = 0;     // line written to employees.txt
    virtual void   writeSlip(ostream& os) const = 0;    // salary slip (screen or file)
    virtual Employee* clone()            const = 0;     // virtual copy constructor
    virtual int    getLeaveBalance()     const = 0;
    virtual bool   isPermanent()         const = 0;

    double calculateNet() const { return calculateGross() - calculateDeductions(); }
    void   displaySlip()  const { writeSlip(cout); }

    // ---- operator overloading ----
    bool operator==(const Employee& o) const { return id == o.id; }
    bool operator>(const Employee& o)  const { return calculateNet() > o.calculateNet(); }
    Employee& operator+=(int days) { applyLeave(days); return *this; }
    friend ostream& operator<<(ostream& os, const Employee& e);

protected:
    void slipHeader(ostream& os) const {
        os << "\n=========================================\n"
           << "            SALARY SLIP\n"
           << "=========================================\n"
           << " Employee ID : " << id << "\n"
           << " Name        : " << name << "\n"
           << " Department  : " << department << "\n"
           << " Category    : " << getType() << "\n"
           << "-----------------------------------------\n";
    }
    static void line(ostream& os, const string& label, double amt) {
        os << " " << left << setw(26) << label << right << setw(12) << fixed << setprecision(2) << amt << "\n";
    }
};
int  Employee::totalEmployees = 0;
bool Employee::trace          = false;

// one-line summary of an employee (friend function)
ostream& operator<<(ostream& os, const Employee& e) {
    os << left << setw(6) << e.id << setw(20) << e.name << setw(12) << e.department
       << setw(11) << e.getType() << right << setw(11) << fixed << setprecision(2) << e.baseAmount
       << setw(8) << e.leaveThisMonth << setw(8) << e.unpaidDays;
    return os;
}

// ----------------------------------------------------------------------
//  Derived class 1 : PermanentEmployee   (monthly salary with PF, tax, LOP)
// ----------------------------------------------------------------------
class PermanentEmployee : public Employee {
    int leaveBalance;                       // paid leave remaining this year

    int consumeLeaveBalance(int days) override {
        int paid = (days <= leaveBalance) ? days : leaveBalance;
        leaveBalance -= paid;
        return paid;
    }
public:
    PermanentEmployee() : Employee(), leaveBalance(ANNUAL_LEAVE_QUOTA) {}
    PermanentEmployee(int i, const char* n, const string& d, double basic,
                      double allow, int balance = ANNUAL_LEAVE_QUOTA)
        : Employee(i, n, d, basic, allow), leaveBalance(balance) {
        if (basic <= 0 || basic > MAX_BASIC)
            throw InvalidSalaryException("basic salary must be between 1 and 1000000");
        if (balance < 0 || balance > 365)
            throw InvalidLeaveException("leave balance must be between 0 and 365");
    }
    ~PermanentEmployee() {}

    double hra()      const { return 0.20 * baseAmount; }
    double da()       const { return 0.10 * baseAmount; }
    double pf()       const { return 0.12 * baseAmount; }
    double profTax()  const { return 200.0; }
    double lop()      const { return (baseAmount / PERM_WORKING_DAYS) * unpaidDays; }
    double incomeTax() const { return calculateGross() > 50000 ? 0.05 * calculateGross() : 0.0; }

    double calculateGross() const override { return baseAmount + hra() + da() + allowance; }
    double calculateDeductions() const override { return pf() + profTax() + incomeTax() + lop(); }
    string getType()  const override { return "Permanent"; }
    bool   isPermanent() const override { return true; }
    int    getLeaveBalance() const override { return leaveBalance; }
    void   setLeaveBalance(int b) { leaveBalance = b; }
    Employee* clone() const override { return new PermanentEmployee(*this); }

    string toRecord() const override {
        ostringstream o;
        o << fixed << setprecision(2) << "P|" << id << "|" << name << "|" << department << "|"
          << baseAmount << "|" << allowance << "|" << leaveBalance << "|"
          << leaveThisMonth << "|" << unpaidDays;
        return o.str();
    }
    void writeSlip(ostream& os) const override {
        slipHeader(os);
        os << " EARNINGS\n";
        line(os, "Basic Pay", baseAmount);
        line(os, "HRA (20% of basic)", hra());
        line(os, "DA (10% of basic)", da());
        line(os, "Allowances", allowance);
        line(os, "GROSS SALARY", calculateGross());
        os << " DEDUCTIONS\n";
        line(os, "Provident Fund (12%)", pf());
        line(os, "Professional Tax", profTax());
        line(os, "Income Tax (5% if>50000)", incomeTax());
        line(os, "Loss of Pay (" + to_string(unpaidDays) + " day)", lop());
        line(os, "TOTAL DEDUCTIONS", calculateDeductions());
        os << "-----------------------------------------\n";
        line(os, "NET SALARY", calculateNet());
        os << " Leave taken this month : " << leaveThisMonth << " (unpaid: " << unpaidDays << ")\n"
           << " Paid leave balance     : " << leaveBalance << " day(s)\n"
           << "=========================================\n";
    }
};

// ----------------------------------------------------------------------
//  Derived class 2 : ContractEmployee    (daily rate, TDS, all leave unpaid)
// ----------------------------------------------------------------------
class ContractEmployee : public Employee {
    int consumeLeaveBalance(int) override { return 0; }   // contract staff: no paid leave
public:
    ContractEmployee() : Employee() {}
    ContractEmployee(int i, const char* n, const string& d, double rate, double allow)
        : Employee(i, n, d, rate, allow) {
        if (rate <= 0 || rate > MAX_DAILY_RATE)
            throw InvalidSalaryException("daily rate must be between 1 and 100000");
    }
    ~ContractEmployee() {}

    int    daysPaid() const { int d = CONTRACT_WORK_DAYS - unpaidDays; return d > 0 ? d : 0; }
    double wages()    const { return baseAmount * daysPaid(); }
    double tds()      const { return 0.10 * calculateGross(); }

    double calculateGross() const override { return wages() + allowance; }
    double calculateDeductions() const override { return tds(); }
    string getType()  const override { return "Contract"; }
    bool   isPermanent() const override { return false; }
    int    getLeaveBalance() const override { return 0; }
    Employee* clone() const override { return new ContractEmployee(*this); }

    string toRecord() const override {
        ostringstream o;
        o << fixed << setprecision(2) << "C|" << id << "|" << name << "|" << department << "|"
          << baseAmount << "|" << allowance << "|" << leaveThisMonth << "|" << unpaidDays;
        return o.str();
    }
    void writeSlip(ostream& os) const override {
        slipHeader(os);
        os << " EARNINGS\n";
        line(os, "Daily Rate", baseAmount);
        os << " " << left << setw(26) << "Days Paid (of 26)" << right << setw(12) << daysPaid() << "\n";
        line(os, "Wages", wages());
        line(os, "Allowances", allowance);
        line(os, "GROSS SALARY", calculateGross());
        os << " DEDUCTIONS\n";
        line(os, "TDS (10% of gross)", tds());
        line(os, "TOTAL DEDUCTIONS", calculateDeductions());
        os << "-----------------------------------------\n";
        line(os, "NET SALARY", calculateNet());
        os << " Leave taken this month : " << leaveThisMonth << " (all unpaid for contract staff)\n"
           << "=========================================\n";
    }
};

// ----------------------------------------------------------------------
//  PayrollSystem : manages a dynamic array of Employee pointers
// ----------------------------------------------------------------------
class PayrollSystem {
    Employee** list;
    int size;
    int capacity;

    void grow() {                                   // double the capacity
        int newCap = capacity * 2;
        Employee** bigger = new Employee*[newCap];
        for (int i = 0; i < size; i++) bigger[i] = list[i];
        for (int i = size; i < newCap; i++) bigger[i] = nullptr;
        delete[] list;
        list = bigger;
        capacity = newCap;
    }
    int indexOf(int id) const {
        for (int i = 0; i < size; i++) if (list[i]->getId() == id) return i;
        return -1;
    }
    static Employee* parseRecord(const string& rec);

public:
    PayrollSystem() : list(nullptr), size(0), capacity(4) {
        list = new Employee*[capacity];
        for (int i = 0; i < capacity; i++) list[i] = nullptr;
    }
    PayrollSystem(const PayrollSystem&) = delete;
    PayrollSystem& operator=(const PayrollSystem&) = delete;
    ~PayrollSystem() {
        for (int i = 0; i < size; i++) { delete list[i]; list[i] = nullptr; }
        delete[] list;
        list = nullptr;
    }

    int count() const { return size; }

    void add(Employee* e) {                         // takes ownership of e
        if (indexOf(e->getId()) != -1) {
            int id = e->getId();
            delete e;                               // avoid leak on failure
            throw DuplicateEmployeeException("employee ID " + to_string(id) + " already exists");
        }
        if (size == capacity) grow();
        list[size++] = e;
    }

    Employee* search(int id) const {                // overload 1 : by ID
        int i = indexOf(id);
        if (i == -1) throw EmployeeNotFoundException("no employee with ID " + to_string(id));
        return list[i];
    }
    int search(const string& partName) const {      // overload 2 : by name, prints matches
        int found = 0;
        string key = partName;
        for (char& c : key) c = (char)tolower((unsigned char)c);
        for (int i = 0; i < size; i++) {
            string nm = list[i]->getName();
            for (char& c : nm) c = (char)tolower((unsigned char)c);
            if (nm.find(key) != string::npos) {
                if (found == 0) printHeader();
                cout << *list[i] << "\n";
                found++;
            }
        }
        return found;
    }

    void remove(int id) {
        int i = indexOf(id);
        if (i == -1) throw EmployeeNotFoundException("no employee with ID " + to_string(id));
        delete list[i];
        for (int j = i; j < size - 1; j++) list[j] = list[j + 1];
        list[--size] = nullptr;
    }

    void newMonth() { for (int i = 0; i < size; i++) list[i]->resetMonth(); }

    static void printHeader() {
        cout << left << setw(6) << "ID" << setw(20) << "Name" << setw(12) << "Dept"
             << setw(11) << "Category" << right << setw(11) << "Base/Rate"
             << setw(8) << "Leave" << setw(8) << "Unpaid" << "\n"
             << string(76, '-') << "\n";
    }
    void displayAll() const {
        if (size == 0) { cout << "No employees in the system.\n"; return; }
        printHeader();
        for (int i = 0; i < size; i++) cout << *list[i] << "\n";   // polymorphic getType()
        cout << string(76, '-') << "\nEmployees managed: " << size
             << "   (Employee objects alive in memory: " << Employee::getTotalEmployees() << ")\n";
    }

    void summary() const {
        if (size == 0) { cout << "No employees in the system.\n"; return; }
        double* net = new double[size];
        double totGross = 0, totDed = 0;
        int perm = 0, contract = 0;
        const Employee* top = list[0];
        for (int i = 0; i < size; i++) {
            net[i] = list[i]->calculateNet();
            totGross += list[i]->calculateGross();
            totDed   += list[i]->calculateDeductions();
            if (list[i]->isPermanent()) perm++; else contract++;
            top = &getMax(*top, *list[i]);                 // template + operator>
        }
        {
            Stats<double> st(net, size);                    // class template
            cout << "\n============ PAYROLL SUMMARY ============\n"
                 << fixed << setprecision(2)
                 << " Total employees       : " << size << " (Permanent " << perm << ", Contract " << contract << ")\n"
                 << " Total gross salary    : " << totGross << "\n"
                 << " Total deductions      : " << totDed << "\n"
                 << " TOTAL NET PAYROLL     : " << st.total() << "\n"
                 << " Average net salary    : " << st.average() << "\n"
                 << " Highest net salary    : " << st.maximum() << " (" << top->getName() << ", ID " << top->getId() << ")\n"
                 << " Lowest net salary     : " << st.minimum() << "\n"
                 << "=========================================\n";
        }
        delete[] net;
    }

    void showAllSlips() const { for (int i = 0; i < size; i++) list[i]->displaySlip(); }

    // ---------------- file handling ----------------
    void save() const {
        ofstream fout(EMP_FILE);
        if (!fout) throw FileException(string("cannot open ") + EMP_FILE + " for writing");
        for (int i = 0; i < size; i++) fout << list[i]->toRecord() << "\n";
        fout.close();

        ofstream rep(REPORT_FILE);
        if (!rep) throw FileException(string("cannot open ") + REPORT_FILE + " for writing");
        rep << "MONTHLY PAYROLL REPORT\n";
        for (int i = 0; i < size; i++) list[i]->writeSlip(rep);
        double tg = 0, td = 0;
        for (int i = 0; i < size; i++) { tg += list[i]->calculateGross(); td += list[i]->calculateDeductions(); }
        rep << fixed << setprecision(2) << "\nTotal gross : " << tg << "\nTotal deductions : " << td
            << "\nTotal net payroll : " << tg - td << "\n";
        rep.close();
    }

    int load() {                                   // returns number of records loaded
        ifstream fin(EMP_FILE);
        if (!fin) throw FileException(string("cannot open ") + EMP_FILE + " (save some records first)");
        string rec;
        int lineNo = 0, loaded = 0, skipped = 0;
        while (getline(fin, rec)) {
            lineNo++;
            if (rec.empty()) continue;
            try {
                add(parseRecord(rec));
                loaded++;
            } catch (const exception& e) {
                skipped++;
                cout << "   Line " << lineNo << " skipped -> " << e.what() << "\n";
            }
        }
        fin.close();
        if (skipped) cout << "   " << skipped << " bad record(s) skipped.\n";
        return loaded;
    }

    static void displayFile() {
        ifstream fin(EMP_FILE);
        if (!fin) throw FileException(string("cannot open ") + EMP_FILE);
        string rec;
        int n = 0;
        cout << "--- contents of " << EMP_FILE << " ---\n";
        while (getline(fin, rec)) { cout << rec << "\n"; n++; }
        cout << "--- " << n << " record(s) ---\n";
    }
};

// Builds an employee from one line of employees.txt; throws on bad data
Employee* PayrollSystem::parseRecord(const string& rec) {
    string f[10];
    int n = 0;
    stringstream ss(rec);
    string tok;
    while (n < 10 && getline(ss, tok, '|')) f[n++] = tok;
    try {
        if (n == 9 && f[0] == "P") {
            PermanentEmployee* p = new PermanentEmployee(stoi(f[1]), f[2].c_str(), f[3],
                                       stod(f[4]), stod(f[5]), stoi(f[6]));
            try { p->restoreLeave(stoi(f[7]), stoi(f[8])); }
            catch (...) { delete p; throw; }
            return p;
        }
        if (n == 8 && f[0] == "C") {
            ContractEmployee* c = new ContractEmployee(stoi(f[1]), f[2].c_str(), f[3],
                                       stod(f[4]), stod(f[5]));
            try { c->restoreLeave(stoi(f[6]), stoi(f[7])); }
            catch (...) { delete c; throw; }
            return c;
        }
    } catch (const invalid_argument&) {
        throw InvalidEmployeeException("non-numeric value in record");
    } catch (const out_of_range&) {
        throw InvalidEmployeeException("number out of range in record");
    }
    throw InvalidEmployeeException("unrecognised record format");
}

// ----------------------------------------------------------------------
//  Input helpers (every read is validated)
// ----------------------------------------------------------------------
string readLine(const string& prompt) {
    cout << prompt;
    string s;
    if (!getline(cin, s)) throw EndOfInputException();
    size_t a = s.find_first_not_of(" \t\r");
    size_t b = s.find_last_not_of(" \t\r");
    return (a == string::npos) ? "" : s.substr(a, b - a + 1);
}
int readInt(const string& prompt) {
    string s = readLine(prompt);
    try {
        size_t pos;
        int v = stoi(s, &pos);
        if (pos != s.size()) throw InvalidInputException("'" + s + "' is not a whole number");
        return v;
    } catch (const invalid_argument&) {
        throw InvalidInputException("'" + s + "' is not a whole number");
    } catch (const out_of_range&) {
        throw InvalidInputException("number too large");
    }
}
double readDouble(const string& prompt) {
    string s = readLine(prompt);
    try {
        size_t pos;
        double v = stod(s, &pos);
        if (pos != s.size()) throw InvalidInputException("'" + s + "' is not a number");
        return v;
    } catch (const invalid_argument&) {
        throw InvalidInputException("'" + s + "' is not a number");
    } catch (const out_of_range&) {
        throw InvalidInputException("number too large");
    }
}

// ----------------------------------------------------------------------
//  Menu actions
// ----------------------------------------------------------------------
void addEmployee(PayrollSystem& ps, bool permanent) {
    int id = readInt("Employee ID           : ");
    string name = readLine("Name                  : ");
    string dept = readLine("Department            : ");
    double base = readDouble(permanent ? "Basic salary (monthly) : " : "Daily rate             : ");
    double allow = readDouble("Allowances            : ");
    Employee* e;
    if (permanent) e = new PermanentEmployee(id, name.c_str(), dept, base, allow);
    else           e = new ContractEmployee(id, name.c_str(), dept, base, allow);
    ps.add(e);
    cout << ">> " << e->getType() << " employee added successfully.\n";
}

void recordLeave(PayrollSystem& ps) {
    int id = readInt("Employee ID : ");
    Employee* e = ps.search(id);                       // may throw
    int days = readInt("Leave days  : ");
    string reason = readLine("Reason (optional) : ");
    if (reason.empty()) *e += days;                    // operator+=
    else                e->applyLeave(days, reason);   // overloaded applyLeave
    cout << ">> Leave recorded. Leave this month: " << e->getLeaveThisMonth()
         << ", unpaid: " << e->getUnpaidDays();
    if (e->isPermanent()) cout << ", paid-leave balance: " << e->getLeaveBalance();
    cout << "\n";
}

void copyDemo(PayrollSystem& ps) {
    int id = readInt("Employee ID to copy : ");
    Employee* original = ps.search(id);
    cout << "Employee objects alive before copy: " << Employee::getTotalEmployees() << "\n";
    Employee::setTrace(true);
    Employee* copy = original->clone();                // copy constructor via clone()
    copy->setName("Copy Of Employee");                 // change only the copy
    cout << "Original name : " << original->getName() << "\n"
         << "Copy name     : " << copy->getName() << "   (deep copy: original unaffected)\n"
         << "Objects alive  : " << Employee::getTotalEmployees() << "\n"
         << "Original == copy (same ID)? " << ((*original == *copy) ? "yes" : "no") << "\n";
    delete copy;                                       // virtual destructor
    Employee::setTrace(false);
    cout << "Objects alive after delete: " << Employee::getTotalEmployees() << "\n";
}

void showMenu() {
    cout << "\n====== EMPLOYEE PAYROLL & LEAVE MANAGEMENT ======\n"
         << " 1. Add permanent employee      8. Display salary slip\n"
         << " 2. Add contract employee       9. Payroll summary\n"
         << " 3. Record leave               10. Delete employee\n"
         << " 4. Start new month (reset)    11. Save records to files\n"
         << " 5. Search employee by ID      12. Load records from file\n"
         << " 6. Search employee by name    13. Display saved file\n"
         << " 7. Display all employees      14. Copy-constructor demo\n"
         << " 0. Save and exit\n"
         << "Enter choice: ";
}

// ----------------------------------------------------------------------
//  main
// ----------------------------------------------------------------------
int main() {
    PayrollSystem ps;
    cout << "Employee Payroll and Leave Management System\n";
    try {                                               // auto-load previous data
        int n = ps.load();
        cout << n << " record(s) loaded from " << EMP_FILE << ".\n";
    } catch (const FileException&) {
        cout << "No saved data found. Starting with an empty system.\n";
    }

    bool running = true;
    while (running) {
        try {
            showMenu();
            int choice = readInt("");
            switch (choice) {
            case 1: addEmployee(ps, true);  break;
            case 2: addEmployee(ps, false); break;
            case 3: recordLeave(ps);        break;
            case 4: ps.newMonth(); cout << ">> Leave counters reset for the new month.\n"; break;
            case 5: {
                Employee* e = ps.search(readInt("Employee ID : "));
                PayrollSystem::printHeader();
                cout << *e << "\n";
                break;
            }
            case 6: {
                int n = ps.search(readLine("Name (or part of name) : "));
                if (n == 0) throw EmployeeNotFoundException("no employee matches that name");
                cout << n << " match(es) found.\n";
                break;
            }
            case 7: ps.displayAll(); break;
            case 8: ps.search(readInt("Employee ID : "))->displaySlip(); break;
            case 9: ps.summary(); break;
            case 10: {
                int id = readInt("Employee ID to delete : ");
                ps.remove(id);
                cout << ">> Employee " << id << " deleted.\n";
                break;
            }
            case 11: ps.save(); cout << ">> Saved to " << EMP_FILE << " and " << REPORT_FILE << ".\n"; break;
            case 12: {
                PayrollSystem::printHeader();
                int n = ps.load();
                cout << ">> " << n << " new record(s) loaded.\n";
                break;
            }
            case 13: PayrollSystem::displayFile(); break;
            case 14: copyDemo(ps); break;
            case 0:  ps.save(); cout << ">> Data saved. Goodbye!\n"; running = false; break;
            default: throw InvalidInputException("menu choice must be between 0 and 14");
            }
        }
        catch (const EndOfInputException&) {
            cout << "\nInput ended. Saving and exiting.\n";
            try { ps.save(); } catch (const exception& e) { cout << e.what() << "\n"; }
            running = false;
        }
        catch (const exception& e) {                    // all payroll exceptions + std ones
            cout << "!! ERROR: " << e.what() << "\n";
        }
    }
    return 0;
}
