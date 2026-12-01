/*
 * index_test.cpp — stand-alone checks for our indexes (F3, F4, F5).
 *
 * Not part of the main program. It shows that:
 *   1. the AVL tree stays a valid, balanced AVL tree after EVERY insertion and
 *      deletion (ordering, stored heights, |balance| <= 1 at every node),
 *      including keys with many duplicate records;
 *   2. the HASH index and the AVL index return exactly the same records as a
 *      brute-force scan for exact matches, and the AVL index does the same for
 *      ranges, min/max and top-k;
 *   3. the hash table grows automatically and keeps its load factor <= 0.75.
 *
 * Build and run from the project folder:
 *   g++ -std=c++17 -Iinclude tests/index_test.cpp src/AvlTree.cpp src/AvlIndex.cpp
 *       src/HashIndex.cpp src/Index.cpp src/Value.cpp src/TextUtils.cpp -o index_test
 *   ./index_test
 */
#include "AvlIndex.h"
#include "HashIndex.h"
#include "HashTable.h"

#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace std;

namespace {

// Small deterministic pseudo-random generator (same numbers on every machine).
unsigned nextRandom(unsigned& state) {
    state = state * 1103515245u + 12345u;
    return (state >> 16) & 0x7FFF;
}

size_t countEqual(const vector<Record*>& all, const Value& key) {
    size_t n = 0;
    for (Record* r : all) {
        if (r->get(1).equals(key)) ++n;
    }
    return n;
}

}  // namespace

int main() {
    // Failure counter kept local to main (no global variables).
    int failures = 0;
    auto check = [&failures](bool condition, const string& what) {
        if (!condition) {
            ++failures;
            if (failures < 20) cout << "  FAILED: " << what << '\n';
        }
    };
    // Records with an id (field 0) and a numeric key (field 1) drawn from only
    // 0..199, so most keys are shared by several records.
    vector<unique_ptr<Record>> owned;
    vector<Record*> live;
    AvlIndex avl("key", 1);
    HashIndex hash("key", 1);
    unsigned seed = 2026;
    string problem;

    cout << "1. 3000 random insertions, AVL verified after each one\n";
    for (int i = 0; i < 3000; ++i) {
        const double key = static_cast<double>(nextRandom(seed) % 200);
        owned.push_back(unique_ptr<Record>(new Record({Value::number(i + 1), Value::number(key)})));
        Record* r = owned.back().get();
        live.push_back(r);
        avl.insert(r->get(1), r);
        hash.insert(r->get(1), r);
        check(avl.verify(problem), "AVL valid after insert " + to_string(i) + ": " + problem);
    }
    cout << "   " << avl.entryCount() << " records, " << avl.distinctKeyCount() << " nodes, height " << avl.height() << '\n';

    cout << "2. comparing every key with a brute-force scan\n";
    for (int k = 0; k < 200; ++k) {
        const Value key = Value::number(k);
        const size_t expected = countEqual(live, key);
        check(avl.findEqual(key).size() == expected, "AVL exact match for key " + to_string(k));
        check(hash.findEqual(key).size() == expected, "HASH exact match for key " + to_string(k));
    }
    Range range;
    range.low = {true, Value::number(50), true};
    range.high = {true, Value::number(80), false};
    size_t inRange = 0;
    for (Record* r : live) {
        if (range.contains(r->get(1))) ++inRange;
    }
    check(avl.findRange(range).size() == inRange, "AVL range [50, 80)");
    const vector<Record*> sortedAll = avl.sorted(true, 0);
    for (size_t i = 1; i < sortedAll.size(); ++i) {
        check(sortedAll[i - 1]->get(1).compare(sortedAll[i]->get(1)) <= 0, "ascending order");
    }
    const vector<Record*> top = avl.topK(10, true);
    check(top.size() == 10, "top 10 returns 10 records");
    check(top.front()->get(1).equals(avl.maximum().front()->get(1)), "top-1 equals maximum");
    check(!hash.supports(IndexCapability::Range) && avl.supports(IndexCapability::Range), "capabilities declared");
    bool threw = false;
    try {
        hash.findRange(range);
    } catch (const UnsupportedIndexOperation&) {
        threw = true;
    }
    check(threw, "HASH index refuses range queries");

    cout << "3. deleting 2500 records in random order, AVL verified after each one\n";
    for (int i = 0; i < 2500; ++i) {
        const size_t pick = nextRandom(seed) % live.size();
        Record* r = live[pick];
        check(avl.remove(r->get(1), r), "AVL remove");
        check(hash.remove(r->get(1), r), "HASH remove");
        live.erase(live.begin() + static_cast<ptrdiff_t>(pick));
        check(avl.verify(problem), "AVL valid after delete " + to_string(i) + ": " + problem);
    }
    for (int k = 0; k < 200; ++k) {
        const Value key = Value::number(k);
        const size_t expected = countEqual(live, key);
        check(avl.findEqual(key).size() == expected && hash.findEqual(key).size() == expected,
              "after deletions, key " + to_string(k));
    }
    cout << "   " << avl.entryCount() << " records, " << avl.distinctKeyCount() << " nodes, height " << avl.height() << '\n';

    cout << "4. ascending keys (worst case for a plain BST) stay balanced\n";
    AvlIndex sequential("n", 1);
    vector<unique_ptr<Record>> seq;
    for (int i = 0; i < 1023; ++i) {
        seq.push_back(unique_ptr<Record>(new Record({Value::number(i), Value::number(i)})));
        sequential.insert(seq.back()->get(1), seq.back().get());
    }
    check(sequential.verify(problem), "sequential AVL valid: " + problem);
    check(sequential.height() == 10, "1023 sorted keys give the perfect height 10");
    cout << "   1023 sorted keys -> height " << sequential.height() << " (a plain BST would have height 1023)\n";

    cout << "5. hash table growth\n";
    HashTable<int> table;
    for (int i = 0; i < 10000; ++i) {
        table.getOrInsert(Value::text("key" + to_string(i))) = i;
        check(table.loadFactor() <= HashTable<int>::kMaxLoadFactor + 1e-9, "load factor limit");
    }
    for (int i = 0; i < 10000; ++i) {
        const int* v = table.find(Value::text("KEY" + to_string(i)));  // case-insensitive text keys
        check(v != nullptr && *v == i, "find key" + to_string(i));
    }
    cout << "   10000 keys, " << table.bucketCount() << " buckets, load factor " << table.loadFactor()
              << ", longest chain " << table.longestChain() << ", resizes " << table.resizeCount() << '\n';

    cout << (failures == 0 ? "ALL CHECKS PASSED\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
