#include "AvlIndex.h"

#include <cmath>

using namespace std;

vector<Record*> AvlIndex::findEqual(const Value& key) const {
    const vector<Record*>* list = tree_.find(key);
    return list == nullptr ? vector<Record*>() : *list;
}

size_t AvlIndex::countEqual(const Value& key) const {
    const vector<Record*>* list = tree_.find(key);
    return list == nullptr ? 0 : list->size();
}

vector<Record*> AvlIndex::findRange(const Range& range) const {
    vector<Record*> out;
    tree_.collectRange(range, out);
    return out;
}

vector<Record*> AvlIndex::sorted(bool ascending, size_t limit) const {
    vector<Record*> out;
    tree_.collectOrdered(ascending, limit, out);
    return out;
}

vector<Record*> AvlIndex::minimum() const {
    const vector<Record*>* list = tree_.minimumRecords();
    return list == nullptr ? vector<Record*>() : *list;
}

vector<Record*> AvlIndex::maximum() const {
    const vector<Record*>* list = tree_.maximumRecords();
    return list == nullptr ? vector<Record*>() : *list;
}

vector<Record*> AvlIndex::topK(size_t k, bool highest) const {
    if (k == 0) return {};
    return sorted(!highest, k);
}

vector<string> AvlIndex::statistics() const {
    const size_t nodes = tree_.nodeCount();
    // The best possible height for this many nodes, for comparison.
    const int perfect = nodes == 0 ? 0 : static_cast<int>(ceil(log2(static_cast<double>(nodes) + 1.0)));
    return {
        "records indexed .... " + to_string(tree_.entryCount()),
        "nodes (distinct) ... " + to_string(nodes),
        "tree height ........ " + to_string(tree_.height()) + "  (a perfectly balanced tree would need " +
            to_string(perfect) + ")",
        "rotations so far ... " + to_string(tree_.rotationCount()),
    };
}
