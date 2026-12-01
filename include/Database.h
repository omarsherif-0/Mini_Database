#ifndef MINIDB_DATABASE_H
#define MINIDB_DATABASE_H

#include "Index.h"
#include "Record.h"
#include "Schema.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>
using namespace std;

/*
 * Database — the table of records plus all of its indexes (F1, F2, F6).
 *
 * Responsibilities
 *  - load the dataset file at start-up and save it back (F1, F2);
 *  - own every Record (heap-allocated, so indexes can keep stable pointers);
 *  - add, update and delete records while keeping ids unique (F2);
 *  - create and drop indexes of either kind on any field at run time, and
 *    keep EVERY index consistent with the records on every change (F6).
 *
 * Indexes are held only as Index (the ADT). The one index that always exists
 * is the primary HASH index on "id": it enforces uniqueness, serves SHOW <id>,
 * UPDATE and DELETE in O(1), and is used by the planner for "id = ..." like any
 * other index. It cannot be dropped.
 *
 * Record order: records keep the order of the file (new ones at the end), so
 * a full scan lists them in a stable, predictable order. Deleting a record is
 * therefore O(n) in the record array (plus O(1)/O(log n) per index), which is
 * negligible for thousands of records and keeps saved files tidy.
 *
 * File format (data/dataset.txt): '#' lines before the schema are comments and
 * are preserved on save; the first other line is the schema (see Schema.h);
 * every following line is one record, fields separated by '|'.
 */
class Database
{
public:
    Database() = default;
    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    bool load(const string &path, vector<string> &warnings, string &error);
    // Saves to `path`, or to the loaded file when path is empty.
    bool save(const string &path, string &message);

    const Schema &schema() const { return schema_; }
    const string &filePath() const { return path_; }
    bool hasUnsavedChanges() const { return modified_; }

    size_t recordCount() const { return records_.size(); }
    template <typename Visitor>
    void forEachRecord(Visitor visit) const
    {
        for (const unique_ptr<Record> &r : records_)
            visit(r.get());
    }

    Record *findById(long id) const;
    long nextFreeId() const;

    bool insertRecord(const vector<Value> &values, string &error);
    bool updateRecord(long id, const vector<pair<size_t, Value>> &changes, string &error);
    bool deleteRecord(long id, string &error);

    bool createIndex(IndexKind kind, size_t field, string &error);
    bool dropIndex(IndexKind kind, size_t field, string &error);
    const Index *indexOn(size_t field, IndexKind kind) const;
    // The index the planner should use for this field and capability, or
    // nullptr. For exact matches a HASH index is preferred (O(1) vs O(log n)).
    const Index *bestIndexFor(size_t field, IndexCapability capability) const;
    vector<const Index *> indexes() const;
    bool isPrimary(const Index *index) const;

    // Validates a value for a field (type, and id rules for the id field).
    bool validateValue(size_t field, const Value &value, string &error) const;

private:
    Schema schema_;
    vector<unique_ptr<Record>> records_;
    vector<unique_ptr<Index>> indexes_; // indexes_[0] is the primary index on id
    vector<string> headerComments_;
    string path_;
    bool modified_ = false;

    void addToIndexes(Record *record);
    void removeFromIndexes(Record *record);
    bool addRecordInternal(const vector<Value> &values, string &error);
};

#endif
