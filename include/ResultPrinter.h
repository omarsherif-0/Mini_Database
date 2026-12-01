#ifndef MINIDB_RESULT_PRINTER_H
#define MINIDB_RESULT_PRINTER_H

#include "Query.h"
#include "Record.h"
#include "Schema.h"

#include <iosfwd>
#include <vector>
using namespace std;

/*
 * ResultPrinter — formats query results for the console (F8).
 *
 * Records are shown as an aligned table: column widths are computed from the
 * values actually shown, numbers are right-aligned and text left-aligned, and
 * the header uses each field's short label. Long results are cut after a
 * display limit with a note saying how many rows were hidden, so a query on
 * the whole table never floods the screen by accident. After every query a
 * one-line report says which method was used (index or full scan), how many
 * records were examined and how long it took (F6).
 */
class ResultPrinter
{
public:
    static const size_t kDefaultDisplayRows = 25;

    ResultPrinter(const Schema &schema, ostream &out) : schema_(schema), out_(out) {}

    // columns: indexes of the fields to show (empty = all fields).
    void printTable(const vector<Record *> &records, const vector<size_t> &columns,
                    size_t maxRows) const;
    void printRecord(const Record &record) const; // one record, one field per line
    void printReport(const QueryResult &result, size_t totalRecords) const;

private:
    const Schema &schema_;
    ostream &out_;
};

#endif
