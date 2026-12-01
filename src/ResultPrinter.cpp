#include "ResultPrinter.h"

#include "TextUtils.h"

#include <ostream>

using namespace std;

void ResultPrinter::printTable(const vector<Record*>& records, const vector<size_t>& requested,
                               size_t maxRows) const {
    if (records.empty()) {
        out_ << "  (no records)\n";
        return;
    }
    vector<size_t> columns = requested;
    if (columns.empty()) {
        for (size_t f = 0; f < schema_.size(); ++f) columns.push_back(f);
    }
    const size_t shown = (maxRows == 0 || records.size() < maxRows) ? records.size() : maxRows;

    vector<size_t> widths;
    for (size_t col : columns) {
        size_t w = schema_.field(col).label.size();
        for (size_t i = 0; i < shown; ++i) {
            const size_t len = records[i]->get(col).toString().size();
            if (len > w) w = len;
        }
        widths.push_back(w);
    }

    string header = " ", rule = " ";
    for (size_t c = 0; c < columns.size(); ++c) {
        const Field& f = schema_.field(columns[c]);
        header += " " + (f.type == FieldType::Number ? textutils::padLeft(f.label, widths[c]) : textutils::padRight(f.label, widths[c])) + " ";
        rule += " " + string(widths[c], '-') + " ";
    }
    out_ << header << '\n' << rule << '\n';
    for (size_t i = 0; i < shown; ++i) {
        string row = " ";
        for (size_t c = 0; c < columns.size(); ++c) {
            const Value& v = records[i]->get(columns[c]);
            row += " " + (v.isNumber() ? textutils::padLeft(v.toString(), widths[c]) : textutils::padRight(v.toString(), widths[c])) + " ";
        }
        out_ << row << '\n';
    }
    if (shown < records.size()) {
        out_ << "  ... " << (records.size() - shown) << " more row(s) not shown (add LIMIT ALL or LIMIT n)\n";
    }
}

void ResultPrinter::printRecord(const Record& record) const {
    size_t width = 0;
    for (size_t f = 0; f < schema_.size(); ++f) {
        if (schema_.field(f).name.size() > width) width = schema_.field(f).name.size();
    }
    for (size_t f = 0; f < schema_.size(); ++f) {
        out_ << "  " << textutils::padRight(schema_.field(f).name, width) << " : " << record.get(f).toString() << '\n';
    }
}

void ResultPrinter::printReport(const QueryResult& result, size_t totalRecords) const {
    out_ << "  [" << result.records.size() << " result(s) | method: " << result.method << " | examined "
         << result.examined << " of " << totalRecords << " records | " << textutils::formatFixed(result.microseconds / 1000.0, 3)
         << " ms]\n";
}
