#ifndef MINIDB_SORTING_H
#define MINIDB_SORTING_H

#include "Record.h"

#include <vector>
using namespace std;

/*
 * RecordSorter — our own merge sort for record lists (std::sort is not
 * allowed). Used when a query needs sorted output but there is no AVL index
 * on the field (full scan + sort), for ORDER BY, and to order OR results.
 *
 * Merge sort was chosen because it is O(n log n) in the worst case and
 * STABLE: records with equal values keep their original order. The AVL index
 * also keeps equal values in insertion order, so "SORT field" gives the same
 * order with or without an index, which lets us compare the two methods.
 */
class RecordSorter
{
public:
    static void sortByField(vector<Record *> &records, size_t field, bool ascending);
    static void sortById(vector<Record *> &records);

private:
    static void mergeSort(vector<Record *> &records, vector<Record *> &buffer, size_t begin,
                          size_t end, size_t field, bool ascending);
};

#endif
