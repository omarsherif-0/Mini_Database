#ifndef MINIDB_BENCHMARK_H
#define MINIDB_BENCHMARK_H

#include "Database.h"
#include "Query.h"

#include <iosfwd>
using namespace std;

/*
 * Benchmark — measures how much the indexes actually speed queries up (the
 * measurement part of the assignment, listed as F9 in our feature map).
 *
 * For one query it times every applicable method on the SAME data:
 *   full scan, HASH index (exact match only) and AVL index.
 * Fresh temporary indexes are built for the experiment (their build time is
 * reported too), so the result does not depend on which indexes the user has
 * created, and the database itself is never modified.
 *
 * With SCALE n the records are copied n times (copies get new ids) to show
 * how each method grows with the table size: a scan grows linearly, a hash
 * lookup stays flat, an AVL lookup grows with log n plus the result size.
 *
 * Each method is repeated many times and the average is reported, because a
 * single query on 380 records takes only microseconds and one measurement
 * would be mostly timer noise. All methods must return the same number of
 * records; the report says whether they agree.
 */
class Benchmark
{
public:
    Benchmark(const Database &db, ostream &out) : db_(db), out_(out) {}

    void runCondition(const Condition &condition, size_t scale) const;
    void runSort(size_t field, size_t scale) const;

private:
    const Database &db_;
    ostream &out_;
};

#endif
