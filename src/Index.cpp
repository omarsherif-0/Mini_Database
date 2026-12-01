#include "Index.h"

#include "AvlIndex.h"
#include "HashIndex.h"

using namespace std;

bool Range::aboveLow(const Value& v) const {
    if (!low.present) return true;
    const int c = v.compare(low.value);
    return low.inclusive ? c >= 0 : c > 0;
}

bool Range::belowHigh(const Value& v) const {
    if (!high.present) return true;
    const int c = v.compare(high.value);
    return high.inclusive ? c <= 0 : c < 0;
}

bool Range::contains(const Value& v) const { return aboveLow(v) && belowHigh(v); }

void Index::unsupported(const string& operation) const {
    throw UnsupportedIndexOperation(kindName() + " index on '" + fieldName_ + "' does not support " + operation);
}

vector<Record*> Index::findRange(const Range&) const {
    unsupported("range queries");
    return {};
}

vector<Record*> Index::sorted(bool, size_t) const {
    unsupported("sorted listing");
    return {};
}

vector<Record*> Index::minimum() const {
    unsupported("minimum");
    return {};
}

vector<Record*> Index::maximum() const {
    unsupported("maximum");
    return {};
}

vector<Record*> Index::topK(size_t, bool) const {
    unsupported("top-k");
    return {};
}

string Index::structure(size_t) const {
    return "A " + kindName() + " index has no tree structure to draw.";
}

unique_ptr<Index> createIndex(IndexKind kind, const string& fieldName, size_t fieldIndex) {
    if (kind == IndexKind::Hash) return unique_ptr<Index>(new HashIndex(fieldName, fieldIndex));
    return unique_ptr<Index>(new AvlIndex(fieldName, fieldIndex));
}

string indexKindName(IndexKind kind) { return kind == IndexKind::Hash ? "HASH" : "AVL"; }
