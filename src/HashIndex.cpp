#include "HashIndex.h"

#include "TextUtils.h"

using namespace std;

void HashIndex::insert(const Value& key, Record* record) {
    table_.getOrInsert(key).push_back(record);
    ++entries_;
}

bool HashIndex::remove(const Value& key, Record* record) {
    vector<Record*>* list = table_.find(key);
    if (list == nullptr) return false;
    for (size_t i = 0; i < list->size(); ++i) {
        if ((*list)[i] == record) {
            list->erase(list->begin() + static_cast<ptrdiff_t>(i));
            --entries_;
            // No record has this value any more: drop the key so it does not
            // count as a distinct value or lengthen its chain.
            if (list->empty()) table_.remove(key);
            return true;
        }
    }
    return false;
}

void HashIndex::clear() {
    table_.clear();
    entries_ = 0;
}

vector<Record*> HashIndex::findEqual(const Value& key) const {
    const vector<Record*>* list = table_.find(key);
    return list == nullptr ? vector<Record*>() : *list;
}

size_t HashIndex::countEqual(const Value& key) const {
    const vector<Record*>* list = table_.find(key);
    return list == nullptr ? 0 : list->size();
}

vector<string> HashIndex::statistics() const {
    return {
        "records indexed .... " + to_string(entries_),
        "distinct values .... " + to_string(table_.size()),
        "buckets ............ " + to_string(table_.bucketCount()) + "  (" +
            to_string(table_.usedBuckets()) + " in use)",
        "load factor ........ " + textutils::formatFixed(table_.loadFactor(), 3) + "  (grows above " +
            textutils::formatFixed(HashTable<vector<Record*>>::kMaxLoadFactor, 2) + ")",
        "longest chain ...... " + to_string(table_.longestChain()),
        "automatic resizes .. " + to_string(table_.resizeCount()),
    };
}
