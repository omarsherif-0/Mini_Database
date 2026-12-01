#ifndef MINIDB_QUERY_ENGINE_H
#define MINIDB_QUERY_ENGINE_H

#include "Database.h"
#include "Query.h"
using namespace std;

/*
 * QueryEngine — runs queries against the Database and decides HOW to run
 * them (F6, F7): with a suitable index when one exists, otherwise with a full
 * scan. Every result carries a description of the method used, the number of
 * records examined and the time taken.
 *
 * Planning rules
 *  - "=" uses a HASH index on the field if there is one (O(1)), else an AVL
 *    index (O(log n)).
 *  - <, <=, >, >=, BETWEEN need order, so only an AVL index can help.
 *  - "!=" and CONTAINS match almost everything / need substring search, so no
 *    index helps; they are always evaluated by scanning.
 *  - AND: the most selective indexed condition drives the query (for "=" the
 *    index itself tells us how many records match, in O(1) or O(log n));
 *    the other conditions are checked only on those candidate records.
 *  - OR: if every condition can use an index, the index results are united
 *    (duplicates removed with our HashTable). If even one condition has no
 *    index, a single full scan is cheaper than scan + index lookups.
 *  - SORT / TOP / BOTTOM / MIN / MAX use an AVL index on the field if there
 *    is one; otherwise a full scan (plus our merge sort when order is needed).
 *
 * All index access goes through the Index ADT.
 */
class QueryEngine
{
public:
    explicit QueryEngine(const Database &database) : db_(database) {}

    QueryResult select(const ConditionList &where) const;
    QueryResult sortedBy(size_t field, bool ascending, size_t limit) const; // limit 0 = all
    QueryResult top(size_t field, size_t k, bool highest) const;
    QueryResult extreme(size_t field, bool maximum) const;
    QueryResult byId(long id) const;

    // Full scan used by select() and by the benchmark.
    static vector<Record *> scan(const Database &db, const ConditionList &where);

private:
    const Database &db_;

    // Index that can answer condition c on its own, or nullptr.
    const Index *indexFor(const Condition &c) const;
    static vector<Record *> runOnIndex(const Index &index, const Condition &c);
    string scanReason(const ConditionList &where) const;
};

#endif
