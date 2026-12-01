#include "Sorting.h"

using namespace std;

void RecordSorter::sortByField(vector<Record*>& records, size_t field, bool ascending) {
    if (records.size() < 2) return;
    vector<Record*> buffer(records.size(), nullptr);
    mergeSort(records, buffer, 0, records.size(), field, ascending);
}

void RecordSorter::sortById(vector<Record*>& records) { sortByField(records, 0, true); }

// Sorts records[begin, end) using buffer as scratch space.
void RecordSorter::mergeSort(vector<Record*>& records, vector<Record*>& buffer, size_t begin,
                             size_t end, size_t field, bool ascending) {
    if (end - begin < 2) return;
    const size_t middle = begin + (end - begin) / 2;
    mergeSort(records, buffer, begin, middle, field, ascending);
    mergeSort(records, buffer, middle, end, field, ascending);

    size_t left = begin, right = middle, out = begin;
    while (left < middle && right < end) {
        const int c = records[right]->get(field).compare(records[left]->get(field));
        // Take from the right half only if it is strictly "earlier"; on ties
        // the left element goes first, which is what makes the sort stable.
        const bool takeRight = ascending ? c < 0 : c > 0;
        buffer[out++] = takeRight ? records[right++] : records[left++];
    }
    while (left < middle) buffer[out++] = records[left++];
    while (right < end) buffer[out++] = records[right++];
    for (size_t i = begin; i < end; ++i) records[i] = buffer[i];
}
