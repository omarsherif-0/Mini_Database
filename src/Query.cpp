#include "Query.h"

#include "TextUtils.h"

using namespace std;

namespace {

// Case-insensitive substring test used by CONTAINS.
bool containsIgnoreCase(const string& haystack, const string& needle) {
    return textutils::toLower(haystack).find(textutils::toLower(needle)) != string::npos;
}

string quoteIfText(const Value& v) { return v.isNumber() ? v.toString() : "\"" + v.toString() + "\""; }

}  // namespace

bool Condition::isRangeOp() const {
    return op == CompareOp::Less || op == CompareOp::LessEqual || op == CompareOp::Greater ||
           op == CompareOp::GreaterEqual || op == CompareOp::Between;
}

Range Condition::toRange() const {
    Range r;
    switch (op) {
        case CompareOp::Less: r.high = {true, value, false}; break;
        case CompareOp::LessEqual: r.high = {true, value, true}; break;
        case CompareOp::Greater: r.low = {true, value, false}; break;
        case CompareOp::GreaterEqual: r.low = {true, value, true}; break;
        case CompareOp::Between:
            r.low = {true, value, true};
            r.high = {true, value2, true};
            break;
        default: break;
    }
    return r;
}

bool Condition::matches(const Record& record) const {
    // Compared directly (no Range object) because a full scan calls this
    // once per record and building a Range would copy two Values each time.
    const Value& v = record.get(field);
    switch (op) {
        case CompareOp::Equal: return v.equals(value);
        case CompareOp::NotEqual: return !v.equals(value);
        case CompareOp::Less: return v.compare(value) < 0;
        case CompareOp::LessEqual: return v.compare(value) <= 0;
        case CompareOp::Greater: return v.compare(value) > 0;
        case CompareOp::GreaterEqual: return v.compare(value) >= 0;
        case CompareOp::Between: return v.compare(value) >= 0 && v.compare(value2) <= 0;
        case CompareOp::Contains: return containsIgnoreCase(v.toString(), value.toString());
    }
    return false;
}

string Condition::describe(const Schema& schema) const {
    const string name = schema.field(field).name;
    switch (op) {
        case CompareOp::Equal: return name + " = " + quoteIfText(value);
        case CompareOp::NotEqual: return name + " != " + quoteIfText(value);
        case CompareOp::Less: return name + " < " + quoteIfText(value);
        case CompareOp::LessEqual: return name + " <= " + quoteIfText(value);
        case CompareOp::Greater: return name + " > " + quoteIfText(value);
        case CompareOp::GreaterEqual: return name + " >= " + quoteIfText(value);
        case CompareOp::Between: return name + " BETWEEN " + quoteIfText(value) + " AND " + quoteIfText(value2);
        case CompareOp::Contains: return name + " CONTAINS " + quoteIfText(value);
    }
    return name;
}

bool ConditionList::matches(const Record& record) const {
    if (conditions.empty()) return true;
    if (connector == Connector::And) {
        for (const Condition& c : conditions) {
            if (!c.matches(record)) return false;
        }
        return true;
    }
    for (const Condition& c : conditions) {
        if (c.matches(record)) return true;
    }
    return false;
}

string ConditionList::describe(const Schema& schema) const {
    string text;
    for (size_t i = 0; i < conditions.size(); ++i) {
        if (i > 0) text += connector == Connector::And ? " AND " : " OR ";
        text += conditions[i].describe(schema);
    }
    return text;
}
