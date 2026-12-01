#ifndef MINIDB_AVL_INDEX_H
#define MINIDB_AVL_INDEX_H

#include "AvlTree.h"
#include "Index.h"
using namespace std;

/*
 * AvlIndex — an Index (F3) built on our AvlTree (F5), ordered by the values
 * of one field.
 *
 * Supports every capability: exact match (O(log n)), ranges, ascending and
 * descending listings, minimum / maximum (all records sharing the extreme
 * value) and the k highest / lowest records. Ties keep the order in which
 * records were added, so results match a stable sort of the full table.
 */
class AvlIndex : public Index
{
public:
    AvlIndex(const string &fieldName, size_t fieldIndex) : Index(fieldName, fieldIndex) {}

    IndexKind kind() const override { return IndexKind::Avl; }
    string kindName() const override { return "AVL"; }
    bool supports(IndexCapability) const override { return true; }

    void insert(const Value &key, Record *record) override { tree_.insert(key, record); }
    bool remove(const Value &key, Record *record) override { return tree_.remove(key, record); }
    void clear() override { tree_.clear(); }
    size_t entryCount() const override { return tree_.entryCount(); }
    size_t distinctKeyCount() const override { return tree_.nodeCount(); }

    vector<Record *> findEqual(const Value &key) const override;
    size_t countEqual(const Value &key) const override;
    vector<Record *> findRange(const Range &range) const override;
    vector<Record *> sorted(bool ascending, size_t limit) const override;
    vector<Record *> minimum() const override;
    vector<Record *> maximum() const override;
    vector<Record *> topK(size_t k, bool highest) const override;

    vector<string> statistics() const override;
    string structure(size_t maxNodes) const override { return tree_.draw(maxNodes); }

    int height() const { return tree_.height(); }
    bool verify(string &problem) const { return tree_.verify(problem); }

private:
    AvlTree tree_;
};

#endif
