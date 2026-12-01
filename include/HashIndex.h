#ifndef MINIDB_HASH_INDEX_H
#define MINIDB_HASH_INDEX_H

#include "HashTable.h"
#include "Index.h"
using namespace std;

/*
 * HashIndex — an Index (F3) built on our separate-chaining HashTable (F4).
 *
 * Maps each distinct value of one field (text or number) to the list of
 * records having that value, so "all matches whose referee is M Oliver" is
 * one hash lookup plus reading the list: O(1) on average, independent of
 * the number of records.
 *
 * Supports only ExactMatch (see the design note in Index.h): a hash table
 * keeps no order, so ranges, sorting, min/max and top-k are left to the AVL
 * index or to a full scan.
 */
class HashIndex : public Index
{
public:
    HashIndex(const string &fieldName, size_t fieldIndex) : Index(fieldName, fieldIndex) {}

    IndexKind kind() const override { return IndexKind::Hash; }
    string kindName() const override { return "HASH"; }
    bool supports(IndexCapability capability) const override { return capability == IndexCapability::ExactMatch; }

    void insert(const Value &key, Record *record) override;
    bool remove(const Value &key, Record *record) override;
    void clear() override;
    size_t entryCount() const override { return entries_; }
    size_t distinctKeyCount() const override { return table_.size(); }

    vector<Record *> findEqual(const Value &key) const override;
    size_t countEqual(const Value &key) const override;

    vector<string> statistics() const override;

private:
    HashTable<vector<Record *>> table_;
    size_t entries_ = 0;
};

#endif
