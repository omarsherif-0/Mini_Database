#include "QueryEngine.h"

#include "HashTable.h"
#include "Sorting.h"

#include <chrono>

using namespace std;

namespace {

typedef chrono::steady_clock Clock;

double microsecondsSince(Clock::time_point start) {
    return chrono::duration<double, micro>(Clock::now() - start).count();
}

string indexLabel(const Index& index) { return index.kindName() + " index on " + index.fieldName(); }

}  // namespace

vector<Record*> QueryEngine::scan(const Database& db, const ConditionList& where) {
    vector<Record*> out;
    db.forEachRecord([&](Record* r) {
        if (where.matches(*r)) out.push_back(r);
    });
    return out;
}

const Index* QueryEngine::indexFor(const Condition& c) const {
    if (c.op == CompareOp::Equal) return db_.bestIndexFor(c.field, IndexCapability::ExactMatch);
    if (c.isRangeOp()) return db_.bestIndexFor(c.field, IndexCapability::Range);
    return nullptr;  // != and CONTAINS cannot use an index
}

vector<Record*> QueryEngine::runOnIndex(const Index& index, const Condition& c) {
    if (c.op == CompareOp::Equal) return index.findEqual(c.value);
    return index.findRange(c.toRange());
}

string QueryEngine::scanReason(const ConditionList& where) const {
    const Schema& schema = db_.schema();
    for (const Condition& c : where.conditions) {
        if (c.op == CompareOp::NotEqual) return "'!=' matches most records, no index can narrow it";
        if (c.op == CompareOp::Contains) return "CONTAINS needs a substring search, no index can do it";
        if (indexFor(c) == nullptr) {
            const string name = schema.field(c.field).name;
            if (c.isRangeOp() && db_.indexOn(c.field, IndexKind::Hash) != nullptr) {
                return "range on " + name + " needs an AVL index; a HASH index cannot answer ranges";
            }
            return "no suitable index on " + name;
        }
    }
    return "no usable index";
}

QueryResult QueryEngine::select(const ConditionList& where) const {
    const Clock::time_point start = Clock::now();
    QueryResult result;

    if (where.empty()) {
        result.records = scan(db_, where);
        result.examined = db_.recordCount();
        result.method = "FULL SCAN (no condition: every record)";
        result.microseconds = microsecondsSince(start);
        return result;
    }

    if (where.connector == Connector::And) {
        // Choose the driving condition: an indexed "=" with the fewest
        // matches beats an indexed range, which beats nothing.
        int bestRank = 3;
        size_t bestEstimate = 0;
        size_t driver = 0;
        const Index* driverIndex = nullptr;
        for (size_t i = 0; i < where.conditions.size(); ++i) {
            const Condition& c = where.conditions[i];
            const Index* index = indexFor(c);
            if (index == nullptr) continue;
            const int rank = c.op == CompareOp::Equal ? 1 : 2;
            const size_t estimate = c.op == CompareOp::Equal ? index->countEqual(c.value) : 0;
            if (rank < bestRank || (rank == bestRank && rank == 1 && estimate < bestEstimate)) {
                bestRank = rank;
                bestEstimate = estimate;
                driver = i;
                driverIndex = index;
            }
        }
        if (driverIndex != nullptr) {
            const Condition& d = where.conditions[driver];
            const vector<Record*> candidates = runOnIndex(*driverIndex, d);
            result.examined = candidates.size();
            for (Record* r : candidates) {
                if (where.matches(*r)) result.records.push_back(r);
            }
            result.usedIndex = true;
            result.method = indexLabel(*driverIndex) + " for '" + d.describe(db_.schema()) + "'";
            if (where.conditions.size() > 1) {
                result.method += ", other condition(s) checked on " + to_string(candidates.size()) + " candidate(s)";
            }
            result.microseconds = microsecondsSince(start);
            return result;
        }
    } else {
        // OR: usable only if every branch has an index.
        vector<const Index*> branchIndexes;
        for (const Condition& c : where.conditions) {
            const Index* index = indexFor(c);
            if (index == nullptr) break;
            branchIndexes.push_back(index);
        }
        if (branchIndexes.size() == where.conditions.size()) {
            HashTable<char> seen;  // record ids already in the result
            string label;
            for (size_t i = 0; i < where.conditions.size(); ++i) {
                const vector<Record*> part = runOnIndex(*branchIndexes[i], where.conditions[i]);
                result.examined += part.size();
                for (Record* r : part) {
                    bool inserted = false;
                    seen.getOrInsert(Value::number(static_cast<double>(r->id())), &inserted);
                    if (inserted) result.records.push_back(r);
                }
                if (i > 0) label += " + ";
                label += indexLabel(*branchIndexes[i]);
            }
            RecordSorter::sortById(result.records);  // present a union in id order
            result.usedIndex = true;
            result.method = label + " (union of the index results, duplicates removed)";
            result.microseconds = microsecondsSince(start);
            return result;
        }
    }

    result.records = scan(db_, where);
    result.examined = db_.recordCount();
    result.method = "FULL SCAN (" + scanReason(where) + ")";
    result.microseconds = microsecondsSince(start);
    return result;
}

QueryResult QueryEngine::sortedBy(size_t field, bool ascending, size_t limit) const {
    const Clock::time_point start = Clock::now();
    QueryResult result;
    if (const Index* index = db_.bestIndexFor(field, IndexCapability::Ordered)) {
        result.records = index->sorted(ascending, limit);
        result.examined = result.records.size();
        result.usedIndex = true;
        result.method = indexLabel(*index) + " (in-order traversal" + string(limit > 0 ? ", stopped early" : "") + ")";
    } else {
        db_.forEachRecord([&](Record* r) { result.records.push_back(r); });
        RecordSorter::sortByField(result.records, field, ascending);
        if (limit > 0 && result.records.size() > limit) result.records.resize(limit);
        result.examined = db_.recordCount();
        result.method = "FULL SCAN + merge sort (no AVL index on " + db_.schema().field(field).name + ")";
    }
    result.microseconds = microsecondsSince(start);
    return result;
}

QueryResult QueryEngine::top(size_t field, size_t k, bool highest) const {
    const Clock::time_point start = Clock::now();
    QueryResult result;
    if (const Index* index = db_.bestIndexFor(field, IndexCapability::Ordered)) {
        result.records = index->topK(k, highest);
        result.examined = result.records.size();
        result.usedIndex = true;
        result.method = indexLabel(*index) + " (" + string(highest ? "reverse " : "") +
                        "in-order traversal, stopped after " + to_string(k) + ")";
    } else {
        db_.forEachRecord([&](Record* r) { result.records.push_back(r); });
        RecordSorter::sortByField(result.records, field, !highest);
        if (result.records.size() > k) result.records.resize(k);
        result.examined = db_.recordCount();
        result.method = "FULL SCAN + merge sort (no AVL index on " + db_.schema().field(field).name + ")";
    }
    result.microseconds = microsecondsSince(start);
    return result;
}

QueryResult QueryEngine::extreme(size_t field, bool maximum) const {
    const Clock::time_point start = Clock::now();
    QueryResult result;
    if (const Index* index = db_.bestIndexFor(field, IndexCapability::Ordered)) {
        result.records = maximum ? index->maximum() : index->minimum();
        result.examined = result.records.size();
        result.usedIndex = true;
        result.method = indexLabel(*index) + " (" + (maximum ? "right-most" : "left-most") + " node)";
    } else {
        // One pass: keep every record that ties with the best value so far.
        db_.forEachRecord([&](Record* r) {
            if (result.records.empty()) {
                result.records.push_back(r);
                return;
            }
            const int c = r->get(field).compare(result.records[0]->get(field));
            if ((maximum && c > 0) || (!maximum && c < 0)) {
                result.records.clear();
                result.records.push_back(r);
            } else if (c == 0) {
                result.records.push_back(r);
            }
        });
        result.examined = db_.recordCount();
        result.method = "FULL SCAN (no AVL index on " + db_.schema().field(field).name + ")";
    }
    result.microseconds = microsecondsSince(start);
    return result;
}

QueryResult QueryEngine::byId(long id) const {
    ConditionList where;
    Condition c;
    c.field = Schema::kIdField;
    c.op = CompareOp::Equal;
    c.value = Value::number(static_cast<double>(id));
    where.conditions.push_back(c);
    return select(where);  // the primary HASH index on id answers it
}
