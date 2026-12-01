#ifndef MINIDB_INDEX_H
#define MINIDB_INDEX_H

#include "Record.h"
#include "Value.h"

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
using namespace std;

/*
 * Bound / Range — one end of a range and a whole range of values, used by
 * range queries (BETWEEN, <, <=, >, >=). A missing bound means "unbounded".
 */
struct Bound
{
    bool present = false;
    Value value;
    bool inclusive = true;
};

// Range: a low and a high Bound; contains() tests both ends.
struct Range
{
    Bound low;
    Bound high;
    bool contains(const Value &v) const;
    bool aboveLow(const Value &v) const;  // v satisfies the low bound
    bool belowHigh(const Value &v) const; // v satisfies the high bound
};

enum class IndexKind
{
    Hash,
    Avl
};

// What an index can do efficiently. Every index can do exact matches.
enum class IndexCapability
{
    ExactMatch, // findEqual / countEqual
    Range,      // findRange
    Ordered     // sorted, minimum, maximum, topK
};

/*
 * UnsupportedIndexOperation — thrown if code calls an operation that an index
 * declared it does not support. It signals a programming error (the planner
 * must check supports() first); it is never shown as a normal query result.
 */
class UnsupportedIndexOperation : public logic_error
{
public:
    explicit UnsupportedIndexOperation(const string &what) : logic_error(what) {}
};

/*
 * Index — the Index ADT (F3): the operations every index in the database
 * supports, independent of how the index is built. HashIndex and AvlIndex
 * implement it; the Database and the QueryEngine only ever use Index& / Index*,
 * so one kind of index can be replaced by another without touching them.
 *
 * An index maps a key (the value of one field) to the records having it.
 * Many records may share a key (F4/F5 duplicates): every operation works
 * with lists of records, and remove() takes the record as well as the key.
 *
 * Operations that not every index supports efficiently - our design choice:
 *   An index states its abilities through supports(capability). The query
 *   planner asks before it uses an index, and falls back to a full scan when
 *   no index on the field can do the job. A hash index therefore declares
 *   only ExactMatch; range, ordered, min/max and top-k exist only on AVL.
 *   The base class gives the ordered operations a default body that throws
 *   UnsupportedIndexOperation, so a hash index cannot be misused silently.
 *   We rejected the alternative of letting HashIndex "fake" range queries by
 *   scanning all its keys: it would hide an O(n) cost behind an interface
 *   that looks like an index lookup, and the statistics printed after each
 *   query would then claim an index was used when it really was a scan.
 */
class Index
{
public:
    Index(const string &fieldName, size_t fieldIndex) : fieldName_(fieldName), fieldIndex_(fieldIndex) {}
    virtual ~Index() = default;
    Index(const Index &) = delete;
    Index &operator=(const Index &) = delete;

    const string &fieldName() const { return fieldName_; }
    size_t fieldIndex() const { return fieldIndex_; }

    virtual IndexKind kind() const = 0;
    virtual string kindName() const = 0;
    virtual bool supports(IndexCapability capability) const = 0;

    // --- maintenance (keeps the index consistent with the records) ---
    virtual void insert(const Value &key, Record *record) = 0;
    virtual bool remove(const Value &key, Record *record) = 0;
    virtual void clear() = 0;
    virtual size_t entryCount() const = 0;       // records indexed
    virtual size_t distinctKeyCount() const = 0; // different values

    // --- every index ---
    virtual vector<Record *> findEqual(const Value &key) const = 0;
    virtual size_t countEqual(const Value &key) const = 0;

    // --- only if supports(Range) / supports(Ordered) ---
    virtual vector<Record *> findRange(const Range &range) const;
    virtual vector<Record *> sorted(bool ascending, size_t limit) const; // limit 0 = all
    virtual vector<Record *> minimum() const;                            // all records sharing the smallest value
    virtual vector<Record *> maximum() const;                            // all records sharing the largest value
    virtual vector<Record *> topK(size_t k, bool highest) const;

    // --- diagnostics ---
    virtual vector<string> statistics() const = 0;
    // A drawing of the structure if it has one and it is small enough.
    virtual string structure(size_t maxNodes) const;

protected:
    void unsupported(const string &operation) const;

private:
    string fieldName_;
    size_t fieldIndex_;
};

// The single place that knows the concrete index classes (factory function).
unique_ptr<Index> createIndex(IndexKind kind, const string &fieldName, size_t fieldIndex);
string indexKindName(IndexKind kind);

#endif
