#ifndef MINIDB_RECORD_H
#define MINIDB_RECORD_H

#include "Value.h"

#include <vector>
using namespace std;

/*
 * Record — one row of the table: one Value per schema field, field 0 being the
 * unique numeric id.
 *
 * Records are created on the heap and owned by the Database; indexes only hold
 * pointers to them. Because a record never moves in memory, adding or
 * deleting other records never invalidates the pointers stored in indexes.
 */
class Record
{
public:
    explicit Record(const vector<Value> &values) : values_(values) {}

    long id() const { return static_cast<long>(values_[0].asNumber()); }
    size_t fieldCount() const { return values_.size(); }
    const Value &get(size_t field) const { return values_[field]; }
    void set(size_t field, const Value &value) { values_[field] = value; }

private:
    vector<Value> values_;
};

#endif
