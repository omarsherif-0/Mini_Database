#include "Value.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>

using namespace std;

namespace {

char lowerAscii(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

// Final mixing step (xor-shift + multiply by the 64-bit golden ratio). It
// makes nearby inputs (ids 1, 2, 3 ...) land in unrelated buckets.
uint64_t mix(uint64_t h) {
    h ^= h >> 33;
    h *= 0x9E3779B97F4A7C15ULL;
    h ^= h >> 29;
    return h;
}

}  // namespace

Value::Value() : type_(FieldType::Number), number_(0.0) {}

Value Value::number(double n) {
    Value v;
    v.type_ = FieldType::Number;
    v.number_ = (n == 0.0) ? 0.0 : n;  // turns -0.0 into 0.0 so they hash alike
    return v;
}

Value Value::text(const string& s) {
    Value v;
    v.type_ = FieldType::Text;
    v.text_ = s;
    return v;
}

int Value::compare(const Value& other) const {
    if (type_ != other.type_) return type_ == FieldType::Number ? -1 : 1;
    if (type_ == FieldType::Number) {
        if (number_ < other.number_) return -1;
        if (number_ > other.number_) return 1;
        return 0;
    }
    const size_t n = text_.size() < other.text_.size() ? text_.size() : other.text_.size();
    for (size_t i = 0; i < n; ++i) {
        const char a = lowerAscii(text_[i]);
        const char b = lowerAscii(other.text_[i]);
        if (a != b) return static_cast<unsigned char>(a) < static_cast<unsigned char>(b) ? -1 : 1;
    }
    if (text_.size() == other.text_.size()) return 0;
    return text_.size() < other.text_.size() ? -1 : 1;
}

uint64_t Value::hash() const {
    if (type_ == FieldType::Number) {
        // Whole numbers (the common case) are hashed as integers; other
        // numbers by their bit pattern. Equal doubles have equal bits once
        // -0.0 has been normalised in number().
        if (fabs(number_) < 9.0e15 && number_ == floor(number_)) {
            return mix(static_cast<uint64_t>(static_cast<int64_t>(number_)) * 2u + 1u);
        }
        uint64_t bits = 0;
        memcpy(&bits, &number_, sizeof(bits));
        return mix(bits);
    }
    // Polynomial hash over the lower-cased bytes (base 131, a prime larger
    // than any ASCII code), so "Man City" and "man city" hash alike.
    uint64_t h = 1469598103934665603ULL;
    for (char c : text_) h = h * 131u + static_cast<unsigned char>(lowerAscii(c));
    return mix(h);
}

string Value::toString() const {
    if (type_ == FieldType::Text) return text_;
    if (fabs(number_) < 9.0e15 && number_ == floor(number_)) {
        return to_string(static_cast<long long>(number_));
    }
    ostringstream out;
    out.precision(6);
    out << number_;
    return out.str();
}

bool Value::parse(const string& raw, FieldType type, Value& out, string& error) {
    size_t begin = 0, end = raw.size();
    while (begin < end && (raw[begin] == ' ' || raw[begin] == '\t' || raw[begin] == '\r')) ++begin;
    while (end > begin && (raw[end - 1] == ' ' || raw[end - 1] == '\t' || raw[end - 1] == '\r')) --end;
    const string s = raw.substr(begin, end - begin);

    if (type == FieldType::Text) {
        if (s.empty()) {
            error = "text values cannot be empty";
            return false;
        }
        if (s.find('|') != string::npos || s.find('\n') != string::npos) {
            error = "text values cannot contain '|' or line breaks";
            return false;
        }
        out = Value::text(s);
        return true;
    }

    if (s.empty()) {
        error = "a number is required";
        return false;
    }
    // strtod accepts "inf", "nan" and hex; we only allow plain decimal numbers.
    for (char c : s) {
        const bool allowed = (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E';
        if (!allowed) {
            error = "\"" + s + "\" is not a number";
            return false;
        }
    }
    char* stop = nullptr;
    const double n = strtod(s.c_str(), &stop);
    if (stop == s.c_str() || *stop != '\0' || !isfinite(n)) {
        error = "\"" + s + "\" is not a number";
        return false;
    }
    out = Value::number(n);
    return true;
}
