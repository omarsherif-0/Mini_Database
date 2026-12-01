#ifndef MINIDB_SCHEMA_H
#define MINIDB_SCHEMA_H

#include "Value.h"

#include <string>
#include <vector>
using namespace std;

/*
 * Field — the description of one column: its name (used in commands), a short
 * label (used as the column header, and also accepted in commands) and its type.
 */
struct Field
{
    string name;
    string label;
    FieldType type = FieldType::Text;
};

/*
 * Schema — the list of fields every record has. It is read from the first
 * non-comment line of the data file, so the program is not tied to one
 * dataset: the same code works for any file whose first field is a numeric
 * "id".
 *
 * Header line format:   name:type:label|name:type:label|...
 *   type is "num" or "text"; the label is optional (defaults to the name).
 */
class Schema
{
public:
    bool parseHeader(const string &line, string &error);
    string headerLine() const;

    size_t size() const { return fields_.size(); }
    const Field &field(size_t index) const { return fields_[index]; }

    // Finds a field by name or label, ignoring case. A linear scan is right
    // here: a schema has a handful of fields, not thousands.
    bool findField(const string &nameOrLabel, size_t &index) const;

    static const size_t kIdField = 0;

private:
    vector<Field> fields_;
};

#endif
